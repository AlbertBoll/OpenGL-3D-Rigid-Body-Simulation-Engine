RenderTarget* ProjectEditorHost::ViewColor(unsigned slot)
{
    if(!slot)return m_RenderTarget.get();
    auto& target=session->Pane(slot).color;return target?&*target:nullptr;
}
MousePickFrameBuffer* ProjectEditorHost::ViewPicking(unsigned slot)
{
    if(!slot)return m_MousePickFrameBuffer.get();
    auto& target=session->Pane(slot).picking;return target?&*target:nullptr;
}

void ProjectEditorHost::DrawResolutionCombo(unsigned slot)
{
    auto& view=session->Pane(slot);
    const auto& current=view.requestedResolution?*view.requestedResolution:view.resolution;
    char value[48];
    const char* preview="Match Viewport";
    if(current.mode==ResolutionMode::Scale){
        std::snprintf(value,sizeof(value),"Scale %d%%",current.percent);preview=value;
    }else if(current.mode==ResolutionMode::Fixed || current.mode==ResolutionMode::Custom){
        const auto size=current.Target({});
        std::snprintf(value,sizeof(value),"%s %u x %u",current.mode==ResolutionMode::Fixed?"Fixed":"Custom",size.Width,size.Height);
        preview=value;
    }
    ImGui::PushID(int(slot));
    if(!ImGui::BeginCombo("##RenderResolution",preview)){ImGui::PopID();return;}
    auto request=[&](ViewResolution next){
        view.resolutionError.clear();
        if(next.Valid()){view.restoringResolution=false;view.requestedResolution=next;view.sizePending=true;}
        else view.resolutionError="Enter a width and height from 1 to 8192 pixels.";
    };
    if(D::MenuItem("Match Viewport",nullptr,current.mode==ResolutionMode::Match)){
        auto next=current;next.mode=ResolutionMode::Match;request(next);
    }
    if(D::BeginMenu("Render Scale")){
        for(int percent:renderScales){
            char label[16];std::snprintf(label,sizeof(label),"%d%%",percent);
            if(D::MenuItem(label,nullptr,current.mode==ResolutionMode::Scale && current.percent==percent)){
                auto next=current;next.mode=ResolutionMode::Scale;next.percent=percent;request(next);
            }
        }
        ImGui::EndMenu();
    }
    if(D::BeginMenu("Fixed Resolution")){
        for(int i=0;i<int(fixedResolutions.size());++i){
            const auto size=fixedResolutions[i];
            char label[32];std::snprintf(label,sizeof(label),"%u x %u",size.Width,size.Height);
            if(D::MenuItem(label,nullptr,current.mode==ResolutionMode::Fixed && current.fixedPreset==i)){
                auto next=current;next.mode=ResolutionMode::Fixed;next.fixedPreset=i;request(next);
            }
        }
        ImGui::EndMenu();
    }
    if(D::BeginMenu("Custom Resolution")){
        ImGui::SetNextItemWidth(E::Px(100));ImGui::InputInt("Width (px)",&view.draftWidth,0);
        ImGui::SetNextItemWidth(E::Px(100));ImGui::InputInt("Height (px)",&view.draftHeight,0);
        if(D::Button("Apply",D::ButtonKind::Compact)){
            auto next=current;next.mode=ResolutionMode::Custom;
            next.width=view.draftWidth;next.height=view.draftHeight;request(next);
        }
        ImGui::EndMenu();
    }
    ImGui::EndCombo();ImGui::PopID();
}

FramebufferResult ProjectEditorHost::CheckViewAllocation(std::uint64_t additionalBytes,std::uint64_t* driverShortfall)
{
    constexpr std::uint64_t viewportBudget=3ull*1024*1024*1024;
    std::uint64_t resident=0;
    for(unsigned i=0;i<4;++i){
        if(i && (!session || !session->auxiliary[i-1]))continue;
        if(auto* target=ViewColor(i)){
            resident+=ViewTargetBytes(*target,target->GetWidth(),target->GetHeight(),target->GetSamples())+target->BloomStorageBytes();
            if(session && session->Pane(i).completedDisplay!=target->Buffer(RenderTargetSurface::Display).StorageIdentity())
                resident+=session->Pane(i).completedBytes;
        }
        if(session)resident+=session->Pane(i).selectionBytes;
    }
    if(resident+additionalBytes>viewportBudget)return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation,
        "Viewport memory budget exceeded. Choose a smaller size or close a view."});
    const auto charged=GpuMemoryCharge::Usage();
    // Keep room for the full-quality scene even if every retired shadow is needed on
    // the next draw and another reader keeps the outgoing viewport attachments alive.
    if(driverShortfall && charged.limit && additionalBytes>charged.limit-charged.live){
        return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation,"Insufficient GPU memory for the replacement viewport."});
    }
    if(GLAD_GL_NVX_gpu_memory_info){
        GLint available=-1;glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX,&available);
        if(available>=0 && additionalBytes>std::uint64_t(available)*1024){
            if(driverShortfall)*driverShortfall=additionalBytes-std::uint64_t(available)*1024;
            return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation,"Insufficient GPU memory. Choose a smaller size."});
        }
    }
    return {};
}

