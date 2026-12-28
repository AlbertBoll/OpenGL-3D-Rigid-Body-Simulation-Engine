#pragma once

#include "SceneShaderProgram.h"
#include "SceneShaderSources.h"
#include "ShaderCompilerProcess.h"
#include <semaphore>

namespace GEngine::SceneShaders
{
    using Clock = std::chrono::steady_clock;
    using Access = Asset::ShaderBackendAccess;
    inline double Milliseconds(Clock::time_point from)
    {
        return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
    }

    inline std::string Dependencies(const Recipe& recipe, const Sources& inputs)
    {
        std::string result;
        for (const auto& name : recipe.roots)
        {
            Field(result, name);
            Field(result, inputs.stages.at(name).fingerprint);
        }
        return result;
    }

    struct AuthoredInterface
    {
        Interface layout;
        std::vector<Asset::ShaderReflection> resources;
    };

    inline std::expected<AuthoredInterface, Asset::ShaderError> InspectAuthored(
        const Asset::Shader& shader, const Variant& variant, std::span<const Asset::ShaderBindingDecl> bindings,
        Interface* linked = nullptr)
    {
        using namespace Asset;
        auto reflected = shader.Reflect(bindings);
        if (!reflected) return std::unexpected(reflected.error());
        for (const auto& item : *reflected)
        {
            if (!item.active || item.name.starts_with("gl_")) continue;
            if (item.kind == ShaderResourceKind::UniformBlock || item.kind == ShaderResourceKind::StorageBlock ||
                item.kind == ShaderResourceKind::BlockMember || !item.semantic ||
                std::ranges::none_of(bindings, [&](const auto& binding) {
                    return binding.name == item.name && binding.semantic == item.semantic;
                }))
                return std::unexpected(ShaderError{ShaderErrorCode::Validation, {}, item.name,
                    "Custom material exposes an undeclared or unsupported interface"});
        }
        return AuthoredInterface{linked ? std::move(*linked) : Inspect(Access::Program(shader), variant.stages),
                                 std::move(*reflected)};
    }

    struct Target
    {
        Recipe recipe;
        std::weak_ptr<Asset::ShaderStorage> slot;
        std::shared_ptr<std::string> identity;
        Interface layout;
        Asset::ShaderVariantKey key{};
        AuthoredInterface authored;
        std::vector<Asset::ShaderReflection> packed;

        bool Matches(const Recipe& other, const Variant& program) const
        {
            return key == program.key && recipe.roots == other.roots &&
                bool(recipe.materialPack) == bool(other.materialPack) &&
                bool(recipe.inspectPacked) == bool(other.inspectPacked) &&
                recipe.coverage == other.coverage && recipe.environment == other.environment &&
                *identity == program.identity;
        }
    };

    struct Costs
    {
        unsigned hits{}, source{}, isolated{}, fallback{}, stored{};
        double packMs{}, compileMs{}, importMs{}, reflectMs{}, maxImportMs{};
        double firstUseMs{}, maxFirstUseMs{};
        Uint64 firstUseStart{};
    };

    // The importer reflects once and holds a new binary only until that
    // program has passed both the authored and the renderer contracts.
    struct LinkResult
    {
        Interface layout;
        Digest key{};
        std::optional<Binary> cached;
        Binary pending;
        unsigned slot = CompilerProtocol::Window;
        CompilerProtocol::Timing timing{};

        void Lookup(const ProgramBinaryCache& cache, const Variant& source, std::string_view dependencies)
        {
            key = cache.Key(source, dependencies);
            cached = cache.Read(key);
        }

        void Store(const ProgramBinaryCache& cache, Costs& costs) const
        {
            if (!pending.bytes.empty()) costs.stored += cache.Write(key, pending);
        }
    };

    // A loaded binary is a new link, including fresh uniform locations.
    // Reject failed or layout-inconsistent binaries before the source path.
    inline std::optional<Asset::Shader> Restore(const Variant& source, const Binary& binary, Costs& costs, LinkResult& result)
    {
        const auto start = Clock::now();
        auto shader = Access::LoadBinary(binary.format, binary.bytes);
        const auto elapsed = Milliseconds(start);
        costs.importMs += elapsed;
        costs.maxImportMs = (std::max)(costs.maxImportMs, elapsed);
        if (!shader) return {};
        const auto check = Clock::now();
        auto layout = Inspect(Access::Program(*shader), source.stages);
        const auto valid = LayoutHash(layout) == binary.layout;
        costs.reflectMs += Milliseconds(check);
        if (!valid) return {};
        result.layout = std::move(layout);
        return std::move(*shader);
    }

