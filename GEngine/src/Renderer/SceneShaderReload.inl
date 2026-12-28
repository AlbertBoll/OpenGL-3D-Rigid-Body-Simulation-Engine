// Included by SceneRenderResources.cpp after the built-in stage adapters.
namespace SceneShaders
{
    inline std::atomic_uint64_t previewRevision{};
    thread_local std::uint64_t coverageRevision{};
    std::uint64_t CoverageRevision() noexcept { return coverageRevision; }

    std::string PathText(const fs::path& path)
    {
        const auto text = path.generic_u8string();
        return std::string(text.begin(), text.end());
    }

    void Load(Sources& result, const std::string& name)
    {
        if (result.stages.contains(name)) return;
        result.Load(name);
        auto& stage = result.stages.at(name);
        if (!stage.error.empty()) return;
        std::string bytes;
        for (const auto& file : stage.files)
        {
            Field(bytes, file);
            Field(bytes, result.files.at(file));
        }
        stage.fingerprint = Hex(Sha256(bytes));
    }

    std::shared_ptr<const Sources> Snapshot(const fs::path& directory, const std::set<std::string>& roots)
    {
        auto result = std::make_shared<Sources>();
        result->directory = directory;
        for (const auto& name : roots) Load(*result, name);
        return result;
    }

    std::uint64_t PreviewKey(const Sources& sources)
    {
        std::string bytes = "renderer-preview/3";
        for (const auto& [name, stage] : sources.stages)
        {
            Field(bytes, name);
            Field(bytes, stage.fingerprint);
        }
        const auto digest = Sha256(bytes);
        std::uint64_t key{};
        std::memcpy(&key, digest.data(), sizeof(key));
        return key ? key : 1;
    }

    Recipe SurfaceRecipe(const SceneShaderRecipe& recipe, Asset::ShaderVariantKey key)
    {
        Recipe result;
        result.inspectPacked = [blocks=recipe.SurfaceBlocks(),profile=key.value==1 || key.value==2,
                                mixed=LayoutOf(recipe.receiver)==LightmapLayout::MixedSurface](const Asset::Shader& shader) {
            return InspectPacked(shader,false,{},blocks,profile,mixed);
        };
        result.receiver = recipe.kind == SceneMaterialKind::Lit && recipe.authored.has_value();
        result.primary = result.receiver;
        if (result.receiver)
        {
            const auto mode = recipe.authored == MaterialKind::Standard ? "Opaque" : "Masked and transparent";
            const auto lighting = !recipe.localProbe ? "surface" : UsesSurfaceLighting(recipe.receiver) ?
                "Surface lighting" : UsesDirectionalLightmap(recipe.receiver) ?
                "lightmap" : DiffuseReceiver(recipe.receiver) == IndirectReceiver::LocalProbe ? "local probe" : "irradiance field";
            result.label = std::format("{} {}{} ({}.{})", mode, lighting, key.value ? " profile" : "",
                                       int(recipe.receiver), key.value);
        }
        else result.label = std::format("{} (variant {})", recipe.Fragment(), key.value);
        result.roots = {recipe.Vertex(), recipe.Fragment()};
        result.pack = [recipe, key](const Sources& inputs) {
            auto desc = DescribeSceneProgram(recipe, &inputs);
            if (!desc) throw std::runtime_error(DescribeSceneResourceError(desc.error()));
            auto source = desc->Select(key);
            if (!source) throw std::runtime_error(source.error().log);
            return **source;
        };
        return result;
    }

    void AppendViewMaterials(std::vector<Recipe>& requests)
    {
        requests.push_back(SurfaceRecipe(SceneShaderRecipe(SceneMaterialKind::Sky, {}), {}));
        requests.push_back(SurfaceRecipe(SceneShaderRecipe(SceneMaterialKind::PointLight, {}), {}));
        const MaterialParameterDecl helper[] {
            {"u_baseColor", MaterialParameterType::Float4, std::array<float, 4>{1, 1, 1, 1}},
            {"u_useVertexColor", MaterialParameterType::Boolean, true}
        };
        requests.push_back(SurfaceRecipe(SceneShaderRecipe(SceneMaterialKind::Helper, helper), {}));
    }

