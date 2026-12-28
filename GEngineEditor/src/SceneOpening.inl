// An unpublished document owns every new GPU handle. Only its immutable inputs
// enter the existing authoring worker. The main context owns all GL admission.
struct SceneOpening
{
    using Clock=std::chrono::steady_clock;
    std::unique_ptr<SceneDocument> doc;
    ProjectAssetWatch watch{doc->Project()};
    size_t entity{}, mesh{}, geometryCount{}, geometryTotal{}, imagesReady{};
    bool selected{}, hierarchyReady{}, admittedAssets{}, boundScene{};
    PreviewBindings preview;
    // Image order is fixed by the inventory. Each surface becomes eligible at
    // its last dependency, even if an earlier surface is waiting on a shader.
    std::vector<std::vector<std::string>> surfacesAfter;
    std::set<Asset::TextureHandle> unusedImages;
    std::deque<std::string> readySurfaces;
    EntityRenderId editorView{};
    std::optional<ModelCache::Published> model;
    struct ModelBatch {
        Uint64 readyAt{};
        ModelRecord first;
        std::deque<ModelRecord> next;
        MeshDerivedData derived;
        Clock::duration elapsed{};
    };
    std::future<Result<ModelBatch>> modelRead;
    std::deque<ModelRecord> readyModels;
    size_t workerReads{},batchHits{},residentImages{},prefetchHits{},baseHits{},baseWrites{},mipHits{};
    size_t meshRequests{},meshHits{},meshWrites{},nextImage{},promoted{};
    Clock::duration meshWorkerTime{};
    Clock::duration rendererPrepareTime{};
    // These accumulated CPU intervals exclude time between Editor frames.
    const bool traceLoading=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")!=nullptr;
    Clock::duration imageWorkerTime{},imageAdmissionTime{};
    size_t transferredImageBytes{}, mipCaptureBytes{}, mipCaptures{};
    std::future<ProjectContent::LibraryResult> libraryRead;
    std::optional<ProjectContent::LibraryResult> installedLibrary;
    SceneTransitionPlan plan;
    SceneTransitionPlan::Views plannedViews;
    std::future<Result<SceneResourceInventory>> inventoryRead;
    std::promise<SceneTransitionPlan> headerBounds;
    std::future<SceneTransitionPlan> headerRead{headerBounds.get_future()};
    bool headerPlan{}, inspection{};
    std::future<Result<std::shared_ptr<PreparedDirectionalLightmap>>> lightmapRead;
    std::future<Result<std::shared_ptr<PreparedReflectionVisibility>>> visibilityRead;
    std::shared_ptr<PreparedReflectionVisibility> visibility;
    bool admittingView{};
    SceneOpeningResidency* residency{};
    size_t initialLive{};
    bool planned{}, balanced{}, preparingAssets{}, preparingSurfaces{}, viewReady{}, exhausted{};
    SceneDocument::OpeningPreviewSlice previewSlice;
    const std::vector<std::filesystem::path> libraryRoots;
    struct Image {
        TextureRecord record;
        OpeningImage pixels;
        DerivedTexture::Request derived;
        Clock::duration workerTime{};
        bool greenOnly{}, generated{};
        std::vector<std::byte> tail;
    };
    std::optional<Asset::TextureResource> mipSource;
    std::optional<Asset::TextureResource> storedTexture;
    unsigned storedLevel{};
    int storedRow{};
    size_t storedOffset{};
    std::future<Result<Image>> imageRead;
    std::future<Result<Image>> prefetched;
    SceneAssetRef prefetchRef;
    SceneDocument* previous{};
    size_t imageBudget{},queuedBytes{};
    std::optional<Image> image;
    std::optional<Asset::StagedRgbaUpload> upload;
    std::optional<FrameSubmission> submission;
    bool programsReady{}, coverageReady{}, selectionMultisample{};
    unsigned selectionVariants{};
    std::function<void()> queuedWork;
    const std::filesystem::path derivedDirectory;
    const std::string mipDriver;
    DerivedMipTransfer mipTransfer;
    Asset::AssetDetail::TextureBackend::PlanePacker packer;
    size_t sharedImages{},sharedImageBytes{};
    Clock::duration sharingTime{};
    SceneTransferBoundary captureBoundary;
    std::array<bool,4> checkedMipFormat{};
    // Destroy/join the queue before releasing anything borrowed by a request.
    std::atomic_bool cancelled{};
    ThumbnailService worker;

    SceneOpening(std::unique_ptr<SceneDocument> document,const std::filesystem::path& directory,SceneDocument* active=nullptr)
        : doc(std::move(document)),libraryRoots(ProjectContent::InstalledLibraryRoots()),
          previous(active && active->Project().id==doc->Project().id && active->Project().file==doc->Project().file?active:nullptr),
          imageBudget(OpeningImageBudget()),
          derivedDirectory(directory.empty()?std::filesystem::path{}:directory.parent_path()/"DerivedTextures-v1"),
          mipDriver(derivedDirectory.empty()?std::string{}:DerivedMipTransfer::Driver()),worker(*doc,directory,imageBudget) {}

    ~SceneOpening(){cancelled.store(true,std::memory_order_release);}

    bool Stop()
    {
        cancelled.store(true,std::memory_order_release);
        queuedWork={};
        const bool stopped=doc->StopOpeningView();
        return worker.DrainOpeningJobs(true) && stopped;
    }

