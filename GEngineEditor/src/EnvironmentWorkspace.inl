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
    thumbs.PrioritizeEnvironment(item.ref);
    inspectedSky=item;
    previewNumber={};previewHistory.clear();previewCursor=0;
    environmentMode=EnvironmentPreview::Panorama;environmentEv=0;environmentMip=0;environmentFraming={};originalPanorama=false;
    environmentMessage.clear();environmentDraft.reset();
    if(item.ref.id){
        auto record=ReadEnvironment(item.collection?*item.collection:doc.Project(),item.ref.uri);
        if(record && record->id==item.ref.id && record->IsHdr())environmentDraft=std::move(*record);
    }
    inspectedFace=-1;
    compactSkyDetails=false;
    focusEnvironment=true;
}

void ProjectContent::State::LeaveEnvironment()
{
    if(inspectedSky && environmentDraft){
        if(!pendingSky || pendingSky->ref!=inspectedSky->ref)thumbs.CancelEnvironmentBake(inspectedSky->ref,true);
        const auto* published=thumbs.SkyDetails(inspectedSky->ref);
        // An unsaved preview bake may differ from the descriptor. Keep only compatible published products.
        const auto saved=ReadEnvironment(doc.Project(),inspectedSky->ref.uri);
        thumbs.ReleaseSky(inspectedSky->ref,!published || !saved || *published!=*saved);
    }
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
        draw.AddRectFilled(a,b,selected?D::Window:hover?D::palette.hover:D::Panel,E::Px(4));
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

float& ProjectContent::State::PreviewValue(EnvironmentValue field)
{
    if(field==EnvironmentValue::Rotation)return skyView.environment.skyDegrees;
    if(field==EnvironmentValue::Brightness)return skyView.environment.skyIntensity;
    if(field==EnvironmentValue::Zoom)return environmentFraming.zoom;
    return environmentEv;
}
void ProjectContent::State::PreviewControl(EnvironmentValue field,const char* id,float speed,float low,float high,float reset,const char* format)
{
    auto& value=PreviewValue(field);
    if(auto original=previewNumber.Draw(field,id,value,speed,low,high,reset,format)){
        previewHistory.resize(previewCursor);
        if(previewHistory.size()==32)previewHistory.erase(previewHistory.begin());
        previewHistory.push_back({field,*original,value});previewCursor=previewHistory.size();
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
        {E::PropertyRow row("Rotation",EnvironmentDragTip);PreviewControl(EnvironmentValue::Rotation,"##rotation",.35f,-180,180,0,"%.1f deg");}
        {E::PropertyRow row("Intensity",EnvironmentDragTip);PreviewControl(EnvironmentValue::Brightness,"##intensity",.02f,0,8,1,"%.2f");}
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
    if(ImGui::GetIO().KeyCtrl && !ImGui::GetIO().WantTextInput && !ImGui::IsAnyItemActive() && !previewNumber.Active() &&
       !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)){
        if(previewCursor && ImGui::IsKeyPressed(ImGuiKey_Z,false)){
            const auto& edit=previewHistory[--previewCursor];PreviewValue(edit.field)=edit.before;
        }else if(previewCursor<previewHistory.size() && ImGui::IsKeyPressed(ImGuiKey_Y,false)){
            const auto& edit=previewHistory[previewCursor++];PreviewValue(edit.field)=edit.after;
        }
    }
    const char* back=skyOrigin.page==EditorPage::Model?"Model Editor":skyOrigin.page==EditorPage::Material?"Material Editor":
        skyOrigin.page==EditorPage::Import?"Import Assets":"Scene Editor";
    if(D::Action(back,D::Icon::Back,D::ButtonKind::Compact)){LeaveEnvironment();ImGui::End();return;}
    ImGui::SameLine();D::Label("Environment Editor",D::Type::PanelHeading);
    if(environmentDraft){
        auto& draft=*environmentDraft;
        ImGui::SameLine();ImGui::BeginDisabled(item.collection!=nullptr || doc.Project().installedView);
        if(D::Action("Save",D::Icon::Save,D::ButtonKind::Compact)){
            const auto* published=thumbs.SkyDetails(item.ref);
            if(published && published->Sizes()==draft.Sizes() && published->panorama==draft.panorama){
                auto saved=WriteEnvironment(doc.Project(),item.ref.uri,draft);
                if(saved)thumbs.Invalidate(item.ref);
                environmentMessage=saved?"Saved":saved.error().detail;
            }else{
                environmentMessage.clear();thumbs.RequestEnvironmentBake(item.ref,draft,false,true);
            }
        }
        ImGui::SameLine();
        if(D::Action("Reimport",D::Icon::Reset,D::ButtonKind::Compact)){environmentMessage.clear();thumbs.RequestEnvironmentBake(item.ref,draft,true);}
        ImGui::SameLine();
        if(D::Button("Bake",D::ButtonKind::Primary)){environmentMessage.clear();thumbs.RequestEnvironmentBake(item.ref,draft,false);}
        ImGui::EndDisabled();ImGui::Separator();
        D::Header(item.label.c_str(),"",D::Icon::Environments);
        const auto ready=thumbs.PrepareSky(item.ref);
        std::string status;const float progress=thumbs.EnvironmentProgress(item.ref,status);
        if(const auto* admitted=thumbs.SkyDetails(item.ref);admitted && progress==1 && draft.panorama.revision!=admitted->panorama.revision){
            draft.panorama=admitted->panorama;draft.width=admitted->width;draft.height=admitted->height;
        }
        constexpr const char* views[]{"Panorama","Cubemap","Diffuse irradiance","GGX prefiltered","BRDF LUT"};
        const auto h=std::max(E::Px(140),ImGui::GetContentRegionAvail().y-E::Px(42));
        if(ImGui::BeginTable("HDR environment panes",2,ImGuiTableFlags_Resizable|ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_NoHostExtendY,{0,h})){
            ImGui::TableSetupColumn("Preview",ImGuiTableColumnFlags_WidthStretch,.71f);
            ImGui::TableSetupColumn("Details",ImGuiTableColumnFlags_WidthStretch,.29f);
            ImGui::TableNextRow();ImGui::TableNextColumn();
            int mode=static_cast<int>(environmentMode);
            ImGui::SetNextItemWidth(E::Px(165));
            if(ImGui::Combo("##Product",&mode,views,IM_ARRAYSIZE(views)))environmentMode=static_cast<EnvironmentPreview>(mode);
            if(environmentMode==EnvironmentPreview::Panorama){
                ImGui::SameLine();ImGui::Checkbox("Original",&originalPanorama);
                if(ImGui::IsItemHovered())ImGui::SetTooltip("Inspect the original HDRI at full resolution.");
                ImGui::SameLine();ImGui::SetNextItemWidth(E::Px(105));
                PreviewControl(EnvironmentValue::Zoom,"Zoom",.04f,1,16,1,"%.1f×");
                if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",EnvironmentDragTip);
            }
            if(environmentMode==EnvironmentPreview::Prefiltered){
                ImGui::SameLine();ImGui::SetNextItemWidth(E::Px(126));
                ImGui::SliderInt("Mip level",&environmentMip,0,int(std::bit_width(draft.specularEdge))-1);
            }
            const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
            const float aspect=environmentMode==EnvironmentPreview::Brdf?1.f:environmentMode==EnvironmentPreview::Cubemap?1.5f:2.f;
            const bool showFaces=width>=E::Px(275) && h>=E::Px(265);
            const float faceHeight=showFaces?std::min(width/6.f,E::Px(70)):0;
            const float imageWidth=std::min(width,std::max(E::Px(80),h-E::Px(88)-faceHeight)*aspect);
            auto a=ImGui::GetCursorScreenPos();a.x+=(width-imageWidth)*.5f;
            const ImVec2 b{a.x+imageWidth,a.y+imageWidth/aspect};
            ImGui::Dummy({width,imageWidth/aspect});
            if(environmentMode==EnvironmentPreview::Panorama){
                const auto& io=ImGui::GetIO();const float z=environmentFraming.zoom;
                if(ImGui::IsItemHovered() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)){
                    environmentFraming.x-=io.MouseDelta.x/(imageWidth*z);
                    environmentFraming.y-=io.MouseDelta.y/((b.y-a.y)*z);
                }
                const float border=.5f/z;
                environmentFraming.x=std::clamp(environmentFraming.x,border,1.f-border);
                environmentFraming.y=std::clamp(environmentFraming.y,border,1.f-border);
            }
            auto rendered=thumbs.DrawEnvironmentProduct(item.ref,environmentMode,unsigned(environmentMip),environmentEv,a,b,
                environmentMode==EnvironmentPreview::Panorama?&environmentFraming:nullptr,environmentMode==EnvironmentPreview::Panorama && originalPanorama);
            if(!rendered)environmentMessage=rendered.error().detail;
            if(showFaces){
                const float stripWidth=6*faceHeight;
                auto start=ImGui::GetCursorScreenPos();start.x+=(width-stripWidth)*.5f;
                auto end=ImVec2{start.x+stripWidth,start.y+faceHeight};
                ImGui::Dummy({width,faceHeight+ImGui::GetTextLineHeight()});
                auto faces=thumbs.DrawEnvironmentProduct(item.ref,EnvironmentPreview::FaceStrip,0,environmentEv,start,end);
                if(!faces)environmentMessage=faces.error().detail;
                for(unsigned i=0;i<6;++i)D::CenteredLabel(*ImGui::GetWindowDrawList(),{start.x+i*faceHeight,end.y},{start.x+(i+1)*faceHeight,end.y+ImGui::GetTextLineHeight()},CubeAxes[i],D::Font(D::Type::Caption),ImGui::GetTextLineHeight(),D::Muted);
            }
            ImGui::TableNextColumn();
            D::Label("Source",D::Type::PanelHeading);
            E::ReadOnly("File",draft.panorama.original.c_str());
            E::ReadOnly("Resolution",std::format("{} × {}",draft.width,draft.height).c_str());
            E::ReadOnly("Encoding","Radiance RGBE · Linear");
            ImGui::Separator();D::Label("Bake settings",D::Type::PanelHeading);
            {
                E::PropertyRow row("Quality preset");
                int preset=static_cast<int>(draft.quality);
                if(ImGui::Combo("##quality",&preset,EnvironmentQualityNames.data(),int(EnvironmentQualityNames.size())))
                    draft.SetQuality(static_cast<EnvironmentQuality>(preset));
            }
            auto sizeControl=[](const char* label,unsigned& value,std::span<const unsigned> choices){
                E::PropertyRow row(label);const auto number=std::to_string(value);
                if(ImGui::BeginCombo("##size",number.c_str())){
                    for(auto option:choices)if(ImGui::Selectable(std::to_string(option).c_str(),option==value))value=option;
                    ImGui::EndCombo();
                }
            };
            if(draft.quality==EnvironmentQuality::Custom){
                constexpr std::array sky{128u,256u,512u,1024u,2048u};
                constexpr std::array preview{512u,1024u,2048u,4096u};
                constexpr std::array diffuse{16u,32u,64u},lut{128u,256u,512u};
                constexpr std::array specular{64u,128u,256u,512u};
                sizeControl("Skybox",draft.edge,sky);sizeControl("Diffuse irradiance",draft.irradianceEdge,diffuse);
                sizeControl("GGX prefilter",draft.specularEdge,specular);sizeControl("BRDF LUT",draft.brdfEdge,lut);
                sizeControl("Panorama width",draft.panoramaWidth,preview);
            }
            if(auto product=doc.EnvironmentProducts(item.ref)){
                const auto sizes=product->Sizes();
                E::ReadOnly("Published skybox",std::format("{} × {}",sizes.sky,sizes.sky).c_str());
                E::ReadOnly("Irradiance / GGX / LUT",std::format("{} / {} / {} px",sizes.irradiance,sizes.specular,sizes.brdf).c_str());
                E::ReadOnly("Panorama preview",std::format("{} × {}",sizes.panorama,sizes.panorama/2).c_str());
            }
            const auto memory=EstimateEnvironmentMemory(draft);
            E::ReadOnly("Estimated GPU",std::format("{:.1f} MiB",(memory.products+memory.sharedLut)/1048576.).c_str());
            if(ImGui::IsItemHovered())ImGui::SetTooltip("Includes the shared BRDF LUT. Cold processing also uses %.1f MiB of source storage.",memory.source/1048576.);
            ImGui::Separator();
            {E::PropertyRow row("Preview exposure",EnvironmentDragTip);PreviewControl(EnvironmentValue::Exposure,"##ev",.025f,-6,6,0,"%.2f EV");}
            D::Label("Processing",D::Type::PanelHeading);
            if(progress>=0 && progress<1){
                ImGui::ProgressBar(progress,{-1,0},status.c_str());
                if(D::Button("Cancel",D::ButtonKind::Compact))thumbs.CancelEnvironmentBake(item.ref);
            }else ImGui::TextWrapped("%s",status.c_str());
            if(!ready && ready.error().detail!=status)ImGui::TextWrapped("%s",ready.error().detail.c_str());
            if(!environmentMessage.empty())ImGui::TextWrapped("%s",environmentMessage.c_str());
            if(originalPanorama && environmentMode==EnvironmentPreview::Panorama && *thumbs.OriginalPanoramaStatus())
                ImGui::TextWrapped("%s",thumbs.OriginalPanoramaStatus());
            if(D::Section("Runtime information",D::Icon::Display)){
                E::ReadOnly("Derived cache",thumbs.EnvironmentCacheStatus(item.ref));
                if(auto product=doc.EnvironmentProducts(item.ref))E::ReadOnly("Last load",product->Restored()?"Verified cache":"Baked from HDRI");
                E::ReadOnly("Estimated cache file",std::format("{:.1f} MiB",memory.cachePayload/1048576.).c_str());
                E::ReadOnly("Cache limit","512 MiB");E::ReadOnly("Upload / readback","512 / 256 KiB");
            }
            ImGui::EndTable();
        }
        ImGui::End();return;
    }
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