    inline Asset::ShaderCreationResult Link(const Variant& source, LinkResult& result,
        const ProgramBinaryCache& cache, Costs& costs, CompilerProcess* compiler = nullptr,
        const std::atomic_bool* cancelled = nullptr)
    {
        if (auto binary = std::move(result.cached))
        {
            if (auto hit = Restore(source, *binary, costs, result))
            {
                ++costs.hits;
                return std::move(*hit);
            }
            ++costs.fallback;
        }
        ++costs.source;
        const auto start = Clock::now();
        if (compiler && cancelled)
        {
            using Command = CompilerProtocol::Command;
            const auto slot = result.slot;
            auto reply = compiler->Link(source, cache.driver, *cancelled,
                slot < CompilerProtocol::Window ? Command::Collect : Command::Link, slot, &result.timing);
            costs.compileMs += Milliseconds(start);
            if (cancelled->load()) throw std::runtime_error("Cancelled");
            if (!reply) return std::unexpected(std::move(reply.error()));
            if (!reply->bytes.empty())
            {
                if (auto imported = Restore(source, *reply, costs, result))
                {
                    ++costs.isolated;
                    result.pending = std::move(*reply);
                    return std::move(*imported);
                }
            }
            // Drivers without a compatible retrievable format still compile
            // on the importer. Report this path, as it can serialize drawing.
            ++costs.fallback;
        }
        const auto local = Clock::now();
        auto shader = Access::Submit(source, !cache.driver.formats.empty());
        if (!shader) return std::unexpected(std::move(shader.error()));
        if (auto linked = Access::CheckLink(*shader, source); !linked) return std::unexpected(std::move(linked.error()));
        costs.compileMs += Milliseconds(local);
        const auto check = Clock::now();
        result.layout = Inspect(Access::Program(*shader), source.stages);
        costs.reflectMs += Milliseconds(check);
        if (!cache.driver.formats.empty()) result.pending = Extract(*shader, result.layout);
        return shader;
    }

    inline Asset::ShaderCreationResult Link(const Variant& source, std::string_view dependencies,
        const ProgramBinaryCache& cache, Costs& costs)
    {
        LinkResult result;
        result.Lookup(cache, source, dependencies);
        auto shader = Link(source, result, cache, costs);
        if (shader) result.Store(cache, costs);
        return shader;
    }

    struct Replacement
    {
        std::shared_ptr<const Target> target;
        std::string identity;
        Asset::Shader candidate;
        GLuint incoming{};
        Interface reflected;
        bool realize{};
        AuthoredInterface authored;
        std::vector<Asset::ShaderReflection> packed;
    };

    // Some drivers return a linked binary but defer native code generation
    // until draw. Exercise only the known typed triangle receiver on the
    // importer's own drawable and VAO. Zero vertices cannot read scene data,
    // submit fragments or write attachments. Restore every changed uniform.
    inline void FirstUse(GLuint program)
    {
        GLuint vao{};
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glUseProgram(program);
        struct Unit { GLint location = -1, previous{}; };
        Unit units[2];
        // The remaining implicit samplers are all 2D. The explicit page and
        // environment bindings start at 12. No incompatible types may alias.
        const char* names[]{"shadowMap", "pointShadowDepthMap"};
        for (int i = 0; i < 2; ++i)
        {
            auto& unit = units[i];
            unit.location = glGetUniformLocation(program, names[i]);
            if (unit.location < 0) continue;
            glGetUniformiv(program, unit.location, &unit.previous);
            glUniform1i(unit.location, 6 + i);
        }
        glDrawArrays(GL_TRIANGLES, 0, 0);
        glFinish();
        for (auto unit : units)
            if (unit.location >= 0) glUniform1i(unit.location, unit.previous);
        glUseProgram(0);
        glBindVertexArray(0);
        glDeleteVertexArrays(1, &vao);
        if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Driver rejected first use of the surface shader");
    }

    // Only one generation can be in flight. The importer builds candidates,
    // releases 'ready' and parks. The UI either exchanges the entire batch
    // or declines it. Only the importer then retires the names it owns.
    struct Generation
    {
        std::shared_ptr<const Sources> inputs;
        std::vector<Replacement> replacements;
        std::atomic_bool cancelled{}, ready{}, done{}, running{}, obsolete{};
        std::atomic_uint issued{}, completed{}, reused{};
        std::atomic_uint toRealize{}, realized{};
        std::atomic_bool waiting{}, activating{};
        std::binary_semaphore retire{0};
        bool published{}, required{};
        std::string failure, failedStage;
        Costs costs;
        Clock::time_point start = Clock::now();

