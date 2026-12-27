// Included in ProjectAssetBrowser.cpp. Workers own source reads and CPU
// products. This state advances only on the document's publication thread.
void ProjectContent::State::BeginReload(std::vector<SceneAssetRef> targets, bool manual)
{
    if (reload || targets.empty()) return;
    reload = std::make_unique<Reload>();
    auto& request = *reload->work;
    request.targets = std::move(targets);
    request.project = doc.Project();
    request.manual = manual;
    request.meshWork.directory = thumbs.DerivedDirectory("DerivedMeshes-v1");
    request.textures = thumbs.DerivedDirectory("DerivedTextures-v1");
    if (manual && request.targets.size()==1) {
        const auto& uri=request.targets.front().uri;
        reload->previewOnly=!doc.MaterialAssets().materials.contains(uri) &&
            !doc.MaterialAssets().textures.contains(uri) && !doc.ModelAssets().models.contains(uri);
    }
    if (!reload->previewOnly) request.bake = doc.AssetBakeInputs();
    reloadTask = {};
    reloadTask.label = request.targets.size()==1 ? "Reload " + Utf8(PathFromUtf8(request.targets.front().uri).stem()) :
        std::format("Reload {} changed assets",request.targets.size());
    reloadTask.progress = {TaskState::Queued,0,0,0,true};
    reloadTask.detail = "Checking project sources";
    retryAssets = request.targets;
    retrySource = manual;
    for (const auto& ref : request.targets) {
        changedAssets.erase(ref.uri);
        if (!ref.id || !ref.uri.starts_with("project://Assets/")) {
            FinishReload(TaskState::Failed,"Shared assets are read-only. Make a project copy first.");
            return;
        }
        if (!reload->previewOnly) unresolvedAssets[ref.uri]=ref;
    }
    reload->revision = doc.Revision();
}

void ProjectContent::State::ReloadChanges()
{
    std::vector<SceneAssetRef> targets;
    for (const auto& [uri,ref] : changedAssets)
        if (!uri.ends_with(".gemodel") && targets.size()<64) targets.push_back(ref);
    // Model metadata is its own atomic package and may require an explicit
    // reimport. It never participates in a texture/material commit.
    if (targets.empty() && !changedAssets.empty()) targets.push_back(changedAssets.begin()->second);
    BeginReload(std::move(targets),false);
}

void ProjectContent::State::FinishReload(TaskState state, std::string detail)
{
    auto job = std::move(reload);
    job->work->cancel.store(true);
    job->upload.reset();
    for (auto handle : job->created)
        if (!doc.Resources().RetireProjectImage(handle)) ++job->retirementErrors;
    for (auto handle : job->work->reimport.replacements)
        if (!doc.Resources().RetireProjectMesh(handle)) ++job->retirementErrors;
    auto& progress = reloadTask.progress;
    progress.state = state;
    progress.cancelable = false;
    if (state == TaskState::Failed) {
        reloadTask.diagnostic = detail;
        reloadTask.detail = "The previous version is still active.";
    } else reloadTask.detail = std::move(detail);
    if (state == TaskState::Completed) progress.completed = progress.total;
    if (job->retirementErrors)
        reloadTask.diagnostic+=" Resources could not retire. Close and reopen the scene before further edits.";
    if (auto& log = Log::GetCoreLogger()) {
        const auto memory=GpuMemoryCharge::Usage();
        log->info("Asset reload {} state={} images={} cache={} stored={} uploaded={} duration_ms={:.2f} "
                  "managed={} textures={} refused={} retirement_errors={} {} {}",
            reloadTask.label,int(state),job->image,job->hits,job->writes,job->transferred,
            std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-job->start).count(),
            memory.live,memory.byKind[size_t(GpuMemoryKind::Texture)],memory.refused,job->retirementErrors,
            reloadTask.detail,reloadTask.diagnostic);
    }
}

