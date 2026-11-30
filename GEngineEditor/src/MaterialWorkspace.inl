// Included inside GEngine::Editor alongside the existing project asset browser.
bool ProjectContent::AssetWorkspaceActive() const{return state->showIntake || state->inspectedSky.has_value() || state->workspace || state->modelWorkspace;}
bool ProjectContent::HasMaterialDocument() const{return state->material.has_value();}
bool ProjectContent::HasUnsavedAssets() const{return Dirty() || (state->material && state->material->dirty) || (state->modelDoc && state->modelDoc->Dirty());}
void ProjectContent::ResumeMaterialWorkspace(){if(state->material){state->returnToModel=false;state->modelWorkspace=false;state->workspace=true;}}
void ProjectContent::ResumeImportWorkspace(){state->ResumeImports();}
bool ProjectContent::ImportOwnsNavigation() const{return state->showIntake || state->intakeNavigationFrame==ImGui::GetFrameCount();}
void ProjectContent::DrawAssetWorkspace(bool editing)
{
    if(state->showIntake)state->DrawImport(editing);
    else if(state->inspectedSky)state->DrawEnvironmentWorkspace();
    else if(state->modelWorkspace)state->DrawModelWorkspace();
    else state->DrawWorkspace();
}
bool ProjectContent::TakeBrowserFocus(){return std::exchange(state->focusBrowser,false);}