FramebufferResult ProjectEditorHost::SetPrimaryViewSamples(unsigned samples)
{
    return Session::ConfigureViews(*this,samples);
}
FramebufferResult ProjectEditorHost::Session::ConfigureViews(ProjectEditorHost& host,unsigned samples,const SceneViewSettings* settings,
                                                               bool primaryOnly)
{
    // All views prepare before any commits. Equal-size display and picking images stay resident.
    std::array<RenderTarget*,4> views{};std::size_t count=0;
    std::array<BloomSettings,4> post{};
    std::array<bool,4> invalidate{},recompose{};
    std::uint64_t pending=0;
    // Only slot zero follows the host across a handoff. Other targets belong
    // to their original session and must stay unchanged during a trial.
    const unsigned slots = primaryOnly ? 1 : 4;
    for(unsigned i=0;i<slots;++i){
        if(i && (!host.session || !host.session->auxiliary[i-1]))continue;
        auto* target=host.ViewColor(i);
        if(!target)continue;
        const auto old=target->Description().bloom;
        const auto next=settings?settings->bloom[i]:old;
        invalidate[i]=target->GetSamples()!=samples;
        if(!invalidate[i] && next==old)continue;
        views[count]=target;post[count++]=next;
        recompose[i]=next!=old && (next.Active() || old.Active());
        const auto& d=target->Description().Storage;
        if(next.Active() && !old.Active())pending+=BloomTargetBytes(d.Width,d.Height);
        if(!invalidate[i])continue;
        const auto color=FramebufferTexelBytes(d.Colors[0]);
        const auto ink=target->OverlayBytes()?FramebufferTexelBytes(FramebufferFormat::RGBA8):0u;
        pending+=std::uint64_t(d.Width)*d.Height*((color+FramebufferTexelBytes(d.Depth)+ink)*samples+
            (d.Samples==1 && samples>1?color:0u));
    }
    if(!count)return {};
    if(pending)if(auto admitted=host.CheckViewAllocation(pending);!admitted)return admitted;
    auto result=RenderTarget::SetViewSamples(std::span(views).first(count),samples,std::span(post).first(count));
    if(result && host.session)for(unsigned i=0;i<slots;++i){
        if(i && !host.session->auxiliary[i-1])continue;
        auto& pane=host.session->Pane(i);
        if(invalidate[i]){pane.imageValid=pane.pickValid=false;pane.sizePending=true;}
        pane.postDirty|=recompose[i];
    }
    return result;
}