Result<bool> ProjectContent::State::UploadImage()
{
    auto& job = *reload;
    auto& picture = *job.work->picture;
    auto& record = picture.record;
    auto& pixels = picture.image;
    auto& cache = job.next;
    auto& resources = doc.Resources();
    auto fail = [&](std::string reason) {
        return std::unexpected(Project::Error{ErrorCode::Limit,{},std::move(reason)});
    };
    if (job.previewOnly) {
        job.hits+=picture.derived.baseHit;
        job.writes+=picture.derived.baseStored;
        job.work->picture.reset();
        reloadTask.progress.completed=unsigned(++job.image);
        reloadTask.progress.reused=unsigned(job.hits);
        return true;
    }
    auto existing = std::ranges::find_if(cache.textures,[&](const auto& pair) {
        const auto& other = pair.second;
        if (other.digest != pixels.digest || !DerivedTexture::SamePixels(other.record,record)) return false;
        auto view=resources.ProjectImageView(other.handle);
        return view && view->Revision()==other.residentRevision;
    });
    MaterialCache::Image result;
    if (existing != cache.textures.end()) {
        result=existing->second;
        if (record.Sampling().UsesBorder2D())
            if (auto ready=resources.PrepareProjectImageBorder(result.handle); !ready)
                return fail(DescribeSceneResourceError(ready.error()));
        result.record=record;
    } else {
        if (!job.upload) {
            Asset::TextureDesc d;
            d.width=pixels.image.width;
            d.height=pixels.image.height;
            d.colorSpace=record.colorSpace;
            d.mips=record.mips;
            d.orientation=record.orientation;
            d.format=pixels.format;
            auto staging=Asset::StagedRgbaUpload::Begin(d);
            if (!staging) return fail(std::string(staging.error().message));
            job.upload.emplace(std::move(*staging));
        }
        const auto stride=pixels.Stride();
        auto data=pixels.Pixels().subspan(size_t(job.upload->Rows())*stride);
        if (!data.empty()) {
            const auto count=std::min(data.size(),std::max(size_t{1},size_t{4u<<20}/stride)*stride);
            auto sent=job.upload->Append(data.first(count));
            if (!sent) return fail(std::string(sent.error().message));
            job.transferred+=count;
            reloadTask.detail=std::format("Uploading {}   {} / {} rows",record.name,job.upload->Rows(),pixels.image.height);
            return false;
        }
        auto complete=job.upload->Finish();
        if (!complete) return fail(std::string(complete.error().message));
        job.upload.reset();
        auto installed=resources.PublishProjectImage(std::move(*complete));
        if (!installed) return fail(DescribeSceneResourceError(installed.error()));
        job.created.push_back(*installed);
        auto view=resources.ProjectImageView(*installed);
        if (!view) return fail(DescribeSceneResourceError(view.error()));
        result={record,std::move(pixels.revision),*installed,pixels.digest,view->Revision(),picture.derived.backing};
        ++cache.uploads;
    }
    cache.textures.insert_or_assign(picture.ref.uri,std::move(result));
    job.hits+=picture.derived.baseHit;
    job.writes+=picture.derived.baseStored;
    job.work->picture.reset();
    ++job.image;
    reloadTask.progress.completed=unsigned(job.image);
    reloadTask.progress.reused=unsigned(job.hits);
    return true;
}

Result<void> ProjectContent::State::PlanBindings()
{
    auto& job=*reload;
    auto& work=*job.work;
    for (const auto& [uri, record] : work.materials) {
        auto existing=job.next.materials.find(uri);
        if (existing==job.next.materials.end()) return work.Conflict({},"The material was retired.");
        if (existing->second.record.id!=record.id) return work.Conflict({},"Material identity changed.");
        for (const auto& slot : existing->second.record.bindings)
            if (slot) job.detached.insert(slot->asset.uri);
        existing->second.record=record;
    }
    // Only a binding removed by this edit can lose its document claim.
    // Check unaffected materials too, including defaults and overrides.
    if (!job.detached.empty()) {
        for (const auto& [uri, entry] : job.next.materials)
            for (const auto& slot : entry.record.bindings)
                if (slot) job.detached.erase(slot->asset.uri);
        // A single save can change an image and remove its last binding.
        // Skip that work before allocating any staging memory. Keep the old
        // image available for exact alias reuse until the new bindings exist.
        std::erase_if(work.images,[&](const auto& ref) { return job.detached.contains(ref.uri); });
    }
    return {};
}