    Recipe Files(std::string label, std::initializer_list<Input> roots, std::uint32_t key,
                 std::string defines, std::function<void(Asset::ShaderStage, std::string&)> adapter)
    {
        Recipe result;
        result.label = std::move(label) + " (variant " + std::to_string(key) + ")";
        for (const auto& input : roots) result.roots.push_back(input.file);
        result.pack = [stages = std::vector<Input>(roots), key, defines = std::move(defines),
                       adapter = std::move(adapter)](const Sources& inputs) {
            std::vector<std::string> text;
            std::vector<Asset::ShaderSource> view;
            text.reserve(stages.size());
            for (const auto& stage : stages)
            {
                const auto& file = inputs.stages.at(stage.file);
                if (!file.error.empty()) throw std::runtime_error(file.error);
                auto& source = text.emplace_back(file.text);
                source.insert(source.find('\n') + 1, defines);
                if (adapter) adapter(stage.stage, source);
                view.push_back({stage.stage, source, stage.file});
            }
            // Each pass requested one fully specialized program. Preserve the
            // description's default slot, and identify the pass permutation
            // separately in the binary key.
            auto desc = Asset::ShaderDescription::Create({view, {}, {}});
            if (!desc) throw std::runtime_error(desc.error().log);
            auto selected = **desc->Select();
            selected.key = {key};
            return selected;
        };
        return result;
    }
}

struct SceneShaderReloadState
{
    using Sources = SceneShaders::Sources;
    using Recipe = SceneShaders::Recipe;
    using Clock = SceneShaders::Clock;
    using Access = SceneShaders::Access;
    SceneShaderReload::Status status;
    SDL_GLContext context = SDL_GL_GetCurrentContext();
    SceneShaders::ProgramBinaryCache cache;
    SceneShaders::Costs initial;
    std::shared_ptr<const Sources> published, observed;
    std::set<std::string> roots;
    std::vector<std::shared_ptr<const SceneShaders::Target>> live;
    // Keep the fixed set of interactive view programs until a scene change.
    // Dynamic admissions transfer to their requester on first consumption.
    std::vector<Asset::Shader> prepared;
    std::vector<std::shared_ptr<SceneShaders::Target>> required, failedRequests;
    std::vector<BackgroundTask> history;
    std::string admissionError;
    std::shared_ptr<SceneShaders::Generation> build;
    std::unique_ptr<EnvironmentShaderRefresh> lighting;
    std::future<std::shared_ptr<const Sources>> scan;
    Clock::time_point nextScan{}, nextCheck{}, lastInteraction{};
    unsigned responsiveFrames{};
    bool requested{}, settling{}, changedSet{}, released{}, manual{};
    SceneShaders::ShaderImportThread importer; // Destroyed first, while the cache still exists.

    explicit SceneShaderReloadState(const std::filesystem::path& directory)
        : cache(directory), importer(cache.driver) {}

#include "SceneShaderTasks.inl"

    void Track(Recipe recipe, const SceneShaders::Variant& variant, const Asset::Shader& shader,
               const std::shared_ptr<std::string>& identity, SceneShaders::AuthoredInterface authored = {},
               std::vector<Asset::ShaderReflection> packed = {})
    {
        if (SDL_GL_GetCurrentContext() != context) return;
        auto layout = SceneShaders::Inspect(Access::Program(shader), variant.stages);
        live.push_back(std::make_shared<SceneShaders::Target>(std::move(recipe), Access::Observe(shader),
                                                              identity, std::move(layout), variant.key, std::move(authored),
                                                              std::move(packed)));
        changedSet = true;
    }

    // Add explicit custom or legacy file roots without invalidating a
    // snapshot already being read by the importer.
    void Register(std::span<const std::string> names)
    {
        if (std::ranges::all_of(names, [&](const auto& name) { return roots.contains(name); })) return;
        auto next = std::make_shared<Sources>(*published);
        for (const auto& name : names)
        {
            SceneShaders::Load(*next, name);
            if (const auto& error = next->stages.at(name).error; !error.empty()) throw std::runtime_error(error);
        }
        if (next->stages.size() > 128) throw std::runtime_error("Too many watched shader roots");
        roots.insert(names.begin(), names.end());
        published = std::move(next);
        if (build || scan.valid()) requested = true;
    }