bool ProjectContent::State::LoadMaterial(const Item& asset)
{
    MaterialRecord initial;
    if(asset.ref.id){
        auto read=ReadMaterial(asset.collection?*asset.collection:doc.Project(),asset.ref.uri);
        if(!Check(read,materialMessage))return false;
        if(read->id!=asset.ref.id){materialMessage="Material identity changed. Refresh the library.";return false;}
        initial=std::move(*read);
    }else initial.name=asset.label;
    material.emplace(MaterialDocument{asset,initial,initial,{initial}});
    ++draftRevision;workspace=true;materialMessage.clear();return true;
}
void ProjectContent::State::OpenMaterial(const Item& asset)
{
    returnToModel=modelWorkspace;modelWorkspace=false;
    if(material && material->item.ref==asset.ref && material->item.collection==asset.collection){workspace=true;return;}
    if(material && material->dirty){nextMaterial=asset;workspace=true;closeMaterial=true;return;}
    if(!LoadMaterial(asset))diagnostic=materialMessage;
}
void ProjectContent::State::LeaveMaterial()
{
    if(nextMaterial){
        auto next=std::exchange(nextMaterial,{});
        if(!LoadMaterial(*next))return;
    }else{
        workspace=false;material.reset();releaseStudio=true;modelWorkspace=std::exchange(returnToModel,false) && modelDoc.has_value();
    }
}
void ProjectContent::State::Browse(const Item& item)
{
    if(dirty){materialMessage="Save or revert the texture Inspector edit before browsing.";return;}
    typeFilter=-1;Navigate(item.folder.empty()?"@"+std::string(Labels[int(item.kind)]):item.folder);
    Select(item);focusBrowser=true;workspace=modelWorkspace=returnToModel=false;
}
void ProjectContent::State::RevertMaterial()
{
    if(!material)return;
    auto item=material->item;
    if(LoadMaterial(item))materialMessage="Restored the saved material.";
}
bool ProjectContent::State::SaveMaterial()
{
    auto& m=*material;m.FinishEdit();
    if(m.item.collection || !m.item.ref.id){materialMessage="Use Save As to create an editable project material.";return false;}
    auto current=ReadMaterial(doc.Project(),m.item.ref.uri);
    if(!Check(current,materialMessage))return false;
    if(*current!=m.saved){materialMessage="The saved material has changed. Revert to reload it, or use Save As to keep this draft.";return false;}
    thumbs.Adopt(m.item.ref);
    for(const auto& t:m.value.bindings)if(t)thumbs.Adopt(t->asset);
    if(!Check(doc.ApplyMaterial(m.item.ref.uri,m.value),materialMessage))return false;
    if(modelDoc){++modelDoc->view.revision;++modelDoc->view.bindingRevision;}
    m.item.label=m.value.name;m.saved=m.value;m.dirty=false;thumbs.Invalidate(m.item.ref);refresh=true;
    if(selected && selected->ref==m.item.ref && !dirty)Select(m.item);
    materialMessage="Saved to project. Shared assignments use this revision.";return true;
}
void ProjectContent::State::DrawWorkspace()
{
    if(!material){workspace=false;return;}
    auto& m=*material;auto& view=studioView;
    const auto* vp=ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);ImGui::SetNextWindowSize(vp->Size);
    ImGui::SetNextWindowViewport(vp->ID);
    constexpr auto flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("Material Editor###MaterialDocument",nullptr,flags);
    const bool readOnly=m.item.collection || !m.item.ref.id;
    const bool shortcut=ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput &&
        !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel) && ImGui::GetIO().KeyCtrl;
    const auto action=[&](const char* label,D::Icon icon,bool enabled,bool primary=false){
        ImGui::BeginDisabled(!enabled);
        const bool hit=D::Action(label,icon,primary?D::ButtonKind::Primary:D::ButtonKind::Toolbar);
        ImGui::EndDisabled();return hit;
    };
    if(returnToModel && modelDoc){
        if(action("Model Editor",D::Icon::Back,true)){m.FinishEdit();workspace=false;modelWorkspace=true;returnToModel=false;}
        ImGui::SameLine();
    }
    if(action("Scene Editor",D::Icon::Back,true)){m.FinishEdit();workspace=false;returnToModel=false;}
    ImGui::SameLine();D::Label("Material Editor",D::Type::PanelHeading);
    ImGui::SameLine();D::Label(m.value.name.c_str(),D::Type::Medium);
    ImGui::SameLine();D::Label(m.dirty?"Unsaved material":readOnly?"Installed material":"Project material",D::Type::Caption,D::Muted);
    ImGui::SameLine();if(action("Close",D::Icon::Stop,true))closeMaterial=true;
    if(ImGui::GetContentRegionAvail().x>D::ActionSize("Import Assets",D::ButtonKind::Compact).x)ImGui::SameLine();
    if(D::Action("Import Assets",D::Icon::Open,D::ButtonKind::Compact))ResumeImports();
    ImGui::Separator();
    if(action("Save",D::Icon::Save,m.dirty&&!readOnly,true) || (!readOnly && shortcut && ImGui::IsKeyPressed(ImGuiKey_S,false)))SaveMaterial();
    const auto nextAction=[&](const char* label){
        const auto width=D::ActionSize(label,D::ButtonKind::Toolbar,false).x;
        if(ImGui::GetItemRectMax().x+width+ImGui::GetStyle().ItemSpacing.x<ImGui::GetWindowPos().x+ImGui::GetWindowContentRegionMax().x)ImGui::SameLine();
    };
    const char* copyLabel=readOnly?"Copy to Project":"Save As";
    nextAction(copyLabel);
    if(readOnly && action(copyLabel,D::Icon::Plus,true))CopyToProject(m.item);
    else if(!readOnly && action(copyLabel,D::Icon::Plus,true)){
        std::snprintf(copyName.data(),copyName.size(),"%s Copy",m.value.name.c_str());
        ImGui::OpenPopup("Save material as");
    }
    nextAction("Revert");if(action("Revert",D::Icon::Reset,m.dirty))RevertMaterial();
    auto historyStep=[&](bool redo){
        m.FinishEdit();
        if((redo && m.cursor+1>=m.history.size()) || (!redo && !m.cursor))return;
        m.cursor=redo?m.cursor+1:m.cursor-1;m.value=m.history[m.cursor];m.dirty=m.value!=m.saved;++draftRevision;
    };
    nextAction("Undo");if(action("Undo",D::Icon::Undo,m.cursor>0 || m.gesture) || (shortcut && ImGui::IsKeyPressed(ImGuiKey_Z,false)))historyStep(false);
    nextAction("Redo");if(action("Redo",D::Icon::Redo,m.cursor+1<m.history.size()) || (shortcut && ImGui::IsKeyPressed(ImGuiKey_Y,false)))historyStep(true);
    nextAction("Browse");if(action("Browse",D::Icon::Folder,true))Browse(m.item);
    nextAction("References");if(action("References",D::Icon::Textures,true))referencesOpen=!referencesOpen;
    ImGui::Separator();
    ImGui::TextWrapped("%s",!materialMessage.empty()?materialMessage.c_str():readOnly?"Installed resource · Copy to Project makes an editable copy.":m.dirty?"Unsaved changes · Previewing the draft.":"Project asset · Shared assignments use the saved revision.");
    const float available=ImGui::GetContentRegionAvail().y;
    const float strip=referencesOpen?std::min(available*.26f,E::Px(158)):0.f;
    const float height=std::max(E::Px(105),available-strip-E::Px(4));
    constexpr auto tableFlags=ImGuiTableFlags_Resizable|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_SizingStretchProp;
    if(ImGui::BeginTable("Material panes",2,tableFlags,{0,height})){
        ImGui::TableSetupColumn("Preview",ImGuiTableColumnFlags_WidthStretch,.61f);
        ImGui::TableSetupColumn("Details",ImGuiTableColumnFlags_WidthStretch,.39f);
        ImGui::TableNextRow();ImGui::TableNextColumn();
        ImGui::BeginChild("Preview stage",{0,height-E::Px(5)},false);
        D::Label("Preview viewport",D::Type::PanelHeading);ImGui::SameLine();StudioSettings(view.environment);
        constexpr std::array<int,4> providers{4,0,1,5};
        constexpr std::array names{"Sphere","Cube","Plane","Cylinder"};
        for(size_t i=0;i<providers.size();++i){
            if(i && ImGui::GetContentRegionAvail().x>0 && ImGui::GetItemRectMax().x+E::Px(95)<ImGui::GetWindowPos().x+ImGui::GetWindowWidth())ImGui::SameLine();
            if(D::Button(names[i],D::ButtonKind::Toggle,{},view.geometry==providers[i]))view.geometry=providers[i];
        }
        const ImVec2 space=ImGui::GetContentRegionAvail(),a=ImGui::GetCursorScreenPos();
        const ImVec2 canvas{std::max(1.f,space.x),std::max(E::Px(64),space.y-E::Px(46))};
        ImGui::InvisibleButton("Orbit preview",canvas,ImGuiButtonFlags_MouseButtonLeft);
        auto* draw=ImGui::GetWindowDrawList();
        draw->AddRectFilled(a,{a.x+canvas.x,a.y+canvas.y},IM_COL32(39,44,53,255),E::Px(4));
        const auto scale=ImGui::GetIO().DisplayFramebufferScale;
        const float factor=std::min(1.f,1536.f/std::max(canvas.x*scale.x,canvas.y*scale.y));
        auto dimension=[&](float n){return std::clamp(int(std::ceil(n*factor/16))*16,32,1536);};
        view.width=dimension(canvas.x*scale.x);view.pixels=dimension(canvas.y*scale.y);
        thumbs.DrawDraft(a,{a.x+canvas.x,a.y+canvas.y});
        if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)){
            auto delta=ImGui::GetIO().MouseDelta;
            view.azimuth-=delta.x*.009f/D::DisplayScale();
            view.elevation=std::clamp(view.elevation+delta.y*.009f/D::DisplayScale(),-1.48f,1.48f);
        }
        if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Middle)){view.azimuth=.26f;view.elevation=.15f;view.distance=1.f;}
        if(ImGui::IsItemHovered())view.distance=std::clamp(view.distance*std::pow(.91f,ImGui::GetIO().MouseWheel),.45f,3.5f);
        const auto& status=thumbs.DraftStatus();
        draw->AddText({a.x+E::Px(10),a.y+E::Px(8)},D::Muted,status.empty()?"Drag to orbit   ·   Scroll to zoom":status.c_str());
        if(D::Action("Reset view",D::Icon::Reset,D::ButtonKind::Compact)){view.azimuth=.26f;view.elevation=.15f;view.distance=1.f;}
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Preview redraws: %zu   ·   Last CPU submission: %.2f ms",thumbs.DraftFrames(),thumbs.DraftSubmitMs());
        ImGui::EndChild();ImGui::TableNextColumn();
        ImGui::BeginChild("Material details",{0,height-E::Px(5)},false);
        D::Header("Material details",readOnly?"Read-only shared material":"Edits preview here until saved",D::Icon::Settings);
        ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha,.80f);ImGui::BeginDisabled(readOnly);
        bool changed=false;
        if(D::Section("Asset identity",D::Icon::Folder,false)){
            E::PropertyRow row("Display name");changed|=ImGui::InputText("##material name",&m.value.name);
        }
        MaterialEditor(m.value,changed);ImGui::EndDisabled();ImGui::PopStyleVar();
        if(changed){materialMessage.clear();m.gesture=true;m.dirty=m.value!=m.saved;++draftRevision;}
        if(m.gesture && !ImGui::IsAnyItemActive())m.FinishEdit();
        if(!diagnostic.empty()){materialMessage=std::exchange(diagnostic,{});}
        ImGui::EndChild();ImGui::EndTable();
    }
    if(referencesOpen)ReferencedTextures();
    if(ImGui::BeginPopupModal("Save material as",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
        ImGui::TextUnformatted("Create an independent material in Project Assets.");
        ImGui::InputText("Name",copyName.data(),copyName.size());
        if(D::Button("Create project material",D::ButtonKind::Primary)){
            auto valid=ValidateName(copyName.data());
            if(Check(valid,materialMessage) && !m.item.collection){
                auto copy=CreateMaterialAsset(doc.Project(),copyName.data(),&m.value);
                if(Check(copy,materialMessage)){
                    RegisterMaterial(*copy,copyName.data());
                    Item next{*copy,Kind::Material,copyName.data(),0,"Assets/Materials"};
                    if(LoadMaterial(next)){refresh=true;materialMessage="Created an independent project material.";ImGui::CloseCurrentPopup();}
                }
            }
        }
        ImGui::SameLine();if(D::Button("Cancel"))ImGui::CloseCurrentPopup();
        if(!materialMessage.empty())ImGui::TextWrapped("%s",materialMessage.c_str());
        ImGui::EndPopup();
    }
    if(std::exchange(closeMaterial,false)){
        if(material->dirty)ImGui::OpenPopup("Unsaved material");
        else LeaveMaterial();
    }
    ImGui::SetNextWindowPos(vp->GetCenter(),ImGuiCond_Appearing,{.5f,.5f});
    if(ImGui::BeginPopupModal("Unsaved material",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
        ImGui::TextUnformatted("Save your material changes before closing this draft?");
        if(D::Button("Save",D::ButtonKind::Primary) && SaveMaterial()){LeaveMaterial();ImGui::CloseCurrentPopup();}
        ImGui::SameLine();if(D::Button("Discard",D::ButtonKind::Destructive)){LeaveMaterial();ImGui::CloseCurrentPopup();}
        ImGui::SameLine();if(D::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)){nextMaterial.reset();ImGui::CloseCurrentPopup();}
        if(!materialMessage.empty())ImGui::TextWrapped("%s",materialMessage.c_str());
        ImGui::EndPopup();
    }
    ImGui::End();
}

