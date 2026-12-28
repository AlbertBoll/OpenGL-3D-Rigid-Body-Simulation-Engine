// This view borrows the unpublished scene, the single primary target and the
// normal frame scheduler. Only its observation camera and UI snapshot survive
// a tick. It never edits, serializes, picks or simulates the document.
struct ProjectEditorHost::OpeningViewport : SceneViewport
{
    SceneWorkspace startup;
    FrameSubmissionDesc::OpeningPrograms replay;
    std::optional<SceneTransferBoundary> trialBoundary;
    bool serviceInput{};
    // Only after irreversible handoff, or the cancellation fence and
    // worker drain. The suspended document outlives its scene/UI clients.
    std::unique_ptr<SceneDocument> retiring;

    bool FinishRetirement()
    {
        if(!retiring)return true;
        {
            OpeningTrace::Scope timer{"retire-images"};
            const auto deadline=Clock::now()+std::chrono::milliseconds(3);
            auto& images=retiring->MaterialAssets().textures;
            while(!images.empty()){
                const auto handle=images.begin()->second.handle;
                // Multiple texture documents can name one physical image.
                // Registry ownership, leases and fences still govern release.
                if(!retiring->Resources().RetireProjectImage(handle))break;
                std::erase_if(images,[handle](const auto& entry){return entry.second.handle==handle;});
                if(Clock::now()>=deadline)return false;
            }
        }
        // The ordinary owner destructor handles the rest, including images
        // in use by other services and any that could not be retired early.
        OpeningTrace::Scope timer{"retire-document"};
        retiring.reset();
        return true;
    }
    std::optional<OpenRequest> returnOnFailure;
    std::array<EditorViewportPixelSize,4> panelPixels{};
    ImRect image,overlayRect;
    ImGuiID viewportId{};
    bool hasPane{}, canNavigate{};
    BackgroundTask operation;
    std::vector<BackgroundTask> tasks;

    void SetOverlayBounds(ImVec2 origin,ImVec2 size,float toolbar)
    {
        hasPane=true;
        viewportId=ImGui::GetWindowViewport()->ID;
        overlayRect={{origin.x,origin.y+toolbar},{origin.x+size.x,origin.y+size.y}};
    }

    std::optional<SavedWorkspace> saved;
    CameraBookmark home{};
    std::string activity, diagnostic;
    bool expanded{}, planned{}, balanced{}, preparingAssets{}, preparingSurfaces{}, viewReady{};
    size_t verifiedBytes{}, surfaceBytes{};
    bool coverage{}, programs{}, bound{}, earlyLights{}, lightsReady{}, receiversReady{};
    bool initialized{}, moved{}, dirty{}, drew{}, displayed{}, reported{}, overlay{}, tracedDetails{};
    bool direct{}, environment{}, checkedBake{}, baked{}, wantsBake{}, hasProbe{};
    size_t skies{}, readySkies{};
    size_t geometry{}, totalGeometry{}, textures{}, totalTextures{}, surfaces{}, totalSurfaces{};
    size_t cached{}, cachedMeshes{}, meshRequests{}, transferred{}, draws{}, visibleDraws{}, neutralDraws{}, shadowDraws{}, maps{};
    size_t lastGeometry{}, lastSurfaces{}, navigation{}, submittedNavigation{}, lastSky{};
    std::uint64_t triangles{};
    MaterialHandle neutral{};
    bool materialDraw{}, textureDraw{}, materialPresented{}, texturePresented{};
    Clock::time_point inputTime{}, submittedInput{};
    double cost{};