    // A cancelled generation has no live owner references. Scene switching
    // can proceed while it retires on the worker. Signal retirement only once.
    void Release(bool applied = false, bool failed = false) noexcept
    {
        if (!build || released) return;
        lighting.reset();
        if (!applied) build->cancelled.store(true);
        build->Resume();
        build->published = applied;
        Record(applied ? TaskState::Completed : failed ? TaskState::Failed : TaskState::Canceled);
        released = true;
        build->retire.release();
    }

    void Discard()
    {
        Log::GetCoreLogger()->info("Shader reload discarded obsolete candidate qpc={}", SDL_GetPerformanceCounter());
        status.message = "Sources or receivers changed. Checking again.";
        Release();
        requested = true;
    }

    void Reject(std::string diagnostic)
    {
        status.diagnostic = std::move(diagnostic);
        const bool first = !required.empty();
        status.message = first ? "A required program failed. Correct the shader and retry." :
            std::format("Reload failed. Generation {} remains active.", status.generation);
        Log::GetCoreLogger()->warn("Shader reload {} qpc={} {}", status.message, SDL_GetPerformanceCounter(), status.diagnostic);
        if (!build || released) Record(TaskState::Failed);
        Release(false, true);
        if (first)
        {
            admissionError = status.diagnostic;
            failedRequests = std::move(required);
            required.clear();
        }
        status.busy = false;
    }

    void StartScan(const std::string& folder)
    {
        using namespace SceneShaders;
        manual = std::exchange(requested, false);
        const auto directory = PathFromUtf8(folder);
        nextScan = Clock::now() + std::chrono::milliseconds(500);
        auto task = std::make_shared<std::packaged_task<std::shared_ptr<const Sources>()>>(
            [directory, files = roots, last = observed, force = manual || settling]() -> std::shared_ptr<const Sources> {
                if (!force && last->directory == directory && last->stages.size() == files.size() &&
                    std::ranges::all_of(last->stages, [](const auto& row) { return row.second.error.empty(); }))
                {
                    if (last->MatchesDisk()) return {};
                }
                return Snapshot(directory, files);
            });
        scan = task->get_future();
        importer.Submit([task] { (*task)(); });
    }

    void ProcessScan(std::shared_ptr<const Sources> inputs)
    {
        using namespace SceneShaders;
        if (!inputs || requested) return;
        const bool stable = inputs->stages == observed->stages && inputs->files == observed->files &&
                            inputs->directory == observed->directory;
        observed = inputs;
        if (!manual && !stable)
        {
            settling = true;
            nextScan = Clock::now() + std::chrono::milliseconds(200);
            return;
        }
        if (!manual && !settling) return;
        settling = false;
        failedRequests.clear();
        status.diagnostic.clear();
        status.failedStage.clear();
        auto job = std::make_shared<Generation>();
        job->inputs = inputs;
        for (const auto& target : live)
        {
            const auto& names = target->recipe.roots;
            if (std::ranges::none_of(names, [&](const auto& root) {
                return inputs->stages.at(root) != published->stages.at(root);
            })) continue;
            for (const auto& name : names)
                if (const auto& error = inputs->stages.at(name).error; !error.empty()) return Reject(error);
            auto& item = job->replacements.emplace_back(target);
            if (const auto slot = target->slot.lock())
                item.realize = target->recipe.prepareDispatch || (target->recipe.receiver && slot->submitted);
        }
        if (job->replacements.empty())
        {
            // Roots with no live program still feed future permutations.
            // Adopt the complete scan (including newly shared includes) so
            // the first later request cannot compile from a stale snapshot.
            previewRevision.store(PreviewKey(*inputs));
            published = std::move(inputs);
            status.message = std::format("No changes to live shaders. Generation {}.", status.generation);
            return;
        }
        if (job->replacements.size() > 128) return Reject("More than 128 live programs affected. Close unused previews and retry.");
        status.busy = true;
        status.message = std::format("Compiling {} programs. Generation {} remains active.", job->replacements.size(), status.generation);
        Log::GetCoreLogger()->info("Shader reload begin qpc={} live={} affected={} manual={} files={}",
            SDL_GetPerformanceCounter(), live.size(), job->replacements.size(), manual, inputs->files.size());
        nextCheck = Clock::now() + std::chrono::milliseconds(200);
        importer.Submit([this, job] { job->Run(cache); });
        build = std::move(job);
        released = false;
    }

