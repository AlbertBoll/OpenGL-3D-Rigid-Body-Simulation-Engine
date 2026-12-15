// An unpublished document owns every new GPU handle. Only its immutable inputs
// enter the existing authoring worker. The main context owns all GL admission.
struct SceneOpening
{
    using Clock=std::chrono::steady_clock;
    std::unique_ptr<SceneDocument> doc;
    size_t entity{}, mesh{}, material{}, binding{};
    bool selected{}, admittedAssets{};
    std::optional<ModelCache::Published> model;
    struct ModelBatch {ModelRecord first;std::deque<ModelRecord> next;};
    std::future<Result<ModelBatch>> modelRead;
    std::deque<ModelRecord> readyModels;
    size_t workerReads{},batchHits{},residentImages{};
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
    std::future<Result<std::shared_ptr<PreparedDirectionalLightmap>>> lightmapRead;
    SceneOpeningResidency* residency{};
    bool planned{}, balanced{}, viewReady{}, exhausted{};
    const bool thumbnail;
    const std::vector<std::filesystem::path> libraryRoots;
    std::vector<SceneAssetRef> materials;
    std::optional<MaterialRecord> surface;
    struct Image { TextureRecord record; OpeningImage pixels; DerivedTexture::Request derived; Clock::duration workerTime{}; };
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
    bool coverageReady{}, selectionMultisample{};
    unsigned selectionVariants{};
    std::function<void()> queuedWork;
    const std::filesystem::path derivedDirectory;
    const std::string mipDriver;
    DerivedMipTransfer mipTransfer;
    SceneTransferBoundary captureBoundary;
    std::array<bool,3> checkedMipFormat{};
    // Destroy/join the queue before releasing anything borrowed by a request.
    std::atomic_bool cancelled{};
    ThumbnailService worker;

    SceneOpening(std::unique_ptr<SceneDocument> document,const std::filesystem::path& directory,Asset::AsyncUploadQueue* sharedWorker=nullptr,
        SceneDocument* active=nullptr)
        : doc(std::move(document)),thumbnail(sharedWorker!=nullptr),
          libraryRoots(thumbnail?std::vector<std::filesystem::path>{}:ProjectContent::InstalledLibraryRoots()),
          previous(active && active->Project().id==doc->Project().id && active->Project().file==doc->Project().file?active:nullptr),
          imageBudget(thumbnail?0:OpeningImageBudget()),
          derivedDirectory(thumbnail || directory.empty()?std::filesystem::path{}:directory.parent_path()/"DerivedTextures-v1"),
          mipDriver(derivedDirectory.empty()?std::string{}:DerivedMipTransfer::Driver()),worker(*doc,directory,sharedWorker,imageBudget) {}

