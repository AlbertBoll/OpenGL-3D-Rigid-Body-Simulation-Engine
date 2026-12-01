// Published skies share the document host and the preview studio used by import review.
void ProjectContent::State::OpenEnvironment(const Item& item)
{
    if(workspace && material)material->FinishEdit();
    skyOrigin=CurrentImportOrigin();
    if(showIntake && currentJob>=0 && currentJob<int(jobs.size()))
        skyOrigin={EditorPage::Import,{},jobs[currentJob].serial};
    showIntake=workspace=modelWorkspace=false;
    dropFrame=envDropFrame=skyViewFrame=-2;
    installedFaceFiles={};
    if(!item.ref.id){
        if(const char* dir=InstalledSkyDirectory(InstalledVisual(item.provider))){
            for(int i=0;i<6;++i){
                auto file=RuntimeAssets::TryFile(std::string("Images/")+dir+CubeFaceNames[i]+".png");
                if(file)installedFaceFiles[i]=PathFromUtf8(*file);
            }
        }
    }
    inspectedSky=item;
    inspectedFace=-1;
    compactSkyDetails=false;
    focusEnvironment=true;
}

void ProjectContent::State::LeaveEnvironment()
{
    inspectedSky.reset();
    skyViewFrame=-2;
    // The last resolved image and its bounded render targets belong to the studio.
    // Closing this document removes its render request; reopening can reuse those targets.
    RestoreWorkspace(skyOrigin);
}

void ProjectContent::State::DrawPublishedFace(int face,const EnvironmentRecord* record,ImVec2 a,ImVec2 b)
{
    if(record)thumbs.DrawSkyFace(inspectedSky->ref,face,a,b);
    else if(!installedFaceFiles[face].empty())thumbs.Draw(FaceItem(installedFaceFiles[face],0),a,b,true);
}

void ProjectContent::State::DrawEnvironmentStrip(const EnvironmentRecord* record,float height)
{
    D::Label("Cubemap faces",D::Type::PanelHeading);
    const float gap=E::Px(5);
    const float width=std::max(1.f,(ImGui::GetContentRegionAvail().x-5*gap)/6);
    const bool wide=width>=E::Px(120);
    const float line=D::LineHeight(D::Font(D::Type::Medium));
    for(int i=0;i<6;++i){
        if(i)ImGui::SameLine(0,gap);
        ImGui::PushID(i);
        const ImVec2 a=ImGui::GetCursorScreenPos(),b{a.x+width,a.y+height};
        const bool selected=inspectedFace==i;
        if(ImGui::Selectable("##inspect",selected,0,{width,height})){
            inspectedFace=selected?-1:i;
            compactSkyDetails=false;
        }
        auto& draw=*ImGui::GetWindowDrawList();
        const bool hover=ImGui::IsItemHovered();
        const bool focus=ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
        draw.AddRectFilled(a,b,selected?IM_COL32(49,77,105,255):hover?D::Control:D::Panel,E::Px(4));
        draw.AddRect(a,b,(selected || focus)?D::Accent:D::Line,E::Px(4));
        const float side=std::max(1.f,std::min(width-2*gap,height-2*gap-(wide?0.f:line)));
        const ImVec2 lo{wide?a.x+gap:a.x+(width-side)*.5f,a.y+gap},hi{lo.x+side,lo.y+side};
        DrawPublishedFace(i,record,lo,hi);
        if(wide){
            const float x=hi.x+E::Px(8),y=a.y+(height-line-D::LineHeight(D::Font(D::Type::Caption)))*.5f;
            D::TextClipped(draw,{x,y},{b.x-gap,b.y},CubeAxes[i],D::Font(D::Type::Semibold),D::Ink);
            const auto file=record?record->faces[i].original:Utf8(installedFaceFiles[i].filename());
            D::TextClipped(draw,{x,y+line},{b.x-gap,b.y},file.c_str(),D::Font(D::Type::Caption),D::Muted);
        }else D::CenteredLabel(draw,{a.x,hi.y},b,CubeAxes[i],D::Font(D::Type::Medium),line,D::Ink);
        if(hover)ImGui::SetTooltip("%s face   ·   %s up",CubeAxes[i],FaceUp[i]);
        ImGui::PopID();
    }
}

void ProjectContent::State::DrawEnvironmentDetails(const Item& item,const EnvironmentRecord* record)
{
    D::Label("Environment details",D::Type::PanelHeading);
    ImGui::Separator();
    E::ReadOnly("Layout","Six-face cubemap");
    if(record){
        E::ReadOnly("Face size",std::format("{} × {} px",record->edge,record->edge).c_str());
        E::ReadOnly("Color space","8-bit sRGB");
    }
    if(D::Section("Preview settings",D::Icon::Settings,true)){
        ImGui::BeginDisabled(inspectedFace>=0 || !requestedView || requestedView->ref!=item.ref);
        auto& env=skyView.environment;
        {E::PropertyRow row("Rotation","Rotates the look-around preview.");ImGui::SliderFloat("##rotation",&env.skyDegrees,-180.f,180.f,"%.1f deg",ImGuiSliderFlags_AlwaysClamp);}
        {E::PropertyRow row("Intensity","Adjusts brightness in the look-around preview.");ImGui::SliderFloat("##intensity",&env.skyIntensity,0.f,8.f,"%.2f",ImGuiSliderFlags_AlwaysClamp);}
        if(D::Button("Reset preview",D::ButtonKind::Compact)){
            env.skyDegrees=0;env.skyIntensity=1;skyView.azimuth=3.14159265f;skyView.elevation=0;
        }
        ImGui::EndDisabled();
    }
    if(D::Section("Source dependencies",D::Icon::Folder)){
        for(int i=0;i<6;++i){
            D::Label(CubeAxes[i],D::Type::Medium);
            if(record)ImGui::TextWrapped("%s",record->faces[i].uri.c_str());
            else if(!installedFaceFiles[i].empty())ImGui::TextWrapped("%s",Utf8(installedFaceFiles[i].filename()).c_str());
            else ImGui::TextDisabled("Unavailable");
        }
    }
    if(D::Section("Technical information",D::Icon::Display)){
        ImGui::TextWrapped("%s",item.ref.uri.c_str());
        if(record){
            E::ReadOnly("Asset ID",FormatId(record->id).c_str());
            E::ReadOnly("Decoded pixels",std::format("{:.2f} MiB",double(record->edge)*record->edge*24/(1024.*1024.)).c_str());
        }
    }
}

