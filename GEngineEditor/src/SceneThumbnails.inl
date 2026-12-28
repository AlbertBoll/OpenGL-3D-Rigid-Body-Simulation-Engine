// Included in ThumbnailService.cpp. A scene card owns pixels only. Explicit
// opening is the sole path to scene admission, lighting and geometry uploads.
namespace
{
    using namespace ThumbnailDisk;
    constexpr size_t MaxSceneImages=8;
    constexpr size_t SceneJobBytes=SceneMetadataBytes+MaxBytes;
    constexpr size_t SceneBudget=8u<<20;
    static_assert((MaxSceneImages+2)*MaxBytes+2u*1024*1024<SceneBudget);

    bool CanGrowSceneCards(size_t bytes)
    {
        // Include replacements, PBOs and other users of this allocation class.
        const auto used=GpuMemoryCharge::Usage().byKind[size_t(GpuMemoryKind::Thumbnail)];
        return used+bytes<=SceneBudget && GpuMemoryCharge::Forecast(StaticLighting::Legacy+1).available>=bytes;
    }

    void TraceSceneCard(const char* event,const std::string& uri)
    {
        if(!LoadingTrace())return;
        const auto usage=GpuMemoryCharge::Usage();
        LoadingEvent("scene-card",std::format("{},{},{},{},{}",event,usage.byKind[size_t(GpuMemoryKind::Thumbnail)],
            usage.byKind[size_t(GpuMemoryKind::Texture)],usage.byKind[size_t(GpuMemoryKind::Mesh)],
            usage.byKind[size_t(GpuMemoryKind::Shadow)]).c_str(),uri);
    }

    // Tags 0 and 1 retain the original preview record. For shifted
    // perspective slot 8 can store shift instead of height.
    constexpr double ShiftedPerspective=2.;
    std::array<double,12> EncodePreview(const CameraSnapshotDesc& v)
    {
        const bool shifted=v.projection==Component::CameraProjection::Perspective && v.shiftY!=0.;
        return {v.position.x,v.position.y,v.position.z,v.orientation.w,v.orientation.x,v.orientation.y,v.orientation.z,
                shifted ? ShiftedPerspective : double(v.projection==Component::CameraProjection::Orthographic),
                shifted ? v.shiftY : v.orthographicHeight,
                v.verticalFovRadians,v.nearPlane,v.farPlane};
    }

    std::optional<CameraSnapshotDesc> DecodePreview(const std::array<double,12>& a)
    {
        if(a[11]==0 || (a[7]!=0 && a[7]!=1 && a[7]!=ShiftedPerspective))return {};
        CameraSnapshotDesc v;
        v.position={a[0],a[1],a[2]};v.orientation={a[3],a[4],a[5],a[6]};
        if(a[7]==1.)v.projection=Component::CameraProjection::Orthographic;
        if(a[7]==ShiftedPerspective)v.shiftY=a[8];else v.orthographicHeight=a[8];
        v.verticalFovRadians=a[9];v.nearPlane=a[10];v.farPlane=a[11];
        if(!CameraSnapshot::Create(v))return {};
        return v;
    }

    bool MatchesPreview(const CameraSnapshotDesc& a,const CameraSnapshotDesc& b)
    {
        return a.projection==b.projection &&
            (a.projection==Component::CameraProjection::Orthographic ? a.orthographicHeight==b.orthographicHeight :
             a.shiftY==b.shiftY && a.verticalFovRadians==b.verticalFovRadians) && a.nearPlane==b.nearPlane && a.farPlane==b.farPlane &&
            glm::distance(a.position,b.position)<1e-4 && std::abs(glm::dot(a.orientation,b.orientation))>1.-1e-7;
    }