void ProjectEditorHost::PrepareViewResolution(unsigned slot)
{
    auto& s=*session;auto& view=s.Pane(slot);
    const unsigned samples=m_RenderTarget->GetSamples();
    if((!view.sizePending && view.resolutionSamples==samples) || !view.pixels.Width || !view.pixels.Height)return;
    auto* color=ViewColor(slot);
    const auto choice=view.requestedResolution.value_or(view.resolution);
    const auto desired=choice.Target(view.pixels);
    view.RequestExtent(desired);
    const auto* trace=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE");
    const auto began=trace?Clock::now():Clock::time_point{};
    const auto traceResize=[&]{
        if(!trace || !color)return;
        GLint freeKiB=-1;
        if(GLAD_GL_NVX_gpu_memory_info)glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX,&freeKiB);
        std::ofstream row(PathFromUtf8(trace),std::ios::app);
        row<<"resize,"<<s.maximized<<','<<view.pixels.Width<<','<<view.pixels.Height<<','<<desired.Width<<','<<desired.Height
           <<','<<color->GetWidth()<<','<<color->GetHeight()<<','<<color->GetSamples()<<','
           <<std::chrono::duration<double,std::milli>(Clock::now()-began).count()<<','<<GpuMemoryCharge::Usage().live
           <<','<<freeKiB<<','<<view.resolutionError<<'\n';
        const auto* pick=ViewPicking(slot);
        row<<"storage,"<<slot<<','<<color->Buffer().StorageIdentity().registry<<','<<color->Buffer(RenderTargetSurface::Resolved).StorageIdentity().registry
           <<','<<color->Buffer(RenderTargetSurface::Display).StorageIdentity().registry<<','<<(pick?pick->Buffer().StorageIdentity().registry:0)<<'\n';
    };
    const bool newSize=!color || color->GetWidth()!=int(desired.Width) || color->GetHeight()!=int(desired.Height);
    // The latest measured physical extent wins. A frame prepares this slot once;
    // compatible storage, including fixed-resolution views, remains in place.
    view.sizePending=false;view.resolutionSamples=samples;
    const auto reject=[&](std::string_view reason){
        if(s.awaitingOpeningView)s.openingViewError=reason;
        view.resolutionError=reason;
        if(color && *color){
            const EditorViewportPixelSize retained{unsigned(color->GetWidth()),unsigned(color->GetHeight())};
            // A refused request leaves the old target available for live draws and picking.
            view.RequestExtent(retained);
            view.FitImage(retained);
            if(!slot)SetEditorViewportPixels(view.logical,retained);
        }
        // A saved preference can fail on another device before this view ever owned an image.
        if((!color || !*color) && view.requestedResolution && choice!=view.resolution)view.sizePending=true;
        view.restoringResolution=false;
        view.requestedResolution.reset();
        traceResize();
    };
    if(newSize || color->GetSamples()!=samples){
        if(desired.Width>8192 || desired.Height>8192){reject("Resolution exceeds the 8192-pixel target limit.");return;}
        const auto bloom=s.document->ViewSettings().bloom[slot];
        const auto allocation=ViewTargetBytes(color?*color:*m_RenderTarget,desired.Width,desired.Height,samples)+
            (newSize && bloom.Active()?BloomTargetBytes(desired.Width,desired.Height):0ull)-
            (newSize?0ull:8ull*desired.Width*desired.Height);
        std::uint64_t shortfall{};
        auto admitted=CheckViewAllocation(allocation,&shortfall);
        while(!admitted && shortfall && s.submission.ReclaimViewportShadowBytes(view.view,shortfall)){
            shortfall=0;
            admitted=CheckViewAllocation(allocation,&shortfall);
        }
        if(!admitted){reject(admitted.error().message);return;}
        auto spec=m_RenderTarget->Description();
        spec.bloom=bloom;
        spec.SizeSource=slot?TargetSizeSource::Fixed:TargetSizeSource::EditorViewport;
        spec.Storage.Width=desired.Width;spec.Storage.Height=desired.Height;
        std::optional<MousePickFrameBuffer> nextPick;
        if(newSize){
            auto made=MousePickFrameBuffer::Create(desired.Width,desired.Height);
            if(!made){reject(made.error().message);return;}
            nextPick.emplace(std::move(*made));nextPick->SetSizeSource(spec.SizeSource);
        }
        // Prepare picking first. Reconfigure commits scene and resolve together, leaving the old pair usable on failure.
        if(color){
            if(auto changed=color->Reconfigure(spec);!changed){reject(changed.error().message);return;}
        }else{
            auto made=RenderTarget::Create(spec);
            if(!made){reject(made.error().message);return;}
            color=&view.color.emplace(std::move(*made));
        }
        if(nextPick){
            if(auto* picking=ViewPicking(slot))*picking=std::move(*nextPick);
            else view.picking.emplace(std::move(*nextPick));
        }
        view.imageValid=view.pickValid=false;++view.targetSets;
    }
    view.resolutionError.clear();
    if(view.requestedResolution){
        s.preferencesDirty|=view.resolution!=choice;
        view.resolution=choice;view.requestedResolution.reset();view.restoringResolution=false;view.resolutionError.clear();
    }
    // Render Scale rounds each storage dimension separately. Frame the full panel
    // at its physical aspect so this rounding never introduces a moving inset.
    view.FitImage(choice.FollowsPanel()?view.pixels:desired);
    if(!slot)SetEditorViewportPixels(view.logical,desired);
    traceResize();
}