    void Observe(const SceneOpening& job)
    {
        planned = job.planned;
        balanced = job.balanced;
        preparingAssets = job.preparingAssets;
        preparingSurfaces = job.preparingSurfaces;
        if (const auto slice=job.doc->OpeningPreviewWork()) {
            verifiedBytes = slice->verifiedBytes;
            surfaceBytes = slice->totalBytes;
        }
        viewReady = job.viewReady;
        programs = job.programsReady;
        coverage = job.coverageReady;
        bound = job.boundScene;
        neutral = job.preview.neutral;
        geometry = job.geometryCount;
        totalGeometry = job.geometryTotal;
        textures = job.imagesReady;
        totalTextures = job.plan.inventory.imageOrder.size();
        totalSurfaces = job.plan.inventory.materials.size();
        surfaces = totalSurfaces ? job.doc->MaterialAssets().materials.size() -
            job.doc->MaterialAssets().materials.count("engine://materials/default") : 0;
        cached = job.baseHits + job.residentImages;
        cachedMeshes = job.meshHits;
        meshRequests = job.meshRequests;
        transferred = job.transferredImageBytes;
        wantsBake = bool(job.doc->ViewSettings().directionalLightmap);
        hasProbe = job.doc->ViewSettings().iblEnabled && job.doc->ViewSettings().localProbe && job.doc->ViewSettings().localProbe->Active();
        if (job.hierarchyReady) skies = job.doc->PendingSkies().size();
        if (job.editorView) view = job.editorView;
    }

    void Navigate(bool reset)
    {
        const auto& io = ImGui::GetIO();
        const auto delta = io.MouseDelta;
        const bool look = ImGui::IsMouseDown(ImGuiMouseButton_Right);
        const bool pan = ImGui::IsMouseDown(ImGuiMouseButton_Middle);
        if (reset) {
            SetPose(home);
            moved = false;
        } else {
            auto pose = Bookmark();
            const float dt = std::min(io.DeltaTime, .05f);
            const float speed = (io.KeyShift ? 16.f : 4.f) * dt;
            const auto axis = [](ImGuiKey positive, ImGuiKey negative) {
                return float(ImGui::IsKeyDown(positive)) - float(ImGui::IsKeyDown(negative));
            };
            Vec3f advance{};
            if (look) advance = speed * Vec3f(axis(ImGuiKey_D, ImGuiKey_A), axis(ImGuiKey_E, ImGuiKey_Q),
                                               axis(ImGuiKey_S, ImGuiKey_W));
            if (pan) advance += Vec3f(-delta.x, delta.y, 0) * (.005f / D::DisplayScale());
            const bool turning = look && (delta.x || delta.y);
            if (!turning && advance == Vec3f(0) && !io.MouseWheel) return;
            if (pose.projection == Projection::Orthographic)
                pose.height = std::clamp(pose.height * std::pow(.85, double(io.MouseWheel)), .001, 1.e7);
            else advance.z -= io.MouseWheel * (io.KeyShift ? 2.f : .5f);
            const float scale = .0035f / D::DisplayScale();
            if (turning) {
                pose.pitch = std::clamp(pose.pitch + delta.y * scale, -1.554f, 1.554f);
                pose.yaw += delta.x * scale;
            }
            const Quat orientation(Vec3f(-pose.pitch, -pose.yaw, 0.f));
            pose.position += (orientation * pose.offset) * advance;
            pose.pivot = pose.position + orientation * Vec3f(0, 0, -pose.distance);
            SetPose(pose);
            moved = true;
        }
        if (!dirty) inputTime = Clock::now();
        dirty = true;
        ++navigation;
    }
};

