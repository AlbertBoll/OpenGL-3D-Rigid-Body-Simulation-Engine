Result<bool> ThumbnailService::State::LoadSky(const SceneAssetRef& ref,std::shared_ptr<PreparedEnvironment> prepared)
{
    if(doc.HasSky(ref))return true;
    auto fail=[&](std::string message)->Result<bool>{
        if(skyErrors.size()>=16)skyErrors.erase(skyErrors.begin());
        skyErrors[ref.uri]=message; skyLoad={};
        return std::unexpected(Project::Error{ErrorCode::InvalidDocument,{},std::move(message)});
    };
    if(auto i=skyErrors.find(ref.uri);i!=skyErrors.end())return std::unexpected(Project::Error{ErrorCode::InvalidDocument,{},i->second});
    if(skyLoad.ref.id && skyLoad.ref!=ref){auto previous=skyLoad.ref;(void)LoadSky(previous);return false;}
    auto& load=skyLoad;load.ref=ref;
    if(prepared && !load.prepared)load.prepared=std::move(prepared);
    if(!load.prepared){
        if(!load.read.valid()){
            if(!Poll(authorTicket))return false;
            using Task=std::packaged_task<Result<PreparedEnvironment>()>;
            auto task=std::make_shared<Task>([project=doc.Project(),ref]{return PrepareEnvironment(project,ref);});
            if(Start([task](const Asset::UploadCancellation& stop){
                if(!stop.StopRequested())(*task)();return std::unique_ptr<ThumbnailPreparation::Prepared>{};
            },nullptr,authorTicket,DefaultModelRequestBytes))load.read=task->get_future();
            return false;
        }
        if(load.read.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{auto r=load.read.get();if(!r)return fail(r.error().detail);load.prepared=std::make_shared<PreparedEnvironment>(std::move(*r));}
        catch(const std::exception& e){return fail(e.what());}
    }
    if(skyUploadFrame==ImGui::GetFrameCount())return false;
    skyUploadFrame=ImGui::GetFrameCount();
    auto& source=*load.prepared;auto& cube=source.cube;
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
    if(auto r=doc.RememberSky(ref,std::move(*image));!r)return fail(r.error().detail);
    std::erase_if(atlases,[&](const auto& entry){return !doc.HasSky({entry.second.record.id,entry.first});});
    auto& atlas=atlases[ref.uri];atlas.record=source.record;atlas.buffer.emplace(std::move(*frame));
    auto view=atlas.buffer->ColorView();if(!view){doc.ForgetSky(ref);atlases.erase(ref.uri);return fail("Could not display the source faces.");}
    atlas.image.emplace(Asset::TextureView(std::move(*view)),"Cubemap faces");
    std::vector<std::byte>().swap(cube.pixels);skyLoad={};return true;
}
Result<bool> ThumbnailService::PrepareSky(const SceneAssetRef& ref,std::shared_ptr<PreparedEnvironment> source)
{return state->LoadSky(ref,std::move(source));}
const EnvironmentRecord* ThumbnailService::SkyDetails(const SceneAssetRef& ref) const
{
    const auto i=state->atlases.find(ref.uri);return i!=state->atlases.end() && i->second.record.id==ref.id?&i->second.record:nullptr;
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
    auto& s=*state;if(std::exchange(s.releaseSkyView,false))s.skyReview={};
    for(const auto& ref:s.retiredSkies){
    if(s.activeProjectSky==ref){if(s.studioSky)(void)s.studio.DestroyEntity(s.studioSky);
        s.studioSky={};s.activeSky.reset();s.activeProjectSky={};s.studioSkyLease.reset();}
    if(s.skyLoad.ref==ref)s.skyLoad={};
    s.doc.ForgetSky(ref);s.atlases.erase(ref.uri);s.skyErrors.erase(ref.uri);
    }
    s.retiredSkies.clear();
}
void ThumbnailService::RenderSky(const AssetItem& item,const MaterialStudioView& view,MousePickFrameBuffer& pick,PointShadowFrameBuffer& point,CascadeShadowFrameBuffer& sun)
{
    auto& s=*state;auto& p=s.skyReview;if(p.rendered && p.ref==item.ref && p.camera==view)return;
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