        void Resume() noexcept
        {
            waiting.store(false);
            waiting.notify_one();
        }

        void Realize()
        {
            const auto count = unsigned(std::ranges::count(replacements, true, &Replacement::realize));
            toRealize.store(count);
            for (const auto& item : replacements)
            {
                if (!item.realize) continue;
                // Only the producer waits, with no GL or project locks held.
                // A cancellation before or after the store always wakes it.
                waiting.store(true);
                if (cancelled.load()) return;
                waiting.wait(true);
                if (cancelled.load()) return;
                if (!required && !inputs->MatchesDisk()) { obsolete.store(true); return; }
                const auto tick = SDL_GetPerformanceCounter();
                if (!costs.firstUseStart) costs.firstUseStart = tick;
                const auto before = Clock::now();
                if (item.target->recipe.prepareDispatch)
                {
                    // Trigger deferred native compilation in the importer,
                    // during loading. No invocation can touch scene data.
                    glUseProgram(item.incoming);
                    glDispatchCompute(0, 1, 1);
                    glFinish();
                    glUseProgram(0);
                    if (glGetError() != GL_NO_ERROR)
                        throw std::runtime_error("Driver rejected compute preparation");
                }
                else FirstUse(item.incoming);
                const auto cost = Milliseconds(before);
                costs.firstUseMs += cost;
                costs.maxFirstUseMs = (std::max)(costs.maxFirstUseMs, cost);
                ++realized;
                activating.store(false);
                if (trace) Log::GetCoreLogger()->info("Shader activation qpc={} ms={:.3f} {}", tick, cost, item.target->recipe.label);
            }
            if (count) glFinish(); // Include the restored unit values in the handoff.
        }

        void Report(const Target& target, const Variant& source, const Asset::ShaderError& error)
        {
            failure = target.recipe.label + "\n";
            if (!error.source.empty()) failure += error.source + "  ";
            failure += error.log;
            for (const auto& stage : source.stages)
                if (stage.type == error.shaderType)
                {
                    failedStage = stage.source;
                    failure += "\nPacked stage: " + stage.label;
                    if (const auto it = inputs->stages.find(stage.label); it != inputs->stages.end())
                        failure += "\nSource numbers\n" + it->second.FileMap();
                }
        }

        struct Prepared
        {
            Variant variant;
            std::string dependencies;
            LinkResult program;
        };
        using Batch = std::array<Prepared, CompilerProtocol::Window>;

        // Only independent built-ins overlap. A custom adapter still waits
        // for its authored contract. Retain the bounded four-link window.
        const bool trace = SDL_getenv("GENGINE_REVIEW_LOADING_TRACE") != nullptr;
        size_t Issue(const ProgramBinaryCache& cache, CompilerProcess& compiler, size_t first, Batch& batch)
        {
            auto end = first + 1;
            const auto independent = [&](size_t i) {
                const auto& recipe = replacements[i].target->recipe;
                return recipe.receiver || recipe.replay;
            };
            if (independent(first) && !cache.driver.formats.empty())
                while (end < replacements.size() && end - first < batch.size() && independent(end)) ++end;
            for (auto i = first; i < end; ++i)
            {
                if (cancelled.load()) return first;
                const auto& target = *replacements[i].target;
                const auto slot = unsigned(i - first);
                auto& prepared = batch[slot];
                prepared = {};
                issued.store(unsigned(i + 1));
                const auto packingStart = Clock::now();
                prepared.variant = target.recipe.pack(*inputs);
                if (required && !target.Matches(target.recipe, prepared.variant))
                    throw std::runtime_error("The requested program changed before compilation");
                costs.packMs += Milliseconds(packingStart);
                prepared.dependencies = Dependencies(target.recipe, *inputs);
                if (target.recipe.materialPack) continue;
                prepared.program.Lookup(cache, prepared.variant, prepared.dependencies);
                if (end == first + 1 || prepared.program.cached) continue;
                const auto startIssue = Clock::now();
                auto result = compiler.Link(prepared.variant, cache.driver, cancelled, CompilerProtocol::Command::Issue, slot);
                costs.compileMs += Milliseconds(startIssue);
                if (!result) { Report(target, prepared.variant, result.error()); return first; }
                prepared.program.slot = slot;
            }
            return end;
        }