void ProjectEditorHost::TraceViewportDraws()
{
    auto& s=*session;
    for(unsigned slot=0;slot<4;++slot)if(s.openViews&(1u<<slot)){
        auto& pane=s.Pane(slot);
        if(!pane.completedDisplay || pane.completedDisplay==pane.tracedDisplay)continue;
        pane.tracedDisplay=pane.completedDisplay;
        if(const auto* path=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")){
            std::ofstream row(PathFromUtf8(path),std::ios::app);
            row<<"draw-size,"<<s.document->Project().startupScene<<','<<slot<<','<<s.maximized<<','<<pane.completedPixels.Width<<','<<pane.completedPixels.Height
               <<','<<ViewColor(slot)->GetSamples()<<','<<s.shadowPayload;
            for(const auto& owner:s.shadowReadback)row<<','<<owner.resolution<<'x'<<owner.projections;
            row<<'\n';
            row.close();
            TraceOpening("viewport-drawn");
        }
    }
}

void ProjectEditorHost::RenderSceneViews(bool layoutPrepared)
{
    auto& s=*session;s.renderedViews=s.cachedViews=s.scenePreparations=0;
    if(SDL_GetWindowFlags(SDL_GetWindowFromID(GetWindow()->GetWindowID())) & (SDL_WINDOW_MINIMIZED|SDL_WINDOW_HIDDEN))return;
    const auto& doc=*s.document;
    const SceneViewport::Stamp shared{doc.SceneRenderRevision(),s.document->Resources().Publication().ContentRevision(),
        s.document->Scene().GetRenderAssignmentRevision(),s.outlineOwnersRevision,s.selected,s.transformPreviewRevision,
        s.liveRevision+s.document->Scene().GetPhysicsTiming().totalSteps,
        GetShadowQuality().resolution,m_RenderTarget->GetSamples(),s.showGrid,s.inspection,s.authoredProjectSky,s.content.SkySampling(),doc.SkyGeneration(),
        s.pilot?0:display.colliderMode,s.pilot?0:s.localPreview,!s.pilot && bool(s.authoredPreview)};
    // The scene picker owns navigation while open. A clean Adaptive view can
    // present its existing frame until its content, pose, or settings change.
    const bool picker=s.mode==E::EditorMode::Edit && s.content.SceneEnvironmentPickerOpen();
    bool servicedDynamic=false;
    std::optional<SceneViewBatch> batch;
    const unsigned start=s.nextAux;
    for(unsigned ordinal=0;ordinal<5;++ordinal){
        const unsigned slot=ordinal?(start+ordinal-1)%4:s.activeView;
        if((ordinal && slot==s.activeView) || !(s.openViews&(1u<<slot)))continue;
        auto& v=s.Pane(slot);
        if(!v.visible || (s.maximized>=0 && s.maximized!=int(slot)))continue;
        if(!layoutPrepared)PrepareViewResolution(slot);
        if(!s.openingViewError.empty())return;
        if(!v.logical.Width || !v.logical.Height || (!slot && !HasVisibleViewport()))continue;
        const bool active=slot==s.activeView;
        auto* target=ViewColor(slot);
        if(!target || !*target)continue;
        const auto& nav=s.pilot && active?s.pilot->navigator:v.camera;
        const auto& lens=s.pilot && active?s.pilot->view:v.initialLens;
        const auto rotation=glm::normalize(nav.GetOrientation()*(s.pilot && active?s.pilot->orientationOffset:v.navigationOffset));
        const auto* was=v.snapshot?&v.snapshot->Description():nullptr;
        const bool projectionChanged=!was || was->position!=glm::dvec3(nav.GetPosition()) ||
            std::abs(glm::dot(was->orientation,glm::normalize(glm::dquat(rotation))))<1.-1.e-12 ||
            was->projection!=lens.projection || was->orthographicHeight!=lens.orthographicHeight ||
            was->shiftY!=lens.shiftY || was->verticalFovRadians!=lens.verticalFovRadians || was->nearPlane!=lens.nearPlane || was->farPlane!=lens.farPlane ||
            was->viewport.logicalOrigin!=glm::dvec2(v.bounds[0]) || was->viewport.logicalSize!=glm::dvec2(v.logical.Width,v.logical.Height) ||
            was->viewport.pixelSize!=glm::uvec2(target->GetWidth(),target->GetHeight()) ||
            was->viewport.framingPixelSize!=glm::uvec2(v.framingPixels.Width,v.framingPixels.Height);
        auto staticStamp=shared;staticStamp.simulation=v.stamp.simulation;
        const bool needsPicking=active && !v.pickValid && (!v.resizeOwner || !s.outlineOwners.empty()) &&
            GetInputManager()->PointerCapture()!=Manager::InputLayer::View;
        const bool dirty=!v.imageValid || v.stamp!=staticStamp || projectionChanged || needsPicking;
        const bool animated=v.stamp.simulation!=shared.simulation;
        const bool due=s.updates==ViewUpdates::AllLive || dirty ||
            (s.updates==ViewUpdates::Adaptive && active && !picker) ||
            (animated && (s.updates==ViewUpdates::OnDemand || !servicedDynamic));
        if(!due){
            const float exposure=s.DisplayExposure(slot);
            const auto tone=s.DisplayToneMapping(slot);
            if(target->ExposureEV()!=exposure || target->DisplayToneMapping()!=tone){
                if(auto staged=target->SetAuthoredDisplay(exposure,tone);!staged){s.message=staged.error().message;continue;}
                v.postDirty=true;
            }
            if(v.postDirty){
                if(auto refreshed=target->RefreshDisplay(target->Buffer(RenderTargetSurface::Display));!refreshed){s.message=refreshed.error().message;continue;}
                v.postDirty=false;
            }
            // On Demand already has a matching successful draw. Never wake
            // the scene renderer just because a card needs a copy.
            if(active && s.content.Thumbnails().NeedsCapture() && was && !progress && !opening &&
               !s.awaitingOpeningView && s.mode==E::EditorMode::Edit && !s.Captured() && !s.pilot &&
               !s.hasTransformPreview && !s.pendingView && !s.sampleEdit && !s.lightingEdit && !s.lightmapFallback &&
               !s.content.Dirty() && !s.content.SceneDragActive() && v.pickValid)
                s.content.Thumbnails().CaptureScene(*target,*was);
            ++v.reuses;++s.cachedViews;continue;
        }
        RenderContext context{*m_Window,*GetWindowManager(),ViewColor(slot),true};
        v.imageValid=false;
        if(!batch)batch.emplace(s.document->Scene(),s.document->Resources());
        RenderSceneViewport(slot,context,false,&*batch);
        if(v.imageValid){v.postDirty=false;v.stamp=shared;++s.renderedViews;}
        if(!active && animated && !dirty){servicedDynamic=true;s.nextAux=(slot+1)%4;}
    }
}