void ProjectEditorHost::RenderOpeningViewport()
{
    OpeningTrace::Scope timer{"preview-render"};
    auto& p = *progress;
    if (!p.view || !p.coverage || !p.geometry || !p.resolutionError.empty() || IsRenderingSuspended()) return;
    auto& doc = preparing ? *preparing->doc : *pendingSession->document;
    auto& submission = preparing ? *preparing->submission : pendingSession->submission;
    const auto& settings = doc.ViewSettings();
    const auto skyGeneration = doc.SkyGeneration();
    if (p.completedColor && !p.dirty && p.lastGeometry == p.geometry && p.lastSurfaces == p.surfaces &&
        p.direct == p.lightsReady && p.lastSky == skyGeneration && (!p.lightsReady || !p.receiversReady || p.checkedBake || !p.wantsBake)) return;
    const auto start = Clock::now();
    auto& color = *m_RenderTarget;
    auto refuse = [&](std::string reason) {
        p.completedColor = {};
        p.resolutionError = "Preview unavailable. " + reason;
        if (auto& log = Log::GetCoreLogger()) log->warn("{}", p.resolutionError);
        TraceOpening("preview-unavailable");
    };
    if (!p.initialized) {
        // On a switch the old view is fenced and its caches have retired.
        // Reuse its storage, including picking. On startup grow the empty
        // primary target once, within the same view budget as the final draw.
        if (!color) {
            const auto size = p.pixels;
            if (!size.Width || !size.Height || size.Width > 8192 || size.Height > 8192) return;
            const auto bytes = ViewTargetBytes(color, size.Width, size.Height, settings.samples);
            if (bytes > GpuMemoryCharge::Forecast().available) return;
            if (auto allowed = CheckViewAllocation(bytes); !allowed) { refuse(allowed.error().message); return; }
            auto spec = color.Description();
            spec.Storage.Width = size.Width;
            spec.Storage.Height = size.Height;
            spec.Storage.Samples = settings.samples;
            auto pick = MousePickFrameBuffer::Create(size.Width, size.Height);
            if (!pick) { refuse(pick.error().message); return; }
            pick->SetSizeSource(TargetSizeSource::EditorViewport);
            if (auto changed = color.Reconfigure(spec); !changed) { refuse(changed.error().message); return; }
            *m_MousePickFrameBuffer = std::move(*pick);
            if (preparing) preparing->plan.views -= std::min<size_t>(preparing->plan.views, bytes);
        }
        if (session) {
            restoreViews = true;
            session->imageValid = session->pickValid = false;
        }
        if (auto configured = Session::ConfigureViews(*this, settings.samples, &settings, true); !configured) {
            refuse(configured.error().message);
            return;
        }
        p.InitializeCamera(doc, p.diagnostic);
        if (!doc.Untitled() && p.saved && p.saved->mask && p.saved->project == doc.Project().file.generic_string() &&
            p.saved->scene == doc.Project().startupScene) p.SetPose(p.saved->saved[p.saved->active].pose);
        p.home = p.Bookmark();
        p.initialized = true;
        p.RequestExtent({unsigned(color.GetWidth()), unsigned(color.GetHeight())});
    }
    auto desc = p.initialLens;
    desc.exposureEV = p.lightsReady ? settings.exposureEV[0] : .5f;
    desc.toneMapping = settings.toneMapping[0];
    desc.position = p.camera.GetPosition();
    desc.orientation = glm::normalize(p.camera.GetOrientation() * p.navigationOffset);
    desc.visibleLayers &= settings.visibleLayers;
    desc.viewport.logicalOrigin = {};
    desc.viewport.logicalSize = {color.GetWidth(), color.GetHeight()};
    desc.viewport.pixelSize = {color.GetWidth(), color.GetHeight()};
    desc.viewport.framingPixelSize = desc.viewport.pixelSize;
    auto snapshot = CameraSnapshot::Create(desc);
    if (!snapshot) { refuse("Invalid camera bounds."); return; }
    auto camera = FrameCamera::FromSnapshot(p.view, *snapshot);
    submission.PrepareProjectLightView(camera);
    const auto splits = E::CameraCascadeSplits(settings.cascadeSplits, .1, 1000, desc.nearPlane, desc.farPlane)
        .value_or(settings.cascadeSplits);
    FrameSubmissionDesc targets{color, *m_MousePickFrameBuffer, *m_PointShadowFrameBuffer, *m_CascadeShadowFrameBuffer,
        {}, splits, float(desc.verticalFovRadians), float(color.GetWidth())/color.GetHeight(),
        float(desc.nearPlane), float(desc.farPlane)};
    constexpr Vec4f neutralBackground{.135f,.145f,.16f,1};
    targets.backgroundColor = &neutralBackground;
    targets.pickingEnabled = false;
    // A switch can borrow the primary target. Keep its layer across ink-free
    // previews. On startup stage the known grid attachment once transfers
    // have drained and the plan fits even with overlapping sky and shadows.
    targets.reserveOverlay = color.OverlayBytes() != 0;
    if (!targets.reserveOverlay && !session && pendingSession && p.earlyLights &&
        pendingSession->showGrid && !pendingSession->grid.empty() && color.IsLinearHdr() &&
        color.GetWidth() == int(p.pixels.Width) && color.GetHeight() == int(p.pixels.Height)) {
        const auto bytes = std::uint64_t(p.pixels.Width) * p.pixels.Height * color.GetSamples() *
                           FramebufferTexelBytes(FramebufferFormat::RGBA8);
        targets.reserveOverlay = bytes <= GpuMemoryCharge::Forecast().available && CheckViewAllocation(bytes);
    }
    targets.hideSkybox = true;
    targets.texelScaledPointShadows = true;
    targets.smoothPunctualFalloff = true;
    targets.projectShadowResolution = GetShadowQuality().resolution;
    targets.shadowByteBudget = settings.shadows.byteBudget;
    targets.shadowFilter = settings.shadowFilter;
    targets.externalShadowBytes = GetShadowQuality().memory.allocatedDepthBytes;
    if (p.lightsReady && pendingSession) {
        pendingSession->RefreshSceneEnvironment();
        auto sky = pendingSession->content.SkySampling();
        targets.skyDegrees = sky.x;
        targets.skyIntensity = sky.y * pendingSession->authoredSkyScale;
        targets.projectSkySrgb = pendingSession->authoredProjectSky;
        targets.hideSkybox = settings.background != BackgroundType::Skybox || !settings.skyVisible;
        if (settings.iblEnabled) targets.environmentLighting = pendingSession->authoredLighting.lock();
        targets.iblIntensity = sky.z;
        if (p.receiversReady && (settings.localProbe || settings.NeedsIndirectReceiver())) doc.ApplyLocalProbe(targets);
    }
    const DirectionalLightData inspection{p.view, 1, glm::normalize(Quat(desc.orientation) * Vec3f(.3f,-.55f,-1.f)),Vec3f(1),1.85f};
    FrameSceneInput input{doc.Scene(),doc.Resources(),submission,targets,p.picks,{&camera,1}};
    if (!p.lightsReady) input.extraction.inspectionLight = &inspection;
    struct Observation { OpeningViewport& viewport; const Project::MaterialCache& assets; };
    Observation observation{p,doc.MaterialAssets()};
    if (traceFirstFrame) {
        input.observationContext = &observation;
        input.observeFrame=[](void* data,const RenderFrame& frame) noexcept {
            auto& [view,assets]=*static_cast<Observation*>(data);
            view.neutralDraws=std::ranges::count(frame.Draws(),view.neutral,&DrawItem::material);
            view.materialDraw=view.textureDraw=false;
            if(view.texturePresented || !view.surfaces)return;
            // A decoded or uploaded image is not a visible textured draw.
            // Match authored handles in this camera's main visibility list.
            if(auto visible=RenderVisibility::Build(frame))for(auto i:visible->Main()){
                const auto handle=frame.Draws()[i].material;
                if(handle==view.neutral)continue;
                for(const auto& [uri,item]:assets.materials)if(item.handle==handle && item.record.id){
                    view.materialDraw=true;
                    for(const auto& slot:item.record.bindings)if(slot && assets.textures.contains(slot->asset.uri)){
                        view.textureDraw=true;
                        return;
                    }
                }
            }
        };
    }
    const auto display = color.Buffer(RenderTargetSurface::Display).StorageIdentity();
    ScheduledFrameStats stats;
    RenderContext context{*m_Window, *GetWindowManager(), &color, true};
    if (auto drawn = FrameScheduler::DrawView(context,&input,stats); !drawn) {
        refuse(DescribeScheduleError(drawn.error()));
        return;
    }
    if (auto recorded = p.RecordResolvedImage(color,display,p.extentGeneration); !recorded || !p.completedColor) {
        refuse(recorded ? "The resolved image changed." : recorded.error().message);
        return;
    }
    p.lastGeometry = p.geometry;
    p.lastSurfaces = p.surfaces;
    p.lastSky = skyGeneration;
    p.direct = p.lightsReady;
    p.environment = bool(targets.environmentLighting);
    p.checkedBake = p.receiversReady && p.lightsReady;
    p.baked = bool(targets.directionalLightmap);
    p.maps = targets.lightmapDraws.size();
    p.draws = stats.extraction.draws;
    p.visibleDraws = stats.submission.colorDraws;
    p.shadowDraws = stats.submission.shadowDraws;
    p.triangles = stats.submission.submittedTriangles;
    p.submittedNavigation = p.navigation;
    p.submittedInput = p.dirty ? p.inputTime : Clock::time_point{};
    p.cost = std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    p.dirty = false;
    p.drew = true;
}