const TextureRecord* ProjectContent::State::TextureMetadata(const Item& item)
{
    auto it=textureInfo.find(item.ref.uri);
    if(it==textureInfo.end()){
        auto read=ReadTexture(item.collection?*item.collection:doc.Project(),item.ref.uri);
        if(!read || read->id!=item.ref.id)return nullptr;
        it=textureInfo.emplace(item.ref.uri,std::move(*read)).first;
    }
    return it->second.id==item.ref.id?&it->second:nullptr;
}
void ProjectContent::State::TextureFacts(const Item& texture)
{
    const auto* t=TextureMetadata(texture);
    if(!t){ImGui::TextDisabled("Texture descriptor unavailable");return;}
    auto extent=thumbs.TextureExtent(texture.ref);
    const char* space=t->colorSpace==Asset::TextureColorSpace::SRGB?"sRGB":"Linear";
    if(extent)ImGui::TextDisabled("%d × %d   ·   %s   ·   %s",extent->x,extent->y,space,Roles[int(t->role)]);
    else ImGui::TextDisabled("%s   ·   %s",space,Roles[int(t->role)]);
}
void ProjectContent::State::ShowRelationships(const Item& item,bool reverse)
{
    const std::string key=std::string(reverse?"@used/":"@refs/")+(item.collection?"installed/":"project/")+FormatId(item.ref.id);
    auto& result=related[key];result={item.ref,reverse,(reverse?"Materials using ":"Textures for ")+item.label};
    result.owner=item.collection;
    if(!reverse && item.ref.id){
        const MaterialRecord* record=nullptr;std::optional<MaterialRecord> stored;
        if(material && material->item.ref==item.ref && material->item.collection==item.collection){
            record=&material->value;if(material->dirty)result.label+=" (draft)";
        }else{
            auto read=ReadMaterial(item.collection?*item.collection:doc.Project(),item.ref.uri);
            if(!Check(read,diagnostic) || read->id!=item.ref.id)return;
            stored=std::move(*read);record=&*stored;
        }
        for(const auto& t:record->bindings)if(t&&!std::ranges::contains(result.members,t->asset))result.members.push_back(t->asset);
    }
    listedPath.clear();typeFilter=-1;Navigate(key);search.fill(0);workspace=false;focusBrowser=true;
}
void ProjectContent::State::UpdateUsedBy(RelatedView& view)
{
    if(linkRead.valid()){
        if(linkRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        try{links=linkRead.get();linkError.clear();}
        catch(const std::exception& e){linkError=e.what();}
        linkGeneration=requestedGeneration;
    }
    if(queuedLinks){
        if(thumbs.ScheduleAuthoring([task=queuedLinks]{(*task)();},1024*1024)){
            linkRead=queuedLinks->get_future();queuedLinks.reset();
        }
        return;
    }
    if(linkGeneration!=generation){
        struct Input {SceneAssetRef ref;const Descriptor* source;fs::file_time_type stamp;};
        std::vector<Input> changed;std::set<std::string> present;
        for(const auto& i:items)if(i.kind==Kind::Material && i.ref.id && present.insert(i.ref.uri).second){
            auto found=stamps.find(i.ref.uri);const auto stamp=found==stamps.end()?fs::file_time_type{}:found->second;
            auto old=links.find(i.ref.uri);
            if(old==links.end() || old->second.stamp!=stamp)changed.push_back({i.ref,i.collection,stamp});
        }
        std::erase_if(links,[&](const auto& p){return !present.contains(p.first);});
        if(changed.empty())linkGeneration=generation;
        else {
            queuedLinks=std::make_shared<std::packaged_task<LinkIndex()>>(
                [todo=std::move(changed),project=doc.Project(),library=collection?std::optional<Descriptor>(collection->source):std::nullopt,prior=links]()mutable {
                    for(const auto& i:todo){
                        auto& result=prior[i.ref.uri];result={i.stamp};
                        auto record=ReadMaterial(i.source?*library:project,i.ref.uri);
                        if(!record || record->id!=i.ref.id){result.error="Unavailable material reference: "+i.ref.uri;continue;}
                        for(const auto& t:record->bindings)if(t&&!std::ranges::contains(result.textures,t->asset))result.textures.push_back(t->asset);
                    }
                    return prior;
                });
            requestedGeneration=generation;
            return;
        }
    }
    if(view.indexed==generation)return;
    view.indexed=generation;view.members.clear();listedPath.clear();
    for(const auto& item:items)if(item.kind==Kind::Material){
        auto i=links.find(item.ref.uri);if(i==links.end())continue;
        if(!i->second.error.empty()){linkError=i->second.error;continue;}
        if(std::ranges::contains(i->second.textures,view.origin) && !std::ranges::contains(view.members,item.ref))view.members.push_back(item.ref);
    }
}
void ProjectContent::State::ReferencedTextures()
{
    auto& m=*material;
    ImGui::BeginChild("Texture relationships",{},false,ImGuiWindowFlags_HorizontalScrollbar);
    D::Label(textureShelf?"Texture picker":"Referenced textures",D::Type::PanelHeading);
    ImGui::SameLine();if(D::Action(textureShelf?"Show bindings":"Pick textures",D::Icon::Textures,D::ButtonKind::Compact))textureShelf=!textureShelf;
    ImGui::SameLine();
    if(textureShelf){
        ImGui::SetNextItemWidth(E::Px(170));ImGui::InputTextWithHint("##texture search","Find a texture",textureSearch.data(),textureSearch.size());
        ImGui::SameLine();ImGui::TextDisabled("Drag onto a compatible slot");
    }else if(D::Action("Show in Content Browser",D::Icon::Folder,D::ButtonKind::Compact))ShowRelationships(m.item,false);
    const float room=ImGui::GetContentRegionAvail().x;
    const float card=textureShelf?E::Px(220):std::clamp((room-2*ImGui::GetStyle().ItemSpacing.x)/3.f,E::Px(242),E::Px(350));
    const float height=std::max(E::Px(48),std::min(E::Px(80),ImGui::GetContentRegionAvail().y-E::Px(4)));
    size_t count=0;
    auto tile=[&](const Item& item,const char* semantic){
        ImGui::PushID(item.ref.uri.c_str());
        if(count++)ImGui::SameLine();
        auto a=ImGui::GetCursorScreenPos();ImGui::InvisibleButton("Texture asset",{card,height});
        if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))Browse(item);
        if(textureShelf && ImGui::BeginDragDropSource()){
            CardPayload drag{doc.Project().id,item.collection?item.collection->id:doc.Project().id,item.ref.id};
            ImGui::SetDragDropPayload(Payloads[int(Kind::Texture)],&drag,sizeof(drag));ImGui::TextUnformatted(item.label.c_str());ImGui::EndDragDropSource();
        }
        if(ImGui::IsItemVisible()){
            auto* draw=ImGui::GetWindowDrawList();ImVec2 b{a.x+card,a.y+height};
            draw->AddRectFilled(a,b,D::Panel,E::Px(4));
            const float inset=E::Px(5),side=height-2*inset;
            thumbs.Draw(item,{a.x+inset,a.y+inset},{a.x+inset+side,a.y+height-inset});
            const float x=a.x+side+E::Px(12);
            D::TextClipped(*draw,{x,a.y+inset},{b.x-inset,a.y+height*.45f},item.label.c_str(),D::Font(D::Type::Medium),D::Ink);
            D::TextClipped(*draw,{x,a.y+height*.38f},{b.x-inset,a.y+height*.68f},semantic,D::Font(D::Type::Caption),D::Muted);
            if(const auto* metadata=TextureMetadata(item)){
                const auto extent=thumbs.TextureExtent(item.ref);
                const char* space=metadata->colorSpace==Asset::TextureColorSpace::SRGB?"sRGB":"Linear";
                char detail[64]{};
                if(extent)std::snprintf(detail,sizeof(detail),"%d × %d · %s",extent->x,extent->y,space);
                else std::snprintf(detail,sizeof(detail),"%s",space);
                D::TextClipped(*draw,{x,a.y+height*.66f},{b.x-inset,b.y-inset},detail,D::Font(D::Type::Caption),D::Muted);
            }
            if(ImGui::IsItemHovered()){ImGui::BeginTooltip();ImGui::TextUnformatted(item.label.c_str());TextureFacts(item);ImGui::TextUnformatted(item.ref.uri.c_str());ImGui::EndTooltip();}
        }
        ImGui::PopID();
    };
    if(textureShelf){
        if(shelfGeneration!=generation || shelfQuery!=textureSearch.data()){
            shelfQuery=textureSearch.data();shelfGeneration=generation;shelfItems.clear();
            for(size_t n=0;n<items.size();++n){
                const auto& i=items[n];
                if(i.kind==Kind::Texture && i.semantic!="Project copy" && (shelfQuery.empty() || ImStristr(i.label.c_str(),nullptr,shelfQuery.c_str(),nullptr)))shelfItems.push_back(n);
            }
        }
        const float stride=card+ImGui::GetStyle().ItemSpacing.x;
        const size_t first=std::min(shelfItems.size(),size_t(std::max(0.f,ImGui::GetScrollX())/stride));
        const size_t end=std::min(shelfItems.size(),first+size_t(ImGui::GetWindowWidth()/stride)+2);
        if(first){ImGui::Dummy({first*stride-ImGui::GetStyle().ItemSpacing.x,height});++count;}
        for(size_t j=first;j<end;++j){const auto& i=items[shelfItems[j]];tile(i,i.semantic.c_str());}
        if(end<shelfItems.size()){ImGui::SameLine();ImGui::Dummy({(shelfItems.size()-end)*stride-ImGui::GetStyle().ItemSpacing.x,height});}
    }else{
        for(size_t i=0;i<m.value.bindings.size();++i)if(const auto& t=m.value.bindings[i]){
            bool earlier=false;for(size_t j=0;j<i;++j)if(m.value.bindings[j] && m.value.bindings[j]->asset==t->asset)earlier=true;
            if(earlier)continue;
            auto found=SourceItem(t->asset,m.item.collection);
            if(found==items.end()){ImGui::TextWrapped("Missing %s texture: %s",Slots[i],t->asset.uri.c_str());continue;}
            const auto* meta=TextureMetadata(*found);
            const char* label=meta && meta->role==TextureRole::PackedORM?"Packed ORM":Slots[i];
            tile(*found,label);
        }
        if(!count)ImGui::TextDisabled("No texture bindings");
    }
    ImGui::EndChild();
}
