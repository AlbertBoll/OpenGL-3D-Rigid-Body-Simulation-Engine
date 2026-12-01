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

void ProjectEditorHost::RenderSceneViews()
{
    auto& s=*session;s.renderedViews=s.cachedViews=s.scenePreparations=0;
    if(SDL_GetWindowFlags(SDL_GetWindowFromID(GetWindow()->GetWindowID())) & (SDL_WINDOW_MINIMIZED|SDL_WINDOW_HIDDEN))return;
    const auto& doc=*s.document;
    const SceneViewport::Stamp shared{doc.Revision(),s.document->Resources().Publication().ContentRevision(),
        s.document->Scene().GetRenderAssignmentRevision(),s.outlineOwnersRevision,s.selected,s.transformPreviewRevision,
        s.liveRevision+s.document->Scene().GetPhysicsTiming().totalSteps,
        GetShadowQuality().resolution,m_RenderTarget->GetSamples(),s.showGrid,s.inspection,s.authoredProjectSky};
    bool servicedDynamic=false;
    std::optional<SceneViewBatch> batch;
    const unsigned start=s.nextAux;
    for(unsigned ordinal=0;ordinal<5;++ordinal){
        const unsigned slot=ordinal?(start+ordinal-1)%4:s.activeView;
        if((ordinal && slot==s.activeView) || !(s.openViews&(1u<<slot)))continue;
        auto& v=s.Pane(slot);
        if(!v.visible || (s.maximized>=0 && s.maximized!=int(slot)))continue;
        if(slot){
            if(!v.pixels.Width || !v.pixels.Height)continue;
            if(!v.color || v.color->GetWidth()!=int(v.pixels.Width) || v.color->GetHeight()!=int(v.pixels.Height) ||
               v.color->GetSamples()!=shared.samples){
                if(v.color && v.stableSizeFrames<2){v.pickValid=false;continue;}
                auto spec=m_RenderTarget->Description();spec.SizeSource=TargetSizeSource::Fixed;
                spec.Storage.Width=v.pixels.Width;spec.Storage.Height=v.pixels.Height;
                auto color=RenderTarget::Create(spec);auto pick=MousePickFrameBuffer::Create(v.pixels.Width,v.pixels.Height);
                if(!color || !pick){s.message="Viewport allocation failed. Resize the panel or close another view.";v.pickValid=false;continue;}
                v.color=std::move(*color);v.picking=std::move(*pick);v.imageValid=v.pickValid=false;++v.targetSets;
            }
        }else if(!HasVisibleViewport())continue;
        const bool active=slot==s.activeView;
        const auto* target=ViewColor(slot);
        const auto& nav=s.pilot && active?s.pilot->navigator:v.camera;
        const auto& lens=s.pilot && active?s.pilot->view:v.initialLens;
        const auto rotation=glm::normalize(nav.GetOrientation()*(s.pilot && active?s.pilot->orientationOffset:v.navigationOffset));
        const auto* was=v.snapshot?&v.snapshot->Description():nullptr;
        const bool projectionChanged=!was || was->position!=glm::dvec3(nav.GetPosition()) ||
            std::abs(glm::dot(was->orientation,glm::normalize(glm::dquat(rotation))))<1.-1.e-12 ||
            was->projection!=lens.projection || was->orthographicHeight!=lens.orthographicHeight ||
            was->verticalFovRadians!=lens.verticalFovRadians || was->nearPlane!=lens.nearPlane || was->farPlane!=lens.farPlane ||
            was->viewport.logicalOrigin!=glm::dvec2(v.bounds[0]) || was->viewport.logicalSize!=glm::dvec2(v.logical.Width,v.logical.Height) ||
            was->viewport.pixelSize!=glm::uvec2(target->GetWidth(),target->GetHeight());
        auto staticStamp=shared;staticStamp.simulation=v.stamp.simulation;
        const bool needsPicking=active && !v.pickValid && GetInputManager()->PointerCapture()!=Manager::InputLayer::View;
        const bool dirty=!v.imageValid || v.stamp!=staticStamp || projectionChanged || needsPicking;
        const bool animated=v.stamp.simulation!=shared.simulation;
        const bool due=s.updates==ViewUpdates::AllLive || dirty ||
            (s.updates==ViewUpdates::Adaptive && active) ||
            (animated && (s.updates==ViewUpdates::OnDemand || !servicedDynamic));
        if(!due){++v.reuses;++s.cachedViews;continue;}
        RenderContext context{*m_Window,*GetWindowManager(),ViewColor(slot),true};
        v.imageValid=false;
        if(!batch)batch.emplace(s.document->Scene(),s.document->Resources());
        RenderSceneViewport(slot,context,false,&*batch);
        if(v.imageValid){v.stamp=shared;++s.renderedViews;}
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
    }else{v.visible=v.imageValid=v.pickValid=false;v.snapshot.reset();(void)SetEditorViewport({},{});}
    s.openViews&=~(1u<<slot);if(s.maximized==int(slot))s.maximized=-1;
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
            other->SetDirection(preset[slot-1]);other->SetProjection(Projection::Orthographic);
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

void ProjectEditorHost::CameraToolbar(unsigned slot, bool compact)
{
    auto& s=*session;auto& v=s.Pane(slot);
    const bool piloting=s.pilot.has_value();
    const bool pilotOwner=piloting && slot==s.activeView;
    const auto pilotControl=[&] {
        const auto* entity=!piloting && s.mode==E::EditorMode::Edit && s.selected ? s.document->Find(s.selected) : nullptr;
        const bool enabled=pilotOwner || (entity && entity->camera && !entity->body);
        const char* label=pilotOwner?"Stop Piloting###PilotCamera":"Pilot Camera###PilotCamera";
        ImGui::BeginDisabled(!enabled);
        const bool pressed=compact ? D::MenuItem(label) :
            D::Button(label,D::ButtonKind::Compact,{E::Px(102),D::ButtonHeight(D::ButtonKind::Compact)},pilotOwner);
        ImGui::EndDisabled();
        E::Tooltip(pilotOwner?"Keep the camera pose. Escape discards changes.":"Navigate the selected scene camera.");
        if(pressed){
            if(pilotOwner)FinishPilot(true);
            else{s.activeView=slot;BeginPilot();}
        }
    };
    ImGui::BeginDisabled(s.Captured() || (piloting && !pilotOwner));
    const float field=std::clamp((ImGui::GetContentRegionAvail().x-E::Px(150))*.5f,E::Px(56),E::Px(140));
    ImGui::SetNextItemWidth(field);
    if(ImGui::BeginCombo("##CameraView",directionNames[int(v.direction)],ImGuiComboFlags_HeightLargest)){
        ImGui::BeginDisabled(piloting);
        if(D::MenuItem("Free View",nullptr,v.direction==ViewDirection::Free))
            s.preferencesDirty|=v.ApplyCameraCommand(ViewDirection::Free);
        for(const auto& binding:cameraBindings){
            const auto* direction=std::get_if<ViewDirection>(&binding.command);
            const bool toggle=!direction && std::get<CameraAction>(binding.command)==CameraAction::ToggleProjection;
            if(toggle)D::MenuSeparator();
            const char* label=direction?directionNames[int(*direction)]:toggle?"Toggle Projection":"Restore Previous View";
            if(D::MenuItem(label,binding.label,direction && *direction==v.direction,direction || toggle || v.freeView.has_value()))
                s.preferencesDirty|=v.ApplyCameraCommand(binding.command);
        }
        ImGui::EndDisabled();
        if(compact || pilotOwner){
            D::MenuSeparator();
            if(compact)pilotControl();
            if(pilotOwner && D::MenuItem("Cancel Camera Changes","Esc"))FinishPilot(false);
        }
        ImGui::EndCombo();
    }
    E::Tooltip("Camera View");ImGui::SameLine();ImGui::SetNextItemWidth(field);
    ImGui::BeginDisabled(piloting);
    if(ImGui::BeginCombo("##Projection",v.initialLens.projection==Projection::Orthographic?"Orthographic":"Perspective")){
        for(const auto p:{Projection::Perspective,Projection::Orthographic})
            if(ImGui::Selectable(p==Projection::Perspective?"Perspective":"Orthographic",p==v.initialLens.projection))
                s.preferencesDirty|=v.ApplyCameraCommand(p);
        ImGui::EndCombo();
    }
    E::Tooltip("Projection");ImGui::SameLine();
    if(ImGui::SmallButton(s.maximized==int(slot)?"Restore":"Maximize")){
        s.activeView=s.routeView=slot;s.maximized=s.maximized==int(slot)?-1:int(slot);v.pickValid=false;
    }
    ImGui::EndDisabled();
    if(!compact){ImGui::SameLine();pilotControl();}
    ImGui::EndDisabled();
}

void ProjectEditorHost::SaveViewWorkspace()
{
    auto& s=*session;
    std::ofstream file(preferences/"scene-views.txt",std::ios::trunc);
    if(!file)return;
    file<<std::setprecision(17)<<"1 "<<s.layout<<' '<<s.openViews<<' '<<s.activeView<<' '<<int(s.updates)<<'\n';
    const auto& project=s.document->Project();
    file<<std::quoted(project.file.generic_string())<<' '<<std::quoted(project.startupScene)<<'\n';
    const auto write=[&](const CameraBookmark& p){
        file<<p.position.x<<' '<<p.position.y<<' '<<p.position.z<<' '<<p.pivot.x<<' '<<p.pivot.y<<' '<<p.pivot.z<<' '
            <<p.offset.w<<' '<<p.offset.x<<' '<<p.offset.y<<' '<<p.offset.z<<' '<<p.yaw<<' '<<p.pitch<<' '<<p.distance<<' '
            <<(p.projection==Projection::Orthographic)<<' '<<p.height<<'\n';
    };
    for(unsigned i=0;i<4;++i)if(s.openViews&(1u<<i)){
        auto& v=s.Pane(i);file<<i<<' '<<int(v.direction)<<' '<<bool(v.freeView)<<'\n';write(v.Bookmark());if(v.freeView)write(*v.freeView);
    }
    s.preferencesDirty=false;
}
void ProjectEditorHost::LoadViewWorkspace()
{
    auto& s=*session;std::ifstream file(preferences/"scene-views.txt");
    int version,layout,mode;unsigned mask,active;std::string project,scene;
    if(!(file>>version>>layout>>mask>>active>>mode>>std::quoted(project)>>std::quoted(scene)) || version!=1 ||
        layout<0 || layout>4 || mask>15 || active>3 || (mask && !(mask&(1u<<active))) || mode<0 || mode>2)return;
    const bool same=project==s.document->Project().file.generic_string() && scene==s.document->Project().startupScene;
    auto read=[&](CameraBookmark& p){
        int ortho;
        if(!(file>>p.position.x>>p.position.y>>p.position.z>>p.pivot.x>>p.pivot.y>>p.pivot.z>>
            p.offset.w>>p.offset.x>>p.offset.y>>p.offset.z>>p.yaw>>p.pitch>>p.distance>>ortho>>p.height))return false;
        p.projection=ortho?Projection::Orthographic:Projection::Perspective;
        return (ortho==0 || ortho==1) && std::isfinite(glm::length(p.position)+glm::length(p.pivot)+p.pitch+p.yaw) &&
            std::abs(glm::length(p.offset)-1.f)<.0001f && p.distance>0 && p.distance<1.e8 && p.height>0 && p.height<1.e8;
    };
    struct Saved {int dir{};bool free{};CameraBookmark pose{},previous{};};std::array<Saved,4> saved;
    for(unsigned i=0;i<4;++i)if(mask&(1u<<i)){
        unsigned index;auto& v=saved[i];
        if(!(file>>index>>v.dir>>v.free) || index!=i || v.dir<0 || v.dir>=int(directionNames.size()) ||
            !read(v.pose) || (v.free && !read(v.previous)))return;
    }
    for(unsigned i=0;i<4;++i)if(mask&(1u<<i)){
        if(i){s.auxiliary[i-1]=std::make_unique<SceneViewport>();s.Pane(i).initialLens=s.initialLens;s.Pane(i).SetPose(s.Bookmark());}
        auto& v=s.Pane(i);const auto& record=saved[i];
        if(same){v.SetPose(record.pose);v.direction=ViewDirection(record.dir);if(record.free)v.freeView=record.previous;}
        else {v.SetDirection(ViewDirection(record.dir));v.SetProjection(record.pose.projection);}
    }
    s.layout=layout;s.openViews=mask;s.activeView=s.routeView=active;s.updates=ViewUpdates(mode);
}