void ProjectEditorHost::CloseViewport(unsigned slot)
{
    auto& s=*session;if(!(s.openViews&(1u<<slot)))return;
    if(s.activeView==slot){s.marquee.Cancel();s.EndGesture();s.rightMenu=s.rightPending=false;
        if(GetInputManager()->PointerCapture()==Manager::InputLayer::View)(void)GetInputManager()->ReleasePointer(Manager::InputLayer::View);}
    auto& v=s.Pane(slot);
    if(slot){
        if(v.view){s.submission.RetireEditorView(v.view);(void)s.document->Scene().RetireEditorViewIdentity(v.view);}
        s.auxiliary[slot-1].reset();
    }else{v.visible=v.imageValid=v.pickValid=false;v.sizePending=true;v.snapshot.reset();(void)SetEditorViewport({},{});}
    s.openViews&=~(1u<<slot);if(s.maximized==int(slot))s.maximized=-1;
    if(s.resolutionTarget==int(slot) || std::popcount(s.openViews)<2)s.resolutionTarget=-1;
    if(s.activeView==slot)s.activeView=s.openViews?unsigned(std::countr_zero(s.openViews)):0;
    s.routeView=s.activeView;s.layout=s.openViews==1?0:4;s.preferencesDirty=true;
}

void ProjectEditorHost::ApplyViewLayout(int layout)
{
    auto& s=*session;
    if(layout<0 || layout>4)return;
    s.marquee.Cancel();s.EndGesture();s.maximized=-1;
    if(layout!=4){
        for(unsigned slot=1;slot<4;++slot)if(slot>unsigned(layout))CloseViewport(slot);
        s.openViews=1u;s.activeView=s.routeView=0;
        for(unsigned slot=1;slot<=unsigned(layout);++slot){
            auto& other=s.auxiliary[slot-1];
            if(!other)other=std::make_unique<SceneViewport>();
            other->SetPose(s.Bookmark());other->direction=ViewDirection::Free;
            other->initialLens=s.initialLens;
            static constexpr std::array preset{ViewDirection::Top,ViewDirection::Front,ViewDirection::Right};
            other->SetDirection(preset[slot-1]);other->SetProjection(Projection::Orthographic,*s.document);
            s.openViews|=1u<<slot;
        }
        s.rebuildDocks=layout!=0;
    }
    s.layout=layout;s.preferencesDirty=true;
}