Result<void> ProjectContent::State::BindReload()
{
    auto& job=*reload;
    auto& work=*job.work;
    for (auto& [uri, entry] : job.next.materials) {
        const auto& record=entry.record;
        if (!work.materials.contains(uri) && !std::ranges::any_of(record.bindings,[&](const auto& slot) {
            return slot && std::ranges::contains(work.images,slot->asset);
        })) continue;
        auto desc=BindPreparedMaterial(doc.Project(),record,doc.Resources(),job.next);
        if (!desc) return std::unexpected(desc.error());
        job.bindings.emplace_back(entry.handle,std::move(*desc));
        if (!work.materials.contains(uri)) job.touched.push_back({record.id,uri});
    }
    for (const auto& uri : job.detached) {
        auto node=job.next.textures.extract(uri);
        if (!node) continue;
        SceneAssetRef ref{node.mapped().record.id,uri};
        if (!std::ranges::contains(job.touched,ref)) job.touched.push_back(std::move(ref));
    }
    // Distinct assets can share an identical image.
    for (const auto& [uri, old] : job.original.textures) {
        auto next=job.next.textures.find(uri);
        if (next!=job.next.textures.end() && next->second.handle==old.handle) continue;
        if (!std::ranges::contains(job.retire,old.handle) &&
            std::ranges::none_of(job.next.textures,[&](const auto& entry){return entry.second.handle==old.handle;}))
            job.retire.push_back(old.handle);
    }
    return {};
}

Result<void> ProjectContent::State::CommitReload()
{
    auto& job=*reload;
    auto& work=*job.work;
    auto& cache=doc.MaterialAssets();
    if (work.model) {
        auto& model=*work.model;
        // Windows cannot replace an open destination. Keep all source
        // pins. Wire::Write checks the descriptor bytes just before rename.
        if (work.reimport.save) work.pins.front().reset();
        auto done=doc.ReloadModel(model,work.reimport);
        if (!done) return done;
        job.published=true;
        const auto& emitted=work.reimport.emitted;
        if (!emitted.empty() && emitted.size()<=65536) {
            auto bytes=std::as_bytes(std::span(emitted));
            if (auto digest=DerivedTexture::DigestBytes(bytes)) ownModelSave=AssetReload::Source{work.inputs.front().path,*digest};
        }
        if (doc.ModelAssets().pendingImport && doc.ModelAssets().pendingImport->uri==work.targets.front().uri)
            doc.ModelAssets().pendingImport.reset();
    } else if (!job.previewOnly) {
        // Scene revision alone does not cover direct asset authoring. A same-
        // size edit to a different binding must never be lost by the swap.
        if (cache!=job.original)
            return work.Conflict({},"Assets changed while preparing the replacement. Retry with the current scene.");
        auto committed=doc.Resources().ReplaceProjectMaterials(job.bindings);
        if (!committed) return work.Conflict({},DescribeSceneResourceError(committed.error()));
        // Swap only after every dependent material has a valid replacement.
        cache.textures.swap(job.next.textures);
        cache.materials.swap(job.next.materials);
        cache.uploads=job.next.uploads;
        job.created.clear();
        job.published=true;
        for (auto handle : job.retire)
            if (!doc.Resources().RetireProjectImage(handle)) ++job.retirementErrors;
        for (const auto& uri : job.detached) {
            changedAssets.erase(uri);
            unresolvedAssets.erase(uri);
        }
    }
    work.pins.clear();
    for (const auto& ref : work.targets) unresolvedAssets.erase(ref.uri);
    if (!work.bake.empty())
        doc.SetAssetInputsCurrent(work.bakeMatches && changedAssets.empty() && unresolvedAssets.empty());
    reloadRedraw=true;
    for (const auto& ref : job.touched) {
        thumbs.Invalidate(ref,!job.previewOnly && !job.detached.contains(ref.uri));
        textureInfo.erase(ref.uri);
        if (selected && selected->ref==ref && !dirty) {
            auto item=*selected;
            Select(item);
        }
        if (material && !material->dirty && material->item.ref==ref &&
            work.materials.contains(ref.uri) && material->saved!=work.materials.at(ref.uri)) {
            auto item=material->item;
            const bool visible=workspace;
            LoadMaterial(item);
            workspace=visible;
        }
    }
    ++generation;
    return {};
}