    // A completed CPU job may still own its ticket until the scheduler drains it.
    // Retry its successor at that boundary, before sleeping until the next update.
    void Dispatch()
    {
        if (cancelled.load()) return;
        if(queuedWork && worker.ScheduleAuthoring(queuedWork,queuedBytes))queuedWork={};
        if(mipTransfer.pending || mipTransfer.writing.valid())mipTransfer.Pump(worker);
    }
    template<class T,class F> Result<bool> Poll(std::future<Result<T>>& future,F work, size_t bytes = DefaultModelRequestBytes)
    {
        if(!future.valid()){
            auto task=std::make_shared<std::packaged_task<Result<T>()>>(std::move(work));
            future=task->get_future();
            queuedBytes=bytes;
            queuedWork=[task]{(*task)();};
            Dispatch();
        }
        if(queuedWork && !worker.Queue())return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},"Opening worker unavailable."});
        return future.wait_for(std::chrono::seconds(0))==std::future_status::ready;
    }

    std::expected<bool,SubmissionError> PrepareRenderer(bool sharedDepth)
    {
        if(!submission){
            auto next=FrameSubmission::BeginCreate();if(!next)return std::unexpected(next.error());
            submission.emplace(std::move(*next));
        }
        if(!coverageReady){
            auto ready=submission->AdvanceCreation();if(!ready)return std::unexpected(ready.error());
            coverageReady=*ready;return false;
        }
        if(selectionVariants<2){
            auto ready=submission->AdvanceSelectionPrograms(selectionMultisample,sharedDepth,selectionVariants!=0);
            if(!ready)return std::unexpected(ready.error());
            if(*ready)++selectionVariants;
        }
        return selectionVariants==2;
    }

    static constexpr size_t UploadBytes=4*1024*1024;
    static constexpr unsigned MaxUploads=4;
    Clock::time_point deadline;
    size_t remainingBytes{};
    unsigned uploadCalls{};
    bool AdmitUpload(size_t bytes,bool continueStored=false)
    {
        // An indivisible mesh may use a whole slice, as in single-mesh admission.
        if(uploadCalls>=MaxUploads || (uploadCalls && bytes>(continueStored?UploadBytes:remainingBytes)) ||
           Clock::now()>=deadline)return false;
        remainingBytes-=std::min(bytes,remainingBytes);++uploadCalls;return true;
    }

    void TracePlan(std::string_view stage, const GpuGrowthRoom& room) const
    {
        if (const auto* path = SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")) {
            const auto usage = GpuMemoryCharge::Usage();
            std::ofstream trace(PathFromUtf8(path), std::ios::app);
            trace << "plan," << stage << ',' << usage.live << ',' << room.logical << ',' << room.device << ','
                  << room.reserve << ',' << room.available << ',' << plan.images << ',' << plan.expanded << ','
                  << plan.sharedBytes << ',' << plan.geometry << ',' << plan.lighting << ',' << plan.staging << ','
                  << plan.products << ',' << plan.environmentScratch << ',' << plan.shadows << ',' << plan.views << ','
                  << plan.expected << ',' << plan.upper << ',' << plan.floor << ',' << SDL_GetPerformanceCounter()
                  << ',' << SDL_GetPerformanceFrequency() << '\n';
            trace << "owners," << stage;
            for (auto bytes : usage.byKind) trace << ',' << bytes;
            trace << '\n';
            trace << "lighting-budget," << stage << ',' << plan.inventory.lighting << ','
                  << plan.inventory.largestLighting << ',' << plan.lighting << ',' << room.localUsage << ','
                  << room.localBudget << ',' << SDL_GetPerformanceCounter() << '\n';
        }
    }

    // Forecast is a target for voluntary reclamation. Only definitive requirements
    // can refuse admission. Never carry unused credit into the next allocation.
    Result<bool> EnsureSpace(size_t target, size_t required, size_t lighting = 0, size_t deferred = 0)
    {
        const auto room = GpuMemoryCharge::Forecast(lighting);
        // First shader use can make already charged buffers board-resident.
        // This is an advisory device forecast only. Never charge them twice
        // to the logical ledger or use this estimate for a hard refusal.
        const bool pressure = room.sampled && deferred && room.device < room.reserve + target + deferred;
        if (residency && !exhausted && (pressure || target > room.available || residency->InFlight())) {
            auto released = residency->MakeRoom(*doc);
            if (released) {
                if (*released) {
                    residency->Trace("retired");
                    if (const auto* path = SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")) {
                        const auto usage = GpuMemoryCharge::Usage();
                        std::ofstream log(PathFromUtf8(path), std::ios::app);
                        log << "transfer," << usage.live << ',' << usage.peak << ',' << GpuMemoryCharge::Forecast(lighting).available << '\n';
                    }
                }
                return false;
            }
            if (released.error().code != Project::ErrorCode::Limit) return std::unexpected(released.error());
            exhausted = true;
        }
        if (required <= room.available) return true;
        TracePlan("capacity", room);
        return std::unexpected(Project::Error{Project::ErrorCode::Limit, {}, std::format(
            "Need {} MiB of GPU space, {} MiB available after reserve and safe retirement. Close unused views or GPU applications.",
            (required + 1048575) >> 20, room.available >> 20)});
    }

    Result<bool> AdmitView(std::shared_ptr<PreparedDirectionalLightmap> lightmap={},bool optionalMapUnavailable=false)
    {
        admittingView=true;
        auto admitted=doc->AdvanceOpeningView(std::move(lightmap),optionalMapUnavailable,std::move(visibility));
        if(!admitted || !*admitted)return admitted;
        viewReady=true;
        // Replace file bounds only after the last verified upload. The live
        // ledger still owns every store, including the outgoing generation.
        plan.EstimatePeak(doc->LightingStorageBytes(),0);
        TracePlan("lighting",GpuMemoryCharge::Forecast());
        return true;
    }

    bool GeometryHostRoom(size_t extra = 0) const
    {
        // Preserve the actual two-file GEHF gate as well as the bounded
        // visibility, directory and model tickets before overlapping work.
        MEMORYSTATUSEX memory{sizeof(MEMORYSTATUSEX)};
        const auto reserve = 2 * plan.inventory.surfaceFileBytes + DefaultModelRequestBytes + extra +
            2 * (StaticLighting::Maximum + (16u << 20));
        return GlobalMemoryStatusEx(&memory) && reserve <= std::min(memory.ullAvailPhys, memory.ullAvailPageFile);
    }

    auto PrepareDirectory(const DirectionalLightmapReference& ref, size_t budget)
    {
        return [this, budget, ref]() -> Result<std::shared_ptr<PreparedDirectionalLightmap>> {
            auto path = ResolveProjectUri(doc->Project().Root(), ref.uri);
            if (!path) return std::unexpected(path.error());
            return DirectionalLightmap::Prepare(doc->Project(), *path, ref.sha256, budget, [this] { return cancelled.load(); });
        };
    }
    static size_t DirectoryBudget(size_t budget) { return std::max(size_t{48} << 20, budget + (16u << 20)); }
    bool directoryPrefetched{};

    Result<bool> PlanOpening(SceneDocument* old, SceneTransitionPlan::Views views,
                             std::unique_ptr<SceneOpeningResidency>& ticket)
    {
        // Past first admission the candidate owns part of plan.lighting.
        // Resume its checked transfers without forecasting those bytes twice.
        if(admittingView)return AdmitView();
        if (!planned) {
            const bool starting = !inventoryRead.valid();
            auto ready = Poll(inventoryRead, [this] {
                return InventoryScene(doc->Project(), doc->Entities(), doc->ViewSettings(), [this] { return cancelled.load(); },
                    [this](const SceneResourceInventory& headers) {
                        SceneTransitionPlan bounds;
                        bounds.BoundPreview(headers);
                        headerBounds.set_value(std::move(bounds));
                    });
            });
            if (!ready) return ready;
            if (starting) {
                initialLive = GpuMemoryCharge::Usage().live;
                for (const auto& e : doc->Entities()) geometryTotal += bool(e.model) + bool(e.mesh);
            }
            if (!*ready && (headerPlan || headerRead.wait_for(std::chrono::seconds(0)) != std::future_status::ready))
                return false;
            auto quality = PlanShadowQuality(doc->ViewSettings().shadows);
            if (!quality) return std::unexpected(Project::Error{Project::ErrorCode::Limit, {}, quality.error().message});
            if (!*ready) {
                plan = headerRead.get();
                plan.Build(*doc, nullptr, views, quality->resolution);
                headerPlan = true;
                TracePlan("headers", GpuMemoryCharge::Forecast(plan.lighting));
                OpeningTrace::Mark("inventory-headers");
                // A private staged document has no model aliases yet. Submit
                // only its first real model on the independent geometry ticket.
                if (geometryTotal && GeometryHostRoom()) {
                    for (const auto& e : doc->Entities()) if (e.model) {
                        QueueModel(e.model->asset, {});
                        break;
                    }
                }
                return false;
            }
            auto inventory = inventoryRead.get();
            if (!inventory) return std::unexpected(inventory.error());
            plan = {};
            plan.inventory = std::move(*inventory);
            plan.Build(*doc, previous, views, quality->resolution);
            if (old) {
                ticket = std::make_unique<SceneOpeningResidency>(*old, derivedDirectory.parent_path(), plan, mipDriver);
                residency = ticket.get();
            }
            std::map<std::string, size_t> order;
            for (const auto& ref : plan.inventory.imageOrder) order.emplace(ref.uri, order.size() + 1);
            surfacesAfter.resize(order.size() + 1);
            for (const auto& [uri, record] : plan.inventory.materials) {
                size_t last{};
                for (const auto& slot : record.bindings) if (slot) last = std::max(last, order.at(slot->asset.uri));
                surfacesAfter[last].push_back(uri);
            }
            QueueSurfaces();
            planned = true;
            TracePlan("forecast", GpuMemoryCharge::Forecast(plan.lighting));
        }
        // The inventory future can finish before its queue ticket retires.
        // Claim the freed slot for GELM on the next publication boundary,
        // leaving the authoring lane available for visibility and images.
        if (const auto& ref = doc->ViewSettings().directionalLightmap;
            ref && !ref->mixedSurface && !lightmapRead.valid() && !visibilityRead.valid() && !visibility &&
            !queuedWork && GeometryHostRoom()) {
            const bool idle = worker.DrainOpeningJobs(false);
            const auto budget = StaticLighting::Device().Ceiling();
            using Job = std::packaged_task<Result<std::shared_ptr<PreparedDirectionalLightmap>>()>;
            auto job = std::make_shared<Job>(PrepareDirectory(*ref, budget));
            if (worker.ScheduleOpeningPrefetch([job]{ (*job)(); }, DirectoryBudget(budget))) {
                lightmapRead = job->get_future();
                directoryPrefetched = true;
                OpeningTrace::Mark("directory-submitted");
            } else if (!idle && worker.Queue()) {
                return false;
            }
        }
        // Device growth and the combined lighting allowance are independent.
        // A small early tranche can fit while the two static owners cannot.
        if (residency && !residency->PrepareLighting(plan.inventory.combinedLighting)) return false;
        // A switch can start drawing in the current viewport before all
        // outgoing images are parked. Admit static lighting and one arena
        // first. The full image floor still gates every incoming texture.
        const auto room = GpuMemoryCharge::Forecast(plan.lighting);
        const auto expected = Outstanding();
        if (!balanced && (!residency || room.available >= expected || exhausted || !residency->HasRetirementWork())) {
            auto ready = EnsureSpace(expected, plan.floor, plan.lighting);
            if (!ready || !*ready) return ready;
            balanced = true;
            TracePlan("balanced", room);
        } else if (!balanced) {
            const auto early = plan.lighting + std::max(plan.inventory.largestLighting, plan.views + (size_t{6} << 20));
            auto ready = EnsureSpace(std::min(expected, early), 0, plan.lighting);
            if (!ready || !*ready) return ready;
            if (exhausted) return false;
        }
        if(const auto& ref=doc->ViewSettings().reflectionVisibility;ref && !visibility){
            const auto budget=StaticLighting::Device().Ceiling();
            auto ready=Poll(visibilityRead,[this,budget,ref=*ref]() -> Result<std::shared_ptr<PreparedReflectionVisibility>> {
                auto path=ResolveProjectUri(doc->Project().Root(),ref.uri);
                if(!path)return std::unexpected(path.error());
                std::optional<ReflectionVisibility::RadianceFile> companion;
                if(!ref.radianceSha256.empty()){
                    auto file=ResolveProjectUri(doc->Project().Root(),ref.RadianceUri());
                    if(!file)return std::unexpected(file.error());
                    companion.emplace(std::move(*file),ref.radianceSha256);
                }
                return ReflectionVisibility::Prepare(*path,ref.sha256,budget,{},companion ? &*companion : nullptr);
            },budget+(16u<<20));
            if(!ready || !*ready)return ready;
            auto result=visibilityRead.get();
            if(!result)return std::unexpected(result.error());
            visibility=std::move(*result);
        }
        std::shared_ptr<PreparedDirectionalLightmap> lightmap;
        bool optionalMapUnavailable=false;
        if (const auto& ref = doc->ViewSettings().directionalLightmap; ref && !ref->mixedSurface) {
            const auto budget = StaticLighting::Device().Ceiling();
            auto ready = Poll(lightmapRead, PrepareDirectory(*ref, budget), DirectoryBudget(budget));
            if (!ready || !*ready) return ready;
            OpeningTrace::Mark("directory-ready");
            auto result = lightmapRead.get();
            if (!result) {
                if (!ref->analyticIndirect || cancelled.load()) return std::unexpected(result.error());
                optionalMapUnavailable=true;
                if(auto& logger=Log::GetCoreLogger())logger->warn("Cannot prepare analytic indirect {}. Using live lighting.",ref->uri);
            } else lightmap = std::move(*result);
        }
        return AdmitView(std::move(lightmap),optionalMapUnavailable);
    }

    size_t Outstanding() const
    {
        const auto total = GpuMemoryCharge::Usage().live + (residency ? residency->ParkedBytes() : 0);
        const auto charged = total - std::min(total, initialLive);
        return plan.expected - std::min(plan.expected, charged);
    }

    bool PreviewFits(size_t bytes) const
    {
        // Keep the conservative file forecast until authentication, then
        // reserve only outstanding surface allocations and transfer scratch.
        const auto pending = previewSlice.pageSteps ? previewSlice.remainingPeak :
            plan.lighting + (admittingView ? StaticLighting::SurfaceTransfer(plan.lighting) : plan.inventory.largestLighting);
        const auto room = GpuMemoryCharge::Forecast(pending);
        return room.sampled && bytes + pending + plan.AfterUploads() + plan.staging <= room.available;
    }

    Result<bool> AdmitStorage(size_t bytes, bool texture = false)
    {
        // Advance can overlap early uploads with incremental parking. Do
        // not spend the next phase's headroom while that parking is still
        // catching up. Advance drives MakeRoom once per slice until balanced.
        if (!viewReady) {
            if (texture && !admittingView) bytes += plan.geometry;
            return PreviewFits(bytes + (balanced && admittingView ? 0 : plan.floor));
        }
        const auto target = bytes + plan.AfterUploads() + plan.staging;
        if (!balanced) return target <= GpuMemoryCharge::Forecast().available;
        return EnsureSpace(target, bytes);
    }

    Result<bool> CanOverlapLighting(Clock::time_point start)
    {
        if (!admittingView) {
            if ((!headerPlan && !planned) || !geometryTotal || !plan.inventory.surfaceFileBytes ||
                (residency && residency->InFlight()) || !GeometryHostRoom()) return false;
            if (!inspection) {
                if (!PreviewFits(plan.floor + std::max(plan.geometry,size_t{6}<<20))) return false;
                auto begun = doc->BeginOpeningPreview();
                if (!begun) return std::unexpected(begun.error());
                inspection = true;
            }
        }
        const auto slice = doc->OpeningPreviewWork();
        if (!slice || slice->pageSteps >= MaxUploads || (residency && residency->InFlight())) return false;
        previewSlice = *slice;
        deadline = start + std::chrono::milliseconds(2);
        if (Clock::now() >= deadline) return false;
        if (!preparingAssets) {
            // Geometry can precede final balancing if we can also keep
            // the image floor. No retirement or speculative texture here.
            if (!PreviewFits(plan.floor + std::max(plan.geometry,size_t{6}<<20))) return false;
            OpeningTrace::Mark("preview-admitted");
        }
        return true;
    }

    Result<bool> FinishTransfers()
    {
        if (mipTransfer.pending || mipTransfer.writing.valid()) {
            mipTransfer.Pump(worker);
            return false;
        }
        if (!worker.DrainOpeningJobs(false)) return false;
        if (mipTransfer.incomplete) {
            auto safe = captureBoundary.Poll();
            if (!safe || !*safe) return safe;
            mipTransfer.incomplete = false;
        }
        mipTransfer.ReleaseBuffer();
        // Neither driver staging nor SSBO readback proves residency for
        // the first lit draw. Allow for the complete lighting payload and
        // the largest reusable multisample visibility image on switches.
        auto firstUse = plan.lighting + plannedViews.sampleOwners;
        if (plan.geometry && doc->ViewSettings().samples == 4 && plannedViews.sampleOwners) {
            // First use can make an entire 4x RGBA16F/D32F pair resident.
            // Give outgoing stores a chance to retire before that draw.
            // This is a device forecast, never a second logical charge.
            const auto room = GpuMemoryCharge::Forecast();
            firstUse += 3 * plannedViews.sampleOwners + (128ull << 20)
                      + ((1ull << 30) - std::min<std::uint64_t>(room.reserve, 1ull << 30));
        }
        auto ready = EnsureSpace(plan.AfterUploads(), std::max(plan.EnvironmentPeak(), plan.firstSpot), 0, firstUse);
        if (ready && *ready && traceLoading) {
            TracePlan("before-sky", GpuMemoryCharge::Forecast());
            if (const auto* path = SDL_getenv("GENGINE_REVIEW_LOADING_TRACE"))
                std::ofstream(PathFromUtf8(path), std::ios::app)
                    << "mip-capture," << mipCaptures << ',' << mipCaptureBytes << '\n';
        }
        return ready;
    }

    void Cancel()
    {
        cancelled.store(true, std::memory_order_release);
        queuedWork = {};
    }

    void QueueSurfaces()
    {
        for (auto& uri : surfacesAfter[imagesReady]) {
            const auto& cache=doc->MaterialAssets().textures;
            for(const auto& slot:plan.inventory.materials.at(uri).bindings) if(slot){
                const auto i=cache.find(slot->asset.uri);
                if(i!=cache.end())unusedImages.erase(i->second.handle);
            }
            readySurfaces.push_back(std::move(uri));
        }
    }

    std::vector<SceneAssetRef> FollowingModels(const SceneAssetRef& first) const
    {
        std::vector<SceneAssetRef> next;
        // Speculative siblings share the same 64 MiB model reservation.
        // A pending image uses the other existing opening reservation.
        const auto package=[](const std::string& uri){return std::string_view(uri).substr(0,uri.rfind('/')+1);};
        const auto& known=doc->ModelAssets().models;
        for(size_t n=entity+1;n<doc->Entities().size() && next.size()<7;++n){
            const auto& entry=doc->Entities()[n];
            if(!entry.model)break;
            const auto& ref=entry.model->asset;
            const auto directory=package(ref.uri);
            const auto sibling=known.lower_bound(std::string(directory));
            if(directory==package(first.uri) || (sibling!=known.end() && sibling->first.starts_with(directory)) ||
               std::ranges::any_of(next,[&](const auto& earlier){return package(earlier.uri)==directory;}))break;
            next.push_back(ref);
        }
        return next;
    }

    Result<ModelBatch> ReadModels(const SceneAssetRef& first,const std::vector<SceneAssetRef>& following)
    {
        const auto start = Clock::now();
        MeshDerivedData derived;
        if (!derivedDirectory.empty()) derived.directory = derivedDirectory.parent_path() / "DerivedMeshes-v1";
        MeshImportControl control{DefaultModelRequestBytes,&cancelled,[](const void* flag) noexcept {
            return static_cast<const std::atomic_bool*>(flag)->load(std::memory_order_acquire);
        }, &derived};
        const auto& project=doc->Project();
        auto required=OpenModel(project,first.uri,control);
        if(!required)return std::unexpected(required.error());
        auto remaining=std::min(DefaultModelRequestBytes-std::min(DefaultModelRequestBytes,required->model.peakRequestBytes),
                                size_t{4}*1024*1024);
        ModelBatch batch{OpeningTrace::Tick(),std::move(*required),{}};
        for(const auto& ref:following){
            if(remaining<65536 || control.Stopped())break;
            control.maxEngineBytes=remaining;
            auto next=OpenModel(project,ref.uri,control);
            // Oversize and failed speculative reads are retried under the ordinary full request budget.
            if(!next || next->id!=ref.id || next->model.peakRequestBytes>remaining)break;
            remaining-=next->model.peakRequestBytes;
            batch.next.push_back(std::move(*next));
        }
        batch.derived = std::move(derived);
        batch.elapsed = Clock::now() - start;
        return batch;
    }

    bool firstModelSubmitted{}, firstModelPublished{};
    void QueueModel(const SceneAssetRef& ref, std::vector<SceneAssetRef> following)
    {
        const auto start=OpeningTrace::Tick();
        auto job=std::make_shared<std::packaged_task<Result<ModelBatch>()>>(
            [this,ref,following=std::move(following)]{return ReadModels(ref,following);});
        if(worker.ScheduleAuthoring([job]{(*job)();},DefaultModelRequestBytes,true)){
            modelRead=job->get_future();
            if(!std::exchange(firstModelSubmitted,true))OpeningTrace::Write("model-submitted",start,start);
        }
    }

    Result<bool> Select(const EntityRecord& e)
    {
        if(!e.model)return true;
        const auto& ref=e.model->asset;
        auto& cache=doc->ModelAssets();
        ModelCache::Published* existing=nullptr;
        if(!modelRead.valid()){
            auto found=FindModelGeometry(doc->Project(),ref,cache);
            if(!found)return std::unexpected(found.error());
            existing=*found;
        }
        if(!existing){
            if(!readyModels.empty() && readyModels.front().uri==ref.uri && readyModels.front().id==ref.id){
                model.emplace();model->record=std::move(readyModels.front());readyModels.pop_front();++batchHits;
            }else{
                if(!modelRead.valid()){
                    readyModels.clear();
                    QueueModel(ref,FollowingModels(ref));
                    return false;
                }else if(modelRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
                auto batch=modelRead.get();
                if(!batch)return std::unexpected(batch.error());
                if(batch->first.id!=ref.id)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Model asset ID mismatch."});
                if(!workerReads)OpeningTrace::Write("model-ready",batch->readyAt,batch->readyAt);
                model.emplace();model->record=std::move(batch->first);++workerReads;
                meshRequests += batch->derived.requests;
                meshHits += batch->derived.hits;
                meshWrites += batch->derived.writes;
                meshWorkerTime += batch->elapsed;
                readyModels=std::move(batch->next);
            }
            model->mirrored.resize(model->record.model.meshes.size());
        }
        return true;
    }

    auto ImageTask(const SceneAssetRef& ref,bool ahead)
    {
        std::optional<MaterialCache::Image> old;
        if (previous) {
            if (auto it = plan.retained.find(ref.uri); it != plan.retained.end()) {
                auto view = previous->Resources().ProjectImageView(it->second.handle);
                if (view && view->Revision() == it->second.residentRevision) old = it->second;
            }
        }
        // Model imports can retire their transient bytes independently. Read
        // the captured project image checked by the inventory, never a moving
        // ModelRecord. Only the foreground task borrows the stable image map.
        auto* cache=ahead?nullptr:&doc->MaterialAssets();
        return std::make_shared<std::packaged_task<Result<Image>()>>([this,ref,old=std::move(old),cache]()->Result<Image>{
            const auto start=traceLoading?Clock::now():Clock::time_point{};
            const auto& project=doc->Project();
            auto t=ReadTexture(project,ref.uri);
            if(!t)return std::unexpected(t.error());
            if(t->id!=ref.id)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Texture reference ID mismatch."});
            const MaterialCache empty;
            DerivedTexture::Request derived;
            derived.directory=derivedDirectory;derived.driver=mipDriver;derived.cancelled=&cancelled;
            auto decoded=DerivedTexture::Prepare(project,*t,cache?*cache:empty,nullptr,false,old?&*old:nullptr,
                imageBudget,&derived);
            if(!decoded)return std::unexpected(decoded.error());
            if(!derived.baseKey.empty() && !derived.nativeBlocks)DerivedTexture::Trace(derived.baseHit?"base-hit":(derived.baseStored?"base-stored":"base-miss"),
                derived,decoded->Pixels().size());
            Image next{std::move(*t),std::move(*decoded),std::move(derived),traceLoading?Clock::now()-start:Clock::duration{}};
            auto& saved=next.derived;
            const auto& im=next.pixels.image;
            if(next.pixels.format==Asset::TextureFormat::PackedMaterialBG8 && !saved.nativeBlocks &&
               next.record.mips==Asset::TextureMipIntent::Generate && im.width<=65536 && ZeroBlue(next.pixels.Pixels())){
                if(!saved.mips.empty())next.greenOnly=saved.channels==2 && ZeroBlue(saved.mips);
                else {
                    // Keep CPU scratch within this image ticket, including an in-place
                    // packed decode that can still own the original RGBA allocation.
                    const auto bytes=DerivedTexture::MipBytes(im.width,im.height,2);
                    if(bytes && bytes<=(32u<<20) && size_t(im.width)*im.height*4+bytes<=imageBudget){
                        try { next.tail.resize(bytes); }
                        catch(const std::bad_alloc&) { /* Keep the ordinary two-channel image. */ }
                    }
                }
            }
            return next;
        });
    }

    void PrefetchNext(const SceneAssetRef& current)
    {
        // While geometry is in flight it owns the other worker reservation.
        if(!admittingView || prefetched.valid() || entity<doc->Entities().size() || !worker.OpeningPrefetchAvailable())return;
        // A single lookahead can span material boundaries. A job samples no
        // mutable cache and cannot publish. It still has to match the plan,
        // source digest, handle version and the normal upload admission.
        const auto& order = plan.inventory.imageOrder;
        while (nextImage < order.size() && (order[nextImage] == current ||
               doc->MaterialAssets().textures.contains(order[nextImage].uri))) ++nextImage;
        if (nextImage == order.size()) return;
        const auto& ref = order[nextImage];
        auto task = ImageTask(ref, true);
        if (worker.ScheduleOpeningPrefetch([task]{ (*task)(); }, imageBudget)) {
            prefetched = task->get_future();
            prefetchRef = ref;
        }
    }

    static bool ZeroBlue(std::span<const std::byte> bg){
        if(bg.empty() || bg.size()%2)return false;
        size_t i=0;
        for(;i+8<=bg.size();i+=8){
            std::uint64_t word;
            std::memcpy(&word,bg.data()+i,sizeof(word));
            if(word&0x00ff00ff00ff00ffull)return false;
        }
        for(;i<bg.size();i+=2)if(bg[i]!=std::byte{})return false;
        return true;
    }

    // A cache miss must use the same driver-generated RG8 mips as a cache hit.
    // Read only the lower levels of the unpublished source. Never regenerate
    // them in R8, where the implementation's filter can differ. Bound each
    // slice by the existing upload budget and leave the incumbent untouched.
    Result<bool> ReadPackedMips()
    {
        using Backend=Asset::AssetDetail::TextureBackend;
        const Backend::StoredImage layout{mipSource->Description()};
        while(storedLevel<unsigned(layout.Levels())){
            const auto stride=layout.RowBytes(storedLevel);
            const int height=std::max(1,layout.desc.height>>storedLevel);
            const int rows=std::min(height-storedRow,int(remainingBytes/stride));
            const auto bytes=rows*stride;
            if(!rows || !AdmitUpload(bytes))return false;
            auto part=std::span(image->tail).subspan(storedOffset,bytes);
            auto copied=Backend::ReadStoredRows(*mipSource,layout,storedLevel,storedRow,rows,part);
            if(!copied)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},copied.error().message});
            if(!ZeroBlue(part))return true; // Preserve the full original on any nonzero byte.
            storedOffset+=bytes;
            storedRow+=rows;
            if(storedRow==height){++storedLevel;storedRow=0;}
        }
        // The base and exact mip tail now reconstruct the complete image.
        // Release the private source before admitting the final store.
        mipSource.reset();
        auto& saved=image->derived;
        saved.mips=std::move(image->tail);
        saved.channels=2;
        image->greenOnly=image->generated=true;
        return true;
    }

    // Only new images of the same material are eligible. Their first
    // dependent surface has not been published. Never repurpose an incumbent,
    // a retained image, or a store with external leases.
    Result<void> SharePlanes(const SceneAssetRef& ref,Asset::TextureHandle handle)
    {
        if(unusedImages.size()<2 || plan.inventory.images.at(ref.uri).border)return {};
        auto& cache=doc->MaterialAssets().textures;
        auto& r=doc->Resources();
        Asset::TextureHandle color{},normal{};
        for(const auto& uri:surfacesAfter[imagesReady+1]){
            const auto& slots=plan.inventory.materials.at(uri).bindings;
            if(!slots[0] || !slots[1] || !slots[2] || !slots[3] ||
               slots[2]->asset.uri!=ref.uri || slots[3]->asset.uri!=ref.uri)continue;
            const auto& a=cache.at(slots[0]->asset.uri);
            const auto& b=cache.at(slots[1]->asset.uri);
            if(a.handle==b.handle || !unusedImages.contains(a.handle) || !unusedImages.contains(b.handle) ||
               !r.CanSuspendImage(a.handle,a.residentRevision) || !r.CanSuspendImage(b.handle,b.residentRevision))continue;
            color=a.handle;
            normal=b.handle;
            break;
        }
        if(!color)return {};
        uint64_t revision{};
        size_t storedBytes{};
        {
            auto view=r.ProjectImageView(handle);
            if(!view)return {};
            const auto layout=Asset::AssetDetail::TextureBackend::DescribeStoredImage(*view);
            if(!layout)return {};
            storedBytes=layout->ResidentBytes();
            revision=view->Revision();
        }
        if(!r.CanSuspendImage(handle,revision))return {};
        const auto start=traceLoading?Clock::now():Clock::time_point{};
        Asset::TextureResource packed;
        auto take=r.ExchangePrivateImage(handle,revision,packed);
        if(!take || !*take)return {};
        bool shared=false;
        {
            auto blue=r.ProjectImageView(color),green=r.ProjectImageView(normal);
            if(blue && green){
                auto done=packer.Share(packed,*blue,*green);
                if(!done)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},done.error().message});
                shared=*done;
            }
        }
        auto replaced=r.ExchangePrivateImage(handle,revision+1,packed);
        if(!replaced || !*replaced)
            return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Could not publish material storage."});
        if(traceLoading)sharingTime+=Clock::now()-start;
        if(shared){
            ++sharedImages;
            sharedImageBytes+=storedBytes;
        }
        return {};
    }

    Result<bool> Texture(const SceneAssetRef& ref)
    {
        auto& cache=doc->MaterialAssets();
        if(auto it=cache.textures.find(ref.uri);it!=cache.textures.end()){
            if(it->second.record.id!=ref.id)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Texture reference ID mismatch."});
            return true;
        }
        if(!image){
            if(!imageRead.valid()){
                if(prefetched.valid() && prefetchRef==ref){
                    imageRead=std::move(prefetched);
                    ++prefetchHits;
                    // An unfinished prefetch is now the foreground request.
                    // Let the next decode use the idle slot before optional
                    // mip storage. Never move a later writer's ticket.
                    if (imageRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready &&
                        worker.PromoteOpeningPrefetch()) {
                        ++promoted;
                        PrefetchNext(ref);
                    }
                }
                else {
                    auto task=ImageTask(ref,false);imageRead=task->get_future();
                    queuedBytes=imageBudget;
                    queuedWork=[task]{(*task)();};
                }
            }
            Dispatch();
            if(queuedWork && !worker.Queue())return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},"Opening worker unavailable."});
            PrefetchNext(ref);
            if(imageRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
            auto next=imageRead.get();if(!next)return std::unexpected(next.error());
            image.emplace(std::move(*next));
            imageWorkerTime+=image->workerTime;
            baseHits += image->derived.baseHit;
            baseWrites += image->derived.baseStored;
            mipHits += image->derived.baseHit && !image->derived.mips.empty();
            {
                auto plannedImage = plan.inventory.images.find(ref.uri);
                if (plannedImage == plan.inventory.images.end() || plannedImage->second.texture != image->record ||
                    plannedImage->second.source != image->pixels.digest)
                    return std::unexpected(Project::Error{Project::ErrorCode::Conflict, {},
                        "A texture changed during scene preparation. Reopen the current revision."});
            }
            // A sibling binding may have published the same bytes while this job ran.
            auto& p=image->pixels;
            if(!p.existing && p.digest)for(const auto& [uri,im]:cache.textures){
                if(im.digest==p.digest && DerivedTexture::SamePixels(im.record,image->record)){p.existing=im.handle;break;}
            }
        }
        auto& t=image->record;auto& pixels=image->pixels;
        if (!balanced) return false;
        PrefetchNext(ref);
        auto handle=pixels.existing;
        if(handle)unusedImages.erase(handle);
        std::shared_ptr<const DerivedTexture::Backing> backing = image->derived.backing;
        if(pixels.previousDocument){
            // A worker result is not permission to claim a later registry version.
            auto it = plan.retained.find(ref.uri);
            auto active = previous->Resources().ProjectImageView(handle);
            if (it == plan.retained.end() || it->second.handle != handle || !active ||
                active->Revision() != it->second.residentRevision ||
                (residency && residency->Unavailable(handle)))
                return std::unexpected(Project::Error{Project::ErrorCode::Conflict, {}, "The shared image version changed."});
            backing = it->second.backing;
            auto retained=doc->Resources().RetainProjectImage(previous->Resources(),handle);
            if(!retained)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},DescribeSceneResourceError(retained.error())});
            ++residentImages;
        }
        if(handle && t.Sampling().UsesBorder2D()){
            auto full=doc->Resources().PrepareProjectImageBorder(handle);
            if(!full)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},DescribeSceneResourceError(full.error())});
        }
        if(!handle){
            struct AdmissionClock {
                SceneOpening& owner;
                Clock::time_point begin;
                ~AdmissionClock(){if(owner.traceLoading)owner.imageAdmissionTime+=Clock::now()-begin;}
            } timer{*this,traceLoading?Clock::now():Clock::time_point{}};
            auto& im=pixels.image;
            const auto data=pixels.Pixels();
            Asset::TextureDesc d;
            d.width=im.width;d.height=im.height;d.colorSpace=t.colorSpace;d.mips=t.mips;d.orientation=t.orientation;
            d.format=pixels.format;
            if(image->derived.nativeBlocks){d.width=image->derived.width;d.height=image->derived.height;}
            if(mipSource){
                auto done=ReadPackedMips();
                if(!done || !*done)return done;
            }
            if(!upload && !storedTexture && !mipSource){
                const auto channels=d.format==Asset::TextureFormat::PackedMaterialBG8?2u:4u;
                const auto bytes=image->derived.nativeBlocks?image->derived.mips.size():
                    data.size()+(d.mips==Asset::TextureMipIntent::Generate?DerivedTexture::MipBytes(d.width,d.height,channels):0);
                auto ready=AdmitStorage(image->greenOnly?bytes/2:bytes,true);if(!ready || !*ready)return ready;
            }
            std::expected<Asset::TextureHandle,SceneResourceError> published;
            if(mipSource){
                published=doc->Resources().PublishProjectImage(std::move(*mipSource));
                mipSource.reset();
            }else if(!image->derived.mips.empty()){
                auto& saved=image->derived;
                if(!storedTexture){
                    if(!AdmitUpload(0))return false;
                    auto next=Asset::AssetDetail::TextureBackend::BeginStoredLevels(d,saved.nativeBlocks,image->greenOnly);
                    if(!next)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},next.error().message});
                    storedTexture.emplace(std::move(*next));storedLevel=0;storedRow=0;storedOffset=0;
                }
                const auto levels=static_cast<unsigned>(std::bit_width(unsigned(std::max(d.width,d.height))));
                // After one stripe of an already admitted immutable mip chain,
                // issue another bounded copy while the same slice has time
                // and calls left. Never grant credit to a different allocation,
                // readback, generated mip or mesh.
                bool sentRows=false;
                while(storedLevel<levels){
                    const auto h=std::max(1,d.height>>storedLevel);
                    const int w=std::max(1,d.width>>storedLevel);
                    const int rowHeight=saved.nativeBlocks?4:1;
                    const size_t rowBytes=saved.nativeBlocks?size_t((w+3)/4)*16:size_t(w)*saved.channels;
                    // On a shared tick the surface already spent part of
                    // this slice. No extra same-chain stripe credit then.
                    const bool credit=sentRows && (viewReady || !previewSlice.pageSteps);
                    const auto groups=std::min((credit?UploadBytes:remainingBytes)/rowBytes,
                                               size_t((h-storedRow+rowHeight-1)/rowHeight));
                    const auto rows=std::min(h-storedRow,int(groups)*rowHeight);
                    const size_t bytes=groups*rowBytes;
                    if(!rows || !AdmitUpload(bytes,credit))return false;
                    transferredImageBytes+=bytes;
                    const auto source=(storedLevel || saved.nativeBlocks)?std::span(saved.mips):data;
                    auto sent=Asset::AssetDetail::TextureBackend::AppendStoredRows(*storedTexture,storedLevel,storedRow,rows,
                        source.subspan(storedOffset,bytes));
                    if(!sent)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},sent.error().message});
                    sentRows=true;
                    storedRow+=rows;storedOffset+=bytes;
                    if(storedRow==h){++storedLevel;storedRow=0;if(storedLevel==1 && !saved.nativeBlocks)storedOffset=0;}
                }
                if(!AdmitUpload(0))return false;
                published=doc->Resources().PublishProjectImage(std::move(*storedTexture));storedTexture.reset();
                DerivedTexture::Trace(image->generated?"green-generated":image->greenOnly?"green-used":!saved.nativeBlocks?"mip-used":saved.channels==2?"bc5-used":
                    t.colorSpace==Asset::TextureColorSpace::SRGB?"bc7-srgb-used":"bc7-linear-used",saved,saved.mips.size());
            }else
            if(data.size()<=UploadBytes && image->tail.empty()){
                if(!AdmitUpload(data.size()))return false;
                transferredImageBytes+=data.size();
                published=doc->Resources().PublishProjectImage(d,data);
            }
            else{
                if(!upload){
                    if(!AdmitUpload(0))return false;
                    auto started=Asset::StagedRgbaUpload::Begin(d);
                    if(!started)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},std::string(started.error().message)});
                    upload.emplace(std::move(*started));
                }
                if(upload->Rows()<im.height){
                    const size_t stride=pixels.Stride(),offset=size_t(upload->Rows())*stride;
                    if(remainingBytes<stride && (uploadCalls || stride<=UploadBytes))return false;
                    const auto bytes=std::min(data.size()-offset,std::max<size_t>(1,remainingBytes/stride)*stride);
                    if(!AdmitUpload(bytes))return false;
                    transferredImageBytes+=bytes;
                    auto wrote=upload->Append(data.subspan(offset,bytes));
                    if(!wrote)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},std::string(wrote.error().message)});
                    if(upload->Rows()<im.height)return false;
                }
                if(!AdmitUpload(0))return false;
                auto gpu=upload->Finish();upload.reset();
                if(!gpu)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},std::string(gpu.error().message)});
                if(!image->tail.empty() && glGetTextureSubImage && glTextureStorage2D){
                    mipSource.emplace(std::move(*gpu));
                    storedLevel=1;storedRow=0;storedOffset=0;
                    return false;
                }
                published=doc->Resources().PublishProjectImage(std::move(*gpu));
            }
            if(!published)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},DescribeSceneResourceError(published.error())});
            handle=*published;++cache.uploads;
            if(d.format==Asset::TextureFormat::RGBA8 && !plan.inventory.images.at(ref.uri).border)
                unusedImages.insert(handle);
            auto& saved=image->derived;
            const size_t format=image->greenOnly?3:saved.channels==2?0:(t.colorSpace==Asset::TextureColorSpace::SRGB?1:2);
            const bool verify=!image->generated && !saved.nativeBlocks && !saved.mips.empty() && !checkedMipFormat[format] && SDL_getenv("GENGINE_REVIEW_VERIFY_STORED_MIPS");
            if(saved.capture || verify){
                if (mipTransfer.Start(saved, handle, verify)) {
                    if (verify) checkedMipFormat[format] = true;
                    ++mipCaptures;
                    mipCaptureBytes += mipTransfer.length;
                }
            }
            if(d.format==Asset::TextureFormat::PackedMaterialBG8 && !saved.nativeBlocks){
                auto result=SharePlanes(ref,handle);
                if(!result)return std::unexpected(result.error());
            }
        }
        auto publishedView = doc->Resources().ProjectImageView(handle);
        if (!publishedView) return std::unexpected(Project::Error{Project::ErrorCode::Conflict, {},
            DescribeSceneResourceError(publishedView.error())});
        const auto revision = publishedView->Revision();
        if (!backing) for (const auto& [uri, alias] : cache.textures)
            if (alias.handle == handle && alias.residentRevision == revision) { backing = alias.backing; break; }
        cache.textures.emplace(ref.uri, MaterialCache::Image{std::move(t), std::move(pixels.revision), handle,
                                                          pixels.digest, revision, std::move(backing)});
        image.reset();return true;
    }

    Result<bool> AdvanceGeometry()
    {
        if (!hierarchyReady) {
            if (!programsReady) return false;
            if (geometryTotal && !preview.neutral) {
                auto handle = doc->Resources().NeutralPreviewMaterial();
                if (!handle) return std::unexpected(Project::Error{Project::ErrorCode::InvalidDocument,{},DescribeSceneResourceError(handle.error())});
                if (!*handle) return false;
                preview.neutral = *handle;
            }
            do {
                auto step = doc->AdmitOpeningHierarchyStep(preview);
                if (!step) return step;
                hierarchyReady = *step;
            } while (!hierarchyReady && Clock::now() < deadline);
            if (!hierarchyReady) return false;
            geometryCount = plan.inventory.procedural;
            auto view = doc->Scene().CreateEditorViewIdentity();
            if (!view) return std::unexpected(Project::Error{Project::ErrorCode::InvalidDocument,{},"Could not create the Editor camera identity."});
            editorView = *view;
        }
        while (entity < doc->Entities().size() && Clock::now() < deadline) {
            const auto& e = doc->Entities()[entity];
            if (!selected) {
                auto done = Select(e);
                if (!done || !*done) return done;
                selected = true;
            }
            if(model){
                auto& cpu=model->record.model;
                if(mesh<cpu.meshes.size()){
                    auto& part=cpu.meshes[mesh];
                    const size_t bytes=part.geometry->Vertices().size_bytes()+part.geometry->Indices().size_bytes();
                    // An eligible small mesh can open a 4 MiB vertex + 2 MiB index arena page.
                    auto ready=AdmitStorage(std::max(bytes,size_t{6}<<20));if(!ready || !*ready)return ready;
                    if(!AdmitUpload(bytes))return false;
                    ++mesh;
                    auto made=doc->Resources().PublishProjectMesh(std::move(*part.geometry));part.geometry.reset();
                    if(!made)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},DescribeSceneResourceError(made.error())});
                    if(!std::exchange(firstModelPublished,true))OpeningTrace::Mark("geometry-published",unsigned(bytes));
                    model->meshes.push_back(made->handle);continue;
                }
                for(auto& im:cpu.images)std::vector<std::byte>().swap(im.rgba);
                for(auto& src:cpu.sources)std::vector<std::byte>().swap(src.bytes);
                doc->ModelAssets().models.emplace(e.model->asset.uri,std::move(*model));model.reset();
            }
            auto bound = doc->AdmitOpeningStep(true, &preview);
            if (!bound) return bound;
            if (e.model) ++geometryCount;
            mesh = 0;
            selected = false;
            ++entity;
        }
        return entity == doc->Entities().size();
    }

    Result<bool> AdvanceSurfaces()
    {
        auto& cache = doc->MaterialAssets();
        // Never wait on a particular program to start an independent upload.
        // Visit a pending surface at most once per pass through the queue.
        size_t attempts = readySurfaces.size();
        while (Clock::now() < deadline) {
            if (attempts && programsReady) {
                --attempts;
                auto uri = std::move(readySurfaces.front());
                readySurfaces.pop_front();
                const auto& record = plan.inventory.materials.at(uri);
                auto made = AdvancePreparedMaterial(doc->Project(), uri, record, doc->Resources(), cache,
                    !doc->ViewSettings().NeedsIndirectReceiver());
                if (!made) return made;
                if (!*made) readySurfaces.push_back(std::move(uri));
                else {
                    auto installed = preview.Install(doc->Project(), doc->Scene(), doc->Resources(), cache, uri);
                    if (!installed) return std::unexpected(installed.error());
                }
                continue;
            }
            if (imagesReady == plan.inventory.imageOrder.size()) return readySurfaces.empty();
            auto ready = Texture(plan.inventory.imageOrder[imagesReady]);
            if (!ready || !*ready) return ready;
            ++imagesReady;
            attempts = surfacesAfter[imagesReady].size() + readySurfaces.size();
            QueueSurfaces();
        }
        return false;
    }

    Result<bool> Advance()
    {
        preparingAssets=true;
        if (viewReady) deadline=Clock::now()+std::chrono::milliseconds(2);
        // Count a whole page even for a short tail or a pending poll.
        uploadCalls=viewReady ? 0 : previewSlice.pageSteps;
        remainingBytes=UploadBytes-uploadCalls*StaticLighting::SurfacePage(UploadBytes);
        try{
            if (viewReady && !balanced) {
                // Account for the staged lighting, view and geometry already
                // live. Never count retirement as an incoming allocation.
                auto ready = EnsureSpace(Outstanding(), plan.floor);
                if (!ready) return ready;
                if (*ready) {
                    balanced = true;
                    TracePlan("balanced", GpuMemoryCharge::Forecast());
                }
            }
            if (!admittedAssets) {
                auto geometry = AdvanceGeometry();
                if (!geometry) return geometry;
                // A switch may preview geometry before balancing. Keep
                // every texture behind the image floor and storage check.
                if (!viewReady && !balanced) return false;
                // Before GEHF staging keep an entire decode ticket free on
                // the host. Only use the author queue after visibility has
                // vacated it and the directory has its independent ticket.
                if (!admittingView && (!directoryPrefetched || !GeometryHostRoom(imageBudget) ||
                    (doc->ViewSettings().reflectionVisibility && !visibility))) return false;
                preparingSurfaces=true;
                auto surfaces = AdvanceSurfaces();
                if (!surfaces) return surfaces;
                if (!balanced || !*geometry || !*surfaces) return false;
                admittedAssets = true;
            }
            // Range authentication, physics and final binding require the
            // installed providers even when the last mesh finished early.
            if (!viewReady) return false;
            auto library=Poll(libraryRead,[this]{return ProjectContent::ReadInstalledLibrary(libraryRoots);});
            if(!library)return std::unexpected(library.error());
            if (!boundScene) {
                auto done=doc->AdmitOpeningStep(true,&preview);
                if (!done || !*done) return done;
                boundScene = true;
            }
            if (!*library) return false;
            // Keep the UI pumping while the last optional write returns its worker ticket.
            if(mipTransfer.writing.valid()){mipTransfer.Pump(worker);if(mipTransfer.writing.valid())return false;}
            installedLibrary.emplace(libraryRead.get());
            if(const auto* path=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")){
                std::ofstream log(PathFromUtf8(path),std::ios::app);
                log<<"scene,"<<doc->Entities().size()<<','<<workerReads<<','<<batchHits<<','
                   <<residentImages<<','<<doc->MaterialAssets().uploads<<','
                   <<std::chrono::duration<double,std::milli>(rendererPrepareTime).count()<<'\n';
                log<<"asset-work,"<<prefetchHits<<','<<baseHits<<','<<baseWrites<<','<<mipHits<<','
                   <<meshRequests<<','<<meshHits<<','<<meshWrites<<','
                   <<std::chrono::duration<double,std::milli>(meshWorkerTime).count()<<','
                   <<plan.inventory.materials.size()<<','<<promoted<<'\n';
                log<<"image-sharing,"<<sharedImages<<','<<sharedImageBytes<<','
                   <<std::chrono::duration<double,std::milli>(sharingTime).count()<<'\n';
                log<<"image-work,"<<std::chrono::duration<double,std::milli>(imageWorkerTime).count()<<','
                   <<std::chrono::duration<double,std::milli>(imageAdmissionTime).count()<<','<<transferredImageBytes<<'\n';
            }
            return true;
        }catch(const std::exception& ex){return std::unexpected(Project::Error{Project::ErrorCode::InvalidDocument,doc->Project().file,ex.what()});}
    }
};