void ProjectEditorHost::DrawOpeningImage(unsigned slot)
{
    auto& p=*progress;
    const auto a=ImGui::GetCursorScreenPos();
    const auto area=ImGui::GetContentRegionAvail();
    const ImVec2 b{a.x+area.x,a.y+area.y};
    ImGui::GetWindowDrawList()->AddRectFilled(a,b,IM_COL32(18,21,26,255));
    // Retain the outgoing document for rollback, but never put its last
    // resolve underneath the incoming scene's loading label.
    const auto size=p.completedPixels;
    p.image={a,b};
    p.canNavigate=false;
    if (p.completedColor && size.Width && size.Height) {
        const float scale=std::min(area.x/size.Width,area.y/size.Height);
        const float w=scale*size.Width,h=scale*size.Height;
        const ImVec2 origin{a.x+(area.x-w)*.5f,a.y+(area.y-h)*.5f};
        p.image={origin,{origin.x+w,origin.y+h}};
        ImGui::SetCursorScreenPos(origin);
        submittedViewportImages[slot]=p.completedColor;
        if (auto drawn=UI::FramebufferImage(submittedViewportImages[slot],w,h); !drawn)
            p.diagnostic=drawn.error().message;
        else {
            p.displayed=true;
            p.canNavigate=restoreDiagnostic.empty() && !confirmClose && p.activity.empty() && !cancelOpening;
        }
    }
    ImGui::SetCursorScreenPos(a);
    ImGui::Dummy(area);
}

