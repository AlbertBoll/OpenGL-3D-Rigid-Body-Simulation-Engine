Result<bool> ThumbnailService::State::LoadSky(const SceneAssetRef& ref,std::shared_ptr<PreparedEnvironment> prepared,bool opening,const State* active)
{
    if(doc.HasSky(ref) && !(skyLoad.ref==ref && skyLoad.request))return true;
    auto fail=[&](std::string message,ErrorCode code=ErrorCode::InvalidDocument)->Result<bool>{
        if(skyErrors.size()>=16)skyErrors.erase(skyErrors.begin());
        // Cache the reason as well as the message. An opening that polls a
        // pending request more than once must still see a resource limit.
        auto& reason=skyErrors[ref.uri];
        reason=Project::Error{code,{},std::move(message)};
        skyLoad={};
        return std::unexpected(reason);
    };
    if(auto i=skyErrors.find(ref.uri);i!=skyErrors.end())return std::unexpected(i->second);
    if(skyLoad.ref.id && skyLoad.ref!=ref){auto previous=skyLoad.ref;(void)LoadSky(previous);return false;}
    auto& load=skyLoad;
    if(!load.ref.id)LoadingEvent("sky","requested",ref.uri);
    load.ref=ref;
    if(prepared && !load.prepared)load.prepared=std::move(prepared);
    if(!load.prepared){
        if(!load.read.valid()){
            if(!Poll(authorTicket))return false;
            using Task=std::packaged_task<Result<PreparedEnvironment>()>;
            if(!load.cancel)load.cancel=std::make_shared<std::atomic_bool>(false);
            const bool useCache=!load.request || (load.save && !load.reimport);
            std::optional<EnvironmentRecord> resident;
            if(active && !load.skipResident && active->doc.Project().id==doc.Project().id && active->doc.Project().file==doc.Project().file){
                auto i=active->atlases.find(ref.uri);
                if(i!=active->atlases.end() && active->doc.EnvironmentProducts(ref))resident=i->second.record;
            }
            load.kernelRecipe=SceneShaderReload::EnvironmentRecipe();
            auto task=std::make_shared<Task>([project=doc.Project(),ref,stop=load.cancel,desired=load.request,cache=cacheDirectory,
                kernelRecipe=load.kernelRecipe,useCache,resident=std::move(resident)]()->Result<PreparedEnvironment>{
                using Clock=std::chrono::steady_clock;
                const auto trace=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE");
                const auto start=trace?Clock::now():Clock::time_point{};
                auto mark=[&](const char* event){if(trace)std::ofstream(PathFromUtf8(trace),std::ios::app)<<"hdr-worker,"<<event<<','
                    <<std::chrono::duration<double,std::milli>(Clock::now()-start).count()<<','<<ref.uri<<'\n';};
                LoadingEvent("sky","worker-start",ref.uri);
                auto record=desired?Result<EnvironmentRecord>(*desired):ReadEnvironment(project,ref.uri);
                if(!record)return std::unexpected(record.error());
                if(record->id!=ref.id)return std::unexpected(Project::Error{ErrorCode::Conflict,project.file,"The environment identity changed."});
                LoadingEvent("sky","descriptor-read",ref.uri);
                if(useCache && record->IsHdr() && !stop->load()){
                    const auto file=EnvironmentCachePath(cache,*record,kernelRecipe);
                    std::error_code ec;
                    const bool matches=resident && *resident==*record;
                    if(matches || std::filesystem::is_regular_file(file,ec)){
                        auto path=ResolveProjectUri(project.Root(),record->panorama.uri);
                        if(!path)return std::unexpected(path.error());
                        auto identity=Asset::DecodeRadiancePanorama(*path,stop.get(),true);
                        if(!identity || identity->sha256!=record->panorama.revision || identity->width!=int(record->width) || identity->height!=int(record->height))
                            return std::unexpected(Project::Error{ErrorCode::Conflict,*path,identity?"HDR source changed. Reimport this environment.":identity.error().message});
                        LoadingEvent("sky","source-verified",ref.uri);
                        mark("source-verified");
                        if(matches){PreparedEnvironment verified;verified.record=std::move(*record);return verified;}
                        float peak{};
                        if(auto bytes=ReadEnvironmentCache(file,*record,peak,stop.get())){
                            LoadingEvent("sky","cache-verified",ref.uri);
                            mark("products-verified");
                            identity->maximum=peak;
                            PreparedEnvironment result;result.record=std::move(*record);result.cachedProducts=std::move(bytes);
                            result.radiance=std::make_shared<Asset::RadiancePanorama>(std::move(*identity));return result;
                        }
                    }
                }
                LoadingEvent("sky","source-start",ref.uri);
                auto faces=PrepareEnvironmentFaces(project,std::move(*record),stop.get());
                LoadingEvent("sky","source-ready",ref.uri);
                mark("source-prepared");return faces;
            });
            if(Start([task](const Asset::UploadCancellation& stop){
                if(!stop.StopRequested())(*task)();return std::unique_ptr<ThumbnailPreparation::Prepared>{};
            },nullptr,authorTicket,useCache?EnvironmentCacheJobBytes:Asset::RadianceRequestBytes)){
                load.read=task->get_future();LoadingEvent("sky","queued",ref.uri);
            }
            return false;
        }
        if(load.read.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{auto r=load.read.get();if(!r)return fail(r.error().detail,r.error().code);load.prepared=std::make_shared<PreparedEnvironment>(std::move(*r));}
        catch(const std::exception& e){return fail(e.what());}
    }
    if(skyUploadFrame==ImGui::GetFrameCount())return false;
    skyUploadFrame=ImGui::GetFrameCount();
    auto& source=*load.prepared;auto& cube=source.cube;
    if(source.record.IsHdr()){
        if(opening && !source.radiance){
            if(active){
                auto i=active->atlases.find(ref.uri);
                if(i!=active->atlases.end() && i->second.record==source.record){
                    auto reused=doc.ReusePreviewEnvironment(active->doc,ref);
                    if(!reused)return fail(reused.error().detail,reused.error().code);
                    if(*reused){
                        auto& atlas=atlases[ref.uri];atlas.record=source.record;atlas.cache=i->second.cache;
                        if(const auto* trace=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE"))
                            std::ofstream(PathFromUtf8(trace),std::ios::app)<<"environment,resident-generation,"<<ref.uri<<'\n';
                        skyLoad={};return true;
                    }
                }
            }
            load.prepared.reset();load.skipResident=true;return false;
        }
        if(!load.baking){
            if(source.cachedProducts && load.kernelRecipe!=SceneShaderReload::EnvironmentRecipe()){
                load.prepared.reset();return false;
            }
            if(const auto* trace=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE"))
                std::ofstream(PathFromUtf8(trace),std::ios::app)<<"environment,"<<(source.cachedProducts?"verified-cache":"source-bake")<<','<<ref.uri<<'\n';
            auto begin=EnvironmentProcessing::Begin(doc.Resources(),load.prepared,&doc.Project());
            if(!begin)return fail(begin.error().detail,begin.error().code);
            load.baking=std::move(*begin);
        }
        auto observe=[&](const char* stage){
            // GPU waits belong to the operation that submitted the batch.
            if(std::string_view(stage)!="Finishing GPU batch" && load.traceStage!=stage){
                load.traceStage=stage;LoadingEvent("sky",stage,ref.uri);
            }
        };
        // Scene admission and selection need the fence-complete lighting. Cache export can follow first presentation.
        const bool stopAtRenderable=!load.request;
        auto done=LoadingTrace()?load.baking->AdvanceBudgeted(stopAtRenderable,observe):load.baking->AdvanceBudgeted(stopAtRenderable);
        if(!done)return fail(done.error().detail,done.error().code);
        if(!*done)return false;
        if(load.request){
            auto current=ReadEnvironment(doc.Project(),ref.uri);
            if(!current || !load.openingRecord || *current!=*load.openingRecord)return fail("The environment asset changed while the bake was running. Reopen it and try again.");
            if(load.reimport){
                const auto folder=ref.uri.substr(0,ref.uri.rfind('/')+1);
                auto card=ResolveProjectUri(doc.Project().Root(),folder+"Preview-"+source.record.panorama.revision+".bmp");
                if(!card)return fail(card.error().detail);
                if(auto wrote=WritePanoramaCard(*card,*source.radiance);!wrote)return fail(wrote.error().detail);
            }
        }
        auto product=load.baking->Completed();
        auto persist=[&]()->Result<void>{return load.reimport || load.save?WriteEnvironment(doc.Project(),ref.uri,source.record):Result<void>{};};
        if(auto r=doc.RememberSky(ref,{},product,persist);!r)return fail(r.error().detail,r.error().code);
        if(load.reimport || load.save)Invalidate(ref,true);
        std::erase_if(atlases,[&](const auto& entry){return !doc.HasSky({entry.second.record.id,entry.first});});
        atlases[ref.uri].record=source.record;
        auto status=std::make_shared<std::atomic<CacheState>>(product->Restored()?CacheState::Restored:CacheState::Unavailable);
        atlases[ref.uri].cache=status;
        LoadingEvent("sky","registered",ref.uri);
        if(!product->Restored()){
            // One optional export owns the source and transfer allocation. A newer selection has priority.
            if(environmentExport)environmentExport->status->store(CacheState::Unavailable);
            status->store(CacheState::Writing);
            environmentExport.emplace(EnvironmentExport{std::move(load.baking),source.record,source.radiance->maximum,status});
            if(load.request)PumpEnvironmentExport();
        }
        skyLoad={};return true;
    }
    if(!load.upload){auto image=Asset::StagedRgbaUpload::Begin(cube.description);if(!image)return fail(image.error().message);
        load.upload.emplace(std::move(*image));}
    const size_t stride=size_t(cube.description.width)*4,face=stride*cube.description.height;
    if(!face || cube.pixels.size()!=face*6)return fail("Incomplete cubemap pixels.");
    const size_t n=std::min(face-load.offset%face,std::max<size_t>(1,ImageChunk/stride)*stride);
    auto rows=std::span<const std::byte>(cube.pixels).subspan(load.offset,n);
    if(auto r=load.upload->Append(rows);!r)return fail(r.error().message);
    load.offset+=n;if(load.offset<cube.pixels.size())return false;
    auto image=load.upload->Finish();if(!image)return fail(image.error().message);
    ThumbnailDisk::Entry strip;strip.w=6*FacePreviewSize;strip.h=FacePreviewSize;strip.pixels=std::move(source.strip);
    auto frame=FrameBuffer::Create(Storage(strip.w,strip.h));
    if(!frame || !RestoreThumbnail(*frame,strip))return fail("Could not prepare the source-face strip.");
    if(auto r=doc.RememberSky(ref,std::move(*image));!r)return fail(r.error().detail,r.error().code);
    std::erase_if(atlases,[&](const auto& entry){return !doc.HasSky({entry.second.record.id,entry.first});});
    auto& atlas=atlases[ref.uri];atlas.record=source.record;atlas.buffer.emplace(std::move(*frame));
    auto view=atlas.buffer->ColorView();if(!view){doc.ForgetSky(ref);atlases.erase(ref.uri);return fail("Could not display the source faces.");}
    atlas.image.emplace(Asset::TextureView(std::move(*view)),"Cubemap faces");
    std::vector<std::byte>().swap(cube.pixels);skyLoad={};return true;
}
void ThumbnailService::State::PumpEnvironmentExport()
{
    if(!environmentExport || !Poll(environmentWrite))return;
    auto& job=*environmentExport;
    auto done=job.processing->AdvanceBudgeted();
    if(done && !*done)return;
    auto bytes=done?job.processing->CachePayload():nullptr;
    if(bytes){
        const auto reservation=bytes->size();
        const auto file=EnvironmentCachePath(cacheDirectory,job.record,SceneShaderReload::EnvironmentRecipe());
        if(!Start([bytes=std::move(bytes),file,record=job.record,peak=job.peak,status=job.status](const Asset::UploadCancellation& stop){
            status->store(WriteEnvironmentCache(file,record,peak,*bytes,&stop)?CacheState::Stored:CacheState::Unavailable);
            return std::unique_ptr<ThumbnailPreparation::Prepared>{};
        },nullptr,environmentWrite,reservation))return;
    }else job.status->store(CacheState::Unavailable);
    environmentExport.reset();
}
Result<bool> ThumbnailService::PrepareSky(const SceneAssetRef& ref,std::shared_ptr<PreparedEnvironment> source)
{return state->LoadSky(ref,std::move(source));}
Result<bool> ThumbnailService::PrepareSceneSky(InstalledVisual visual)
{
    std::string status;
    auto& s=*state;
    s.preparingEnvironment=false;
    if(s.PrepareInstalledSky(visual,status))return true;
    if(s.preparingEnvironment)return false;
    return std::unexpected(Project::Error{ErrorCode::InvalidDocument,{},std::move(status)});
}
void ThumbnailService::PrioritizeEnvironment(const SceneAssetRef& ref)
{
    auto& s=*state;
    if(s.skyLoad.ref.id && s.skyLoad.ref!=ref && !s.skyLoad.request)SupersedeSceneSky(s.skyLoad.ref);
    if(!ref.id || s.doc.HasSky(ref))return;
    if(s.sceneRead && !s.cancelledRead && s.queue->Cancel(*s.sceneRead))s.cancelledRead=true;
    if(s.ticket && s.active && !s.active->needResource && !s.active->priority){
        if(s.queue->Cancel(*s.ticket))s.obsolete=true;
    }
}
void ThumbnailService::SupersedeSceneSky(const SceneAssetRef& ref)
{
    auto& s=*state;
    if(!ref.id)return;
    s.skyErrors.erase(ref.uri);
    // Authored bake/reimport jobs have their own lifetime and publication guards.
    if(s.skyLoad.ref==ref && !s.skyLoad.request){
        if(s.skyLoad.cancel)s.skyLoad.cancel->store(true);
        s.skyLoad={};
    }
}
Result<bool> ThumbnailService::PrepareOpeningSky(const SceneAssetRef& ref,const ThumbnailService* active)
{return state->LoadSky(ref,{},true,active?active->state.get():nullptr);}
const EnvironmentRecord* ThumbnailService::SkyDetails(const SceneAssetRef& ref) const
{
    const auto i=state->atlases.find(ref.uri);return i!=state->atlases.end() && i->second.record.id==ref.id?&i->second.record:nullptr;
}
void ThumbnailService::RequestEnvironmentBake(const SceneAssetRef& ref,EnvironmentRecord record,bool reimport,bool save)
{
    auto& s=*state;
    if(s.skyLoad.cancel)s.skyLoad.cancel->store(true);
    s.skyLoad={};s.skyErrors.erase(ref.uri);
    auto current=ReadEnvironment(s.doc.Project(),ref.uri);
    if(!current || current->id!=ref.id){s.skyErrors[ref.uri]={ErrorCode::InvalidDocument,{},"The environment asset is unavailable."};return;}
    s.skyLoad.openingRecord=std::move(*current);
    if(reimport)record.panorama.revision.clear();
    s.skyLoad.ref=ref;s.skyLoad.request=std::move(record);s.skyLoad.reimport=reimport;s.skyLoad.save=save;
}
void ThumbnailService::CancelEnvironmentBake(const SceneAssetRef& ref,bool closing)
{
    auto& s=*state;
    if(s.skyLoad.ref==ref){
        if(s.skyLoad.cancel)s.skyLoad.cancel->store(true);
        s.skyLoad={};
        if(closing)s.skyErrors.erase(ref.uri);
        else s.skyErrors[ref.uri]={ErrorCode::InvalidDocument,{},"Environment preparation cancelled."};
    }
}
bool ThumbnailService::EnvironmentPending(const SceneAssetRef& ref) const
{
    return ref.id && state->skyLoad.ref==ref;
}
float ThumbnailService::EnvironmentProgress(const SceneAssetRef& ref,std::string& detail) const
{
    const auto& s=*state;
    if(s.skyLoad.ref==ref){
        if(s.skyLoad.baking){detail=s.skyLoad.baking->Stage();return s.skyLoad.baking->Progress();}
        detail="Preparing source";return 0;
    }
    if(auto e=s.skyErrors.find(ref.uri);e!=s.skyErrors.end()){detail=e->second.detail;return -1;}
    detail="Ready";return 1;
}
const char* ThumbnailService::OriginalPanoramaStatus() const{
    const auto& source=state->originalInspection;
    if(!source.error.empty())return source.error.c_str();
    if(!source.revision.empty() && !source.ready)return "Loading original…";
    return "";
}
const char* ThumbnailService::EnvironmentCacheStatus(const SceneAssetRef& ref) const{
    const auto i=state->atlases.find(ref.uri);
    if(i==state->atlases.end() || !i->second.cache)return "Pending";
    if(auto live=state->doc.EnvironmentProducts(ref);live && live->LightingRevision())return "Resident after shader reload";
    switch(i->second.cache->load()){
        case State::CacheState::MemoryOnly:return "Resident in memory";
        case State::CacheState::Writing:return "Writing";
        case State::CacheState::Stored:return "Saved";
        case State::CacheState::Restored:return "Verified and restored";
        default:return "Unavailable · check disk space or retry Bake";
    }
}
Result<void> ThumbnailService::DrawEnvironmentProduct(const SceneAssetRef& ref,EnvironmentPreview mode,unsigned mip,float ev,ImVec2 a,ImVec2 b,
    const EnvironmentFraming* framing,bool original)
{
    auto& s=*state;auto generation=s.doc.EnvironmentProducts(ref);
    if(!generation)return {};
    const bool strip=mode==EnvironmentPreview::FaceStrip;
    auto& full=s.originalInspection;
    const auto* record=SkyDetails(ref);
    if(!strip){
        const bool need=record && mode==EnvironmentPreview::Panorama && original;
        if(!full.revision.empty() && (!need || full.revision!=record->panorama.revision))s.ReleaseOriginal();
        if(need && !full.ready && full.error.empty()){
            if(full.revision.empty() && s.Poll(s.authorTicket)){
                auto path=ResolveProjectUri(s.doc.Project().Root(),record->panorama.uri);
                if(!path)return std::unexpected(path.error());
                auto cancel=std::make_shared<std::atomic_bool>(false);
                using Task=std::packaged_task<std::expected<Asset::RadiancePanorama,Asset::TextureError>()>;
                auto task=std::make_shared<Task>([path=*path,cancel]{return Asset::DecodeRadiancePanorama(path,cancel.get());});
                if(s.Start([task](const Asset::UploadCancellation& stop){
                    if(!stop.StopRequested())(*task)();return std::unique_ptr<ThumbnailPreparation::Prepared>{};
                },nullptr,s.authorTicket,Asset::RadianceRequestBytes)){
                    full.revision=record->panorama.revision;full.cancel=std::move(cancel);full.read=task->get_future();
                }
            }
            if(full.read.valid() && full.read.wait_for(std::chrono::seconds(0))==std::future_status::ready){
                try{auto decoded=full.read.get();
                    if(!decoded)full.error=decoded.error().message;
                    else if(decoded->sha256!=full.revision)full.error="Source changed. Reimport this environment.";
                    else{full.pixels=std::move(*decoded);full.gpu=std::make_unique<EnvironmentOriginalPanorama>();}
                }catch(const std::exception& e){full.error=e.what();}
            }
            if(full.pixels){
                auto advanced=full.gpu->Advance(*full.pixels);
                if(!advanced){full.error=advanced.error().detail;full.gpu.reset();full.pixels.reset();}
                else if(*advanced){full.ready=true;full.pixels.reset();}
            }
        }
    }
    auto& p=strip?s.environmentFaces:s.environmentInspector;
    const auto scale=ImGui::GetIO().DisplayFramebufferScale;
    const unsigned width=strip?768u:std::clamp((unsigned(std::ceil(std::max(1.f,b.x-a.x)*scale.x))+127u)/128u*128u,256u,2048u);
    const unsigned height=strip?128u:mode==EnvironmentPreview::Brdf?width:mode==EnvironmentPreview::Cubemap?width*2/3:width/2;
    if(!p.target || p.target->Description().Width!=width || p.target->Description().Height!=height){
        auto target=FrameBuffer::Create(Storage(width,height));
        if(!target)return std::unexpected(Project::Error{ErrorCode::Limit,{},target.error().message});
        // ColorView resolves through its FrameBuffer owner for the lifetime of the borrow.
        p.target.emplace(std::move(*target));p.image.reset();p.generation.reset();
        auto view=p.target->ColorView();
        if(!view)return std::unexpected(Project::Error{ErrorCode::Limit,{},"Could not display the environment preview."});
        p.image.emplace(Asset::TextureView(std::move(*view)),"Environment preview");
    }
    const auto frame=framing?*framing:EnvironmentFraming{};
    const bool raw=original && full.ready && !strip;
    if(p.generation.lock()!=generation || p.lightingRevision!=generation->LightingRevision() ||
       p.mode!=mode || p.mip!=mip || p.exposure!=ev || p.framing!=frame || p.raw!=raw){
        auto rendered=generation->Preview(*p.target,mode,mip,ev,p.panorama,frame,raw?full.gpu.get():nullptr);if(!rendered)return rendered;
        if(p.generation.lock()!=generation)LoadingEvent("environment-editor",strip?"faces-drawn":"preview-drawn",ref.uri);
        p.generation=generation;p.lightingRevision=generation->LightingRevision();
        p.mode=mode;p.mip=mip;p.exposure=ev;p.framing=frame;p.raw=raw;
    }
    UI::DrawImage(&*p.image,a,b,{0,1},{1,0},{1,1,1,1});return {};
}
void ThumbnailService::DrawSkyFace(const SceneAssetRef& ref,int face,ImVec2 a,ImVec2 b) const
{
    auto i=state->atlases.find(ref.uri);if(i==state->atlases.end() || !i->second.image || face<0 || face>=6)return;
    const float inset=.5f/FacePreviewSize;
    UI::DrawImage(&*i->second.image,a,b,{(face+inset)/6,inset},{(face+1-inset)/6,1-inset},{1,1,1,1});
}
void ThumbnailService::ReleaseSky(const SceneAssetRef& ref,bool unpublished)
{
    auto& s=*state;s.releaseSkyView=true;
    if(unpublished && ref.id && std::ranges::find(s.retiredSkies,ref)==s.retiredSkies.end())s.retiredSkies.push_back(ref);
}
void ThumbnailService::FlushReleasedSkies()
{
    // ImGui draw commands from the preceding UI frame have consumed these texture names.
    auto& s=*state;if(std::exchange(s.releaseSkyView,false)){s.skyReview={};s.environmentInspector={};s.environmentFaces={};s.ReleaseOriginal();}
    for(const auto& ref:s.retiredSkies){
    if(s.activeProjectSky==ref){if(s.studioSky)(void)s.studio.DestroyEntity(s.studioSky);
        s.studioSky={};s.activeSky.reset();s.activeProjectSky={};s.studioSkyLease.reset();}
    if(s.skyLoad.ref==ref){if(s.skyLoad.cancel)s.skyLoad.cancel->store(true);s.skyLoad={};}
    s.doc.ForgetSky(ref);if(!s.doc.HasSky(ref))s.atlases.erase(ref.uri);s.skyErrors.erase(ref.uri);
    }
    s.retiredSkies.clear();
}
void ThumbnailService::RenderSky(const AssetItem& item,const MaterialStudioView& view,MousePickFrameBuffer& pick,PointShadowFrameBuffer& point,CascadeShadowFrameBuffer& sun)
{
    auto& s=*state;auto& p=s.skyReview;
    if(p.rendered && p.ref==item.ref && p.camera==view){p.RefreshPost(s.doc.ViewSettings().bloom[0],p.status);return;}
    Card result;s.Render(item,result,s.doc.Resources(),s.surfaces,s.models,pick,point,sun,&view);
    p.status=std::move(result.error);p.rendered=!s.preparingEnvironment;p.ref=item.ref;p.camera=view;
    if(p.rendered && p.status.empty())++s.skyFrames;
}
void ThumbnailService::DrawSky(const SceneAssetRef& ref,ImVec2 a,ImVec2 b) const
{
    if(auto& image=state->skyReview.image;image && state->skyReview.ref==ref && state->skyReview.rendered && !state->releaseSkyView && state->skyReview.status.empty())UI::DrawImage(&*image,a,b,{0,1},{1,0},{1,1,1,1});
}
std::string_view ThumbnailService::SkyStatus(const SceneAssetRef& ref) const
{return state->skyReview.ref==ref?std::string_view(state->skyReview.status):std::string_view{};}
size_t ThumbnailService::SkyFrames() const{return state->skyFrames;}