    // Use the resolved HDR color before selection, debug ink and ImGui. Fit
    // non-16:9 views without stretching, and compose only the small private copy.
    void ReduceScene(const RenderTarget& source,const FrameBuffer& destination,const CameraSnapshotDesc& camera)
    {
        GLint read{},draw{};
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
        const bool scissor=glIsEnabled(GL_SCISSOR_TEST);
        if(scissor)glDisable(GL_SCISSOR_TEST);
        source.Bind(FramebufferBinding::Read,RenderTargetSurface::Resolved);
        destination.Bind(FramebufferBinding::Draw);
        auto frame=camera.viewport.framingPixelSize;
        if(!frame.x || !frame.y)frame=camera.viewport.pixelSize;
        const auto scale=std::min(double(SceneWidth)/frame.x,double(SceneHeight)/frame.y);
        const int w=std::max(1,int(std::round(frame.x*scale))),h=std::max(1,int(std::round(frame.y*scale)));
        const int x=(SceneWidth-w)/2,y=(SceneHeight-h)/2;
        constexpr GLfloat black[]{0,0,0,1};
        glClearBufferfv(GL_COLOR,0,black);
        glBlitFramebuffer(0,0,source.GetWidth(),source.GetHeight(),x,y,x+w,y+h,GL_COLOR_BUFFER_BIT,GL_LINEAR);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,read);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);
        if(scissor)glEnable(GL_SCISSOR_TEST);
    }
}

bool ThumbnailService::State::Dependencies(ThumbnailDisk::Entry& e) const
{
    if(!e.Include(doc.Project().startupScene))return false;
    for(const auto& [uri,m]:doc.ModelAssets().models){
        if(!e.Include(uri,m.record.id))return false;
        const auto base=uri.substr(0,uri.rfind('/')+1)+"Source/";
        for(const auto& source:m.record.model.sources)if(!e.Include(base+source.relativePath))return false;
    }
    for(const auto& [uri,m]:doc.MaterialAssets().materials)
        if(m.record.id && !e.Include(uri,m.record.id))return false;
    for(const auto& [uri,t]:doc.MaterialAssets().textures)
        if(!e.Include(uri,t.record.id) || !e.Include(t.record.source,0,t.digest))return false;
    const auto sky=[&](const SceneAssetRef& ref){
        auto found=atlases.find(ref.uri);
        if(found==atlases.end() || found->second.record.id!=ref.id || !e.Include(ref.uri,ref.id))return false;
        const auto& record=found->second.record;
        if(record.IsHdr())return e.Include(record.panorama.uri);
        for(const auto& face:record.faces)if(!e.Include(face.uri))return false;
        return true;
    };
    for(const auto& entity:doc.Entities()){
        if(entity.environment && !sky(*entity.environment))return false;
        if(entity.visual)if(const auto* dir=InstalledSkyDirectory(*entity.visual))
            for(const auto* face:{"posx.png","negx.png","posy.png","negy.png","posz.png","negz.png"})
                if(!e.Include(std::string("runtime://Images/")+dir+face))return false;
    }
    const auto& view=doc.ViewSettings();
    if(view.iblEnabled && view.localProbe && view.localProbe->Active() && !sky(view.localProbe->environment))return false;
    return (!view.directionalLightmap || e.Include(view.directionalLightmap->uri)) &&
           (view.lightingQuality==LightingQuality::Standard || e.Include(view.LightingUri())) &&
           (!view.reflectionVisibility || (e.Include(view.reflectionVisibility->uri) &&
               (view.reflectionVisibility->radianceSha256.empty() || e.Include(view.reflectionVisibility->RadianceUri())))) &&
           (!view.UsesIrradianceField() || e.Include(view.irradianceField->uri));
}

void ThumbnailService::RecheckScenes()
{
    auto& s=*state;
    ++s.revision;s.checkedActive=false;
    for(auto& [uri,card]:s.cards)if(card.scene)card.recheck=true;
}

bool ThumbnailService::SceneStale(const std::string& uri) const
{
    auto i=state->cards.find(uri);
    return i!=state->cards.end() && i->second.image && (i->second.stale ||
        (uri==state->doc.Project().startupScene && state->doc.Dirty()));
}

void ThumbnailService::RefreshScene(const std::string& uri,bool saveCamera)
{
    auto& s=*state;
    if(auto i=s.cards.find(uri);i!=s.cards.end())i->second.stale=true;
    ++s.revision;
    if(uri!=s.doc.Project().startupScene){
        s.refreshOnOpen=uri;
        return;
    }
    s.captureDue=true;s.saveCamera=saveCamera;
    s.recall=s.previewCamera && !saveCamera;
}

const CameraSnapshotDesc* ThumbnailService::PreviewCamera() const
{
    return state->previewCamera?&*state->previewCamera:nullptr;
}

bool ThumbnailService::RecallRequested(){return std::exchange(state->recall,false);}
bool ThumbnailService::NeedsCapture() const
{
    const auto& s=*state;
    return !s.doc.Untitled() && s.captureDue && s.checkedActive && !s.capture && !s.recall && !s.authorTicket &&
        !s.skyLoad.ref.id && s.invalidated.empty() && !s.doc.Dirty();
}