void ProjectEditorHost::DrawOpeningStatus()
{
    auto& p=*progress;
    ImGui::SameLine();
    const bool recovering=!restoreDiagnostic.empty();
    const bool camera=p.completedColor && !recovering && !cancelOpening && !confirmClose && p.activity.empty();
    if (camera) {
        if (ImGui::SmallButton("Reset view")) p.Navigate(true);
        ImGui::SameLine();
    }
    const auto status=std::format("{}{}   /   {}{}",opening->recoveryNotice.empty() ? "" : opening->recoveryNotice+" ",operationLabel,
        recovering ? p.operation.detail : !p.completedColor ? p.operation.detail :
        p.direct ? "Scene lighting" : "Neutral lighting",
        camera ? "    Right drag + WASD to fly    /    Middle drag to pan    /    Wheel to zoom" : "");
    const auto pos=ImGui::GetCursorScreenPos();
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
    D::TextClipped(*ImGui::GetWindowDrawList(),pos,{pos.x+width,pos.y+ImGui::GetTextLineHeight()},
        status.c_str(),D::Font(),D::Ink);
    ImGui::Dummy({width,ImGui::GetTextLineHeight()});
    E::Tooltip(status.c_str());
}

void ProjectEditorHost::DrawOpeningSettings(const SceneDocument* doc)
{
    // The active GL targets may already belong to the incoming scene. Show
    // authored values, never effective settings sampled from the wrong view.
    if (!doc) { ImGui::TextDisabled("Reading scene settings..."); return; }
    const auto scene=SceneLabel(doc->Project().startupScene);
    D::Header("Scene settings",scene.c_str(),D::Icon::Settings);
    ImGui::TextWrapped("%s",session ? "Current scene (read-only)" : "Preview (read-only)");
    const auto& view=doc->ViewSettings();
    if (D::WorldSection("Environment",D::Icon::Environments,true)) {
        E::ReadOnly("Sky",view.skyVisible?"Visible":"Hidden");
        E::ReadOnly("Image-based lighting",view.iblEnabled?"Enabled":"Disabled");
    }
    if (D::WorldSection("Rendering",D::Icon::Materials,true)) {
        E::ReadOnly("Anti-aliasing",std::format("{}x MSAA",view.samples).c_str());
        E::ReadOnly("Texture filtering",std::format("{}x",view.anisotropy).c_str());
        E::ReadOnly("Shadows",ShadowQualityLabel(view.shadows.quality).data());
    }
}