    bool Advance(const SceneShaderReload::Schedule& schedule)
    {
        using namespace SceneShaders;
        auto& job = *build;
        if (released)
        {
            if (!job.done.load()) return false;
            const auto usage = GpuMemoryCharge::Usage();
            Log::GetCoreLogger()->info("Shader {} retired qpc={} applied={} source={} isolated={} cache_hits={} writes={} fallback={} "
                "pack_ms={:.2f} compile_ms={:.2f} import_ms={:.2f} max_import_ms={:.2f} reflect_ms={:.2f} "
                "realized={} first_use_ms={:.2f} max_first_use_ms={:.2f} first_use_qpc={} managed={} refused={}",
                job.required ? "admission" : "reload", SDL_GetPerformanceCounter(), job.published, job.costs.source, job.costs.isolated, job.costs.hits, job.costs.stored,
                job.costs.fallback, job.costs.packMs, job.costs.compileMs, job.costs.importMs, job.costs.maxImportMs,
                job.costs.reflectMs, job.realized.load(), job.costs.firstUseMs, job.costs.maxFirstUseMs,
                job.costs.firstUseStart, usage.live, usage.refused);
            build.reset();
            status.busy = !required.empty();
            return false;
        }
        if (job.required) { AdmitRequired(); return false; }
        if (requested || job.obsolete.load()) { Discard(); return false; }
        if (!job.ready.load()) return false;
        if (!job.failure.empty())
        {
            if (!job.inputs->MatchesDisk()) Discard();
            else { status.failedStage = std::move(job.failedStage); Reject(std::move(job.failure)); }
            return false;
        }
        const bool environment = std::ranges::any_of(job.replacements, [](const auto& item) {
            return item.target->recipe.environment;
        });
        if (environment && !lighting)
        {
            lighting = std::make_unique<EnvironmentShaderRefresh>();
            status.message = "Rebuilding lighting. The last complete generation remains active.";
        }
        if (lighting && Clock::now() >= nextCheck)
        {
            nextCheck = Clock::now() + std::chrono::milliseconds(200);
            if (!job.inputs->MatchesDisk()) { Discard(); return false; }
        }
        if (lighting && !lighting->Advance(schedule, [&](GLuint old) {
            for (const auto& item : job.replacements)
                if (auto slot = item.target->slot.lock(); slot && slot->program == old) return item.incoming;
            return old;
        })) return false;
        const auto start = Clock::now();
        std::vector<std::shared_ptr<Asset::ShaderStorage>> owners;
        bool coverage{};
        for (const auto& item : job.replacements)
        {
            owners.push_back(item.target->slot.lock());
            if (!owners.back()) { Discard(); return false; }
            coverage |= item.target->recipe.coverage;
        }
        const auto preview = PreviewKey(*job.inputs);
        auto message = std::format("Generation {} applied to {} programs in {:.1f} ms.",
            status.generation + 1, owners.size(), Milliseconds(job.start));
        GLint bound{};
        glGetIntegerv(GL_CURRENT_PROGRAM, &bound);
        if (!job.inputs->MatchesDisk()) { Discard(); return false; }
        for (size_t i = 0; i < owners.size(); ++i)
        {
            if (!owners[i]->assignments || owners[i]->assignments->empty()) continue;
            auto& item = job.replacements[i];
            const auto& locations = Access::Uniforms(item.candidate);
            for (const auto& [name, set] : *owners[i]->assignments)
                if (!locations.contains(name) || locations.at(name) < 0)
                    throw std::runtime_error("Cannot restore material uniform " + name);
            glUseProgram(item.incoming);
            for (const auto& [name, set] : *owners[i]->assignments) set(locations.at(name));
            glUseProgram(bound);
            if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Could not restore material uniforms");
        }
        const auto products = lighting ? lighting->Commit() : 0;
        // No allocations, callbacks, active frame leases or pass-state caches
        // during exchange. Each slot keeps its own owner, profile and handles.
        for (size_t i = 0; i < owners.size(); ++i)
        {
            auto& item = job.replacements[i];
            const bool current = owners[i]->program == GLuint(bound);
            Access::Exchange(*owners[i], item.candidate, importer.context);
            item.target->identity->swap(item.identity);
            if (current) glUseProgram(owners[i]->program);
        }
        published = job.inputs;
        previewRevision.store(preview);
        if (coverage) ++coverageRevision;
        ++status.generation;
        status.message.swap(message);
        Release(true);
        Log::GetCoreLogger()->info("Shader reload {} qpc={} publish_ms={:.3f} coverage={} lighting={}",
            status.message, SDL_GetPerformanceCounter(), Milliseconds(start), coverage, products);
        return true;
    }
};