    ~SceneOpening(){cancelled.store(true,std::memory_order_release);}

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
        if(queuedWork && !thumbnail && !worker.Queue())return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},"Opening worker unavailable."});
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
    bool AdmitUpload(size_t bytes)
    {
        // An indivisible mesh may use a whole slice, as in single-mesh admission.
        if(uploadCalls>=MaxUploads || (uploadCalls && bytes>remainingBytes) || Clock::now()>=deadline)return false;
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
                  << plan.expected << ',' << plan.upper << ',' << plan.floor << '\n';
            trace << "owners," << stage;
            for (auto bytes : usage.byKind) trace << ',' << bytes;
            trace << '\n';
        }
    }

    // Forecast is a target for voluntary reclamation. Only definitive requirements
    // can refuse admission. Never carry unused credit into the next allocation.
    Result<bool> EnsureSpace(size_t target, size_t required, size_t lighting = 0)
    {
        const auto room = GpuMemoryCharge::Forecast(lighting);
        if (residency && !exhausted && (target > room.available || residency->InFlight())) {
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

    Result<bool> PlanOpening(SceneDocument* old, SceneTransitionPlan::Views views,
                             std::unique_ptr<SceneOpeningResidency>& ticket)
    {
        if (!planned) {
            auto ready = Poll(inventoryRead, [this] {
                return InventoryScene(doc->Project(), doc->Entities(), doc->ViewSettings(), [this] { return cancelled.load(); });
            });
            if (!ready || !*ready) return ready;
            auto inventory = inventoryRead.get();
            if (!inventory) return std::unexpected(inventory.error());
            auto quality = PlanShadowQuality(doc->ViewSettings().shadows);
            if (!quality) return std::unexpected(Project::Error{Project::ErrorCode::Limit, {}, quality.error().message});
            plan.inventory = std::move(*inventory);
            plan.Build(*doc, previous, views, quality->resolution);
            if (old) {
                ticket = std::make_unique<SceneOpeningResidency>(*old, derivedDirectory.parent_path(), plan, mipDriver);
                residency = ticket.get();
            }
            planned = true;
            TracePlan("forecast", GpuMemoryCharge::Forecast(plan.lighting));
        }
        if (!balanced) {
            auto ready = EnsureSpace(plan.expected, plan.floor, plan.lighting);
            if (!ready || !*ready) return ready;
            balanced = true;
            TracePlan("balanced", GpuMemoryCharge::Forecast(plan.lighting));
        }
        std::shared_ptr<PreparedDirectionalLightmap> lightmap;
        if (const auto& ref = doc->ViewSettings().directionalLightmap) {
            const auto budget = StaticLighting::Device().Ceiling();
            auto ready = Poll(lightmapRead, [this, budget, ref = *ref]() -> Result<std::shared_ptr<PreparedDirectionalLightmap>> {
                auto path = ResolveProjectUri(doc->Project().Root(), ref.uri);
                if (!path) return std::unexpected(path.error());
                return DirectionalLightmap::Prepare(doc->Project(), *path, ref.sha256, budget, [this] { return cancelled.load(); });
            }, std::max(size_t{48} << 20, budget + (16u << 20)));
            if (!ready || !*ready) return ready;
            auto result = lightmapRead.get();
            if (!result) return std::unexpected(result.error());
            lightmap = std::move(*result);
        }
        auto admitted = doc->AdmitOpeningView(std::move(lightmap));
        if (!admitted) return std::unexpected(admitted.error());
        viewReady = true;
        TracePlan("lighting", GpuMemoryCharge::Forecast());
        return true;
    }

    Result<bool> AdmitStorage(size_t bytes)
    {
        if (thumbnail) return true;
        return EnsureSpace(bytes + plan.AfterUploads(), bytes);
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
        auto ready = EnsureSpace(plan.AfterUploads(), std::max(plan.EnvironmentPeak(), plan.firstSpot));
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

    Result<void> ListMaterials(const ProjectModelInstance& instance,const ModelCache::Published& source)
    {
        const auto& record=source.record;
        std::map<ModelSlotKey,SceneAssetRef> overrides;
        for(const auto& edit:instance.overrides)overrides.emplace(ModelSlotKey{edit.node,edit.mesh,edit.primitive},edit.material);
        for(std::uint32_t n=0;n<record.model.nodes.size();++n)for(auto m:record.model.nodes[n].meshes){
            const auto& imported=record.model.meshes.at(m).geometry;
            auto list=[&](const MeshAsset& geometry){
                const auto parts=geometry.Submeshes();
                for(std::uint32_t p=0;p<parts.size();++p){
                    const ModelSlotKey key{n,static_cast<std::uint32_t>(m),p};
                    auto ref=ImportedMaterial(record,parts[p].materialSlot);
                    if(auto i=record.defaults.find(key);i!=record.defaults.end())ref=i->second;
                    if(auto i=overrides.find(key);i!=overrides.end())ref=i->second;
                    materials.push_back(std::move(ref));
                }
            };
            if(imported)list(*imported);
            else{
                auto geometry=doc->Resources().GeometrySource(source.meshes.at(m));
                if(!geometry)return std::unexpected(Project::Error{Project::ErrorCode::InvalidDocument,{},DescribeSceneResourceError(geometry.error())});
                list(*geometry->source);
            }
        }
        return {};
    }

    std::vector<SceneAssetRef> FollowingModels(const SceneAssetRef& first) const
    {
        std::vector<SceneAssetRef> next;
        if(prefetched.valid())return next;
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
        MeshImportControl control{DefaultModelRequestBytes,&cancelled,[](const void* flag) noexcept {
            return static_cast<const std::atomic_bool*>(flag)->load(std::memory_order_acquire);
        }};
        const auto& project=doc->Project();
        auto required=OpenModel(project,first.uri,control);
        if(!required)return std::unexpected(required.error());
        auto remaining=std::min(DefaultModelRequestBytes-std::min(DefaultModelRequestBytes,required->model.peakRequestBytes),
                                size_t{4}*1024*1024);
        ModelBatch batch{std::move(*required),{}};
        for(const auto& ref:following){
            if(remaining<65536 || control.Stopped())break;
            control.maxEngineBytes=remaining;
            auto next=OpenModel(project,ref.uri,control);
            // Oversize and failed speculative reads are retried under the ordinary full request budget.
            if(!next || next->id!=ref.id || next->model.peakRequestBytes>remaining)break;
            remaining-=next->model.peakRequestBytes;
            batch.next.push_back(std::move(*next));
        }
        return batch;
    }

    Result<bool> Select(const EntityRecord& e)
    {
        if(!e.model){if(e.mesh)materials.push_back(e.mesh->material);return true;}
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
                    auto ready=Poll(modelRead,[this,ref,following=FollowingModels(ref)]{return ReadModels(ref,following);});
                    if(!ready || !*ready)return ready;
                }else if(modelRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
                auto batch=modelRead.get();
                if(!batch)return std::unexpected(batch.error());
                if(batch->first.id!=ref.id)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Model asset ID mismatch."});
                model.emplace();model->record=std::move(batch->first);++workerReads;
                readyModels=std::move(batch->next);
            }
            model->mirrored.resize(model->record.model.meshes.size());
        }
        if(e.mesh)materials.push_back(e.mesh->material);
        auto result=ListMaterials(*e.model,model?*model:*existing);
        if(!result)return std::unexpected(result.error());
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
        auto* prepared=!ahead && model?&model->record:nullptr;
        auto* cache=ahead?nullptr:&doc->MaterialAssets();
        return std::make_shared<std::packaged_task<Result<Image>()>>([this,ref,old=std::move(old),prepared,cache]()->Result<Image>{
            const auto start=traceLoading?Clock::now():Clock::time_point{};
            const auto& project=doc->Project();
            auto t=ReadTexture(project,ref.uri);
            if(!t)return std::unexpected(t.error());
            if(t->id!=ref.id)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Texture reference ID mismatch."});
            const MaterialCache empty;
            DerivedTexture::Request derived;
            if(!thumbnail){derived.directory=derivedDirectory;derived.driver=mipDriver;derived.cancelled=&cancelled;}
            auto decoded=DerivedTexture::Prepare(project,*t,cache?*cache:empty,prepared,false,old?&*old:nullptr,
                imageBudget?imageBudget:SIZE_MAX,thumbnail?nullptr:&derived);
            if(!decoded)return std::unexpected(decoded.error());
            if(!derived.baseKey.empty() && !derived.nativeBlocks)DerivedTexture::Trace(derived.baseHit?"base-hit":(derived.baseStored?"base-stored":"base-miss"),
                derived,decoded->Pixels().size());
            return Image{std::move(*t),std::move(*decoded),std::move(derived),traceLoading?Clock::now()-start:Clock::duration{}};
        });
    }

    void PrefetchNext(const SceneAssetRef& current)
    {
        // Embedded importer pixels may be moved by the foreground job. Keep that path serial.
        if(thumbnail || prefetched.valid() || !surface || (model && !model->record.model.images.empty()) || !worker.OpeningPrefetchAvailable())return;
        for(size_t i=binding+1;i<surface->bindings.size();++i){
            const auto& slot=surface->bindings[i];
            if(!slot || slot->asset==current || doc->MaterialAssets().textures.contains(slot->asset.uri))continue;
            auto task=ImageTask(slot->asset,true);
            if(worker.ScheduleOpeningPrefetch([task]{(*task)();},imageBudget)){
                prefetched=task->get_future();prefetchRef=slot->asset;
            }
            break;
        }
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
                // Give texture jobs their full original reservation.
                readyModels.clear();
                if(prefetched.valid() && prefetchRef==ref)imageRead=std::move(prefetched);
                else {
                    auto task=ImageTask(ref,false);imageRead=task->get_future();
                    queuedBytes=thumbnail?DefaultModelRequestBytes:imageBudget;
                    queuedWork=[task]{(*task)();};
                }
            }
            Dispatch();
            if(queuedWork && !thumbnail && !worker.Queue())return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},"Opening worker unavailable."});
            PrefetchNext(ref);
            if(imageRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
            auto next=imageRead.get();if(!next)return std::unexpected(next.error());
            image.emplace(std::move(*next));
            imageWorkerTime+=image->workerTime;
            if (!thumbnail) {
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
        PrefetchNext(ref);
        auto handle=pixels.existing;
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
            if(!thumbnail && !upload && !storedTexture){
                const auto channels=d.format==Asset::TextureFormat::PackedMaterialBG8?2u:4u;
                const auto bytes=image->derived.nativeBlocks?image->derived.mips.size():
                    data.size()+(d.mips==Asset::TextureMipIntent::Generate?DerivedTexture::MipBytes(d.width,d.height,channels):0);
                auto ready=AdmitStorage(bytes);if(!ready || !*ready)return ready;
            }
            std::expected<Asset::TextureHandle,SceneResourceError> published;
            if(!image->derived.mips.empty()){
                auto& saved=image->derived;
                if(!storedTexture){
                    if(!AdmitUpload(0))return false;
                    auto next=Asset::AssetDetail::TextureBackend::BeginStoredLevels(d,saved.nativeBlocks);
                    if(!next)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},next.error().message});
                    storedTexture.emplace(std::move(*next));storedLevel=0;storedRow=0;storedOffset=0;
                }
                const auto levels=static_cast<unsigned>(std::bit_width(unsigned(std::max(d.width,d.height))));
                while(storedLevel<levels){
                    const auto h=std::max(1,d.height>>storedLevel);
                    const int w=std::max(1,d.width>>storedLevel);
                    const int rowHeight=saved.nativeBlocks?4:1;
                    const size_t rowBytes=saved.nativeBlocks?size_t((w+3)/4)*16:size_t(w)*saved.channels;
                    const auto groups=std::min(remainingBytes/rowBytes,size_t((h-storedRow+rowHeight-1)/rowHeight));
                    const auto rows=std::min(h-storedRow,int(groups)*rowHeight);
                    const size_t bytes=groups*rowBytes;
                    if(!rows || !AdmitUpload(bytes))return false;
                    transferredImageBytes+=bytes;
                    const auto source=(storedLevel || saved.nativeBlocks)?std::span(saved.mips):data;
                    auto sent=Asset::AssetDetail::TextureBackend::AppendStoredRows(*storedTexture,storedLevel,storedRow,rows,
                        source.subspan(storedOffset,bytes));
                    if(!sent)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},sent.error().message});
                    storedRow+=rows;storedOffset+=bytes;
                    if(storedRow==h){++storedLevel;storedRow=0;if(storedLevel==1 && !saved.nativeBlocks)storedOffset=0;}
                }
                if(!AdmitUpload(0))return false;
                published=doc->Resources().PublishProjectImage(std::move(*storedTexture));storedTexture.reset();
                DerivedTexture::Trace(!saved.nativeBlocks?"mip-used":saved.channels==2?"bc5-used":
                    t.colorSpace==Asset::TextureColorSpace::SRGB?"bc7-srgb-used":"bc7-linear-used",saved,saved.mips.size());
            }else
            if(data.size()<=UploadBytes){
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
                published=doc->Resources().PublishProjectImage(std::move(*gpu));
            }
            if(!published)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},DescribeSceneResourceError(published.error())});
            handle=*published;++cache.uploads;
            auto& saved=image->derived;
            const size_t format=saved.channels==2?0:(t.colorSpace==Asset::TextureColorSpace::SRGB?1:2);
            const bool verify=!saved.nativeBlocks && !saved.mips.empty() && !checkedMipFormat[format] && SDL_getenv("GENGINE_REVIEW_VERIFY_STORED_MIPS");
            if(saved.capture || verify){
                if (mipTransfer.Start(saved, handle, verify)) {
                    if (verify) checkedMipFormat[format] = true;
                    ++mipCaptures;
                    mipCaptureBytes += mipTransfer.length;
                }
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

    Result<bool> Advance()
    {
        deadline=Clock::now()+std::chrono::milliseconds(2);
        remainingBytes=UploadBytes;uploadCalls=0;
        try{
            do{
                if(admittedAssets){
                    if(thumbnail){
                        auto done=doc->AdmitOpeningStep(false);
                        if(!done || *done)return done;
                        continue;
                    }
                    auto library=Poll(libraryRead,[this]{return ProjectContent::ReadInstalledLibrary(libraryRoots);});
                    if(!library)return std::unexpected(library.error());
                    auto done=doc->AdmitOpeningStep();
                    if(!done)return done;
                    if(*done && *library){
                        // Keep the UI pumping while the last optional write returns its worker ticket.
                        if(mipTransfer.writing.valid()){mipTransfer.Pump(worker);if(mipTransfer.writing.valid())return false;}
                        installedLibrary.emplace(libraryRead.get());
                        if(const auto* path=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")){
                            std::ofstream log(PathFromUtf8(path),std::ios::app);
                            log<<"scene,"<<doc->Entities().size()<<','<<workerReads<<','<<batchHits<<','
                               <<residentImages<<','<<doc->MaterialAssets().uploads<<','
                               <<std::chrono::duration<double,std::milli>(rendererPrepareTime).count()<<'\n';
                            log<<"image-work,"<<std::chrono::duration<double,std::milli>(imageWorkerTime).count()<<','
                               <<std::chrono::duration<double,std::milli>(imageAdmissionTime).count()<<','<<transferredImageBytes<<'\n';
                        }
                        return true;
                    }
                    if(*done)return false;
                    continue;
                }
                if(entity==doc->Entities().size()){admittedAssets=true;continue;}
                const auto& e=doc->Entities()[entity];
                if(!selected){
                    auto done=Select(e);
                    if(!done || !*done)return done;
                    selected=true;
                }
                auto& cache=doc->MaterialAssets();
                if(material<materials.size()){
                    const auto& ref=materials[material];
                    if(!ref.id || cache.materials.contains(ref.uri)){++material;continue;}
                    if(!surface){
                        auto read=ReadMaterial(doc->Project(),ref.uri);
                        if(!read)return std::unexpected(read.error());
                        if(read->id!=ref.id)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Material reference ID mismatch."});
                        surface.emplace(std::move(*read));binding=0;
                    }
                    if(binding<surface->bindings.size()){
                        if(const auto& slot=surface->bindings[binding]){
                            auto done=Texture(slot->asset);
                            if(!done || !*done)return done;
                        }
                        ++binding;continue;
                    }
                    auto made=PublishPreparedMaterial(doc->Project(),ref.uri,*surface,doc->Resources(),cache);
                    if(!made)return std::unexpected(made.error());
                    surface.reset();++material;continue;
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
                        model->meshes.push_back(made->handle);continue;
                    }
                    for(auto& im:cpu.images)std::vector<std::byte>().swap(im.rgba);
                    for(auto& src:cpu.sources)std::vector<std::byte>().swap(src.bytes);
                    doc->ModelAssets().models.emplace(e.model->asset.uri,std::move(*model));model.reset();
                }
                materials.clear();material=mesh=0;selected=false;++entity;
            }while(Clock::now()<deadline);
            return false;
        }catch(const std::exception& ex){return std::unexpected(Project::Error{Project::ErrorCode::InvalidDocument,doc->Project().file,ex.what()});}
    }
};