void ProjectEditorHost::ViewportMenu()
{
    auto& s=*session;
    ImGui::BeginDisabled(s.Captured() || bool(s.pilot));
    if(D::MenuItem("Open New Viewport",nullptr,false,s.openViews!=15)){
        const unsigned slot=std::countr_zero((~s.openViews)&15u);
        if(slot){s.auxiliary[slot-1]=std::make_unique<SceneViewport>();s.Pane(slot).initialLens=s.Pane(s.activeView).initialLens;s.Pane(slot).SetPose(s.Pane(s.activeView).Bookmark());}
        const bool nested=s.layout!=0 || s.openViews!=1;
        if(nested && s.openViews){s.dockNewSlot=int(slot);s.dockBeside=s.Pane(s.activeView).dockNode;}
        s.openViews|=1u<<slot;s.activeView=s.routeView=slot;
        s.layout=s.openViews==1?0:4;s.rebuildDocks=!nested;s.maximized=-1;s.preferencesDirty=true;
    }
    if(D::BeginMenu("Viewport Layout")){
        for(int i=0;i<5;++i)if(D::MenuItem(layoutNames[i],nullptr,s.layout==i))s.requestedLayout=i;
        ImGui::EndMenu();
    }
    if(D::BeginMenu("Viewport Updates")){
        for(int i=0;i<3;++i)if(D::MenuItem(updateNames[i],nullptr,int(s.updates)==i)){s.updates=ViewUpdates(i);s.preferencesDirty=true;}
        E::Tooltip("Adaptive keeps the active view live and rotates updates between changing background views.");
        ImGui::EndMenu();
    }
    ImGui::EndDisabled();D::MenuSeparator();
}