void ThumbnailService::State::CaptureFailed(const char* reason)
{
    const auto& uri=doc.Project().startupScene;
    capture.reset();captureDue=saveCamera=false;
    if(auto i=cards.find(uri);i!=cards.end()){
        i->second.error=reason;i->second.stale=true;
    }
    LoadingEvent("scene-card-error",reason,uri);
}

void ThumbnailService::CaptureScene(const RenderTarget& source,const CameraSnapshotDesc& view)
{
    auto& s=*state;
    if(!NeedsCapture() || (s.previewCamera && !s.saveCamera && !MatchesPreview(view,*s.previewCamera)))return;
    if(!source.IsLinearHdr() || source.Buffer(RenderTargetSurface::Resolved).Description().Samples!=1 ||
       source.InspectionMode()!=HdrInspection::Off || s.doc.WorkingPosesDiffer())return;
    const auto& uri=s.doc.Project().startupScene;
    // 512x288 HDR plus the smaller bloom pyramid, new RGBA card and readback.
    if(!CanGrowSceneCards((2u<<20)+2*MaxBytes))return s.CaptureFailed("Low GPU headroom. Retry Refresh thumbnail.");
    const auto start=LoadingTrace()?SDL_GetPerformanceCounter():0;
    Entry entry;entry.w=SceneWidth;entry.h=SceneHeight;
    entry.recipe=ThumbnailPreparation::SceneRecipe(s.device);
    if(!s.Dependencies(entry))return s.CaptureFailed("Preview dependencies are unavailable or exceed the metadata budget.");
    for(auto& [path,input]:entry.pendingFiles){
        const auto edit=s.publishedInputs.find(path);
        input.admitted=edit==s.publishedInputs.end()?s.opened:edit->second;
    }
    if(s.saveCamera || s.previewCamera)entry.camera=EncodePreview(view);
    auto spec=Storage(SceneWidth,SceneHeight);spec.Colors[0]=FramebufferFormat::RGBA16F;
    auto target=RenderTarget::Create(RenderTargetDesc{spec,RenderTargetUsage::Attachment|RenderTargetUsage::Sampled,
        TargetSizeSource::Fixed,source.Description().bloom});
    auto image=FrameBuffer::Create(Storage(SceneWidth,SceneHeight));
    if(!target || !image || !target->SetAuthoredDisplay(source.ExposureEV(),source.DisplayToneMapping()))
        return s.CaptureFailed("Could not allocate the preview.");
    ReduceScene(source,target->Buffer(),view);
    if(!target->ResolveForDisplay(*image))return s.CaptureFailed("Could not resolve the preview.");
    s.capture=std::make_unique<State::Capture>();
    s.capture->linear.emplace(std::move(*target));s.capture->image.emplace(std::move(*image));
    s.capture->transfer.Arm(std::move(entry),uri,s.revision);
    s.captureDue=false;
    if(start)LoadingEvent("scene-capture-us",std::to_string((SDL_GetPerformanceCounter()-start)*1000000/SDL_GetPerformanceFrequency()).c_str(),uri);
    TraceSceneCard("captured",uri);
}

