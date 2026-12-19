// The browser owns review state. Workers receive immutable project and request snapshots.
namespace
{
    constexpr std::array IntakeNames{"Model","Material","Texture","Environment"};
    constexpr std::array JobNames{"Settings","Queued","Preparing","Ready to import","Completed","Needs attention","Cancelled","Model dependency","Verifying sources"};
    bool IsTerminal(unsigned stage){return stage==4 || stage==6 || stage==7;}
    std::string IntakeExtension(const fs::path& file)
    {
        auto ext=Utf8(file.extension());
        std::ranges::transform(ext,ext.begin(),[](unsigned char c){return char(std::tolower(c));});
        return ext;
    }

    Result<std::unique_ptr<StagedAssetIntake>> PrepareIntake(const Descriptor& destination,AssetIntakeRequest request,const std::atomic_bool& stop)
    {
        if(!request.sourceProject && !request.file.empty()){
            const auto ext=IntakeExtension(request.file);
            if(ext==".gemodel" || ext==".gematerial" || ext==".getexture"){
                std::error_code ec;auto file=fs::canonical(request.file,ec);
                if(ec)return std::unexpected(Project::Error{ErrorCode::Io,request.file,ec.message()});
                auto parent=file.parent_path();
                while(parent!=parent.root_path() && parent.filename()!="Assets")parent=parent.parent_path();
                if(parent.filename()!="Assets")return std::unexpected(Project::Error{ErrorCode::InvalidPath,file,"Select a native descriptor inside its source project's Assets folder."});
                auto source=OpenProject(parent.parent_path());if(!source)return std::unexpected(source.error());
                file.replace_extension(ext); // Native descriptor URIs use the canonical extension on Windows.
                const auto uri="project://"+Utf8(file.lexically_relative(source->Root()));
                auto asset=InspectAsset(*source,uri);if(!asset)return std::unexpected(asset.error());
                request.sourceProject=std::move(*source);request.sourceAsset=std::move(*asset);
            }
        }
        return StageAssetIntake(destination,request,stop);
    }
}
std::string ProjectContent::State::Destination(IntakeType type) const
{
    return Writable() && history[historyAt]!="Assets"?history[historyAt]:std::string("Assets/")+Labels[int(AssetType(type))];
}
ProjectContent::State::WorkspaceOrigin ProjectContent::State::CurrentImportOrigin() const
{
    if(showIntake && currentJob>=0 && currentJob<int(jobs.size()))return jobs[currentJob].returnTo;
    if(modelWorkspace && modelDoc)return {EditorPage::Model,modelDoc->request.item.ref,modelDoc->view.session};
    if(workspace && material)return {EditorPage::Material,material->item.ref,0,returnToModel};
    return {};
}
void ProjectContent::State::ShowJob(int index)
{
    if(index<0 || index>=int(jobs.size()))return;
    if(workspace && material)material->FinishEdit();
    if(inspectedSky || (showIntake && index!=currentJob)){
        inspectedSky.reset();requestedView.reset();thumbs.ReleaseSky({},false);
    }
    currentJob=index;
    workspace=modelWorkspace=false;
    showIntake=focusIntake=true;
    dropFrame=envDropFrame=skyViewFrame=-2;
}
void ProjectContent::State::NavigateFromImport(EditorPage page)
{
    showIntake=focusIntake=false;
    workspace=page==EditorPage::Material && material.has_value();
    modelWorkspace=page==EditorPage::Model && modelDoc.has_value();
    envDropFrame=skyViewFrame=-2;
}
void ProjectContent::State::RestoreWorkspace(const WorkspaceOrigin& origin)
{
    if(origin.page==EditorPage::Import){
        const auto match=std::ranges::find(jobs,origin.session,&ImportJob::serial);
        if(match!=jobs.end()){ShowJob(int(match-jobs.begin()));return;}
    }
    auto page=EditorPage::Scene;
    if(origin.page==EditorPage::Model && modelDoc && modelDoc->request.item.ref==origin.asset && modelDoc->view.session==origin.session)
        page=EditorPage::Model;
    if(origin.page==EditorPage::Material && material && material->item.ref==origin.asset){
        page=EditorPage::Material;returnToModel=origin.materialFromModel && modelDoc.has_value();
    }
    NavigateFromImport(page);
}
void ProjectContent::State::FinishImport(const ImportJob& job)
{
    RestoreWorkspace(job.returnTo);
    requestedView.reset();
    thumbs.ReleaseSky({},false);
    diagnostic=job.cancel->load()?"Import cancelled.":job.request.name+" imported into "+job.request.folder+".";
    if(modelWorkspace)modelMessage=std::exchange(diagnostic,{});
    if(workspace)materialMessage=std::exchange(diagnostic,{});
}
void ProjectContent::State::ResumeImports()
{
    if(currentJob>=0 && currentJob<int(jobs.size()) && !IsTerminal(unsigned(jobs[currentJob].stage)) && !jobs[currentJob].cancel->load()){
        ShowJob(currentJob);return;
    }
    const auto pending=std::ranges::find_if(jobs,[](const auto& j){return !IsTerminal(unsigned(j.stage)) && !j.cancel->load();});
    if(pending!=jobs.end())ShowJob(int(pending-jobs.begin()));
    else if(!jobs.empty())ShowJob(currentJob>=0 && currentJob<int(jobs.size())?currentJob:int(jobs.size())-1);
    else StartEnvironment();
}
void ProjectContent::State::MarkImportControl()
{
    // The initiating press can focus Content Browser a frame before the menu or workspace opens.
    if(ImGui::IsItemActive() || ImGui::IsItemClicked())intakeNavigationFrame=ImGui::GetFrameCount();
}
void ProjectContent::State::AddJob(ImportJob job)
{
    job.returnTo=CurrentImportOrigin();
    if(retiringImports.size()>=16){diagnostic="Finishing the previous import. Try again shortly.";return;}
    if(jobs.size()>=16){
        auto old=std::ranges::find_if(jobs,[&](const auto& row){return IsTerminal(unsigned(row.stage)) && row.serial!=job.batch;});
        if(old==jobs.end()){diagnostic="The import queue is full. Finish or cancel a job before adding more.";return;}
        jobs.erase(old);
    }
    if(job.batch)job.returnTo={EditorPage::Import,{},job.batch};
    job.serial=++nextJob;jobs.push_back(std::move(job));ShowJob(int(jobs.size())-1);
}
void ProjectContent::State::QueueFiles(const std::vector<fs::path>& paths)
{
    if(!Writable()){diagnostic="Choose a writable folder in Project Assets to import files.";return;}
    for(const auto& path:paths){
        std::error_code ec;if(fs::is_directory(path,ec)){OpenFolder(path);continue;}
        auto file=fs::weakly_canonical(path,ec);
        if(ec){diagnostic="Cannot resolve "+Utf8(path);continue;}
        if(auto existing=std::ranges::find_if(jobs,[&](const auto& row){return !IsTerminal(unsigned(row.stage)) && row.request.file==file;});existing!=jobs.end()){
            ShowJob(int(existing-jobs.begin()));continue;
        }
        const auto ext=IntakeExtension(file);
        ImportJob j;j.origin="External file";j.request.file=file;j.request.name=Utf8(file.stem());
        if(ext==".glb" || ext==".gltf" || ext==".obj" || ext==".fbx" || ext==".gemodel")j.request.type=IntakeType::Model;
        else if(ext==".gematerial")j.request.type=IntakeType::Material;
        else if(ext==".png" || ext==".jpg" || ext==".jpeg" || ext==".getexture")j.request.type=IntakeType::Texture;
        else {j.stage=JobStage::Failed;j.detail="Unsupported standalone file. Model sidecars belong with their model.";}
        j.request.folder=Destination(j.request.type);AddJob(std::move(j));
    }
}
void ProjectContent::State::NewMaterial(const Item* texture)
{
    ImportJob j;j.origin="New project material";j.request.type=IntakeType::Material;j.request.name="New Material";
    j.request.folder=Destination(j.request.type);
    if(texture && !texture->collection && texture->kind==Kind::Texture){
        const auto* source=TextureMetadata(*texture);
        if(!source){diagnostic="The selected texture could not be read.";return;}
        j.request.name=texture->label+" Material";
        auto bind=[&](size_t slot,ModelTextureChannel channel){j.request.material.bindings[slot]=TextureReference{texture->ref,channel};};
        if(source->role==TextureRole::PackedORM){bind(2,ModelTextureChannel::B);bind(3,ModelTextureChannel::G);bind(4,ModelTextureChannel::R);}
        else if(source->role==TextureRole::Normal)bind(1,ModelTextureChannel::RGB);
        else if(source->role==TextureRole::Emissive)bind(5,ModelTextureChannel::RGB);
        else if(source->role==TextureRole::BaseColor)bind(0,ModelTextureChannel::RGBA);
        else{
            auto stem=texture->label;std::ranges::transform(stem,stem.begin(),[](unsigned char c){return char(std::tolower(c));});
            if(stem.ends_with("roughness"))bind(3,ModelTextureChannel::R);
            else if(stem.ends_with("metallic") || stem.ends_with("metalness"))bind(2,ModelTextureChannel::R);
            else if(stem.ends_with("_ao") || stem.ends_with("occlusion"))bind(4,ModelTextureChannel::R);
        }
        j.detail="Review the suggested texture slots and channels before creating the material.";
    }
    AddJob(std::move(j));
}
void ProjectContent::State::CopyToProject(const Item& item)
{
    if(item.kind>Kind::Texture || (!item.collection && item.ref.uri!="engine://materials/default"))return;
    ImportJob j;j.request.type=static_cast<IntakeType>(item.kind);j.request.name=item.label;
    j.origin=item.collection?"Installed Collections / StarterAssetLibrary":"Engine Content / Default surface";
    if(item.collection){j.request.sourceProject=*item.collection;j.request.sourceProject->installedView=false;j.request.sourceAsset=PortableRef(item);}
    if(!item.collection)j.request.material.factors=MaterialAuthoringDesc{};
    j.request.folder=Destination(j.request.type);AddJob(std::move(j));
}
void ProjectContent::State::ReleaseDependencies(ImportJob& parent)
{
    if(parent.batch)for(auto& j:jobs)if(j.serial==parent.batch && j.folder)
        for(auto& row:j.folder->entries)if(std::erase(row.dependencyOwners,parent.serial) && row.dependencyOwners.empty())row.note.clear();
    for(auto& row:jobs)if(row.stage==JobStage::Included && row.includedWith==parent.serial){
        row.stage=JobStage::Draft;row.includedWith=0;row.detail.clear();
    }
}
void ProjectContent::PollImports(bool editing)
{
    auto& s=*state;
    if(!s.retiringImports.empty()){
        auto eligible=std::ranges::find_if(s.retiringImports,[](auto& group){return group.use_count()==1;});
        if(eligible!=s.retiringImports.end() && s.thumbs.ScheduleAuthoring([group=*eligible]()mutable{group.reset();},64*1024))
            s.retiringImports.erase(eligible);
    }
    if(s.recoveryRemoval.valid() && s.recoveryRemoval.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        auto done=s.recoveryRemoval.get();auto row=std::ranges::find(s.recovery,s.removingGroup,&IntakeRecovery::path);
        if(row!=s.recovery.end()){
            if(done)s.recovery.erase(row);else row->status=done.error().detail;
        }
        s.removingGroup.clear();
    }
    if(s.recoveryRead.valid() && s.recoveryRead.wait_for(std::chrono::seconds(0))==std::future_status::ready)
        s.recovery=s.recoveryRead.get();
    else if(s.showIntake && !s.recoveryReadOnce){
        auto scan=std::make_shared<std::packaged_task<std::vector<IntakeRecovery>()>>([owner=s.doc.Project()]{return InspectIntakeRecovery(owner);});
        if(s.thumbs.ScheduleAuthoring([scan]{(*scan)();},64*1024)){s.recoveryRead=scan->get_future();s.recoveryReadOnce=true;}
    }
    if(!s.jobs.empty()){s.PollFolder();s.PollJobs();}
    if(!s.pendingSky){
        if(s.doc.ViewSettings().NeedsIndirectReceiver()){
            auto linked=s.doc.Resources().PrepareLocalProbeReceivers(s.doc.ActiveIndirectReceiver(),true);
            if(!linked)s.diagnostic=DescribeSceneResourceError(linked.error());
        }
        if(s.requestedProbe.id || s.doc.ViewSettings().localProbe)(void)s.PrepareProbe();
        return;
    }
    if(!editing){s.CancelSky();return;}
    if(s.pendingSkyRevision!=s.doc.Revision()){
        const auto* sky=s.SceneSky();
        if((sky?sky->id:0)!=s.pendingSkyOwner ||
            (sky && (sky->visual!=s.previousVisual || sky->environment!=s.previousAsset))){
            s.CancelSky();return;
        }
        s.pendingSkyRevision=s.doc.Revision();
    }
    const auto& item=*s.pendingSky;
    auto ready=item.ref.id?s.thumbs.PrepareSky(item.ref):s.thumbs.PrepareSceneSky(static_cast<InstalledVisual>(item.provider));
    if(!Check(ready,s.skyError)){s.diagnostic=s.skyError;s.pendingSky.reset();return;}
    if(*ready){
        std::uint64_t owner{};
        s.AssignSky(item,s.pendingSkyBackground,owner);
        s.pendingSky.reset();
    }
}
Asset::AsyncUploadQueue* ProjectContent::PendingUploads() const {return state->thumbs.Queue();}
bool ProjectContent::CancelOpeningJobs() { return state->thumbs.DrainOpeningJobs(true); }
bool ProjectContent::RetireScenePreview(){
    return state->thumbs.RetireScenePreview();
}
Result<bool> ProjectContent::PrepareOpeningSkies(const ProjectContent* active, bool& receiversReady)
{
    auto& s=*state;auto pending=s.doc.PendingSkies();
    if(pending.empty()){
        if(s.doc.ViewSettings().NeedsIndirectReceiver()){
            auto linked=s.doc.Resources().PrepareLocalProbeReceivers(s.doc.ActiveIndirectReceiver(),true);
            if(!linked)return std::unexpected(Error{ErrorCode::InvalidDocument,s.doc.Project().file,DescribeSceneResourceError(linked.error())});
            if(!*linked)return false;
        }
        if(s.doc.ViewSettings().localProbe){
            auto ready=s.PrepareProbe(active?&active->state->thumbs:nullptr);
            if(!ready || !*ready)return ready;
        }
        // Publish the receiver and its probe together. No trial draw may
        // consume the remaining probe allowance with partial lighting.
        receiversReady=true;
        s.Refresh();return true;
    }
    const auto [id,ref]=pending.front();
    auto ready=s.thumbs.PrepareOpeningSky(ref,active?&active->state->thumbs:nullptr);if(!ready || !*ready)return ready;
    if(auto bound=s.doc.BindProjectSky(s.doc.Scene(),id,ref);!bound)return std::unexpected(bound.error());
    s.doc.FinishSky(id);
    if(!s.doc.PendingSkies().empty() || s.doc.ViewSettings().localProbe || s.doc.ViewSettings().NeedsIndirectReceiver())return false;
    s.Refresh();return true;
}
Result<bool> ProjectContent::State::PrepareProbe(const ThumbnailService* previous)
{
    const auto& settings=doc.ViewSettings();
    const auto& p=settings.localProbe;
    if(!p || !p->Active() || !settings.iblEnabled){
        if(requestedProbe.id)thumbs.SupersedeSceneSky(requestedProbe);
        requestedProbe={};probeError.clear();return true;
    }
    if(requestedProbe!=p->environment){
        if(requestedProbe.id)thumbs.SupersedeSceneSky(requestedProbe);
        requestedProbe=p->environment;probeError.clear();
    }
    if(!probeError.empty())return true;
    if(!doc.EnvironmentProducts(requestedProbe)){
        auto ready=thumbs.PrepareOpeningSky(requestedProbe,previous);
        if(!ready){
            probeError=ready.error().detail;
            // Preserve the existing stale/missing-source inspection path.
            // A failed GPU admission must abort a transactional open.
            if(ready.error().code==ErrorCode::Limit)return std::unexpected(ready.error());
            return true;
        }
        if(!*ready)return false;
        if(!doc.EnvironmentProducts(requestedProbe)){probeError="The capture needs a linear HDR panorama.";return true;}
    }
    if(!doc.LocalProbeProducts(*p))return true;
    auto linked=doc.Resources().PrepareLocalProbeReceivers(doc.ActiveIndirectReceiver(),true);
    if(!linked){probeError=DescribeSceneResourceError(linked.error());return true;}
    return *linked;
}
void ProjectContent::State::PollJobs()
{
    for(auto& j:jobs)if(j.stage==JobStage::Verifying){
        // Review no longer requests the studio job. Let the existing queue
        // drain that lease before checking and renaming the captured sources.
        if(thumbs.ImportPreviewActive(*j.prepared))return;
        if(!j.verification.valid()){
            auto task=std::make_shared<std::packaged_task<Result<void>()>>([group=j.prepared,stop=j.cancel]{return VerifyIntakeSources(*group,*stop);});
            if(thumbs.ScheduleAuthoring([task]{(*task)();},128*1024))j.verification=task->get_future();
        }else if(j.verification.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            auto result=j.verification.get();
            if(j.cancel->load()){ResetReview(j);j.stage=JobStage::Cancelled;}
            else if(!result){ReleaseDependencies(j);ResetReview(j);j.stage=JobStage::Failed;j.detail=result.error().detail;}
            else{
                j.verified=true;j.stage=JobStage::Review;Publish(j);
                if(j.returnWhenPublished && j.stage==JobStage::Completed && showIntake && currentJob==int(&j-jobs.data()))FinishImport(j);
            }
        }
        return;
    }
    for(auto& j:jobs)if(j.stage==JobStage::Preparing){
        if(j.future.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        try{
            auto result=j.future.get();
            if(j.cancel->load())j.stage=JobStage::Cancelled;
            else if(!result){j.stage=JobStage::Failed;j.detail=result.error().detail;if(j.request.type!=IntakeType::Environment)j.detail+="  "+Utf8(result.error().path);}
            else{
                j.prepared=std::move(*result);j.stage=JobStage::Review;
                j.meshRequests=j.prepared->meshWork.requests;
                j.meshHits=j.prepared->meshWork.hits;
                const auto exceeds=[&](const ModelImage& im){return im.width>imageLimit || im.height>imageLimit;};
                if((j.request.type!=IntakeType::Environment && (j.prepared->width>imageLimit || j.prepared->height>imageLimit)) ||
                   (j.prepared->model && std::ranges::any_of(j.prepared->model->model.images,exceeds))){
                    j.detail=std::format("A source image exceeds the active GPU limit of {} pixels per edge.",imageLimit);
                    ResetReview(j);j.stage=JobStage::Failed;return;
                }
                j.modelView.session=j.prepared->asset.id;j.modelView.bounds=j.includeBounds;
                if(auto& image=j.prepared->previewImage;image && image->sourceChannels!=2 && image->sourceChannels!=4)j.imageChannel=1;
                j.modelView.camera.geometry=j.request.type==IntakeType::Material?4:0;
                j.modelView.camera.environment.floor=j.request.type==IntakeType::Model;
                if(j.batch){
                    for(auto& parent:jobs)if(parent.serial==j.batch && parent.folder){
                        for(auto& row:parent.folder->entries)if(!row.job && row.type!=IntakeType::Model){
                            const auto path=parent.folder->root/row.relative;
                            if(std::ranges::any_of(j.prepared->sourceFiles,[&](const auto& s){std::error_code ec;return fs::equivalent(s,path,ec);})){
                                if(!std::ranges::contains(row.dependencyOwners,j.serial))row.dependencyOwners.push_back(j.serial);
                                row.note="Required by "+std::to_string(row.dependencyOwners.size())+" model group(s)";
                            }
                        }
                    }
                }
                if(j.request.type==IntakeType::Model){
                    for(auto& sidecar:jobs)if(&sidecar!=&j && (sidecar.stage==JobStage::Queued || sidecar.stage==JobStage::Failed) && !sidecar.request.file.empty()){
                        const auto match=std::ranges::any_of(j.prepared->sourceFiles,[&](const auto& path){
                            std::error_code ec;return fs::equivalent(sidecar.request.file,path,ec) && !ec;
                        });
                        if(match){sidecar.stage=JobStage::Included;sidecar.includedWith=j.serial;sidecar.detail="Included in "+j.request.name+"'s dependency group.";}
                    }
                }
            }
        }catch(const std::exception& e){j.stage=JobStage::Failed;j.detail=e.what();}
        return;
    }
    for(auto& j:jobs)if(j.stage==JobStage::Review && j.prepared && j.prepared->environment && !j.reviewSkyLease){
        auto ready=thumbs.PrepareSky(j.prepared->asset,j.prepared->environment);
        if(!ready){j.detail=ready.error().detail;thumbs.ReleaseSky(j.prepared->asset,true);j.prepared.reset();j.stage=JobStage::Failed;}
        else if(*ready)j.reviewSkyLease=doc.SkyLease(j.prepared->asset);
        return;
    }
    auto next=std::ranges::find_if(jobs,[](const auto& j){return j.stage==JobStage::Queued && j.request.type==IntakeType::Model;});
    if(next==jobs.end())next=std::ranges::find(jobs,JobStage::Queued,&ImportJob::stage);
    if(next==jobs.end())return;
    if(auto held=std::ranges::find_if(jobs,[&](const auto& other){
        return &other!=&*next && other.prepared &&
            _wcsicmp(PathFromUtf8(other.prepared->folderUri.substr(10)).generic_wstring().c_str(),(PathFromUtf8(next->request.folder)/PathFromUtf8(next->request.name)).generic_wstring().c_str())==0;
    });held!=jobs.end()){
        next->stage=JobStage::Failed;next->detail="A pending group uses this destination. Change the name or folder.";return;
    }
    if (!next->pending) {
        next->request.derivedMeshes = thumbs.DerivedDirectory("DerivedMeshes-v1");
        next->meshRequests=next->meshHits=0;
    }
    if(!next->pending)next->pending=std::make_shared<ImportJob::Task>(
        [owner=doc.Project(),request=next->request,stop=next->cancel]{return PrepareIntake(owner,request,*stop);});
    if(thumbs.ScheduleAuthoring([task=next->pending]{(*task)();},DefaultModelRequestBytes)){
        if(next->request.type==IntakeType::Model)
            for(auto& row:jobs)if(row.prepared)row.prepared->model.reset();
        next->future=next->pending->get_future();next->pending.reset();next->stage=JobStage::Preparing;
        if(const auto* path=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE"))
            std::ofstream(PathFromUtf8(path),std::ios::app)<<"import-start,"<<next->serial<<','<<SDL_GetPerformanceCounter()
                <<','<<SDL_GetPerformanceFrequency()<<','<<next->request.name<<'\n';
    }
}
void ProjectContent::State::Publish(ImportJob& j)
{
    if(!j.prepared || j.imageFailed || j.stage!=JobStage::Review)return;
    auto& group=*j.prepared;
    if(j.request.type==IntakeType::Material && !j.mappingConfirmed)return;
    if(j.request.type==IntakeType::Environment && (!j.reviewed || !group.environment || (group.environment->record.RepeatsSource() && !j.allowRepeated) || !doc.HasSky(group.asset)))return;
    if(j.request.type!=IntakeType::Environment && !j.verified){j.stage=JobStage::Verifying;return;}
    j.reviewSkyLease.reset();
    auto result=PublishAssetIntake(doc.Project(),group);
    if(!result){if(group.environment)thumbs.ReleaseSky(group.asset,true);ReleaseDependencies(j);j.detail=result.error().detail;ResetReview(j);j.stage=JobStage::Failed;return;}
    haveOwnedAssets=true;j.result=group.asset;
    for(auto& entry:group.entries){
        const auto relative=PathFromUtf8(entry.ref.uri.substr(10));auto parent=relative.parent_path();
        if(entry.type==IntakeType::Environment)parent=parent.parent_path();
        const auto folder=Utf8(parent);
        items.push_back({entry.ref,AssetType(entry.type),entry.name,0,folder,
            entry.type==IntakeType::Texture?Roles[int(entry.role)]:entry.type==IntakeType::Environment?"LDR cubemap":"Project asset"});
        ++counts[int(AssetType(entry.type))];
        for(;!parent.empty();parent=parent.parent_path()){
            auto path=Utf8(parent);
            if(std::ranges::find(directories,path)!=directories.end())break;
            directories.push_back(std::move(path));
        }
    }
    std::ranges::sort(items,{},&Item::label);std::ranges::sort(directories);++generation;
    if(group.model)CacheImportedModel(doc.ModelAssets(),std::move(*group.model));
    j.detail=std::format("{} native asset descriptor{} published.",group.entries.size(),group.entries.size()==1?"":"s");
    j.renderItem.reset();retiringImports.push_back(std::move(j.prepared));j.stage=JobStage::Completed;
}
void ProjectContent::State::OpenResult(ImportJob& job,bool editor)
{
    const auto i=FindItem(job.result);if(i==items.end()){diagnostic="The imported asset is no longer available.";return;}
    if(editor && i->kind==Kind::Environment){OpenEnvironment(*i);return;}
    Browse(*i);if(editor){
        if(i->kind==Kind::Model)OpenModelDoc({*i});
        else if(i->kind==Kind::Material)OpenMaterial(*i);
    }
    showIntake=false;
}
void ProjectContent::ExternalDrop(const char* path,int x,int y)
{
    auto& s=*state;auto pos=ImGui::GetMainViewport()->Pos;
    if(!path || s.dirty || s.workspace || s.modelWorkspace || s.inspectedSky)return;
    if(s.showIntake && s.envDropFrame>=ImGui::GetFrameCount()-1 && s.currentJob>=0 &&
       s.currentJob<int(s.jobs.size()) && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)){
        auto& job=s.jobs[s.currentJob];const ImVec2 mouse{pos.x+x,pos.y+y};
        if(job.request.type==IntakeType::Environment && (job.stage==State::JobStage::Draft || job.stage==State::JobStage::Failed) && s.envDropArea.Contains(mouse)){
            int slot=-1;for(int i=0;i<6;++i)if(s.faceAreas[i].Contains(mouse))slot=i;
            s.AssignFaces(job,{PathFromUtf8(path)},slot);return;
        }
    }
    if(s.showIntake || s.dropFrame!=ImGui::GetFrameCount() ||
       !ImRect(s.dropMin,s.dropMax).Contains({pos.x+x,pos.y+y}) ||
       ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel))return;
    s.QueueFiles({PathFromUtf8(path)});
}
bool ProjectContent::State::AddFolder()
{
    if(!Writable())return false;
    std::string name(createName.data());auto valid=ValidateName(name);if(!Check(valid,diagnostic))return false;
    const auto folder=history[historyAt]+"/"+name;
    auto resolved=ResolveProjectUri(doc.Project().Root(),"project://"+folder);
    if(!Check(resolved,diagnostic))return false;
    std::error_code ec;
    if(*resolved!=(fs::canonical(doc.Project().Root(),ec)/PathFromUtf8(folder)).lexically_normal() || ec || name.starts_with(".")){
        diagnostic="Choose a visible folder inside this project's Assets.";return false;
    }
    if(!fs::create_directory(*resolved,ec)){diagnostic=ec?ec.message():"A folder with this name already exists.";return false;}
    directories.push_back(folder);std::ranges::sort(directories);++generation;Navigate(folder);createName.fill(0);return true;
}
void ProjectContent::State::Actions(bool editing)
{
    ImGui::BeginDisabled(!editing || dirty || !Writable());
    if(D::Action("Add",D::Icon::Plus))ImGui::OpenPopup("Create asset");
    MarkImportControl();
    if(D::BeginMenuPopup("Create asset")){
        if(D::MenuItem("Create Material...",nullptr,false,true,D::Icon::Materials))NewMaterial();
        if(D::BeginMenu("New Folder",D::Icon::Folder)){
            ImGui::InputTextWithHint("##folder","Folder name",createName.data(),createName.size());
            if(D::Button("Create folder") && AddFolder())ImGui::CloseCurrentPopup();
            ImGui::EndMenu();
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();if(D::Action("Import",D::Icon::Open,D::ButtonKind::Primary))ImGui::OpenPopup("Import files");
    MarkImportControl();
    if(D::BeginMenuPopup("Import files")){
        if(D::MenuItem("Import assets...",nullptr,false,true,D::Icon::Open))QueueFiles(BrowseAssetFiles(PickerKind::Assets,doc.Project().Root(),diagnostic));
        if(D::MenuItem("Static models...",nullptr,false,true,D::Icon::Models))QueueFiles(BrowseAssetFiles(PickerKind::Model,doc.Project().Root(),diagnostic));
        if(D::MenuItem("Textures...",nullptr,false,true,D::Icon::Textures))QueueFiles(BrowseAssetFiles(PickerKind::Texture,doc.Project().Root(),diagnostic));
        if(D::MenuItem("Material from texture set...",nullptr,false,true,D::Icon::Materials))OpenTextureSet();
        if(D::MenuItem("Import folder...",nullptr,false,true,D::Icon::Folder))if(auto dir=BrowsePath(PickerKind::Folder,diagnostic))OpenFolder(*dir);
        if(D::MenuItem("Import Environment...",nullptr,false,true,D::Icon::Environments))StartEnvironment();
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();
}
void ProjectContent::State::DrawSources()
{
    if(treeGeneration!=generation){
        children.clear();
        for(size_t index=0;index<directories.size();++index){
            const auto& path=directories[index];
            const auto slash=path.rfind('/');
            if(slash!=path.npos)children[path.substr(0,slash)].push_back(index);
            else if(path=="Scenes")children["Assets"].push_back(index);
        }
        treeGeneration=generation;
    }
    D::Label("Sources",D::Type::Caption,D::Muted);
    const auto branch=[&](auto&& self,const std::string& path,const char* title)->void{
        const auto i=children.find(path);const bool leaf=i==children.end();
        const bool selected=history[historyAt]==path;
        auto flags=ImGuiTreeNodeFlags_OpenOnArrow|ImGuiTreeNodeFlags_SpanAvailWidth;
        if(selected)flags|=ImGuiTreeNodeFlags_Selected;
        if(leaf)flags|=ImGuiTreeNodeFlags_Leaf|ImGuiTreeNodeFlags_NoTreePushOnOpen;
        const bool open=ImGui::TreeNodeEx(path.c_str(),flags,"%s",title);
        if(ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())Navigate(path);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",path.starts_with("Installed Collections")?"Read-only installed collection":path.starts_with("Engine Content")?"Read-only engine content":path.c_str());
        if(open && !leaf){
            for(auto index:i->second){
                const auto& child=directories[index];
                self(self,child,child.c_str()+(child.rfind('/')+1));
            }
            ImGui::TreePop();
        }
    };
    branch(branch,"Assets","Project Assets");branch(branch,"Engine Content","Engine Content");branch(branch,"Installed Collections","Installed Collections");
}
// Import pages use the existing single-viewport document host. Jobs remain owned by ProjectContent.
namespace
{
    void NextImportControl(const char* label,D::ButtonKind kind=D::ButtonKind::Compact)
    {
        const auto right=ImGui::GetWindowPos().x+ImGui::GetWindowContentRegionMax().x;
        if(ImGui::GetItemRectMax().x+ImGui::GetStyle().ItemSpacing.x+D::ActionSize(label,kind).x<=right)ImGui::SameLine();
    }

    template<class DrawPane>
    void ImportPanes(const std::array<const char*,3>& titles,int& narrowPane,float height,DrawPane draw)
    {
        const auto pane=[&](int index,float available){
            ImGui::PushStyleColor(ImGuiCol_ChildBg,D::Panel);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{E::Px(10),E::Px(9)});
            if(ImGui::BeginChild(titles[index],{0,std::max(1.f,available)},true,ImGuiWindowFlags_AlwaysUseWindowPadding)){
                D::Label(titles[index],D::Type::PanelHeading);
                ImGui::Separator();
                draw(index);
            }
            ImGui::EndChild();ImGui::PopStyleVar();ImGui::PopStyleColor();
        };
        if(ImGui::GetContentRegionAvail().x<E::Px(690)){
            const float start=ImGui::GetCursorPosY();
            for(int i=0;i<3;++i){
                if(i)ImGui::SameLine();
                constexpr std::array compactTitles{"Sources","Preview","Settings"};
                if(D::ContentTab(compactTitles[i],i==narrowPane))narrowPane=i;
            }
            pane(narrowPane,height-(ImGui::GetCursorPosY()-start));
            return;
        }
        constexpr auto flags=ImGuiTableFlags_Resizable|ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_NoHostExtendY;
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,{E::Px(3),0});
        if(ImGui::BeginTable("Import authoring panes",3,flags,{0,height})){
            constexpr std::array weights{.235f,.48f,.285f};
            for(int i=0;i<3;++i)ImGui::TableSetupColumn(titles[i],ImGuiTableColumnFlags_WidthStretch,weights[i]);
            ImGui::TableNextRow();
            for(int i=0;i<3;++i){ImGui::TableNextColumn();pane(i,height);}
            ImGui::EndTable();
        }
        ImGui::PopStyleVar();
    }
}
void ProjectContent::State::ImportNavigation()
{
    if(D::ContentTab("Scene Editor",false))NavigateFromImport(EditorPage::Scene);
    if(modelDoc){NextImportControl("Model Editor");if(D::ContentTab("Model Editor",false))NavigateFromImport(EditorPage::Model);}
    if(material){NextImportControl("Material Editor");if(D::ContentTab("Material Editor",false))NavigateFromImport(EditorPage::Material);}
    NextImportControl("Import Assets");D::ContentTab("Import Assets",true);

    const auto label=std::format("Jobs ({})",jobs.size());
    const float width=D::ActionSize(label.c_str(),D::ButtonKind::Compact).x;
    if(ImGui::GetItemRectMax().x+width+E::Px(10)<ImGui::GetWindowPos().x+ImGui::GetWindowContentRegionMax().x)
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x-width);
    if(D::Action(label.c_str(),D::Icon::Recent,D::ButtonKind::Compact))ImGui::OpenPopup("Project import jobs");
    if(ImGui::BeginPopup("Project import jobs")){
        D::Label("Project jobs",D::Type::Semibold);ImGui::Separator();
        for(int n=0;n<int(jobs.size());++n){
            const auto& j=jobs[n];ImGui::PushID(int(j.serial));
            const char* status=JobNames[int(j.stage)];
            if(j.folder)status=j.detail.c_str();
            if(j.request.type==IntakeType::Material && j.stage==JobStage::Review && !j.mappingConfirmed)status="Confirm bindings";
            if(j.stage==JobStage::Preparing && j.cancel->load())status="Cancelling";
            if(j.request.type==IntakeType::Environment && j.stage==JobStage::Review){
                if(!j.reviewSkyLease)status="Preparing preview";
                else if(!j.reviewed || (j.prepared->environment->record.RepeatsSource() && !j.allowRepeated))status="Awaiting confirmation";
            }
            const auto title=std::format("{}   ·   {}   ·   {}",j.request.name,j.folder?"Folder":IntakeNames[int(j.request.type)],status);
            if(ImGui::Selectable(title.c_str(),n==currentJob))ShowJob(n);
            ImGui::PopID();
        }
        if(!recovery.empty()){
            ImGui::Separator();D::Label("Staging recovery",D::Type::Semibold);
            for(auto it=recovery.begin();it!=recovery.end();){
                ImGui::PushID(&*it);ImGui::TextWrapped("%s",Utf8(it->path.filename()).c_str());
                ImGui::TextDisabled("%s",it->status.c_str());
                if(it->removable && !recoveryRemoval.valid() && D::Button("Remove abandoned group",D::ButtonKind::Compact)){
                    auto task=std::make_shared<std::packaged_task<Result<void>()>>([owner=doc.Project(),dir=it->path]{return RemoveAbandonedIntake(owner,dir);});
                    if(thumbs.ScheduleAuthoring([task]{(*task)();},64*1024)){
                        removingGroup=it->path;it->removable=false;it->status="Checking and removing";recoveryRemoval=task->get_future();
                    }else it->status="Preparation in progress. Try again when it finishes.";
                }
                ImGui::PopID();++it;
            }
        }
        ImGui::EndPopup();
    }
    ImGui::Separator();
}
void ProjectContent::State::DrawImport(bool editing)
{
    if(jobs.empty()){NavigateFromImport(EditorPage::Scene);return;}
    auto* viewport=ImGui::GetMainViewport();
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::SetNextWindowPos(viewport->Pos);ImGui::SetNextWindowSize(viewport->Size);
    if(std::exchange(focusIntake,false))ImGui::SetNextWindowFocus();
    constexpr auto flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoSavedSettings;
    if(ImGui::Begin("Import Assets###ProjectImportWorkspace",nullptr,flags)){
        ImportNavigation();
        if(showIntake){
            auto& job=jobs[currentJob];
            // Pane windows and splitter widths belong to the provider. Job data has its own lifetime.
            ImGui::PushID(int(job.request.type));
            if(job.folder)DrawFolder(job,editing);
            else if(job.request.type==IntakeType::Environment)DrawEnvironmentJob(job,editing);
            else DrawAssetImportForm(job,editing);
            ImGui::PopID();
        }
    }
    ImGui::End();
}
#include "FolderImport.inl"
#include "IntakePreview.inl"
void ProjectContent::State::DrawAssetImportForm(ImportJob& j,bool editing)
{
    auto& r=j.request;
    const bool copy=r.sourceProject || j.origin.starts_with("Engine Content");
    const auto ext=IntakeExtension(r.file);
    const bool nativeSource=ext==".getexture" || ext==".gematerial" || ext==".gemodel";
    const bool draft=j.stage==JobStage::Draft || j.stage==JobStage::Failed;
    const char* title=copy?"Copy to Project":r.type==IntakeType::Model?"Import Model":r.type==IntakeType::Texture?"Import Texture":"Create Material";
    D::Header(title,doc.Project().name.c_str(),Icons[int(r.type)]);
    const float height=std::max(E::Px(58),ImGui::GetContentRegionAvail().y-D::ButtonHeight(D::ButtonKind::Primary)-E::Px(28));
    auto* g=j.prepared.get();
    ImportPanes({r.type==IntakeType::Model?"Source hierarchy":"Source assets", r.type==IntakeType::Texture?"Image inspector":"Draft preview","Import settings"},j.compactPane,height,[&](int pane){
        if(pane==0){
            D::Label(j.origin.c_str(),D::Type::Semibold);
            if(!r.file.empty())ImGui::TextWrapped("%s",Utf8(r.file.filename()).c_str());
            if(r.sourceProject)ImGui::TextWrapped("%s",r.sourceAsset.uri.c_str());
            if(g && !g->nodes.empty()){
                ImGui::Text("%zu nodes",g->nodes.size());
                ImGuiListClipper list; // Depth is computed only for visible rows of the imported hierarchy.
                list.Begin(int(g->nodes.size()));
                while(list.Step())for(int n=list.DisplayStart;n<list.DisplayEnd;++n){
                    auto& node=g->nodes[n];int depth=0;
                    for(auto parent=node.parent;parent && *parent<g->nodes.size() && depth<12;parent=g->nodes[*parent].parent)++depth;
                    float indent=depth*E::Px(10);ImGui::Indent(indent+1);ImGui::TextUnformatted(node.name.c_str());ImGui::Unindent(indent+1);
                }
            }
            for(auto& path:j.candidates){
                if(g && imageOwner==g->asset.id){
                    for(size_t n=0;n<g->sourceThumbnails.size();++n)if(g->sourceThumbnails[n].first==path && reviewImages[n+1] && reviewImages[n+1]->complete){
                        ImGui::Image((ImTextureID)(uintptr_t)reviewImages[n+1]->name,{E::Px(40),E::Px(40)});ImGui::SameLine();break;
                    }
                }
                ImGui::TextWrapped("%s",Utf8(path.filename()).c_str());
            }
            if(g && r.type==IntakeType::Model && D::Section("Material slots",D::Icon::Materials,false))
                for(const auto& e:g->entries)if(e.type==IntakeType::Material){ImGui::TextWrapped("%s",e.name.c_str());if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",e.ref.uri.c_str());}
            if(g && D::Section("Dependencies",D::Icon::Folder,false))for(auto& name:g->dependencies)ImGui::TextWrapped("%s",name.c_str());
        }else if(pane==1){
            if(r.type==IntakeType::Texture)DrawTextureInspector(j);
            else DrawImportStudio(j);
        }else{
            D::Label(j.stage==JobStage::Completed?"Published":"Project-owned draft",D::Type::Semibold);
            if(draft){
                ImGui::BeginDisabled(!editing);
        {E::PropertyRow row("Display name");ImGui::InputText("##asset name",&r.name);}
        {E::PropertyRow row("Project folder");ImGui::InputText("##destination",&r.folder);}
        if(D::Button("Browse destination...",D::ButtonKind::Compact)){
            if(auto f=BrowsePath(PickerKind::Folder,diagnostic)){
                auto rel=Utf8(f->lexically_relative(doc.Project().Root()));
                if(rel=="Assets" || rel.starts_with("Assets/"))r.folder=std::move(rel);
                else j.detail="Choose a folder inside this project's Assets directory.";
            }
        }
        if(!copy && !nativeSource && r.type==IntakeType::Texture){
            if(Choice("Texture use",r.texture.role,std::array{"Base color","Emission","Normal map","Scalar (roughness, metallic, AO)","Packed ORM"}))
                r.texture.colorSpace=r.texture.role>=TextureRole::Normal?Asset::TextureColorSpace::Linear:Asset::TextureColorSpace::SRGB;
            ImGui::BeginDisabled(r.texture.role>=TextureRole::Normal);
            Choice("Color space",r.texture.colorSpace,std::array{"Linear","sRGB"});ImGui::EndDisabled();
            if(D::Section("Image and sampler",D::Icon::Settings,false)){
                Choice("Image origin",r.texture.orientation,std::array{"Top left","Bottom left"});
                Choice("Mipmaps",r.texture.mips,std::array{"None","Generate"});
                EditTextureSampler(r.texture,doc);
                if(r.texture.role==TextureRole::Normal)ImGui::TextWrapped("Set the normal map’s Y direction in the material.");
            }
        }else if(!copy && !nativeSource && r.type==IntakeType::Material){
            constexpr std::array litKinds{MaterialKind::Standard,MaterialKind::Masked,MaterialKind::Transparent};
            int kind=int(std::ranges::find(litKinds,r.material.factors.kind)-litKinds.begin());
            if(Choice("Surface type",kind,std::array{"Standard","Masked","Transparent"}))r.material.factors.kind=litKinds[kind];
            if(r.material.factors.kind==MaterialKind::Masked)E::Number("Alpha cutoff",r.material.factors.alphaCutoff,.01f,nullptr,E::Numeric::Closed(0.f,1.f));
            if(!j.candidates.empty()){
                ImGui::TextWrapped("Check the suggested slots and channels before importing.");
                if(D::Button("Add candidate images",D::ButtonKind::Compact)){
                    for(auto& file:BrowseAssetFiles(PickerKind::Texture,doc.Project().Root(),diagnostic))
                        if(j.candidates.size()<32 && !std::ranges::contains(j.candidates,file))j.candidates.push_back(file);
                }
                for(size_t slot=0;slot<Slots.size();++slot){
                    ImGui::PushID(int(slot));auto& binding=r.sourceBindings[slot];
                    {E::PropertyRow row(Slots[slot]);
                    const auto name=binding?Utf8(binding->file.filename()):j.ambiguous[slot]?"Ambiguous / choose":"Unassigned";
                    if(ImGui::BeginCombo("##source",name.c_str())){
                        if(ImGui::Selectable("Unassigned",!binding)){binding.reset();j.ambiguous[slot]=false;}
                        for(auto& file:j.candidates){
                            ImGui::PushID(&file);
                            if(ImGui::Selectable(Utf8(file.filename()).c_str(),binding && binding->file==file)){
                                auto channel=slot==0?ModelTextureChannel::RGBA:slot==1 || slot==5?ModelTextureChannel::RGB:ModelTextureChannel::R;
                                binding=AssetIntakeRequest::SourceBinding{file,channel};j.ambiguous[slot]=false;
                            }
                            ImGui::PopID();
                        }
                        ImGui::EndCombo();
                    }}
                    if(binding && slot>=2 && slot<=4){
                        int ch=int(binding->channel)-int(ModelTextureChannel::R);
                        if(Choice("Channel",ch,std::array{"Red","Green","Blue","Alpha"}))binding->channel=ModelTextureChannel(int(ModelTextureChannel::R)+ch);
                    }
                    ImGui::PopID();
                }
            }else
            for(size_t n=0;n<Slots.size();++n){
                ImGui::PushID(int(n));auto& binding=r.material.bindings[n];
                {E::PropertyRow row(Slots[n]);auto it=binding?FindItem(binding->asset):items.end();
                if(ImGui::BeginCombo("##texture",it==items.end()?"None":it->label.c_str())){
                    if(ImGui::Selectable("None",!binding))binding.reset();
                    for(const auto& t:items)if(!t.collection && t.kind==Kind::Texture){
                        const bool compatible=n==1?t.semantic==Roles[2]:n>=2 && n<=4?(t.semantic==Roles[3] || t.semantic==Roles[4]):
                            (t.semantic==Roles[0] || t.semantic==Roles[1]);
                        if(!compatible)continue;
                        ImGui::PushID(t.ref.uri.c_str());
                        if(ImGui::Selectable(t.label.c_str(),binding && binding->asset==t.ref))
                            binding=TextureReference{t.ref,n==0?ModelTextureChannel::RGBA:n<2 || n==5?ModelTextureChannel::RGB:t.semantic==Roles[4] && n==2?ModelTextureChannel::B:t.semantic==Roles[4] && n==3?ModelTextureChannel::G:ModelTextureChannel::R};
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }}
                if(binding && n>=2 && n<=4){
                    int channel=int(binding->channel)-int(ModelTextureChannel::R);
                    if(Choice("Channel",channel,std::array{"Red","Green","Blue","Alpha"}))binding->channel=static_cast<ModelTextureChannel>(channel+int(ModelTextureChannel::R));
                }
                ImGui::PopID();
            }
            E::Number("Metallic factor",r.material.factors.metallic,.01f,nullptr,E::Numeric::Closed(0.f,1.f));
            if(r.sourceBindings[5] || r.material.bindings[5])E::Color3("Emission tint",r.material.factors.emissive.data());
            Choice("Normal convention",r.material.factors.normalConvention,std::array{"Negative Y","Positive Y"});
        }else if(r.type==IntakeType::Model){
            if(!copy && !nativeSource){
                {E::PropertyRow row("Uniform scale","Scales the imported model. Required textures are copied with it.");ImGui::InputFloat("##scale",&r.modelScale,0,0,"%.4g");}
                int axis=r.convertZUp?1:0;
                if(Choice("Coordinate conversion",axis,std::array{"Keep imported axes","Rotate Z-up to Y-up"}))r.convertZUp=axis==1;
            }
        }

                ImGui::EndDisabled();
            }else{
                ImGui::TextWrapped("%s/%s",r.folder.c_str(),r.name.c_str());
                if(g && r.type==IntakeType::Model){
                    ImGui::TextWrapped("%zu meshes   %zu vertices   %zu triangles   %zu material slots",g->meshes,g->vertices,g->triangles,g->materials);
                    auto dims=[&](const char* label,const auto& bounds){
                        auto size=bounds[1]-bounds[0];ImGui::TextWrapped("%s   %.4g x %.4g x %.4g m",label,size.x,size.y,size.z);
                    };
                    dims("Source extent",g->sourceBounds);dims("Prepared extent",g->preparedBounds);
                    ImGui::TextWrapped("Right-handed, Y up  /  scale %.4g%s",r.modelScale,r.convertZUp?"  /  Z-up conversion":"");
                }else if(g && g->previewImage){
                    ImGui::TextWrapped("Source   %s  /  %d x %d  /  %d channels",g->previewImage->name.c_str(),g->width,g->height,g->previewImage->sourceChannels);
                    ImGui::Text("Interpretation   %s",g->textureColorSpace==Asset::TextureColorSpace::SRGB?"sRGB":"Linear data");
                }else if(g && g->previewMaterial){
                    for(size_t slot=0;slot<Slots.size();++slot){
                        const auto& b=g->previewMaterial->bindings[slot];if(!b)continue;
                        const char* channels[]={"RGB","RGBA","Red","Green","Blue","Alpha"};
                        auto name=r.sourceBindings[slot]?Utf8(r.sourceBindings[slot]->file.filename()):b->asset.uri;
                        ImGui::TextWrapped("%s   %s   /   %s",Slots[slot],name.c_str(),channels[int(b->channel)]);
                    }
                    ImGui::Checkbox("Confirm material bindings",&j.mappingConfirmed);
                }
            }
            ImGui::Spacing();
            const bool unconfirmed=r.type==IntakeType::Material && j.stage==JobStage::Review && !j.mappingConfirmed;
            ImGui::TextWrapped("%s",unconfirmed?"Confirm the texture assignments to import.":j.detail.empty()?JobNames[int(j.stage)]:j.detail.c_str());
        }
    });
    ImGui::Separator();
    if(std::exchange(j.cancelPreview,false)){
        CancelImport(j);
        FinishImport(j);
        return;
    }
    if(draft){
        ImGui::BeginDisabled(!editing || (!j.candidates.empty() && std::ranges::any_of(j.ambiguous,[](bool b){return b;})));
        if(D::Button("Prepare preview",D::ButtonKind::Primary)){r.textureCandidates=j.candidates;j.stage=JobStage::Queued;j.detail.clear();j.cancel->store(false);}
        ImGui::EndDisabled();
    }else if(j.stage==JobStage::Review){
        ImGui::BeginDisabled(!editing || j.imageFailed || (r.type==IntakeType::Material && !j.mappingConfirmed));
        if(D::Button(copy?"Create project copy":r.type==IntakeType::Material?"Create material":"Import asset",D::ButtonKind::Primary)){
            j.returnWhenPublished=true;Publish(j);
        }
        ImGui::EndDisabled();
        NextImportControl("Edit settings");if(D::Button("Edit settings")){ReleaseDependencies(j);ResetReview(j);j.stage=JobStage::Draft;}
    }else if(j.stage==JobStage::Completed){
        if(D::Button("Show in Browser",D::ButtonKind::Primary))OpenResult(j,false);
        if(r.type!=IntakeType::Texture){NextImportControl("Open Editor");if(D::Button("Open Editor"))OpenResult(j,true);}
    }else ImGui::TextDisabled("%s",JobNames[int(j.stage)]);
    if(!IsTerminal(unsigned(j.stage))){
        NextImportControl("Cancel job");if(D::Button("Cancel job")){
            CancelImport(j);
            FinishImport(j);
        }
    }else if(j.stage!=JobStage::Completed){NextImportControl("Return");if(D::Button("Return"))RestoreWorkspace(j.returnTo);}
}