void ProjectEditorHost::CameraToolbar(unsigned slot)
{
    auto& s=*session;
    auto& v=s.Pane(slot);
    const bool piloting=s.pilot.has_value();
    const bool pilotOwner=piloting && slot==s.activeView;
    const auto projection=pilotOwner?s.pilot->view.projection:v.initialLens.projection;

    auto row=[&](const char* label,CameraCommand command,CameraCommand shortcut,bool checked,bool enabled=true){
        const auto binding=std::ranges::find(cameraBindings,shortcut,&CameraBinding::command);
        const char* primary=nullptr;
        const char* alternate=nullptr;
        if(binding!=std::end(cameraBindings)){
            primary=binding->standardLabel;
            alternate=binding->numpadLabel;
            if(display.numpadCameraShortcuts)std::swap(primary,alternate);
        }
        if(D::MenuItem(label,primary,checked,enabled))
            s.preferencesDirty|=v.ApplyCameraCommand(command,*s.document);
        if(alternate)E::Tooltip(alternate);
    };
    ImGui::BeginDisabled(s.Captured() || (piloting && !pilotOwner));
    ImGui::BeginDisabled(piloting);
    D::Subheading("Projection");
    for(const auto p:{Projection::Perspective,Projection::Orthographic}){
        const bool current=projection==p;
        row(p==Projection::Perspective?"Perspective":"Orthographic",p,
            current?CameraCommand(p):CameraCommand(CameraAction::ToggleProjection),current);
    }

    D::WorldSubheading("View Direction");
    auto direction=[&](ViewDirection d){row(directionNames[int(d)],d,d,!pilotOwner && v.direction==d);};
    for(auto d:{ViewDirection::Free,ViewDirection::Front,ViewDirection::Back,ViewDirection::Left,
                ViewDirection::Right,ViewDirection::Top,ViewDirection::Bottom})direction(d);
    if(D::BeginMenu("Diagonal views")){
        for(auto d:{ViewDirection::FrontLeft,ViewDirection::FrontRight,ViewDirection::BackLeft,
                    ViewDirection::BackRight,ViewDirection::Elevated})direction(d);
        ImGui::EndMenu();
    }
    ImGui::EndDisabled();

    D::WorldSubheading("Camera Actions");
    row("Restore Previous View",CameraAction::RestorePrevious,CameraAction::RestorePrevious,false,
        !piloting && v.freeView.has_value());
    const auto* entity=!piloting && s.mode==E::EditorMode::Edit && s.selected?s.document->Find(s.selected):nullptr;
    if(D::MenuItem(pilotOwner?"Stop Piloting###PilotCamera":"Pilot Camera###PilotCamera",nullptr,false,
                   pilotOwner || (entity && entity->camera && !entity->body))){
        if(pilotOwner)FinishPilot(true);
        else{s.activeView=slot;BeginPilot();}
    }
    E::Tooltip(pilotOwner?"Keep the camera pose. Escape discards changes.":"Navigate the selected scene camera.");
    if(pilotOwner && D::MenuItem("Cancel Camera Changes","Esc"))FinishPilot(false);
    if(!piloting && slot==s.activeView && s.mode==E::EditorMode::Edit){
        auto& thumbs=s.content.Thumbnails();
        const bool ready=!s.document->Untitled() && !s.document->Dirty() && !s.content.Dirty() && !s.document->WorkingPosesDiffer();
        if(D::MenuItem("Save preview camera",nullptr,false,ready,D::Icon::Camera))
            thumbs.RefreshScene(s.document->Project().startupScene,true);
        E::Tooltip("Capture this view and remember its camera for thumbnail refreshes.");
        if(D::MenuItem("Refresh thumbnail",nullptr,false,ready,D::Icon::Reset))
            thumbs.RefreshScene(s.document->Project().startupScene);
        E::Tooltip(thumbs.PreviewCamera()?"Return to the saved preview camera and capture.":"Capture the active viewport without Editor guides.");
    }
    ImGui::EndDisabled();

    D::MenuSeparator();
    if(D::BeginMenu("Shortcut display")){
        for(bool numpad:{false,true}){
            const bool current=numpad==display.numpadCameraShortcuts;
            if(D::MenuItem(numpad?"Numpad":"Standard Keyboard",nullptr,current) && !current){
                display.numpadCameraShortcuts=numpad;
                SaveDisplay();
            }
        }
        ImGui::EndMenu();
    }
}

// A project's initial viewport must not inherit another project's last panel
// size, or replace the user's ordinary workspace when leaving this project.
static fs::path WorkspaceFile(const fs::path& preferences, const Descriptor* project)
{
    if (project && project->editor.width)
        return preferences / ("scene-views-" + FormatId(project->id) + ".txt");
    return preferences / "scene-views.txt";
}

void ProjectEditorHost::SaveViewWorkspace()
{
    auto& s=*session;
    std::ofstream file(WorkspaceFile(preferences,&s.document->Project()),std::ios::trunc);
    if(!file)return;
    file<<std::setprecision(17)<<"2 "<<s.layout<<' '<<s.openViews<<' '<<s.activeView<<' '<<int(s.updates)<<'\n';
    const auto& project=s.document->Project();
    file<<std::quoted(project.file.generic_string())<<' '<<std::quoted(project.startupScene)<<'\n';
    const auto write=[&](const CameraBookmark& p){
        file<<p.position.x<<' '<<p.position.y<<' '<<p.position.z<<' '<<p.pivot.x<<' '<<p.pivot.y<<' '<<p.pivot.z<<' '
            <<p.offset.w<<' '<<p.offset.x<<' '<<p.offset.y<<' '<<p.offset.z<<' '<<p.yaw<<' '<<p.pitch<<' '<<p.distance<<' '
            <<(p.projection==Projection::Orthographic)<<' '<<p.height<<'\n';
    };
    for(unsigned i=0;i<4;++i)if(s.openViews&(1u<<i)){
        auto& v=s.Pane(i);
        const auto& r=v.restoringResolution && v.requestedResolution?*v.requestedResolution:v.resolution;
        file<<i<<' '<<int(v.direction)<<' '<<bool(v.freeView)<<' '<<int(r.mode)<<' '<<r.percent<<' '<<r.fixedPreset
            <<' '<<r.width<<' '<<r.height<<'\n';write(v.Bookmark());if(v.freeView)write(*v.freeView);
    }
    s.preferencesDirty=false;
}
struct SavedWorkspace
{
    struct Pane { int dir{}; bool free{}; CameraBookmark pose{}, previous{}; ViewResolution resolution; };
    int layout{}, mode{};
    unsigned mask{1}, active{};
    std::string project, scene;
    std::array<Pane, 4> saved;
};