void ThumbnailService::State::PumpCapture()
{
    auto& x=*capture;
    auto& transfer=x.transfer;
    if(!x.ready){
        if(!transfer.fence)return CaptureFailed("Preview transfer unavailable.");
        const auto status=transfer.PollFence();
        if(status==GL_TIMEOUT_EXPIRED)return;
        if(status==GL_WAIT_FAILED)return CaptureFailed("Preview fence failed.");
        if(transfer.revision!=revision){capture.reset();captureDue=true;return;}
        if(!transfer.reading){
            if(!CanGrowSceneCards(MaxBytes))return CaptureFailed("No room for preview readback.");
            transfer.Read(*x.image,false);
            TraceSceneCard("readback",transfer.uri);
            x.linear.reset();
            return;
        }
        if(!transfer.Copy())return CaptureFailed("Preview readback failed.");
        x.ready=std::make_shared<Entry>(std::move(transfer.entry));
    }
    if(transfer.revision!=revision){capture.reset();captureDue=true;return;}
    // Retain the single payload if Submit encounters temporary queue pressure.
    if(Start([project=doc.Project(),directory=cacheDirectory,driver=device,proof=sceneSignatures,
              pixels=x.ready](const Asset::UploadCancellation& stop){
        auto result=std::make_unique<ThumbnailPreparation::Prepared>();
        auto& e=*pixels;
        e.key=ThumbnailPreparation::SceneKey(project,project.startupScene);
        auto lease=proof->Begin(directory);
        e.files.reserve(e.pendingFiles.size());
        while(!e.pendingFiles.empty()){
            if(stop.StopRequested())return result;
            auto node=e.pendingFiles.extract(e.pendingFiles.begin());
            const auto path=DependencyPath(project,node.key());
            const auto& input=node.mapped();
            // A verified production digest can also identify a newly admitted
            // source. Otherwise reject writes newer than this input's admission.
            auto hash=path?proof->Get(*path,stop,input.digest?std::nullopt:std::optional(input.admitted)):std::nullopt;
            if(!hash || (input.digest && hash->sha256!=*input.digest)){
                LoadingEvent("scene-card-error","signature",node.key());return result;
            }
            e.files.push_back({std::move(node.key()),*hash});
        }
        proof->Flush();
        result->cached=Save(directory/"Scenes",e,&stop);
        if(result->cached)LoadingEvent("scene-card-saved",std::to_string(e.files.size()).c_str(),project.startupScene);
        return result;
    },&sceneReply,sceneRead,SceneJobBytes)){
        readingRevision=revision;readingScene=doc.Project().startupScene;sceneWriting=true;cancelledRead=false;
    }
}


bool ThumbnailService::State::SceneRoom(const std::string& uri,bool priority)
{
    const auto it=cards.find(uri);
    if(it!=cards.end() && it->second.image)return true;
    auto oldest=cards.end();
    size_t count{};
    for(auto i=cards.begin();i!=cards.end();++i){
        if(!i->second.scene || !i->second.image)continue;
        ++count;
        if(i->first==doc.Project().startupScene)continue;
        if(oldest==cards.end() || i->second.lastFrame<oldest->second.lastFrame)oldest=i;
    }
    if(count<MaxSceneImages)return true;
    if(oldest==cards.end() || (!priority && oldest->second.lastFrame>=ImGui::GetFrameCount()-1))return false;
    cards.erase(oldest);
    return true;
}