Result<bool> ProjectContent::State::AdvanceReload()
{
    using Step=Reload::Step;
    using namespace std::chrono_literals;
    auto& job=*reload;
    auto work=job.work;
    auto& task=reloadTask;
    auto& progress=task.progress;
    auto run=[&](auto fn, size_t bytes)->Result<bool> {
        if (!job.result.valid()) {
            auto request=std::make_shared<std::packaged_task<Result<void>()>>([work,fn]{return fn(*work);});
            if (!thumbs.ScheduleAuthoring([request]{(*request)();},bytes)) {
                if (!thumbs.Queue()) return work->Conflict({},"Asset processing is unavailable.");
                return false;
            }
            job.result=request->get_future();
            progress.state=TaskState::Running;
            return false;
        }
        if (job.result.wait_for(0s)!=std::future_status::ready) return false;
        auto done=job.result.get();
        if (!done) return std::unexpected(done.error());
        return true;
    };
    switch (job.step) {
    case Step::Read: {
        auto done=run([](AssetReload& r){return r.Plan();},DefaultModelRequestBytes);
        if (!done || !*done) return done;
        job.touched=work->targets;
        if (work->model) {
            auto& model=*work->model;
            auto found=doc.ModelAssets().models.find(model.uri);
            const bool geometry=found!=doc.ModelAssets().models.end() &&
                (work->reimport.save || found->second.record.geometryKey!=model.geometryKey);
            job.step=geometry?Step::Mesh:Step::Verify;
            work->reimport.replacements.reserve(model.model.meshes.size());
            task.unit="Meshes";
            progress.total=geometry?unsigned(model.model.meshes.size()):0;
            if (!geometry && found!=doc.ModelAssets().models.end() && found->second.record.defaults==model.defaults)
                task.detail="Model inputs unchanged";
        } else {
            if (!job.previewOnly) {
                job.original=doc.MaterialAssets();
                job.next=job.original;
                if (auto plan=PlanBindings(); !plan) return std::unexpected(plan.error());
            }
            for (const auto& [uri,record] : work->materials)
                for (const auto& slot : record.bindings) if (slot && !job.next.textures.contains(slot->asset.uri) &&
                    !std::ranges::contains(work->images,slot->asset)) work->images.push_back(slot->asset);
            job.created.reserve(work->images.size());
            progress.total=unsigned(work->images.size());
            task.unit="Images";
            job.step=Step::Decode;
        }
        break;
    }
    case Step::Decode: {
        if (job.image==work->images.size()) { job.step=job.previewOnly?Step::Verify:Step::Bind; break; }
        task.detail="Preparing " + Utf8(PathFromUtf8(work->images[job.image].uri).stem());
        auto done=run([index=job.image](AssetReload& r){return r.Decode(index);},work->imageBudget);
        if (!done || !*done) return done;
        job.step=Step::Upload;
        break;
    }
    case Step::Upload: {
        auto done=UploadImage();
        if (!done || !*done) return done;
        job.step=Step::Decode;
        break;
    }
    case Step::Mesh: {
        auto& meshes=work->model->model.meshes;
        if (job.mesh==meshes.size()) { job.step=Step::Verify; break; }
        task.detail="Uploading mesh " + meshes[job.mesh].name;
        auto& geometry=meshes[job.mesh].geometry;
        auto published=doc.Resources().PublishProjectMesh(std::move(*geometry));
        if (!published) return work->Conflict({},DescribeSceneResourceError(published.error()));
        geometry.reset();
        work->reimport.replacements.push_back(published->handle);
        progress.completed=unsigned(++job.mesh);
        break;
    }
    case Step::Bind: {
        auto ready=BindReload();
        if (!ready) return std::unexpected(ready.error());
        job.step=Step::Programs;
        break;
    }
    case Step::Programs: {
        if (job.shader==job.bindings.size()) { job.step=Step::Verify; break; }
        task.detail=std::format("Checking shaders   {} / {} materials ready",job.shader,job.bindings.size());
        auto ready=doc.Resources().PrepareMaterialPrograms(job.bindings[job.shader].second,
            !doc.ViewSettings().NeedsIndirectReceiver());
        if (!ready) return work->Conflict({},DescribeSceneResourceError(ready.error()));
        if (*ready) ++job.shader;
        break;
    }
    case Step::Verify: {
        task.detail="Verifying sources and baked lighting";
        auto done=run([](AssetReload& r){return r.Verify();},DefaultModelRequestBytes);
        if (!done || !*done) return done;
        job.step=Step::Commit;
        [[fallthrough]];
    }
    case Step::Commit: {
        auto committed=CommitReload();
        if (!committed) return std::unexpected(committed.error());
        return true;
    }
    }
    return false;
}

