// Page presentation for the retained Model document. A draw keeps its imported key in every view.
void ProjectContent::State::IndexModelMaterials(ModelDocument& d)
{
    d.groups.clear();d.bindingValues.clear();d.bindingValues.reserve(d.slots.size());
    std::map<std::string_view,size_t> groupIndex;
    for(size_t i=0;i<d.slots.size();++i){
        const auto& s=d.slots[i];const auto& defaults=d.request.instances?d.saved:d.value;
        auto found=defaults.find(s.key);ModelDocument::BindingValue b;
        b.mapped=found!=defaults.end();const auto& inherited=b.mapped?found->second:s.imported;b.ref=inherited;
        if(d.request.instances){
            if(auto pending=d.pending.find(s.key);pending!=d.pending.end()){
                b.overridden=pending->second.has_value();b.ref=pending->second.value_or(inherited);
            }else for(size_t k=0;k<d.targetBindings.size();++k){
                const auto& target=d.targetBindings[k];auto it=target.find(s.key);
                const bool local=it!=target.end();const auto& ref=local?it->second:inherited;
                if(!k){b.ref=ref;b.overridden=local;}else{b.mixed|=b.ref!=ref;b.mixedOwner|=b.overridden!=local;}
            }
        }
        d.bindingValues.push_back(std::move(b));const auto& value=d.bindingValues.back();
        auto [g,fresh]=groupIndex.emplace(value.mixed?std::string_view{}:value.ref.uri,d.groups.size());
        if(fresh)d.groups.push_back({value.ref,value.mixed,{}});
        d.groups[g->second].draws.push_back(i);
    }
}