static std::optional<SavedWorkspace> ReadWorkspace(const fs::path& preferences, const Descriptor* descriptor=nullptr)
{
    SavedWorkspace result;
    auto& [layout, mode, mask, active, project, scene, saved] = result;
    int version;
    std::ifstream file(WorkspaceFile(preferences,descriptor));
    if(!file && descriptor && descriptor->editor.width){
        auto& resolution=saved[0].resolution;
        resolution.mode=ResolutionMode::Custom;
        resolution.width=int(descriptor->editor.width);
        resolution.height=int(descriptor->editor.height);
        for(int i=0;i<int(fixedResolutions.size());++i){
            if(fixedResolutions[i].Width==descriptor->editor.width && fixedResolutions[i].Height==descriptor->editor.height){
                resolution.mode=ResolutionMode::Fixed;
                resolution.fixedPreset=i;
                break;
            }
        }
        return result;
    }
    if(!(file>>version>>layout>>mask>>active>>mode>>std::quoted(project)>>std::quoted(scene)) || (version!=1 && version!=2) ||
        layout<0 || layout>4 || mask>15 || active>3 || (mask && !(mask&(1u<<active))) || mode<0 || mode>2)return {};
    auto read=[&](CameraBookmark& p){
        int ortho;
        if(!(file>>p.position.x>>p.position.y>>p.position.z>>p.pivot.x>>p.pivot.y>>p.pivot.z>>
            p.offset.w>>p.offset.x>>p.offset.y>>p.offset.z>>p.yaw>>p.pitch>>p.distance>>ortho>>p.height))return false;
        p.projection=ortho?Projection::Orthographic:Projection::Perspective;
        return (ortho==0 || ortho==1) && std::isfinite(glm::length(p.position)+glm::length(p.pivot)+p.pitch+p.yaw) &&
            std::abs(glm::length(p.offset)-1.f)<.0001f && p.distance>0 && p.distance<1.e8 && p.height>0 && p.height<1.e8;
    };
    for(unsigned i=0;i<4;++i)if(mask&(1u<<i)){
        unsigned index;auto& v=saved[i];
        if(!(file>>index>>v.dir>>v.free) || index!=i || v.dir<0 || v.dir>=int(directionNames.size()))return {};
        if(version==2){
            int choice;auto& r=v.resolution;
            if(!(file>>choice>>r.percent>>r.fixedPreset>>r.width>>r.height))return {};
            r.mode=ResolutionMode(choice);
            if(!r.Valid())r={};
        }
        if(!read(v.pose) || (v.free && !read(v.previous)))return {};
    }
    return result;
}

void ProjectEditorHost::LoadViewWorkspace()
{
    auto workspace = ReadWorkspace(preferences,&session->document->Project());
    if (!workspace) return;
    auto& [layout, mode, mask, active, project, scene, saved] = *workspace;
    auto& s = *session;
    const bool same=!s.document->Untitled() && project==s.document->Project().file.generic_string() && scene==s.document->Project().startupScene;
    for(unsigned i=0;i<4;++i)if(mask&(1u<<i)){
        if(i){s.auxiliary[i-1]=std::make_unique<SceneViewport>();s.Pane(i).initialLens=s.initialLens;s.Pane(i).SetPose(s.Bookmark());}
        auto& v=s.Pane(i);const auto& record=saved[i];
        if(record.resolution!=v.resolution){v.requestedResolution=record.resolution;v.restoringResolution=true;}
        v.draftWidth=record.resolution.width;v.draftHeight=record.resolution.height;
        if(same){v.SetPose(record.pose);v.direction=ViewDirection(record.dir);if(record.free)v.freeView=record.previous;}
        else {v.SetDirection(ViewDirection(record.dir));v.SetProjection(record.pose.projection,*s.document);}
    }
    s.layout=layout;s.openViews=mask;s.activeView=s.routeView=active;s.updates=ViewUpdates(mode);
}