void ProjectContent::State::PollReload(bool editing)
{
    using namespace std::chrono;
    auto events=watch.Poll();
    if(const auto& view=doc.ViewSettings();!events.Empty() && view.directionalLightmap &&
       (view.lightingQuality!=Project::LightingQuality::Standard || view.directionalLightmap->analyticIndirect) &&
       (events.Contains(view.LightingUri()) || events.Contains(view.directionalLightmap->uri))){
        doc.RecheckLightingFiles();
        reloadRedraw=true;
    }
    if (ownModelSave && !events.Empty()) {
        // Suppress just our small metadata write, and only on byte identity.
        // Concurrent source changes and overflow still go through the watcher.
        auto key=ownModelSave->path.lexically_relative(doc.Project().Root()).generic_wstring();
        if (events.names.contains(key)) {
            if (DerivedTexture::SourceDigest(ownModelSave->path,65536,{})==ownModelSave->digest)
                events.names.erase(key);
            ownModelSave.reset();
        }
    }
    bool superseded=false;
    events.Visit(doc,[&](const SceneAssetRef& ref) {
        if (!ref.uri.starts_with("project://Assets/")) return;
        changedAssets[ref.uri]=ref;
        if (reload && std::ranges::contains(retryAssets,ref)) superseded=true;
        quietUntil=steady_clock::now()+milliseconds(350);
    });
    if (!events.Empty() && !changedAssets.empty()) {
        // The active generation can be retained, but disk inputs now need
        // verification before its bake can be claimed as current.
        doc.SetAssetInputsCurrent(false);
        reloadRedraw=true;
    }
    if (reload && (superseded || !editing || reload->work->cancel.load())) {
        if (superseded)
            for (const auto& ref : retryAssets) changedAssets[ref.uri]=ref;
        FinishReload(TaskState::Canceled,superseded ? "Superseded by a newer save." : "Canceled. Previous version retained.");
        return;
    }
    if (!editing || !doc.Resources().Publication().CanPublish()) return;
    if (!reload && autoReload && !changedAssets.empty() && steady_clock::now()>=quietUntil) ReloadChanges();
    if (!reload) return;
    if (reload->revision!=doc.Revision()) {
        FinishReload(TaskState::Failed,"The document changed during processing. Retry to use the current inputs.");
        return;
    }
    for (const auto& ref : retryAssets) {
        if ((dirty && selected && selected->ref==ref) ||
            (material && material->dirty && material->item.ref==ref) ||
            (modelDoc && modelDoc->request.item.ref==ref)) {
            FinishReload(TaskState::Failed,"Save or revert the affected draft and close its model workspace before retrying.");
            return;
        }
    }
    try {
        auto done=AdvanceReload();
        if (!done) {
            auto detail=done.error().detail;
            if (!done.error().path.empty()) detail+="  "+Utf8(done.error().path);
            FinishReload(TaskState::Failed,std::move(detail));
        } else if (*done) {
            const auto& work=*reload->work;
            auto message=work.model ? std::format("Model ready. {} of {} mesh products from cache.",
                work.meshWork.hits,work.meshWork.requests) :
                std::format("Bindings checked {}    Upload {:.1f} MiB    Cache writes {}",
                    reload->bindings.size(),double(reload->transferred)/1048576.,reload->writes);
            if (reload->previewOnly && !work.model) message="Source checked. Preview invalidated.";
            if (!work.bake.empty() && !work.bakeMatches) message+=" Baked lighting is out of date.";
            FinishReload(TaskState::Completed,std::move(message));
        }
    } catch (const std::exception& ex) {
        if (!reload) throw;
        if (reload->published) {
            reloadRedraw=true;
            reloadTask.diagnostic=ex.what();
            FinishReload(TaskState::Completed,"Asset updated. Refresh the browser to see the new preview.");
        } else FinishReload(TaskState::Failed,ex.what());
    }
}

bool ProjectContent::PollAssetChanges(bool editing)
{
    state->PollReload(editing);
    return std::exchange(state->reloadRedraw,false);
}

bool ProjectContent::OpeningAssetsChanged() { return state->watch.Changed(state->doc); }

void ProjectContent::CancelAssetChanges()
{
    if (state->reload) state->FinishReload(TaskState::Canceled,"Canceled for scene change.");
}