namespace
{
    const SceneShaders::Sources* PublishedShaders()
    {
        return editorShaders && editorShaders->context == SDL_GL_GetCurrentContext()
            ? editorShaders->published.get() : nullptr;
    }
}

namespace SceneShaders
{
    const Sources& Resolve(std::span<const std::string> roots, Sources& disk)
    {
        if (PublishedShaders())
        {
            editorShaders->Register(roots);
            return *editorShaders->published;
        }
        auto root = RuntimeAssets::ResolvePath("Shaders");
        if (!root) throw std::runtime_error("Missing shader directory");
        disk.directory = fs::weakly_canonical(PathFromUtf8(*root));
        for (const auto& name : roots) Load(disk, name);
        return disk;
    }

    Asset::ShaderCreationResult Create(const Recipe& recipe, std::string* geometry) try
    {
        Sources disk;
        const auto* inputs = &Resolve(recipe.roots, disk);
        auto program = recipe.pack(*inputs);
        if (geometry)
            for (const auto& stage : program.stages)
                if (stage.type == Asset::GEOMETRY) *geometry = stage.source;
        if (!editorShaders || inputs == &disk)
        {
            std::vector<Asset::ShaderSource> stages;
            for (const auto& stage : program.stages) stages.push_back({stage.type, stage.source, stage.label});
            return Asset::CreateShaderProgram(stages);
        }
        if (auto reuse = editorShaders->Take(recipe, program)) return std::move(*reuse);
        Log::GetCoreLogger()->info("Shader on demand {}", recipe.label);
        auto shader = Link(program, Dependencies(recipe, *inputs), editorShaders->cache, editorShaders->initial);
        if (shader) editorShaders->Track(recipe, program, *shader, std::make_shared<std::string>(program.identity));
        return shader;
    }
    catch (const std::exception& e)
    {
        return std::unexpected(Asset::ShaderError{Asset::ShaderErrorCode::InvalidInput, {}, recipe.label, e.what()});
    }

    Asset::ShaderCreationResult CreateFromFiles(std::span<const std::string> paths) try
    {
        if (!PublishedShaders() || paths.empty()) return Asset::CreateShaderProgramFromFiles(paths);
        Recipe recipe;
        recipe.label = "Material";
        std::vector<Input> stages;
        for (const auto& path : paths)
        {
            const auto type = Access::FileType(path);
            const auto name = fs::canonical(PathFromUtf8(path)).lexically_relative(PublishedShaders()->directory);
            // External tools own their source paths and explicit lifetimes.
            if (!type || name.empty() || *name.begin() == "..") return Asset::CreateShaderProgramFromFiles(paths);
            auto root = PathText(name);
            recipe.roots.push_back(root);
            stages.push_back({*type, root});
            recipe.label += " " + root;
        }
        recipe.pack = [stages](const Sources& inputs) {
            std::vector<Asset::ShaderSource> sources;
            for (const auto& input : stages)
            {
                const auto& stage = inputs.stages.at(input.file);
                if (!stage.error.empty()) throw std::runtime_error(stage.error);
                sources.push_back({input.stage, stage.text, input.file});
            }
            auto description = Asset::ShaderDescription::Create({sources, {}, {}, true});
            if (!description) throw std::runtime_error(description.error().log);
            return **description->Select();
        };
        auto program = Create(recipe);
        if (program)
        {
            auto slot = Access::Observe(*program).lock();
            if (!slot->assignments) slot->assignments = std::make_unique<Asset::ShaderStorage::Assignments>();
        }
        return program;
    }
    catch (const std::exception& e)
    {
        return std::unexpected(Asset::ShaderError{Asset::ShaderErrorCode::FileRead, {}, {}, e.what()});
    }