        void Build(const ProgramBinaryCache& cache)
        {
            running.store(true);
            CompilerProcess compiler;
            Batch batch;
            size_t first{}, end{};
            for (size_t i = 0; i < replacements.size(); ++i)
            {
                if (i == end)
                {
                    first = i;
                    end = Issue(cache, compiler, first, batch);
                    if (first == end) return;
                }
                if (cancelled.load()) return;
                auto& item = replacements[i];
                const auto& target = *item.target;
                auto& [variant, dependencies, packed] = batch[i - first];
                bool hit = true;
                LinkResult authored;
                if (target.recipe.materialPack)
                {
                    const auto before = costs.hits;
                    authored.Lookup(cache, variant, "authored" + dependencies);
                    auto source = Link(variant, authored, cache, costs, &compiler, &cancelled);
                    if (!source) return Report(target, variant, source.error());
                    hit = costs.hits != before;
                    const auto check = Clock::now();
                    auto reflected = InspectAuthored(*source, variant, target.recipe.bindings, &authored.layout);
                    costs.reflectMs += Milliseconds(check);
                    if (!reflected) return Report(target, variant, reflected.error());
                    if (!required)
                    {
                        auto change = Difference(target.authored.layout, reflected->layout);
                        if (!change.empty()) { failure = target.recipe.label + "\n" + change; return; }
                    }
                    item.authored = std::move(*reflected);
                    target.recipe.materialPack(variant);
                    dependencies.insert(0, "material");
                    packed.Lookup(cache, variant, dependencies);
                }
                const auto previousHits = costs.hits;
                const auto previousImport = costs.importMs, previousReflect = costs.reflectMs;
                auto program = Link(variant, packed, cache, costs, &compiler, &cancelled);
                if (!program) return Report(target, variant, program.error());
                const auto check = Clock::now();
                item.reflected = std::move(packed.layout);
                const auto difference = required ? std::string{} : Difference(target.layout, item.reflected);
                if (!difference.empty())
                {
                    failure = target.recipe.label + "\n" + difference + ". Restore the original interface and retry.";
                    return;
                }
                // Reload only accepts an identical linked interface, so the
                // published CPU description is also valid after an exchange.
                if (required && target.recipe.inspectPacked)
                {
                    auto reflected = target.recipe.inspectPacked(*program);
                    if (!reflected) return Report(target, variant, reflected.error());
                    item.packed = std::move(*reflected);
                }
                item.identity = std::move(variant.identity);
                item.candidate = std::move(*program);
                item.incoming = Access::Program(item.candidate);
                costs.reflectMs += Milliseconds(check);
                if (cancelled.load()) return;
                authored.Store(cache, costs);
                packed.Store(cache, costs);
                if (trace) {
                    const auto& t = packed.timing;
                    Log::GetCoreLogger()->info("Shader prepared qpc={} key={} hit={} stage_ms={:.3f} link_submit_ms={:.3f} "
                        "polls={} completion_ms={:.3f} status_ms={:.3f} layout_ms={:.3f} export_ms={:.3f} "
                        "import_ms={:.3f} verify_ms={:.3f} {}", SDL_GetPerformanceCounter(), Hex(packed.key),
                        previousHits != costs.hits, t.submitMs, t.linkMs, t.polls, t.completionMs, t.checkMs, t.reflectMs,
                        t.exportMs, costs.importMs-previousImport, costs.reflectMs-previousReflect, target.recipe.label);
                }
                if (hit && previousHits != costs.hits) ++reused;
                ++completed;
                if (!required && !inputs->MatchesDisk()) { obsolete.store(true); return; }
            }
            // GL 4.6 section 5.3. Completion in the producing context precedes
            // the CPU handoff. The render context attaches each new program
            // with glUseProgram. No shared program is ever relinked in place.
            glFinish();
            if (glGetError() != GL_NO_ERROR) throw std::runtime_error("GL error preparing shader generation");
        }

        void Run(const ProgramBinaryCache& cache) noexcept
        {
            try
            {
                Build(cache);
                if (failure.empty() && !cancelled.load() && !obsolete.load()) Realize();
                if (required && failure.empty() && !cancelled.load() && !inputs->MatchesDisk())
                    failure = "Shader inputs changed during preparation. Reload the current sources and retry.";
            }
            catch (const std::exception& e) { failure = e.what(); }
            activating.store(false);
            ready.store(true);
            retire.acquire();
            for (auto& item : replacements)
            {
                if (published && !required) RenderCounters::ExchangeProgram(item.incoming, Access::Program(item.candidate));
#if GENGINE_RENDER_COUNTERS
                if (published && required) RenderCounters::Detail::Deleted(RenderCounters::Resource::Program, 1, &item.incoming);
#endif
                item.candidate.Destroy();
            }
            done.store(true);
        }
    };
}