void ProjectContent::DrawAssetDiagnostics()
{
    auto& s=*state;
    if (!ImGui::TreeNodeEx("Asset hot reload", ImGuiTreeNodeFlags_SpanAvailWidth)) return;
    if (s.watch.Available()) ImGui::Checkbox("Reload project assets automatically",&s.autoReload);
    else ImGui::TextWrapped("File notifications unavailable. Use Reload asset on a project card.");
    ImGui::TextWrapped("Watches live project materials, textures and model packages. Use Reimport source for new model revisions.");
    ImGui::TextDisabled("%zu changed assets waiting",s.changedAssets.size());
    if (!s.changedAssets.empty() && !s.reload && D::Button("Reload changes",D::ButtonKind::Compact)) s.ReloadChanges();
    if (!s.unresolvedAssets.empty() && !s.reload) {
        ImGui::TextWrapped("%zu updates were not applied. The previous versions are still active.",s.unresolvedAssets.size());
        if (D::Button("Retry unapplied changes",D::ButtonKind::Compact)) {
            for (const auto& entry : s.unresolvedAssets) s.changedAssets.insert(entry);
            s.ReloadChanges();
        }
    }
    if (!s.reloadTask.label.empty()) {
        ImGui::TextWrapped("%s",s.reloadTask.label.c_str());
        ImGui::TextWrapped("%s",s.reloadTask.detail.c_str());
        if (!s.reloadTask.diagnostic.empty()) ImGui::TextWrapped("%s",s.reloadTask.diagnostic.c_str());
    }
    ImGui::TreePop();
}

void ProjectContent::State::CancelImport(ImportJob& job)
{
    ReleaseDependencies(job);
    job.cancel->store(true);
    job.pending.reset();
    if (job.stage!=JobStage::Preparing && job.stage!=JobStage::Verifying) {
        ResetReview(job);
        job.stage=JobStage::Cancelled;
    }
}

std::vector<BackgroundTask> ProjectContent::AssetTasks()
{
    auto& s=*state;
    std::vector<BackgroundTask> tasks;
    if (!s.reloadTask.label.empty()) {
        auto& task=tasks.emplace_back(s.reloadTask);
        if (s.reload) {
            task.cancelLabel="Cancel reload";
            task.cancel=[stop=s.reload->work]{stop->cancel.store(true);};
        } else if (!s.retryAssets.empty() && (task.progress.state==TaskState::Failed || task.progress.state==TaskState::Canceled)) {
            task.retry=[&s]{s.BeginReload(s.retryAssets,s.retrySource);};
        }
    }
    using Stage=State::JobStage;
    for (auto& job : s.jobs) {
        const auto stage=job.stage;
        if (stage==Stage::Draft || stage==Stage::Included) continue;
        const bool done=stage==Stage::Completed;
        const bool canceled=stage==Stage::Cancelled;
        const bool failed=stage==Stage::Failed;
        if ((done || canceled) && &job!=&s.jobs.back()) continue;
        auto& task=tasks.emplace_back();
        task.label="Import "+job.request.name;
        task.unit="Steps";
        task.detail=job.detail.empty()?JobNames[int(stage)]:job.detail;
        if (job.meshRequests)
            task.detail+=std::format("   Mesh cache {} / {}",job.meshHits,job.meshRequests);
        auto& progress=task.progress;
        progress.state=done?TaskState::Completed:canceled?TaskState::Canceled:failed?TaskState::Failed:
            stage==Stage::Review?TaskState::Waiting:stage==Stage::Queued?TaskState::Queued:TaskState::Running;
        progress.total=2;
        progress.completed=done?2u:(stage==Stage::Review || stage==Stage::Verifying)?1u:0u;
        if (done && job.meshRequests) {
            task.unit="Mesh products";
            progress.completed=progress.total=job.meshRequests;
            progress.reused=job.meshHits;
        }
        if (stage==Stage::Review) task.detail="Waiting for import review. "+task.detail;
        if (failed) { task.diagnostic=job.detail; task.detail="The asset was not imported."; }
        if (canceled) task.detail="Canceled before publication.";
        if ((failed || canceled) && !job.folder) {
            task.retry=[&s,&job]{
                s.ResetReview(job);
                job.pending.reset();
                job.cancel=std::make_shared<std::atomic_bool>(false);
                job.detail.clear();
                job.verified=false;
                job.stage=Stage::Queued;
            };
        } else if (!done && !canceled && !failed && !job.folder) {
            progress.cancelable=true;
            task.cancelLabel="Cancel import";
            task.cancel=[&s,&job]{s.CancelImport(job);};
        }
    }
    return tasks;
}