    std::expected<bool, Asset::ShaderError> Prepare(std::span<const Recipe> recipes, std::span<Asset::Shader*> claim) try
    {
        if (!PublishedShaders() || !editorShaders->importer.context) {
            if (claim.empty()) return true;
            return std::unexpected(Asset::ShaderError{Asset::ShaderErrorCode::InvalidState, {}, {},
                "The viewport shader preparation context is unavailable."});
        }
        return editorShaders->Prepare(recipes, claim);
    }
    catch (const std::exception& e)
    {
        return std::unexpected(Asset::ShaderError{Asset::ShaderErrorCode::InvalidInput, {}, {}, e.what()});
    }
}

int SceneShaderReload::RunCompiler(int argc, wchar_t** argv) noexcept
{
    try { return SceneShaders::CompilerProtocol::Run(argc, argv); }
    catch (...) { return 10; }
}

SceneShaderReload::SceneShaderReload(const std::filesystem::path& cacheDirectory)
    : state(std::make_unique<SceneShaderReloadState>(cacheDirectory))
{
    using namespace SceneShaders;
    auto root = RuntimeAssets::ResolvePath("Shaders");
    if (!root || !state->context) throw std::runtime_error("Missing Editor shader directory or context");
    const auto directory = fs::weakly_canonical(PathFromUtf8(*root));
    auto& info = state->status;
    info.directory = PathText(directory);
    const auto repo = directory.parent_path().parent_path().parent_path().parent_path().parent_path();
    const auto working = repo / "GEngine/include/GEngine/Assets/Shaders";
    if (fs::is_regular_file(repo / "GEngine.sln") && fs::is_directory(working))
        info.workingDirectory = PathText(working);
    state->roots = {Surface, SkyVertex, SkyFragment, Helper, Point,
        "environment_cube.frag", "environment_prefilter.frag", "environment_brdf.frag",
        "background.frag", "background.vert", "bloom.vert", "bloom_down.frag",
        "bloom_up.frag", "coverage.frag", "coverage.vert", "debug_color.frag",
        "compact_visibility.vert", "compact_visibility.frag", "projected_replay.comp", "projected_footprint.comp",
        "debug_line.frag", "debug_line.vert", "depth_prepass.frag", "depth_prepass.vert",
        "display.comp", "environment.vert", "fullscreen.vert", "helper.vert",
        "local_bounce.vert", "local_bounce.frag", "local_bounce.comp",
        "selection_composite.frag", "selection_resolve.frag", "selection_tiles.comp", "shadow_directional.geom",
        "shadow_indirect.frag", "shadow_indirect.vert", "shadow_point.geom", "sun_bounds.comp", "surface.vert",
        "unlit.frag",
    };
    state->published = state->observed = Snapshot(directory, state->roots);
    previewRevision.store(PreviewKey(*state->published));
    info.driver = std::format("{} | {} | {} program binary formats | {}",
        reinterpret_cast<const char*>(glGetString(GL_RENDERER)), reinterpret_cast<const char*>(glGetString(GL_VERSION)),
        state->cache.driver.formats.size(), state->cache.driver.formats.empty() ?
        "Shared WGL compiler (driver stalls possible)" : "Isolated compiler + shared WGL import");
    info.message = "Watching renderer shaders.";
    if (!state->importer.context)
    {
        info.message = "Shader reload unavailable.";
        info.diagnostic = state->importer.unavailable;
    }
    Log::GetCoreLogger()->info("Shader reload {} directory={} {}", info.driver, info.directory, info.diagnostic);
    Asset::AssetDetail::RequireInvariant(!editorShaders);
    editorShaders = state.get();
}

SceneShaderReload::~SceneShaderReload()
{
    Cancel();
    editorShaders = nullptr;
    const auto& c = state->initial;
    Log::GetCoreLogger()->info("Shader programs on demand source={} cache_hits={} writes={} fallback={} link_ms={:.2f} import_ms={:.2f}",
        c.source, c.hits, c.stored, c.fallback, c.compileMs, c.importMs);
    state.reset();
    SceneShaders::previewRevision.store(0);
}