void ProjectEditorHost::UpdateOpeningTasks()
{
    auto& p=*progress;
    const bool trial=session && session->awaitingOpeningView;
    const bool recovering=!restoreDiagnostic.empty();
    auto& operation=p.operation;
    operation={};
    operation.label = operationLabel;
    operation.progress = {TaskState::Running,0,0,0,!recovering && !confirmClose && !cancelOpening};
    if (operation.progress.cancelable) {
        operation.cancelLabel="Cancel";
        operation.cancel=[this] { cancelOpening=true; };
    }
    if (recovering) operation.detail = unwinding ? "Finishing pending transfers" :
        std::format("{} MiB left to restore",switchResidency ? switchResidency->ParkedBytes()>>20 : 0);
    else if (cancelOpening) operation.detail = "Stopping safely";
    else if (!p.activity.empty()) operation.detail = p.activity;
    else if (trial && p.replay.pending && shaderReload->Read().busy) operation.detail = "Preparing viewport shaders";
    else if (trial) operation.detail = "Checking the final viewport";
    else if (!p.planned) operation.detail = loadingStep <= 1 ? "Reading project" : loadingStep == 2 ?
        "Preparing renderer" : "Checking assets and memory";
    else if (!p.viewReady && p.surfaceBytes)
        operation.detail = std::format("Lighting verified   {} / {} MiB",p.verifiedBytes>>20,(p.surfaceBytes+1048575)>>20);
    else if (!p.viewReady && p.preparingAssets) operation.detail = "Preparing baked lighting";
    else if (!p.viewReady) operation.detail = "Preparing scene resources";
    else if (!p.balanced) operation.detail = std::format("Making room   {} MiB released",
        switchResidency ? switchResidency->ParkedBytes()>>20 : 0);
    else if (!p.resolutionError.empty()) operation.detail = p.resolutionError;
    else if (p.bound) operation.detail = p.direct ? "Preparing the environment" : "Preparing scene lighting";
    else if (!p.visibleDraws && p.totalGeometry) operation.detail = "Preparing visible geometry";
    else operation.detail = "Read-only until the scene is ready";
    const auto seconds = std::chrono::duration<double>(Clock::now()-operationStart).count();
    operation.diagnostic = std::format("{:.1f} s elapsed    {} MiB uploaded\nMeshes from cache   {} / {}\nImages reused   {}\n{}",
        seconds,p.transferred>>20,p.cachedMeshes,p.meshRequests,p.cached,recovering ? restoreDiagnostic : p.diagnostic);
    auto& tasks=p.tasks;
    tasks.clear();
    if (!recovering) {
        const auto count = [&](const char* name,size_t done,size_t total,bool active,size_t reused=0) {
            if (p.planned && !total) return;
            tasks.push_back(PreparationStep(name,total && done == total ? TaskState::Completed :
                active ? TaskState::Running : TaskState::Queued,done,total,reused));
        };
        count("Geometry",p.geometry,p.totalGeometry,p.preparingAssets);
        count("Textures",p.textures,p.totalTextures,p.preparingSurfaces,p.cached);
        count("Materials",p.surfaces,p.totalSurfaces,p.preparingSurfaces);
        const auto& shaders = shaderReload->Read();
        auto programs = PreparationStep("Shaders", p.replay.pending ? TaskState::Running : (trial || p.receiversReady) ? TaskState::Completed :
            p.programs ? TaskState::Waiting : TaskState::Running,0,0,0,p.programs && !p.receiversReady && !trial ? "View ready" : "");
        if (shaders.progress.total && shaders.progress.state == TaskState::Running) {
            programs.progress = shaders.progress;
            programs.detail = shaders.message;
        }
        programs.diagnostic = shaders.diagnostic;
        tasks.push_back(std::move(programs));
        tasks.push_back(PreparationStep("Lighting",trial ? TaskState::Completed :
            p.bound ? TaskState::Running : TaskState::Queued, 0,0,0,
            !trial && p.direct ? (p.environment ? "Sky ready" : "Direct light") : ""));
        if (p.skies) count("Environment",p.readySkies,p.skies,p.bound);
        if (p.hasProbe && p.receiversReady && !trial)
            tasks.push_back(PreparationStep("Local probe",TaskState::Running));
        if (p.wantsBake) {
            const bool known = trial ? session->tracedLightingRevision != 0 : p.checkedBake;
            const bool valid = trial ? session->tracedLightmap : p.baked;
            tasks.push_back(PreparationStep("Baked lighting",known ? (valid ? TaskState::Completed : TaskState::Waiting) :
                p.planned ? TaskState::Running : TaskState::Queued,0,0,0,
                known ? (valid ? "Valid" : "Fallback") : p.viewReady ? "Unverified" : "Checking"));
        }
    }
}