void ThumbnailService::State::ReadVisibleScenes(bool defer)
{
    // Remove *all* scene demand before the studio scheduler selects a job.
    // A miss must never fall through to model import or SceneOpening.
    struct Filter {
        std::vector<Job>& list;
        ~Filter(){std::erase_if(list,[](const Job& j){return j.item.kind==AssetKind::Scene;});}
    } filter{visible};
    if(retiringCard){
        if(glClientWaitSync(retiringCard->fence,0,0)==GL_TIMEOUT_EXPIRED)return;
        // If polling fails, normal GL deletion remains the safe fallback.
        retiringCard.reset();
    }
    const auto& current=doc.Project().startupScene;
    const int frame=ImGui::GetFrameCount();
    if(sceneRead){
        const auto wanted=std::ranges::find_if(visible,[&](const Job& j){return j.item.ref.uri==readingScene;});
        if(!cancelledRead && (readingRevision!=revision ||
           (readingScene!=current && readingScene!=refreshOnOpen && wanted==visible.end()))){
            (void)queue->Cancel(*sceneRead);cancelledRead=true;
        }
        if((defer && !cancelledRead) || !Poll(sceneRead))return;
        auto result=std::move(sceneReply);
        const auto uri=std::exchange(readingScene,{});
        const bool writing=std::exchange(sceneWriting,false);
        if(cancelledRead){
            if(writing){capture.reset();captureDue=true;}
            return;
        }
        const bool hit=result && result->cached;
        if(writing){
            if(!hit)return CaptureFailed("Could not verify or save this preview. Check the project and retry.");
            auto& saved=*capture->ready;
            previewCamera=DecodePreview(saved.camera);saveCamera=false;
            Card card;card.scene=true;card.lastFrame=frame;card.revision=revision;
            card.size={saved.w,saved.h};card.dependencies=std::move(saved.ids);
            card.pixels=std::move(capture->image);
            SceneRoom(uri,true);
            if(auto old=cards.find(uri);old!=cards.end() && old->second.scene && old->second.pixels){
                if(auto fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0)){
                    // Release the CPU view before moving its attachment.
                    old->second.image.reset();
                    retiringCard.emplace(std::move(*old->second.pixels),fence);
                }
            }
            PublishCard(uri,std::move(card));
            capture.reset();++renders;
            TraceSceneCard("committed",uri);
            return;
        }
        if(uri==refreshOnOpen)refreshOnOpen.clear();
        if(uri==current){
            checkedActive=true;
            previewCamera=hit?DecodePreview(result->entry.camera):std::nullopt;
            captureDue|=!hit || result->entry.stale;
        }
        auto old=cards.find(uri);
        if(old!=cards.end()){
            old->second.recheck=false;
            if(result && !result->error.empty()){
                old->second.error=result->error;
                return;
            }
        }
        if(!hit){
            if(old!=cards.end() && old->second.image)old->second.stale=true;
            else{
                Card card;card.lastFrame=frame;card.scene=true;
                card.error=uri==current?"Waiting for a saved Edit view.":"Open this scene to capture its preview.";
                PublishCard(uri,std::move(card));
            }
            TraceSceneCard("placeholder",uri);
            return;
        }
        auto& e=result->entry;
        if(old!=cards.end() && old->second.image && e.stale){old->second.stale=true;return;}
        if(!SceneRoom(uri,uri==current || (wanted!=visible.end() && wanted->priority)) || !CanGrowSceneCards(MaxBytes)){
            if(old==cards.end()){
                Card card;card.lastFrame=frame;card.scene=true;card.deferred=true;card.error="Preview deferred by the thumbnail budget.";
                PublishCard(uri,std::move(card));
            }
            return;
        }
        Card card;card.lastFrame=frame;card.scene=true;card.stale=e.stale;card.revision=revision;
        card.size={e.w,e.h};card.dependencies=std::move(e.ids);
        auto buffer=FrameBuffer::Create(Storage(e.w,e.h));
        if(buffer && RestoreThumbnail(*buffer,e))card.pixels.emplace(std::move(*buffer));
        else if(old!=cards.end() && old->second.image){old->second.stale=true;return;}
        else card.error="Could not display the cached preview.";
        PublishCard(uri,std::move(card));
        TraceSceneCard(e.stale?"stale":"restored",uri);
        return;
    }
    if(defer || authorTicket)return;
    if(capture)return PumpCapture();
    std::string uri;
    if(!current.empty() && !checkedActive)uri=current;
    else if(!refreshOnOpen.empty())uri=refreshOnOpen;
    else for(const auto& j:visible){
        if(j.item.kind!=AssetKind::Scene)continue;
        auto it=cards.find(j.item.ref.uri);
        if(it!=cards.end() && !it->second.recheck)continue;
        if(uri.empty() || j.priority)uri=j.item.ref.uri;
        if(j.priority)break;
    }
    if(uri.empty())return;
    if(!sceneSignatures)sceneSignatures=std::make_shared<SceneSignatures>();
    const bool refresh=uri==refreshOnOpen;
    if(Start([project=doc.Project(),uri,directory=cacheDirectory,driver=device,proof=sceneSignatures,refresh]
        (const Asset::UploadCancellation& stop){
        auto result=std::make_unique<ThumbnailPreparation::Prepared>();
        auto& e=result->entry;
        e.key=ThumbnailPreparation::SceneKey(project,uri);
        // A manual invalidation only needs the intact record, never a full
        // dependency scan before it can mark that record stale.
        e.recipe=refresh?"invalidate":ThumbnailPreparation::SceneRecipe(driver);
        auto lease=proof->Begin(directory);
        result->cached=Load(directory/"Scenes",project,e,stop,proof.get());
        if(!result->cached && !stop.StopRequested()){
            e.key=ThumbnailPreparation::LegacySceneKey(project,uri,driver);
            e.recipe.clear();
            result->cached=Load(directory,project,e,stop,proof.get());
        }
        if(refresh && result->cached && !e.recipe.empty()){
            e.recipe="refresh-requested";
            e.stale=Save(directory/"Scenes",e,&stop);
            if(!e.stale)result->error="Could not queue the refresh.";
        }
        proof->Flush();
        if(LoadingTrace())LoadingEvent("scene-cache",std::format("{},{},{}",proof->reused,proof->hashed,e.files.size()).c_str(),uri);
        return result;
    },&sceneReply,sceneRead,SceneJobBytes)){
        readingScene=uri;readingRevision=revision;cancelledRead=false;
    }
}