void ProjectContent::State::DrawModelList(ModelDocument& d,const ModelRecord& record)
{
    D::Header("Material assignments",d.request.instances?"Scene instance bindings":"Model default bindings",D::Icon::Materials);
    if(D::ContentTab("By material",!d.byNode))d.byNode=false;
    ImGui::SameLine();if(D::ContentTab("By node",d.byNode))d.byNode=true;
    auto select=[&](size_t i){
        d.slot=i;d.scope={i};d.node=int(d.slots[i].key[0]);d.mesh=int(d.slots[i].key[1]);UpdateModelSelection(d,record.model,false);
    };
    if(d.byNode){
        DrawModelHierarchy(d,record.model);
        if(!d.filtered.empty() && ImGui::CollapsingHeader("Draw assignments",ImGuiTreeNodeFlags_DefaultOpen)){
            std::optional<size_t> chosen;
            for(auto i:d.filtered){ImGui::PushID(int(i));if(ImGui::Selectable(d.slots[i].title.c_str(),d.scope.size()==1 && d.scope.front()==i))chosen=i;ImGui::PopID();}
            if(chosen)select(*chosen);
        }
        return;
    }
    ImGui::TextDisabled("%zu groups   ·   %zu assignments",d.groups.size(),d.slots.size());
    for(const auto& g:d.groups){
        ImGui::PushID(g.mixed?"##mixed":g.ref.uri.c_str());
        const Item* surface=g.mixed?nullptr:&BindingItem(d,g.ref);
        const float side=E::Px(32);const auto a=ImGui::GetCursorScreenPos();
        ImGui::Dummy({side,side});if(surface)thumbs.Draw(*surface,a,{a.x+side,a.y+side});
        ImGui::SameLine();ImGui::AlignTextToFramePadding();
        const bool open=ImGui::TreeNodeEx("##group",ImGuiTreeNodeFlags_SpanAvailWidth,"%s  (%zu)",surface?surface->label.c_str():"Mixed",g.draws.size());
        if(ImGui::IsItemHovered() && surface)ImGui::SetTooltip("%s",surface->ref.uri.c_str());
        if(open){
            if(g.draws.size()>1 && D::Button("Select all assignments",D::ButtonKind::Compact)){
                d.node=d.mesh=-1;UpdateModelSelection(d,record.model,false);d.scope=g.draws;d.slot=g.draws.front();
            }
            for(auto i:g.draws){ImGui::PushID(int(i));if(ImGui::Selectable(d.slots[i].title.c_str(),d.scope.size()==1 && d.slot==i))select(i);
                if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",d.slots[i].title.c_str());ImGui::PopID();}
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
}

void ProjectContent::State::DrawModelSlots(ModelDocument& d,const ModelRecord&)
{
    if(d.scope.empty() || d.bindingValues.empty()){D::EmptyState("No assignments","Choose a draw in the assignment list.",D::Icon::Materials);return;}
    const auto& slot=d.slots[d.scope.front()];const auto& b=d.bindingValues[d.scope.front()];
    bool mixed=b.mixed,mixedOwner=b.mixedOwner,canReset=false;
    for(auto i:d.scope){const auto& other=d.bindingValues[i];mixed|=other.mixed || b.ref!=other.ref;
        mixedOwner|=other.mixedOwner || other.overridden!=b.overridden;
        canReset|=d.request.instances?(other.overridden||other.mixedOwner):other.mapped;}
    const bool locked=d.collision.dirty || d.stale || d.bindingConflict || (!d.request.instances && d.request.item.collection);
    const Item* surface=mixed?nullptr:&BindingItem(d,b.ref);
    D::Header("Assignment details",d.request.instances?"Scene instance / Overrides":"Model asset / Defaults",D::Icon::Materials);
    if(surface){const auto a=ImGui::GetCursorScreenPos();const float side=E::Px(58);ImGui::Dummy({side,side});thumbs.Draw(*surface,a,{a.x+side,a.y+side},true);
        D::Label(surface->label.c_str(),D::Type::Semibold);}
    else D::Label("Mixed materials");
    if(d.scope.size()==1)ImGui::TextWrapped("%s",slot.title.c_str());
    ImGui::TextWrapped("%zu draw assignment%s%s",d.scope.size(),d.scope.size()==1?"":"s",
        d.request.instances?std::format(" on {} named instance{}",d.request.targets.size(),d.request.targets.size()==1?"":"s").c_str():" in this model");
    if(d.scope.size()>1 && ImGui::TreeNode("Affected draws")){
        for(auto i:d.scope)ImGui::TextWrapped("%s",d.slots[i].title.c_str());ImGui::TreePop();}
    const char* origin=d.request.instances?(mixedOwner?"Mixed inheritance":b.overridden?"Instance override":"Inherited model default"):
        canReset?"Model remap":"Imported material";
    D::Label(origin,D::Type::Caption,D::Muted);ImGui::Separator();
    ImGui::BeginDisabled(locked);
    if(auto chosen=MaterialPicker("Assign",mixed?SceneAssetRef{0,"Mixed"}:b.ref))StageModelSlots(d,chosen);
    ImGui::EndDisabled();
    auto next=[](const char* name){if(ImGui::GetItemRectMax().x+D::ActionSize(name,D::ButtonKind::Compact).x+ImGui::GetStyle().ItemSpacing.x<
        ImGui::GetWindowPos().x+ImGui::GetWindowContentRegionMax().x)ImGui::SameLine();};
    // A successful assignment can rebuild the index. Re-resolve actions on the following frame.
    ImGui::BeginDisabled(!surface);
    if(D::Action("Edit Material",D::Icon::Materials,D::ButtonKind::Compact))OpenMaterial(*surface);
    next("Browse");if(D::Action("Browse",D::Icon::Folder,D::ButtonKind::Compact))Browse(*surface);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(locked || !surface);
    if(D::Action("Make unique",D::Icon::Plus,D::ButtonKind::Compact))
        if(auto clone=CloneForSlot(surface->ref,modelMessage))StageModelSlots(d,clone);
    ImGui::EndDisabled();const char* reset=d.request.instances?"Reset override":"Restore imported";
    next(reset);ImGui::BeginDisabled(locked || !canReset);if(D::Action(reset,D::Icon::Reset,D::ButtonKind::Compact))StageModelSlots(d,{});
    ImGui::EndDisabled();
    if(d.scope.size()==1 && ImGui::TreeNode("Source identity")){ImGui::Text("Node %u   Mesh %u   Primitive %u",slot.key[0],slot.key[1],slot.key[2]);ImGui::TreePop();}
}

void ProjectContent::State::DrawDependencyList(ModelDocument& d)
{
    D::Header("Dependencies","Model resources",D::Icon::Folder);
    auto row=[&](const Item& asset){
        ImGui::PushID(asset.ref.uri.c_str());
        if(ImGui::Selectable(asset.label.c_str(),d.dependency==asset.ref.uri))d.dependency=asset.ref.uri;
        if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",asset.ref.uri.c_str());
        ImGui::PopID();
    };
    if(d.dependency.empty() && !d.effectiveMaterials.empty())d.dependency=d.effectiveMaterials.front().uri;
    if(ImGui::CollapsingHeader("Effective materials",ImGuiTreeNodeFlags_DefaultOpen))
        for(const auto& ref:d.effectiveMaterials)row(BindingItem(d,ref));
    ImGui::PushID("package");
    if(ImGui::CollapsingHeader("Imported package",ImGuiTreeNodeFlags_DefaultOpen))for(const auto& uri:d.importedDependencies)row(d.dependencies.at(uri));
    ImGui::PopID();
}
void ProjectContent::State::DrawDependencyDetails(ModelDocument& d)
{
    const Item* asset=nullptr;
    for(const auto& ref:d.effectiveMaterials)if(ref.uri==d.dependency){asset=&BindingItem(d,ref);break;}
    if(!asset)if(auto it=d.dependencies.find(d.dependency);it!=d.dependencies.end())asset=&it->second;
    if(!asset){D::EmptyState("Choose a dependency","Select a material or texture.",D::Icon::Folder);return;}
    D::Header("Resource details",asset->kind==Kind::Material?"Material":"Texture",Icons[int(asset->kind)]);
    const auto a=ImGui::GetCursorScreenPos();const float size=std::min(E::Px(112),ImGui::GetContentRegionAvail().x);
    ImGui::Dummy({size,size});thumbs.Draw(*asset,a,{a.x+size,a.y+size},true);
    D::Label(asset->label.c_str());ImGui::TextWrapped("%s",asset->ref.uri.c_str());ImGui::Spacing();
    if(asset->kind==Kind::Material && D::Action("Edit Material",D::Icon::Materials,D::ButtonKind::Compact))OpenMaterial(*asset);
    if(D::Action("Browse to asset",D::Icon::Folder,D::ButtonKind::Compact))Browse(*asset);
    if(asset->kind==Kind::Material)if(auto* mat=thumbs.PreparedMaterial(asset->ref)){
        if(ImGui::TreeNode("Texture bindings")){
            for(size_t i=0;i<mat->bindings.size();++i)if(const auto& binding=mat->bindings[i]){
                const auto& ref=binding->asset;auto known=FindItem(ref);
                const auto* texture=thumbs.PreparedTexture(ref);
                auto entry=d.dependencies.find(ref.uri);
                if(entry==d.dependencies.end()){
                    Item item=known!=items.end()?*known:Item{ref,Kind::Texture,texture?texture->name:"Texture",0,{}, {},asset->collection};
                    entry=d.dependencies.emplace(ref.uri,std::move(item)).first;
                }
                ImGui::PushID(int(i));D::Label(Slots[i],D::Type::Caption,D::Muted);
                if(ImGui::Selectable(entry->second.label.c_str()))d.dependency=ref.uri;
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
    }
    if(ImGui::TreeNode("Asset identity")){ImGui::TextUnformatted(FormatId(asset->ref.id).c_str());ImGui::TreePop();}
}

void ProjectContent::State::DrawStudioViewport(ModelDocument& d)
{
    auto& v=d.view;auto& cam=v.camera;const auto* published=thumbs.Model(d.request.item.ref);
    D::Label("Preview viewport",D::Type::PanelHeading);ImGui::SameLine();
    if(D::Button("View",D::ButtonKind::Compact))ImGui::OpenPopup("Preview view controls");
    if(ImGui::BeginPopup("Preview view controls")){
        const bool selectable=d.node>=0 && d.page!=ModelPage::Collision;
        if(D::MenuItem("Frame selected",nullptr,false,selectable && !d.filtered.empty())){v.framed=v.selected;v.framedMesh=d.mesh;cam.distance=1.f;++v.revision;}
        if(D::MenuItem("Isolate selected",nullptr,d.isolate,selectable)){d.isolate=!d.isolate;UpdateModelSelection(d,published->record.model,false);}
        if(D::MenuItem("Hide branch",nullptr,false,selectable)){d.hidden[d.node]=1;UpdateModelSelection(d,published->record.model,false);}
        if(D::MenuItem("Show all")){std::ranges::fill(d.hidden,0);d.isolate=false;UpdateModelSelection(d,published->record.model,false);}
        D::MenuSeparator();if(D::MenuItem("Bounds",nullptr,v.bounds)){v.bounds=!v.bounds;++v.revision;}
        if(D::MenuItem("Pivot",nullptr,v.pivot)){v.pivot=!v.pivot;++v.revision;}
        if(D::MenuItem("Reset camera")){cam.azimuth=.54f;cam.elevation=.19f;cam.distance=1.f;v.framed.clear();v.framedMesh=-1;++v.revision;}
        ImGui::EndPopup();
    }
    ImGui::SameLine();StudioSettings(cam.environment);modelEnvironment=cam.environment;
    const auto a=ImGui::GetCursorScreenPos();const auto room=ImGui::GetContentRegionAvail();
    const ImVec2 size{std::max(1.f,room.x),std::max(E::Px(64),room.y-ImGui::GetFrameHeightWithSpacing())};
    ImGui::InvisibleButton("Orbit model",size,ImGuiButtonFlags_MouseButtonLeft);
    if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)){
        const auto delta=ImGui::GetIO().MouseDelta;cam.azimuth-=delta.x*.009f/D::DisplayScale();
        cam.elevation=std::clamp(cam.elevation+delta.y*.009f/D::DisplayScale(),-1.48f,1.48f);
    }
    if(ImGui::IsItemHovered())cam.distance=std::clamp(cam.distance*std::pow(.91f,ImGui::GetIO().MouseWheel),.25f,5.f);
    const auto fb=ImGui::GetIO().DisplayFramebufferScale;
    const float factor=std::min(1.f,1536.f/std::max(size.x*fb.x,size.y*fb.y));
    auto dimension=[&](float px){return std::clamp(int(std::ceil(px*factor/16))*16,32,1536);};
    cam.width=dimension(size.x*fb.x);cam.pixels=dimension(size.y*fb.y);
    ImGui::GetWindowDrawList()->AddRectFilled(a,{a.x+size.x,a.y+size.y},D::Window);
    thumbs.DrawModel(a,{a.x+size.x,a.y+size.y});
    const auto& status=thumbs.ModelStatus();
    if(!status.empty())ImGui::GetWindowDrawList()->AddText({a.x+E::Px(8),a.y+E::Px(6)},D::Ink,status.c_str());
    D::Label("Drag to orbit   ·   Scroll to zoom",D::Type::Caption,D::Muted);
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Preview redraws: %zu   ·   Last CPU submission: %.2f ms",thumbs.ModelFrames(),thumbs.ModelSubmitMs());
}

void ProjectContent::State::DrawModelPages(ModelDocument& d,const ModelCache::Published& published)
{
    constexpr std::array pages{"Model","Materials","Collision","Dependencies"};
    for(int i=0;i<4;++i){if(i)ImGui::SameLine();if(D::ContentTab(pages[i],int(d.page)==i))d.page=ModelPage(i);}
    ImGui::Separator();
    auto& c=d.collision;
    if(d.page==ModelPage::Collision || c.dirty || c.future.valid()){
        SyncCollision(d);PollCollision(d);
        if(std::exchange(d.request.quickFit,false) && c.loaded && !c.dirty && !d.MaterialDirty())PrepareCollision(d,true);
    }
    const bool collision=d.page==ModelPage::Collision && c.loaded;
    const Vec3f scale=collision?c.scale:Vec3f(1);
    if(d.view.collisionPage!=collision || d.view.rootScale!=scale || d.view.collisionMode!=c.mode){
        d.view.collisionPage=collision;d.view.rootScale=scale;d.view.collisionMode=c.mode;++d.view.revision;
    }
    auto list=[&]{
        if(d.page==ModelPage::Materials)DrawModelList(d,published.record);
        else if(d.page==ModelPage::Dependencies)DrawDependencyList(d);
        else DrawModelHierarchy(d,published.record.model);
    };
    auto details=[&]{
        switch(d.page){
        case ModelPage::Model:DrawModelDetails(d,published.record);break;
        case ModelPage::Materials:DrawModelSlots(d,published.record);break;
        case ModelPage::Collision:DrawCollisionDetails(d);break;
        case ModelPage::Dependencies:DrawDependencyDetails(d);break;
        }
    };
    const bool narrow=ImGui::GetContentRegionAvail().x<E::Px(800);
    const float h=std::max(E::Px(140),ImGui::GetContentRegionAvail().y-E::Px(3));
    if(narrow){
        const float upper=std::max(E::Px(150),h*.57f);
        ImGui::BeginChild("Inspection viewport",{0,upper},true);DrawStudioViewport(d);ImGui::EndChild();
        const char* nav=d.page==ModelPage::Dependencies?"Resources":d.page==ModelPage::Materials?"Assignments":"Hierarchy";
        if(D::ContentTab(nav,!d.compactDetails))d.compactDetails=false;
        ImGui::SameLine();if(D::ContentTab("Details",d.compactDetails))d.compactDetails=true;
        ImGui::BeginChild("Inspection content",{0,0},true);if(d.compactDetails)details();else list();ImGui::EndChild();
        return;
    }
    const auto flags=ImGuiTableFlags_Resizable|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_SizingStretchProp;
    if(ImGui::BeginTable("Asset workspace panes",3,flags,{0,h})){
        ImGui::TableSetupColumn("Navigator",ImGuiTableColumnFlags_WidthStretch,.21f);
        ImGui::TableSetupColumn("Preview",ImGuiTableColumnFlags_WidthStretch,.51f);
        ImGui::TableSetupColumn("Inspector",ImGuiTableColumnFlags_WidthStretch,.28f);
        ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::BeginChild("Page navigator",{0,h-E::Px(6)},true);list();ImGui::EndChild();
        ImGui::TableNextColumn();ImGui::BeginChild("Inspection viewport",{0,h-E::Px(6)},true);DrawStudioViewport(d);ImGui::EndChild();
        ImGui::TableNextColumn();ImGui::BeginChild("Page inspector",{0,h-E::Px(6)},true);details();ImGui::EndChild();
        ImGui::EndTable();
    }
}
