namespace
{
    constexpr std::array FaceUp{"+Y","+Y","-Z","+Z","+Y","+Y"};
    int SuggestedFace(const fs::path& path)
    {
        auto key=Utf8(path.stem());
        std::ranges::transform(key,key.begin(),[](unsigned char c){return char(std::tolower(c));});
        constexpr std::array<std::array<const char*,4>,6> aliases{{
            {"posx","+x","px","right"},{"negx","-x","nx","left"},{"posy","+y","py","top"},
            {"negy","-y","ny","bottom"},{"posz","+z","pz","front"},{"negz","-z","nz","back"}}};
        for(int i=0;i<6;++i)for(std::string_view alias:aliases[i]){
            if(key==alias || (key.size()>alias.size() && key.ends_with(alias) &&
               std::string_view("_-. ").find(key[key.size()-alias.size()-1])!=std::string_view::npos))return i;
        }
        return -1;
    }
    Item FaceItem(const fs::path& path,std::uint64_t revision)
    {
        const auto uri=Utf8(path);
        return {{0,std::format("review-face://{}/{}",revision,uri)},Kind::Environment,Utf8(path.filename()),-2,uri};
    }
}
void ProjectContent::State::StartEnvironment()
{
    const auto pending=std::ranges::find_if(jobs,[](const auto& j){
        return j.request.type==IntakeType::Environment && !IsTerminal(unsigned(j.stage)) && !j.cancel->load();
    });
    if(pending!=jobs.end()){ShowJob(int(pending-jobs.begin()));return;}
    ImportJob j;j.request.type=IntakeType::Environment;j.request.name="New Environment";
    j.request.folder=Destination(IntakeType::Environment);j.request.cubeLimit=cubeLimit;j.origin="Environment source";
    AddJob(std::move(j));
}
void ProjectContent::State::AssignFaces(ImportJob& j,const std::vector<fs::path>& files,int slot)
{
    if(files.empty())return;
    if(slot>=0 && files.size()!=1){j.detail="Choose one image to replace this face.";return;}
    j.stage=JobStage::Draft;j.reviewed=j.allowRepeated=false;j.detail.clear();
    if(files.size()==1 && slot<0 && IntakeExtension(files.front())==".hdr"){
        j.request.file=files.front();j.request.faces={};j.ambiguous={};
        const auto title=Utf8(j.request.file.stem());if(ValidateName(title))j.request.name=title;
        return;
    }
    j.request.file.clear();
    for(const auto& path:files){
        std::error_code ec;auto file=fs::weakly_canonical(path,ec);const auto ext=IntakeExtension(file);
        if(ec || (ext!=".png" && ext!=".jpg" && ext!=".jpeg")){j.detail="Select an individual PNG or JPEG image.";continue;}
        if(std::ranges::find(j.candidates,file)==j.candidates.end()){
            if(j.candidates.size()>=32){j.detail="Use up to 32 source candidates in one environment.";continue;}
            j.candidates.push_back(file);
        }
        const int axis=slot>=0?slot:SuggestedFace(file);
        if(axis<0){j.detail="Select a face and assign each unrecognized filename from Source image.";continue;}
        if(slot<0 && (j.ambiguous[axis] || (!j.request.faces[axis].empty() && j.request.faces[axis]!=file))){
            j.detail="Multiple images suggest the same axis. Choose the source image for that face.";j.ambiguous[axis]=true;j.request.faces[axis].clear();continue;
        }
        j.ambiguous[axis]=false;
        j.request.faces[axis]=file;j.face=axis;
    }
    if(!files.empty() && j.request.name=="New Environment"){
        auto title=Utf8(files.front().parent_path().filename());if(ValidateName(title))j.request.name=std::move(title);
    }
}
void ProjectContent::State::EnvironmentViewer(const Item& item,float height,ImportJob* draftJob)
{
    if(!requestedView || requestedView->ref!=item.ref){
        if(draftJob)thumbs.ReleaseSky({},false);
        skyView={};skyView.azimuth=draftJob?draftJob->previewYaw:3.14159265f;skyView.elevation=draftJob?draftJob->previewPitch:0;
        auto& env=skyView.environment;
        env.background=StudioBackground::Skybox;env.floor=env.grid=false;
        if(item.ref.id)env.projectSky=item.ref;
        else env.sky=static_cast<InstalledVisual>(item.provider);
        requestedView=item;
    }
    skyViewFrame=ImGui::GetFrameCount();
    const auto a=ImGui::GetCursorScreenPos();const float w=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const ImVec2 b{a.x+w,a.y+height};const float scale=std::min({1.f,1024.f/height,1536.f/w});
    skyView.pixels=std::clamp(int(height*scale),64,1024);skyView.width=std::clamp(int(w*scale),64,1536);
    ImGui::InvisibleButton("##look around",{w,height});
    if(ImGui::IsItemActive() && ImGui::IsMouseDragging(0)){
        const auto d=ImGui::GetIO().MouseDelta;skyView.azimuth-=d.x/E::Px(190);
        skyView.elevation=std::clamp(skyView.elevation+d.y/E::Px(190),-1.53f,1.53f);
    }
    ImGui::GetWindowDrawList()->AddRectFilled(a,b,IM_COL32(27,32,39,255));
    thumbs.DrawSky(item.ref,a,b);if(!thumbs.SkyStatus(item.ref).empty())ImGui::GetWindowDrawList()->AddText({a.x+E::Px(8),a.y+E::Px(8)},IM_COL32_WHITE,thumbs.SkyStatus(item.ref).data());
    if(D::Button("Reset view",D::ButtonKind::Compact)){skyView.azimuth=3.14159265f;skyView.elevation=0;}
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Drag in the preview to look around.\nPreview redraws: %zu",thumbs.SkyFrames());
    if(draftJob){draftJob->previewYaw=skyView.azimuth;draftJob->previewPitch=skyView.elevation;}
}
void ProjectContent::State::DrawFaceSources(ImportJob& job,const EnvironmentRecord* sky,bool editing)
{
    if((job.stage==JobStage::Draft || job.stage==JobStage::Failed) && editing){
        if(D::Action("HDR panorama folder...",D::Icon::Open,D::ButtonKind::Compact)){
            if(auto folder=BrowsePath(PickerKind::Folder,job.detail)){
                std::error_code ec;job.candidates.clear();
                for(const auto& e:fs::directory_iterator(*folder,ec)){
                    if(e.is_regular_file(ec) && IntakeExtension(e.path())==".hdr")job.candidates.push_back(e.path());
                    if(job.candidates.size()==32)break;
                }
                std::ranges::sort(job.candidates);
                if(ec)job.detail=ec.message();else if(job.candidates.empty())job.detail="No Radiance HDR files in this folder.";
                else if(job.candidates.size()==1)AssignFaces(job,{job.candidates.front()});
            }
        }
        if(!job.candidates.empty() && IntakeExtension(job.candidates.front())==".hdr"){
            const auto label=job.request.file.empty()?std::string("Choose panorama"):Utf8(job.request.file.filename());
            if(ImGui::BeginCombo("##HDR panorama",label.c_str())){
                for(const auto& file:job.candidates)if(ImGui::Selectable(Utf8(file.filename()).c_str(),file==job.request.file))AssignFaces(job,{file});
                ImGui::EndCombo();
            }
        }
    }
    if(!job.request.file.empty()){
        ImGui::TextWrapped("%s",Utf8(job.request.file.filename()).c_str());
        if((job.stage==JobStage::Draft || job.stage==JobStage::Failed) && D::Button("Use cubemap faces",D::ButtonKind::Compact)){
            job.request.file.clear();job.candidates.clear();
        }
        return;
    }
    auto& request=job.request;
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float gap=E::Px(7),height=std::max(E::Px(44),D::LineHeight(D::Font(D::Type::Medium))+D::LineHeight(D::Font(D::Type::Caption))+gap);
    for(int i=0;i<6;++i){
        ImGui::PushID(i);
        const auto a=ImGui::GetCursorScreenPos();const ImVec2 b{a.x+width,a.y+height};
        if(ImGui::Selectable("##source face",job.face==i,ImGuiSelectableFlags_None,{width,height})){
            job.face=i;job.inspectFace=true;
        }
        faceAreas[i]=ImRect(a,b);faceAreas[i].ClipWith(ImGui::GetCurrentWindow()->ClipRect);
        if(ImGui::IsItemVisible()){
            auto& draw=*ImGui::GetWindowDrawList();
            const bool chosen=job.face==i,hover=ImGui::IsItemHovered();
            draw.AddRectFilled(a,b,chosen?IM_COL32(49,77,105,255):hover?D::Control:D::Window,E::Px(3));
            draw.AddRect(a,b,chosen?D::Accent:D::Line,E::Px(3));
            const ImVec2 lo{a.x+E::Px(3),a.y+E::Px(3)},hi{lo.x+height-E::Px(6),b.y-E::Px(3)};
            const bool assigned=!request.faces[i].empty();
            if(sky)thumbs.DrawSkyFace(job.prepared->asset,i,lo,hi);
            else if(assigned)thumbs.Draw(FaceItem(request.faces[i],job.serial),lo,hi,chosen);
            else D::Glyph(draw,D::Icon::Environments,{(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f},E::Px(17),D::Muted);
            const auto label=std::format("{}   ·   {} up",CubeAxes[i],FaceUp[i]);
            const float x=hi.x+gap,y=a.y+(height-D::LineHeight(D::Font(D::Type::Medium))-D::LineHeight(D::Font(D::Type::Caption)))*.5f;
            const float right=std::max(x+1,b.x-(sky?E::Px(25):gap));
            D::TextClipped(draw,{x,y},{right,b.y},label.c_str(),D::Font(D::Type::Medium),D::Ink);
            const auto file=sky?sky->faces[i].original:assigned?Utf8(request.faces[i].filename()):job.ambiguous[i]?"Choose matching image":"Unassigned";
            D::TextClipped(draw,{x,y+D::LineHeight(D::Font(D::Type::Medium))},{right,b.y},file.c_str(),D::Font(D::Type::Caption),D::Muted);
            if(ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)draw.AddRect(a,b,D::Accent,E::Px(3),0,E::Px(2));
            if(sky)D::Glyph(draw,D::Icon::Check,{b.x-E::Px(13),a.y+height*.5f},E::Px(12),IM_COL32(141,199,164,255));
            if(hover && assigned)ImGui::SetTooltip("%s",Utf8(request.faces[i]).c_str());
        }
        ImGui::PopID();
    }
    const bool draft=job.stage==JobStage::Draft || job.stage==JobStage::Failed;
    if(!draft){
        if(sky && D::Button("Edit sources",D::ButtonKind::Compact)){
            job.reviewSkyLease.reset();requestedView.reset();thumbs.ReleaseSky(job.prepared->asset,true);
            job.prepared.reset();job.stage=JobStage::Draft;job.reviewed=job.allowRepeated=false;
        }
        return;
    }
    ImGui::BeginDisabled(!editing);
    if(D::Action("Select files...",D::Icon::Open,D::ButtonKind::Compact))
        AssignFaces(job,BrowseAssetFiles(PickerKind::Texture,doc.Project().Root(),job.detail));
    NextImportControl("Replace...");
    if(D::Button("Replace...",D::ButtonKind::Compact))
        AssignFaces(job,BrowseAssetFiles(PickerKind::Texture,doc.Project().Root(),job.detail),job.face);
    if(!request.faces[job.face].empty()){
        NextImportControl("Clear");
        if(D::Button("Clear",D::ButtonKind::Compact)){
            request.faces[job.face].clear();job.ambiguous[job.face]=false;job.detail.clear();job.stage=JobStage::Draft;
        }
    }
    if(!job.candidates.empty()){
        ImGui::Text("Source for %s",CubeAxes[job.face]);ImGui::SetNextItemWidth(-1);
        const auto current=request.faces[job.face].empty()?std::string("Choose image"):Utf8(request.faces[job.face].filename());
        if(ImGui::BeginCombo("##source image",current.c_str())){
            for(const auto& path:job.candidates){
                const auto uri=Utf8(path);ImGui::PushID(uri.c_str());
                if(ImGui::Selectable(Utf8(path.filename()).c_str(),path==request.faces[job.face])){
                    request.faces[job.face]=path;job.ambiguous[job.face]=false;job.stage=JobStage::Draft;job.detail.clear();
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
    }
    ImGui::EndDisabled();
}
void ProjectContent::State::DrawEnvironmentDraft(ImportJob& job,const EnvironmentRecord* sky)
{
    auto& r=job.request;
    ImGui::BeginDisabled(!sky);
    if(D::Button("Look around",D::ButtonKind::Toggle,{},sky && !job.inspectFace))job.inspectFace=false;
    ImGui::EndDisabled();
    const auto faceTitle=std::format("Inspect {} face",CubeAxes[job.face]);
    NextImportControl(faceTitle.c_str(),D::ButtonKind::Toggle);
    ImGui::BeginDisabled(!sky && r.faces[job.face].empty());
    if(D::Button(faceTitle.c_str(),D::ButtonKind::Toggle,{},job.inspectFace || (!sky && !r.faces[job.face].empty())))job.inspectFace=true;
    ImGui::EndDisabled();
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float height=std::max(E::Px(65),ImGui::GetContentRegionAvail().y-D::ButtonHeight(D::ButtonKind::Compact)-E::Px(14));
    if(sky && !job.inspectFace){
        EnvironmentViewer({job.prepared->asset,Kind::Environment,r.name},height,&job);
        return;
    }
    auto& draw=*ImGui::GetWindowDrawList();const auto a=ImGui::GetCursorScreenPos();
    const ImVec2 b{a.x+width,a.y+height};ImGui::Dummy({width,height});
    draw.AddRectFilled(a,b,D::Window,E::Px(3));
    const auto side=std::min(width,height);const ImVec2 lo{a.x+(width-side)*.5f,a.y+(height-side)*.5f},hi{lo.x+side,lo.y+side};
    if(sky)thumbs.DrawSkyFace(job.prepared->asset,job.face,lo,hi);
    else if(!r.faces[job.face].empty())thumbs.Draw(FaceItem(r.faces[job.face],job.serial),lo,hi,true);
    else{
        const ImVec2 center{(a.x+b.x)*.5f,(a.y+b.y)*.5f};
        D::Glyph(draw,D::Icon::Environments,{center.x,center.y-E::Px(17)},E::Px(30),D::Muted);
        D::CenteredLabel(draw,{a.x,center.y+E::Px(5)},{b.x,center.y+E::Px(35)},"Choose six source faces",D::Font(D::Type::Medium),D::LineHeight(D::Font(D::Type::Medium)),D::Muted);
    }
    ImGui::TextDisabled("Selected face  %s     Image top  %s",CubeAxes[job.face],FaceUp[job.face]);
}
void ProjectContent::State::DrawEnvironmentSettings(ImportJob& job,const EnvironmentRecord* sky,bool editing)
{
    const bool draft=job.stage==JobStage::Draft || job.stage==JobStage::Failed;
    auto& r=job.request;
    const bool writable=draft && editing;
    D::Label("Environment name",D::Type::Caption,D::Muted);
    if(writable){
        ImGui::SetNextItemWidth(-1);
        if(ImGui::InputText("##environment name",&r.name)){job.detail.clear();job.stage=JobStage::Draft;}
    }else ImGui::TextWrapped("%s",r.name.c_str());
    D::Label("Project destination",D::Type::Caption,D::Muted);
    E::Tooltip("Assign the imported skybox in World Settings.");
    if(writable){
        ImGui::SetNextItemWidth(-1);
        if(ImGui::InputText("##environment folder",&r.folder)){job.detail.clear();job.stage=JobStage::Draft;}
    }else ImGui::TextWrapped("%s",r.folder.c_str());
    ImGui::Spacing();ImGui::Separator();ImGui::Spacing();D::Label("Source validation",D::Type::Semibold);
    const auto count=std::ranges::count_if(r.faces,[](const auto& p){return !p.empty();});
    if(r.file.empty())ImGui::Text("Faces supplied   %d / 6",int(count));
    if(sky && sky->IsHdr()){ImGui::Text("Panorama   %u × %u px",sky->width,sky->height);ImGui::TextUnformatted("Radiance RGBE · Linear");}
    else if(sky){ImGui::Text("Face size   %u x %u px",sky->edge,sky->edge);ImGui::TextUnformatted("Encoding   8-bit sRGB");}
    else ImGui::TextWrapped("Use six upright, square sRGB images of the same size (PNG or JPEG).");
    if(draft){
        ImGui::BeginDisabled(!editing || (r.file.empty() && count!=6) || !ValidateName(r.name));
        if(D::Action("Validate and preview",D::Icon::Check,D::ButtonKind::Secondary)){
            job.stage=JobStage::Queued;job.cancel->store(false);job.detail.clear();job.inspectFace=false;job.compactPane=1;
        }
        ImGui::EndDisabled();
    }
    if(sky){
        ImGui::Checkbox("Confirm face orientation",&job.reviewed);
        if(sky->RepeatsSource())ImGui::Checkbox("Use repeated image content",&job.allowRepeated);
    }
    if(!job.detail.empty())ImGui::TextWrapped("%s",job.detail.c_str());
    ImGui::Spacing();
    if(ImGui::TreeNode("Orientation and layouts")){
        ImGui::TextWrapped("Side images use +Y up. The +Y face uses -Z up. The -Y face uses +Z up.");
        ImGui::TextWrapped("Use a 2:1 Radiance HDR panorama or six upright sRGB faces.");ImGui::TreePop();
    }

}
void ProjectContent::State::DrawEnvironmentJob(ImportJob& job,bool editing)
{
    D::Header("Import Assets  /  Environment",doc.Project().name.c_str(),D::Icon::Environments);
    ImGui::Separator();
    if(job.stage==JobStage::Completed || job.stage==JobStage::Cancelled){
        D::Header(job.request.name.c_str(),JobNames[int(job.stage)],D::Icon::Environments);
        if(job.stage==JobStage::Completed){
            ImGui::TextWrapped("%s",job.result.uri.c_str());
            if(D::Button("Show in Browser",D::ButtonKind::Primary))OpenResult(job,false);
            NextImportControl("Inspect environment");if(D::Button("Inspect environment"))OpenResult(job,true);
        }
        if(D::Button("Return to editor"))FinishImport(job);
        return;
    }
    const bool draft=job.stage==JobStage::Draft || job.stage==JobStage::Failed;
    envDropFrame=draft && editing?ImGui::GetFrameCount():-2;
    envDropArea=ImGui::GetCurrentWindow()->Rect();
    for(auto& rect:faceAreas)rect=ImRect();
    const float height=std::max(1.f,ImGui::GetContentRegionAvail().y-D::ButtonHeight(D::ButtonKind::Primary)-ImGui::GetStyle().ItemSpacing.y*3);
    const auto record=[&]() -> const EnvironmentRecord* {
        return job.stage==JobStage::Review && job.reviewSkyLease && job.prepared?thumbs.SkyDetails(job.prepared->asset):nullptr;
    };
    constexpr std::array panes{"Source faces","Environment preview","Import settings"};
    ImportPanes(panes,job.compactPane,height,[&](int pane){
        if(pane==0)DrawFaceSources(job,record(),editing);
        else if(pane==1)DrawEnvironmentDraft(job,record());
        else DrawEnvironmentSettings(job,record(),editing);
    });
    const auto* sky=record();
    const bool confirmed=sky && job.reviewed && (!sky->RepeatsSource() || job.allowRepeated);
    ImGui::Separator();
    const auto state=job.stage;
    const char* status=state==JobStage::Failed?"Check the import settings":state==JobStage::Queued?"Queued for validation":
        state==JobStage::Preparing?"Validating source images...":state==JobStage::Review?
            (sky?(confirmed?"Ready to import":"Review face orientation"):"Preparing preview..."):"Unpublished draft";
    const float cancelWidth=D::ActionSize("Cancel",D::ButtonKind::Secondary).x;
    const float importWidth=D::ActionSize("Import environment",D::ButtonKind::Primary).x;
    const float right=ImGui::GetWindowContentRegionMax().x;
    const float buttons=cancelWidth+importWidth+ImGui::GetStyle().ItemSpacing.x;
    const auto a=ImGui::GetCursorScreenPos();
    const float statusWidth=std::max(1.f,ImGui::GetContentRegionAvail().x-buttons-E::Px(9));
    const float line=D::LineHeight(D::Font(D::Type::Medium)),y=a.y+(D::ButtonHeight(D::ButtonKind::Primary)-line)*.5f;
    ImGui::Dummy({statusWidth,line});
    D::TextClipped(*ImGui::GetWindowDrawList(),{a.x,y},{a.x+statusWidth,y+line},status,D::Font(D::Type::Medium),
        state==JobStage::Failed?IM_COL32(235,164,135,255):confirmed?IM_COL32(141,199,164,255):D::Muted);
    ImGui::SameLine(right-buttons);
    if(D::Button("Cancel",D::ButtonKind::Secondary,{cancelWidth,0})){
        job.cancel->store(true);job.reviewSkyLease.reset();
        if(job.prepared)thumbs.ReleaseSky(job.prepared->asset,true);
        if(job.stage!=JobStage::Preparing){job.pending.reset();job.prepared.reset();job.stage=JobStage::Cancelled;}
        FinishImport(job);
    }
    ImGui::SameLine();ImGui::BeginDisabled(!editing || !confirmed || !showIntake);
    if(D::Button("Import environment",D::ButtonKind::Primary,{importWidth,0})){
        Publish(job);if(job.stage==JobStage::Completed)FinishImport(job);
    }
    ImGui::EndDisabled();
}
#include "EnvironmentWorkspace.inl"