const SceneShaderReload::Status& SceneShaderReload::Read() const
{
    state->status.progress = state->Progress();
    return state->status;
}

std::vector<BackgroundTask> SceneShaderReload::Tasks()
{
    auto tasks = state->history;
    const auto progress = state->Progress();
    if (progress.total) tasks.insert(tasks.begin(), state->Task(progress));
    if (progress.cancelable)
    {
        tasks.front().cancelLabel = "Cancel reload";
        tasks.front().cancel = [this] { CancelReload(); };
    }
    else if (!tasks.empty() && tasks.front().progress.state == TaskState::Failed)
        tasks.front().retry = [this] { Request(); };
    return tasks;
}
std::uint64_t SceneShaderReload::PreviewRevision() noexcept { return SceneShaders::previewRevision.load(); }
std::string SceneShaderReload::EnvironmentRecipe()
{
    using namespace SceneShaders;
    const auto* inputs = PublishedShaders();
    if (!inputs) return {};
    std::string bytes = "environment/5";
    for (const auto* name : {"environment.vert", "environment_cube.frag", "environment_prefilter.frag", "environment_brdf.frag"})
    {
        Field(bytes, name);
        Field(bytes, inputs->stages.at(name).fingerprint);
    }
    return Hex(Sha256(bytes));
}
void SceneShaderReload::Request() { state->failedRequests.clear(); state->requested = true; }

void SceneShaderReload::CancelReload()
{
    if (!state->Progress().cancelable) return;
    state->status.message = "Reload canceled. Edit a shader or reload to retry.";
    state->requested = false;
    state->Release();
    state->status.busy = false;
}

void SceneShaderReload::Cancel()
{
    if ((state->build && !state->released) || state->scan.valid() || !state->required.empty())
    {
        state->status.message = "Canceled for a project change.";
        if (!state->required.empty() && (!state->build || state->released)) state->Record(TaskState::Canceled);
        state->Release();
        state->requested = automatic;
    }
    state->failedRequests.clear();
    state->prepared.clear();
    state->required.clear();
    state->status.busy = false;
}

bool SceneShaderReload::PreparingDriver() const noexcept
{
    const auto& s = *state;
    return s.build && s.build->required && s.build->activating.load();
}

void SceneShaderReload::PumpRequired(bool interacting)
{
    auto& s = *state;
    if (!s.importer.context || SDL_GL_GetCurrentContext() != s.context) return;
    try
    {
        if (interacting) s.lastInteraction = SceneShaders::Clock::now();
        if (s.build && !s.released) s.AdvanceFirstUse();
        if (s.build && (s.released || s.build->required)) s.Advance({});
        if (s.required.empty() || s.build) return;
        if (s.scan.valid())
        {
            if (s.scan.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            s.scan.get();
            s.requested |= s.manual;
        }
        s.StartRequired();
    }
    catch (const std::exception& e) { s.Reject(e.what()); }
}

bool SceneShaderReload::Update(const Schedule& schedule)
{
    auto& s = *state;
    if (!s.importer.context || SDL_GL_GetCurrentContext() != s.context) return false;
    if (!s.required.empty() || (s.build && (s.build->required || s.released))) return false;
    try
    {
        const bool removed = std::erase_if(s.live, [](const auto& t) { return t->slot.expired(); }) != 0;
        if (std::exchange(s.changedSet, false) || removed)
        {
            std::set<std::string> names;
            for (const auto& target : s.live)
                names.insert(target->recipe.roots.begin(), target->recipe.roots.end());
            s.status.sources.clear();
            for (const auto& name : names) s.status.sources += (s.status.sources.empty() ? "" : ", ") + name;
            if (s.build || automatic) s.requested = true;
        }
        if (s.build) return s.Advance(schedule);
        if (s.scan.valid())
        {
            if (s.scan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) s.ProcessScan(s.scan.get());
            return false;
        }
        if (s.requested || (automatic && SceneShaders::Clock::now() >= s.nextScan))
            s.StartScan(useWorkingDirectory && !s.status.workingDirectory.empty() ? s.status.workingDirectory : s.status.directory);
    }
    catch (const std::exception& e) { s.Reject(e.what()); }
    return false;
}
