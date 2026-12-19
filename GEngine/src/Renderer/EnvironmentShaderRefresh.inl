// Included by EnvironmentProcessing.cpp. The private bake uses the normal
// transfer rings, source verification, memory accounting and fence schedule.
struct EnvironmentShaderRefresh::State
{
    struct Batch
    {
        std::weak_ptr<EnvironmentGeneration> live;
        std::uint64_t revision{};
        std::unique_ptr<EnvironmentProcessing> staged;
    };
    std::vector<Batch> batches;
    std::shared_ptr<Kernels> kernels;
    std::shared_ptr<std::atomic_bool> cancel = std::make_shared<std::atomic_bool>(false);
    std::future<Project::Result<Project::PreparedEnvironment>> read;
    std::size_t next{};
    ~State() { cancel->store(true); }

    static std::vector<std::shared_ptr<EnvironmentGeneration>> Current()
    {
        std::vector<std::shared_ptr<EnvironmentGeneration>> result;
        for (const auto& weak : lighting)
            if (auto lease = weak.lock()) result.push_back(std::move(lease));
        return result;
    }
    void Check(const std::vector<std::shared_ptr<EnvironmentGeneration>>& current) const
    {
        if (current.size() == batches.size())
        {
            std::size_t i{};
            for (const auto& product : current)
                if (!product->storage->building && batches[i].live.lock() == product) ++i;
                else break;
            if (i == current.size()) return;
        }
        throw std::runtime_error("Lighting changed during shader reload. Retry after the environment finishes loading.");
    }
};

EnvironmentShaderRefresh::EnvironmentShaderRefresh() : state(std::make_unique<State>()) {}
EnvironmentShaderRefresh::~EnvironmentShaderRefresh() = default;

bool EnvironmentShaderRefresh::Advance(const SceneShaderReload::Schedule& schedule,
    const std::function<unsigned(unsigned)>& replacement)
{
    auto& s = *state;
    const auto current = State::Current();
    if (!s.kernels)
    {
        // An initial bake may still be exporting the old generation to disk.
        if (std::ranges::any_of(current, [](const auto& p) { return p->storage->building; })) return false;
        auto candidate = GetKernels(true);
        if (!candidate) throw std::runtime_error(candidate.error().detail);
        s.kernels = std::move(*candidate);
        for (const auto& product : current)
        {
            const auto& original = *product->storage;
            const auto& previous = original.kernels;
            if (!previous || previous->context != s.kernels->context ||
                previous != current.front()->storage->kernels || !original.project)
                throw std::runtime_error("Environment programs are not available in the active context.");
            s.kernels->convert.borrowed = replacement(Native(previous->convert));
            s.kernels->filter.borrowed = replacement(Native(previous->filter));
            s.kernels->integrate.borrowed = replacement(Native(previous->integrate));
            auto sky = product->skyOwner_->ProjectImageView(original.sky);
            if (!sky) throw std::runtime_error(DescribeSceneResourceError(sky.error()));
            s.batches.push_back({product, sky->Revision()});
        }
    }
    s.Check(current);
    if (s.next == current.size()) return true;
    auto& batch = s.batches[s.next];
    const auto& product = *current[s.next];
    const auto& original = *product.storage;
    if (!batch.staged)
    {
        if (!s.read.valid())
        {
            using Task = std::packaged_task<Project::Result<Project::PreparedEnvironment>()>;
            auto task = std::make_shared<Task>([project = *original.project, record = original.record, stop = s.cancel] {
                return Project::PrepareEnvironmentFaces(project, record, stop.get());
            });
            if (schedule([task] { (*task)(); }, Asset::RadianceRequestBytes)) s.read = task->get_future();
            return false;
        }
        if (s.read.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
        auto source = s.read.get();
        if (!source) throw std::runtime_error(source.error().detail);
        auto processing = EnvironmentProcessing::Begin(*product.skyOwner_,
            std::make_shared<Project::PreparedEnvironment>(std::move(*source)));
        if (!processing) throw std::runtime_error(processing.error().detail);
        batch.staged = std::move(*processing);
        auto& work = *batch.staged->work_;
        // Private objects never borrow an owner across updates. The private
        // sky stays outside the registry until the whole transaction commits.
        work.product->skyOwner_ = nullptr;
        work.product->storage->kernels = s.kernels;
        if (work.product->storage->scale != original.scale)
            throw std::runtime_error("Environment source scale changed. Reimport the HDR source.");
    }
    auto ready = batch.staged->AdvanceBudgeted(true);
    if (!ready) throw std::runtime_error(ready.error().detail);
    if (!*ready) return false;
    batch.staged->work_->source->radiance.reset();
    return ++s.next == current.size();
}

std::size_t EnvironmentShaderRefresh::Commit()
{
    auto& s = *state;
    const auto current = State::Current();
    s.Check(current);
    for (std::size_t i = 0; i < current.size(); ++i)
    {
        const auto& product = *current[i];
        const auto& batch = s.batches[i];
        if (!batch.staged || !batch.staged->Renderable() ||
            !product.skyOwner_->CanSuspendImage(product.Sky(), batch.revision))
            throw std::runtime_error("Environment still has a reader or shared owner. Retry when the view is idle.");
    }
    // CanSuspendImage reserves room for two revisions. No other user of the
    // registry can enter during this frame boundary. Roll back in reverse
    // order if even one guarded exchange declines.
    const auto swapSky = [&](std::size_t i, unsigned offset) {
        auto& batch = s.batches[i];
        auto result = current[i]->skyOwner_->ExchangePrivateImage(current[i]->Sky(),
            batch.revision + offset, batch.staged->work_->privateSky);
        return result && *result;
    };
    for (std::size_t i = 0; i < current.size(); ++i)
    {
        if (swapSky(i, 0)) continue;
        while (i) Asset::AssetDetail::RequireInvariant(swapSky(--i, 1));
        throw std::runtime_error("Environment changed before publication. Retry shader reload.");
    }
    for (std::size_t i = 0; i < current.size(); ++i)
    {
        auto& published = *current[i]->storage;
        auto& staged = *s.batches[i].staged->work_->product->storage;
        published.diffuse.Swap(staged.diffuse);
        published.specular.Swap(staged.specular);
        published.sourcePreview.Swap(staged.sourcePreview);
        published.preview.swap(staged.preview);
        published.lut.swap(staged.lut);
        published.kernels->luts = s.kernels->luts;
        published.restored = false;
        ++published.revision;
    }
    return current.size();
}
