// Included in SceneShaderReloadState. All bookkeeping here belongs to the
// graphics owner. Only atomic counts are sampled from a running generation.

TaskProgress Progress() const
{
    if (build && !released)
    {
        const auto& job = *build;
        TaskProgress progress;
        progress.state = job.running.load() ? TaskState::Running : TaskState::Queued;
        progress.reused = job.reused.load();
        progress.completed = job.completed.load();
        progress.total = unsigned(job.replacements.size());
        progress.cancelable = !job.required;
        return progress;
    }
    return {TaskState::Queued, 0, unsigned(required.size())};
}

BackgroundTask Task(TaskProgress progress) const
{
    const bool active = build && !released;
    const bool first = active ? build->required : !required.empty();
    BackgroundTask task{first ? "Required shader programs" : "Shader reload", status.message, {}, progress};
    task.unit = "Programs";
    const auto step = [&](const auto& target) {
        const auto i = task.steps.size();
        auto state = TaskState::Queued;
        if (i < progress.completed) state = TaskState::Completed;
        else if (progress.state == TaskState::Canceled) state = TaskState::Canceled;
        else if (progress.state == TaskState::Failed)
            state = i == progress.completed ? TaskState::Failed : TaskState::Canceled;
        else if (progress.state == TaskState::Running && active && i < build->issued.load())
            state = TaskState::Running;
        task.steps.push_back({target->recipe.label, state});
    };
    if (active) for (const auto& item : build->replacements) step(item.target);
    else for (const auto& item : required) step(item);
    return task;
}

void Record(TaskState state) noexcept try
{
    auto progress = Progress();
    progress.state = state;
    progress.cancelable = false;
    auto task = Task(progress);
    if (state == TaskState::Failed) task.diagnostic = status.diagnostic;
    if (history.size() == 8) history.pop_back();
    history.insert(history.begin(), std::move(task));
}
catch (...) {} // Optional diagnostics must never prevent GL retirement.

std::shared_ptr<Asset::ShaderStorage> Find(const Recipe& recipe, const SceneShaders::Variant& source,
                                          std::shared_ptr<std::string>* identity = nullptr,
                                          std::vector<Asset::ShaderReflection>* authored = nullptr,
                                          std::vector<Asset::ShaderReflection>* packed = nullptr)
{
    for (const auto& target : live)
    {
        if (!target->Matches(recipe, source)) continue;
        if (auto owner = target->slot.lock())
        {
            if (identity) *identity = target->identity;
            if (authored) *authored = target->authored.resources;
            if (packed) *packed = target->packed;
            return owner;
        }
    }
    return {};
}

std::optional<Asset::Shader> Take(const Recipe& recipe, const SceneShaders::Variant& source,
                                  std::shared_ptr<std::string>* identity = nullptr,
                                  std::vector<Asset::ShaderReflection>* authored = nullptr,
                                  std::vector<Asset::ShaderReflection>* packed = nullptr)
{
    auto owner = Find(recipe, source, identity, authored, packed);
    if (!owner) return {};
    // Keep the finite set of viewport programs across target reallocations
    // (including the Editor's temporary sample-count probes). Dynamic
    // material and environment generations belong to the consumer only.
    if (recipe.receiver || recipe.materialPack || recipe.environment || recipe.replay)
        std::erase_if(prepared, [&](const auto& shader) { return Access::Program(shader) == owner->program; });
    return Access::Share(std::move(owner));
}

