// An unpublished document owns every new GPU handle. Only its immutable inputs
// enter the existing authoring worker. The main context owns all GL admission.
struct SceneOpening
{
    using Clock=std::chrono::steady_clock;
    std::unique_ptr<SceneDocument> doc;
    size_t entity{}, mesh{}, material{}, binding{};
    bool selected{}, admittedAssets{};
    std::optional<ModelCache::Published> model;
    std::future<Result<ModelRecord>> modelRead;
    std::future<ProjectContent::LibraryResult> libraryRead;
    std::optional<ProjectContent::LibraryResult> installedLibrary;
    const bool thumbnail;
    const std::vector<std::filesystem::path> libraryRoots;
    std::vector<SceneAssetRef> materials;
    std::optional<MaterialRecord> surface;
    struct Image { TextureRecord record; OpeningImage pixels; };
    std::future<Result<Image>> imageRead;
    std::optional<Image> image;
    std::optional<Asset::StagedRgbaUpload> upload;
    std::optional<FrameSubmission> submission;
    bool coverageReady{}, selectionMultisample{};
    unsigned selectionVariants{};
    std::function<void()> queuedWork;
    // Destroy/join the queue before releasing anything borrowed by a request.
    std::atomic_bool cancelled{};
    ThumbnailService worker;

    SceneOpening(std::unique_ptr<SceneDocument> document,const std::filesystem::path& directory,Asset::AsyncUploadQueue* sharedWorker=nullptr)
        : doc(std::move(document)),thumbnail(sharedWorker!=nullptr),
          libraryRoots(thumbnail?std::vector<std::filesystem::path>{}:ProjectContent::InstalledLibraryRoots()),worker(*doc,directory,sharedWorker) {}

    ~SceneOpening(){cancelled.store(true,std::memory_order_release);}

    // A completed CPU job may still own its ticket until the scheduler drains it.
    // Retry its successor at that boundary, before sleeping until the next update.
    void Dispatch()
    {
        if(queuedWork && worker.ScheduleAuthoring(queuedWork,DefaultModelRequestBytes))queuedWork={};
    }
    template<class T,class F> Result<bool> Poll(std::future<Result<T>>& future,F work)
    {
        if(!future.valid()){
            auto task=std::make_shared<std::packaged_task<Result<T>()>>(std::move(work));
            future=task->get_future();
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

    Result<bool> Select(const EntityRecord& e)
    {
        if(e.mesh)materials.push_back(e.mesh->material);
        if(!e.model)return true;
        const auto& ref=e.model->asset;
        auto& cache=doc->ModelAssets();
        auto existing=FindModelGeometry(doc->Project(),ref,cache);
        if(!existing)return std::unexpected(existing.error());
        if(!*existing){
            const auto& project=doc->Project();
            auto ready=Poll(modelRead,[this,&project,ref]{
                MeshImportControl control{DefaultModelRequestBytes,&cancelled,[](const void* flag) noexcept {
                    return static_cast<const std::atomic_bool*>(flag)->load(std::memory_order_acquire);
                }};
                return OpenModel(project,ref.uri,control);
            });
            if(!ready || !*ready)return ready;
            auto cpu=modelRead.get();
            if(!cpu)return std::unexpected(cpu.error());
            if(cpu->id!=ref.id)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Model asset ID mismatch."});
            model.emplace();model->record=std::move(*cpu);
            model->mirrored.resize(model->record.model.meshes.size());
        }
        auto result=ListMaterials(*e.model,model?*model:**existing);
        if(!result)return std::unexpected(result.error());
        return true;
    }

    Result<bool> Texture(const SceneAssetRef& ref)
    {
        auto& cache=doc->MaterialAssets();
        if(auto it=cache.textures.find(ref.uri);it!=cache.textures.end()){
            if(it->second.record.id!=ref.id)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Texture reference ID mismatch."});
            return true;
        }
        if(!image){
            const auto& project=doc->Project();
            auto* prepared=model?&model->record:nullptr;
            auto ready=Poll(imageRead,[&project,&cache,prepared,ref]()->Result<Image>{
                auto t=ReadTexture(project,ref.uri);
                if(!t)return std::unexpected(t.error());
                if(t->id!=ref.id)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Texture reference ID mismatch."});
                auto decoded=PrepareOpeningImage(project,*t,cache,prepared);
                if(!decoded)return std::unexpected(decoded.error());
                return Image{std::move(*t),std::move(*decoded)};
            });
            if(!ready || !*ready)return ready;
            auto next=imageRead.get();if(!next)return std::unexpected(next.error());
            image.emplace(std::move(*next));
        }
        auto& [t,pixels]=*image;
        auto handle=pixels.existing;
        if(!handle){
            auto& im=pixels.image;
            Asset::TextureDesc d;
            d.width=im.width;d.height=im.height;d.colorSpace=t.colorSpace;d.mips=t.mips;d.orientation=t.orientation;
            std::expected<Asset::TextureHandle,SceneResourceError> published;
            if(im.rgba.size()<=UploadBytes){
                if(!AdmitUpload(im.rgba.size()))return false;
                published=doc->Resources().PublishProjectImage(d,im.rgba);
            }
            else{
                if(!upload){
                    if(!AdmitUpload(0))return false;
                    auto started=Asset::StagedRgbaUpload::Begin(d);
                    if(!started)return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},std::string(started.error().message)});
                    upload.emplace(std::move(*started));
                }
                if(upload->Rows()<im.height){
                    const size_t stride=size_t(im.width)*4,offset=size_t(upload->Rows())*stride;
                    if(remainingBytes<stride && (uploadCalls || stride<=UploadBytes))return false;
                    const auto bytes=std::min(im.rgba.size()-offset,std::max<size_t>(1,remainingBytes/stride)*stride);
                    if(!AdmitUpload(bytes))return false;
                    auto wrote=upload->Append(std::span(im.rgba).subspan(offset,bytes));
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
        }
        cache.textures.emplace(ref.uri,MaterialCache::Image{std::move(t),std::move(pixels.revision),handle});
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
                    if(*done && *library){installedLibrary.emplace(libraryRead.get());return true;}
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
                        if(!AdmitUpload(part.geometry->Vertices().size_bytes()+part.geometry->Indices().size_bytes()))return false;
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