void ProjectEditorHost::DrawOpeningOverlay()
{
    auto& p=*progress;
    if (!p.hasPane) return;
    DrawPreparationOverlay(p.overlayRect.Min,p.overlayRect.Max,p.operation,p.tasks,p.expanded,p.viewportId);
    p.overlay=true;
}

void ProjectEditorHost::TraceOpeningPresentation()
{
    auto& p = *progress;
    if (std::exchange(p.overlay,false)) {
        if (!std::exchange(p.reported,true)) TraceOpening("overlay-presented");
        if (p.expanded != p.tracedDetails) {
            p.tracedDetails=p.expanded;
            TraceOpening(p.expanded ? "details-open" : "details-closed");
        }
    }
    if (!std::exchange(p.drew,false) || !std::exchange(p.displayed,false)) return;
    if (p.visibleDraws && !p.renders++) TraceOpening("first-visible-preview");
    if (p.visibleDraws && p.materialDraw && !std::exchange(p.materialPresented,true)) TraceOpening("first-material-preview");
    if (p.visibleDraws && p.textureDraw && !std::exchange(p.texturePresented,true)) TraceOpening("first-texture-preview");
    if (const auto* path=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")) {
        const auto now=Clock::now();
        const auto elapsed=std::chrono::duration<double,std::milli>(now-operationStart).count();
        const auto latency=p.submittedInput!=Clock::time_point{} ? std::chrono::duration<double,std::milli>(now-p.submittedInput).count() : 0.;
        const auto usage=GpuMemoryCharge::Usage();
        std::ofstream log(PathFromUtf8(path),std::ios::app);
        log<<"preview,"<<openingGeneration<<','<<elapsed<<','<<p.lastGeometry<<','<<p.totalGeometry<<','
           <<p.textures<<','<<p.totalTextures<<','<<p.lastSurfaces<<','<<p.totalSurfaces<<','
           <<p.draws<<','<<p.visibleDraws<<','<<p.neutralDraws<<','<<p.triangles<<','<<p.direct<<','
           <<p.shadowDraws<<','<<p.environment<<','<<p.baked<<','<<p.maps<<','<<p.submittedNavigation<<','
           <<latency<<','<<p.cost<<','<<usage.live<<','<<usage.peak<<','<<usage.refused<<','
           <<p.completedPixels.Width<<','<<p.completedPixels.Height<<','<<m_RenderTarget->GetSamples()<<'\n';
    }
}