std::expected<bool, Asset::ShaderError> Prepare(std::span<const Recipe> requests, std::span<Asset::Shader*> claim)
{
    using namespace SceneShaders;
    if (!claim.empty() && (claim.size() != requests.size() || !std::ranges::all_of(requests, &Recipe::replay) ||
                           std::ranges::find(claim, nullptr) != claim.end()))
        throw std::runtime_error("Invalid viewport program batch");
    // Yield to the current generation before deriving any new variant from
    // its predecessor. Each caller retries from its existing loading step.
    if (!required.empty()) return false;
    if (build && !released)
    {
        // A newly opened environment can itself be waiting for kernels.
        // Its initial bake must not wait on a refresh waiting on that bake.
        if (!lighting || !std::ranges::any_of(requests, &Recipe::environment)) return false;
        Discard();
    }
    // Extend a single immutable snapshot for the entire incoming variant set.
    std::vector<std::string> additional;
    for (const auto& request : requests)
        for (const auto& root : request.roots)
            if (!roots.contains(root)) additional.push_back(root);
    if (!additional.empty()) Register(additional);
    std::vector<std::shared_ptr<Target>> missing;
    std::vector<std::shared_ptr<Asset::ShaderStorage>> owners;
    owners.reserve(claim.size());
    for (const auto& request : requests)
    {
        auto program = request.pack(*published);
        if (auto match = Find(request, program)) {
            if (!claim.empty()) owners.push_back(std::move(match));
            continue;
        }
        if (std::ranges::any_of(failedRequests, [&](const auto& t) { return t->Matches(request, program); }))
            return std::unexpected(Asset::ShaderError{Asset::ShaderErrorCode::Compile, {}, request.label, admissionError});
        if (std::ranges::any_of(missing, [&](const auto& t) { return t->Matches(request, program); })) continue;
        auto target = std::make_shared<Target>();
        target->recipe = request;
        target->key = program.key;
        target->identity = std::make_shared<std::string>(std::move(program.identity));
        missing.push_back(std::move(target));
    }
    if (missing.empty()) {
        // No partially claimed batches on a miss, rejection or cancellation.
        for (size_t i = 0; i < owners.size(); ++i) {
            std::erase_if(prepared, [&](const auto& shader) { return Access::Program(shader) == owners[i]->program; });
            *claim[i] = Access::Share(std::move(owners[i]));
        }
        return true;
    }
    if (missing.size() + prepared.size() > 64)
        return std::unexpected(Asset::ShaderError{Asset::ShaderErrorCode::Capacity, {}, {}, "Too many unclaimed shader programs"});
    required = std::move(missing);
    status.message = "Preparing missing shader programs.";
    status.busy = true;
    return false;
}

void StartRequired()
{
    using namespace SceneShaders;
    auto job = std::make_shared<Generation>();
    job->required = true;
    job->inputs = published;
    for (auto& target : required)
        job->replacements.emplace_back(target).realize =
            target->recipe.primary || target->recipe.prepareDispatch;
    Log::GetCoreLogger()->info("Shader programs required qpc={} count={}", SDL_GetPerformanceCounter(), required.size());
    importer.Submit([this, job] { job->Run(cache); });
    build = std::move(job);
    released = false;
}

void AdvanceFirstUse()
{
    const auto count = build->toRealize.load();
    if (!count || build->ready.load()) return;
    const bool idle = Clock::now() - lastInteraction >= std::chrono::milliseconds(350);
    status.message = std::format("Driver preparation   {} of {} ready.{}", build->realized.load(), count,
        idle ? "" : " Waiting for a pause in input.");
    if (!build->waiting.load()) { responsiveFrames = 0; return; }
    // A driver may serialize even SwapBuffers. Give the Editor a chance
    // to process input and present between two non-interruptible calls.
    if (!idle || ++responsiveFrames < 4) return;
    responsiveFrames = 0;
    build->activating.store(true);
    build->Resume();
}

void AdmitRequired()
{
    using namespace SceneShaders;
    auto& job = *build;
    if (!job.ready.load()) return;
    if (!job.failure.empty())
    {
        status.failedStage = std::move(job.failedStage);
        Reject(std::move(job.failure));
        return;
    }
    if (job.inputs != published)
    {
        Reject("Shader inputs changed during preparation. Reload the current sources and retry.");
        return;
    }
    live.reserve(live.size() + required.size());
    prepared.reserve(prepared.size() + required.size());
    status.message = std::format("Prepared {} shader programs in {:.1f} ms.", required.size(), Milliseconds(job.start));
    for (size_t i = 0; i < required.size(); ++i)
    {
        auto& item = job.replacements[i];
        Access::Adopt(item.candidate, importer.context);
        required[i]->slot = Access::Observe(item.candidate);
        required[i]->layout.swap(item.reflected);
        required[i]->authored = std::move(item.authored);
        required[i]->packed = std::move(item.packed);
        live.push_back(required[i]);
        prepared.push_back(std::move(item.candidate));
    }
    changedSet = true;
    Release(true);
    required.clear();
}