void ProjectContent::State::DrawEnvironmentWorkspace()
{
    auto* viewport=ImGui::GetMainViewport();
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::SetNextWindowPos(viewport->Pos);ImGui::SetNextWindowSize(viewport->Size);
    if(std::exchange(focusEnvironment,false))ImGui::SetNextWindowFocus();
    constexpr auto flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoSavedSettings;
    if(!ImGui::Begin("Environment Editor###PublishedEnvironmentWorkspace",nullptr,flags)){ImGui::End();return;}

    const auto& item=*inspectedSky;
    const char* back=skyOrigin.page==EditorPage::Model?"Model Editor":skyOrigin.page==EditorPage::Material?"Material Editor":
        skyOrigin.page==EditorPage::Import?"Import Assets":"Scene Editor";
    if(D::Action(back,D::Icon::Back,D::ButtonKind::Compact)){LeaveEnvironment();ImGui::End();return;}
    ImGui::SameLine();D::ContentTab("Environment Editor",true);
    ImGui::Separator();
    D::Header(item.label.c_str(),item.collection?"Installed collection  /  Read-only":item.ref.id?"Project environment":"Engine Content  /  Read-only",D::Icon::Environments);
    ImGui::Separator();

    const auto ready=item.ref.id?thumbs.PrepareSky(item.ref):Result<bool>(true);
    const auto* record=item.ref.id?thumbs.SkyDetails(item.ref):nullptr;
    const float width=ImGui::GetContentRegionAvail().x;
    const bool compact=width<E::Px(670);
    if(compact){
        if(D::ContentTab("Preview",!compactSkyDetails))compactSkyDetails=false;
        ImGui::SameLine();
        if(D::ContentTab("Details",compactSkyDetails))compactSkyDetails=true;
    }
    const float faceHeight=E::Px(width<E::Px(760)?66.f:74.f);
    const float strip=faceHeight+D::LineHeight(D::Font(D::Type::PanelHeading))+ImGui::GetStyle().ItemSpacing.y*4;
    const float height=std::max(E::Px(110),ImGui::GetContentRegionAvail().y-strip);
    auto pane=[&](bool details){
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{E::Px(10),E::Px(9)});
        ImGui::PushStyleColor(ImGuiCol_ChildBg,D::Panel);
        const auto options=ImGuiWindowFlags_AlwaysUseWindowPadding|(details?0:ImGuiWindowFlags_NoScrollbar);
        if(ImGui::BeginChild(details?"Details pane":"Preview pane",{0,height},true,options)){
            if(details)DrawEnvironmentDetails(item,record);
            else{
                D::Label(inspectedFace<0?"Environment preview":CubeAxes[inspectedFace],D::Type::PanelHeading);
                if(inspectedFace>=0){
                    ImGui::SameLine();if(D::Button("Look around",D::ButtonKind::Compact))inspectedFace=-1;
                }
                const float h=std::max(E::Px(40),ImGui::GetContentRegionAvail().y-D::ButtonHeight(D::ButtonKind::Compact)-E::Px(10));
                if(!ready)ImGui::TextWrapped("%s",ready.error().detail.c_str());
                else if(!*ready)ImGui::TextDisabled("Preparing environment…");
                else if(inspectedFace<0)EnvironmentViewer(item,h);
                else{
                    const float w=ImGui::GetContentRegionAvail().x,side=std::min(w,h);
                    const ImVec2 a=ImGui::GetCursorScreenPos();ImGui::Dummy({w,h});
                    const ImVec2 lo{a.x+(w-side)*.5f,a.y+(h-side)*.5f};
                    DrawPublishedFace(inspectedFace,record,lo,{lo.x+side,lo.y+side});
                    ImGui::TextDisabled("%s face   ·   %s up",CubeAxes[inspectedFace],FaceUp[inspectedFace]);
                }
            }
        }
        ImGui::EndChild();ImGui::PopStyleColor();ImGui::PopStyleVar();
    };
    if(compact)pane(compactSkyDetails);
    else if(ImGui::BeginTable("Environment panes",2,ImGuiTableFlags_Resizable|ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_NoHostExtendY,{0,height})){
        ImGui::TableSetupColumn("Preview",ImGuiTableColumnFlags_WidthStretch,.70f);
        ImGui::TableSetupColumn("Details",ImGuiTableColumnFlags_WidthStretch,.30f);
        ImGui::TableNextRow();ImGui::TableNextColumn();pane(false);
        ImGui::TableNextColumn();pane(true);ImGui::EndTable();
    }
    ImGui::Separator();DrawEnvironmentStrip(record,faceHeight);ImGui::End();
}
