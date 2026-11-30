// One retained Model Editor document, scoped to this project session.
bool ProjectContent::HasModelDocument() const{return state->modelDoc.has_value();}
void ProjectContent::ResumeModelWorkspace(){if(state->modelDoc){state->modelWorkspace=true;state->workspace=false;}}
void ProjectContent::OpenInstanceMaterials(std::span<const std::uint64_t> targets)
{
    if(targets.empty())return;
    auto& s=*state;const auto* first=s.doc.Find(targets.front());if(!first || !first->model)return;
    auto item=s.FindItem(first->model->asset);if(item==s.items.end())return;
    s.OpenModelDoc({*item,{targets.begin(),targets.end()},true,State::ModelPage::Materials});
}

bool ProjectContent::State::LoadModelDoc(ModelRequest request)
{
    const auto& item=request.item;
    const auto* published=thumbs.Model(item.ref);
    if(published && published->record.id!=item.ref.id){modelMessage="The model identity changed. Refresh the library.";return false;}
    int node=-1,mesh=-1;
    if(modelDoc && modelDoc->request.item.ref==item.ref && modelDoc->request.item.collection==item.collection){node=modelDoc->node;mesh=modelDoc->mesh;}
    ModelDocument fresh;fresh.view.camera.environment=modelEnvironment;fresh.page=request.page;fresh.request=std::move(request);
    fresh.node=node;fresh.mesh=mesh;fresh.view.session=++modelGeneration;modelDoc=std::move(fresh);
    workspace=false;modelWorkspace=true;returnToModel=false;modelMessage.clear();return true;
}
void ProjectContent::OpenInstanceCollision(std::uint64_t target,bool fit)
{
    auto& s=*state;const auto* e=s.doc.Find(target);if(!e || !e->model || !e->body || !e->body->colliderAttached)return;
    auto item=s.FindItem(e->model->asset);if(item!=s.items.end())s.OpenModelDoc({*item,{target},true,State::ModelPage::Collision,fit});
}
void ProjectContent::State::OpenModelDoc(ModelRequest request)
{
    if(modelDoc && modelDoc->request.item.ref==request.item.ref && modelDoc->request.item.collection==request.item.collection && modelDoc->request.instances==request.instances &&
        modelDoc->request.targets==request.targets){
        modelDoc->page=request.page;modelDoc->request.quickFit=request.quickFit;modelWorkspace=true;workspace=false;return;
    }
    if(modelDoc && modelDoc->Dirty()){nextModel=std::move(request);modelWorkspace=true;workspace=false;closeModel=true;return;}
    if(!LoadModelDoc(std::move(request)))diagnostic=modelMessage;
}
void ProjectContent::State::FinishModelClose()
{
    if(nextModel){auto next=std::exchange(nextModel,{});LoadModelDoc(std::move(*next));return;}
    modelDoc.reset();modelWorkspace=false;releaseModel=true;returnToModel=false;
}
void ProjectContent::State::RevertModel()
{
    if(!modelDoc)return;
    auto& d=*modelDoc;
    if(d.request.instances){d.pending.clear();d.bindingConflict=false;d.sceneRevision=~std::uint64_t{};UpdateModelBindings(d);modelMessage="Restored the scene assignments.";return;}
    const auto& item=d.request.item;
    const auto& project=item.collection?*item.collection:doc.Project();
    auto disk=ReadModelSettings(project,item.ref.uri);if(!Check(disk,modelMessage))return;
    if(disk->asset!=item.ref){modelMessage="The stored model identity changed.";return;}
    auto* published=thumbs.Model(item.ref);
    if(published && published->record.geometryKey!=disk->geometryKey){modelMessage="The imported geometry changed. Reopen the project.";return;}
    if(published && !item.collection && published->record.defaults!=disk->defaults){
        thumbs.Adopt(item.ref);
        if(!Check(doc.SaveModelDefaults(item.ref,published->record.defaults,disk->defaults),modelMessage))return;
    }
    d.saved=d.value=disk->defaults;d.history={d.saved};d.cursor=0;UpdateModelBindings(d);
    modelMessage="Restored saved model defaults.";
}
bool ProjectContent::State::CommitModel()
{
    if(!modelDoc)return true;
    auto& d=*modelDoc;const auto& item=d.request.item;
    if(d.collision.dirty)return ApplyCollision(d);
    if(d.stale || d.bindingConflict){modelMessage="The scene bindings changed. Revert the draft or reopen the intended targets.";return false;}
    if(!d.Dirty())return true;
    if(!d.request.instances){
        if(item.collection){modelMessage="Use Save As to create an editable project model.";return false;}
        thumbs.Adopt(item.ref);
        for(const auto& [k,mat]:d.value)thumbs.Adopt(mat);
        if(!Check(doc.SaveModelDefaults(item.ref,d.saved,d.value),modelMessage))return false;
        d.saved=d.value;thumbs.Invalidate(item.ref);
        modelMessage="Saved model defaults. Inheriting instances were updated.";
    }else{
        UpdateModelBindings(d);
        if(d.stale || d.bindingConflict){modelMessage="The captured scene targets changed. Revert before applying.";return false;}
        for(const auto& [k,mat]:d.pending)if(mat)thumbs.Adopt(*mat);
        auto applied=doc.EditComponents(d.request.targets,BatchComponent::ModelSlot,[&](EntityRecord& e)->Result<void>{
            if(!e.model || e.model->asset!=item.ref)return std::unexpected(Error{ErrorCode::Conflict,{},"An instance changed or retired."});
            for(const auto& [key,mat]:d.pending){
                auto& list=e.model->overrides;
                auto it=std::ranges::find_if(list,[&](const auto& o){return key==ModelSlotKey{o.node,o.mesh,o.primitive};});
                if(it!=list.end()){if(mat)it->material=*mat;else list.erase(it);}
                else if(mat)list.push_back({key[0],key[1],key[2],*mat});
            }
            return {};
        });
        if(!Check(applied,modelMessage))return false;
        d.pending.clear();modelMessage="Applied to the named scene instances. Scene Undo restores the prior bindings.";
    }
    d.sceneRevision=~std::uint64_t{};UpdateModelBindings(d);return true;
}

void ProjectContent::State::UpdateModelBindings(ModelDocument& d)
{
    auto& v=d.view;
    if(d.request.instances && d.sceneRevision!=doc.Revision()){
        d.stale=d.request.targets.empty();std::vector<ModelDefaults> now;now.reserve(d.request.targets.size());
        for(auto id:d.request.targets){
            const auto* entity=doc.Find(id);
            if(!entity || !entity->model || entity->model->asset!=d.request.item.ref){d.stale=true;break;}
            ModelDefaults mapped;
            for(const auto& o:entity->model->overrides)mapped.emplace(ModelSlotKey{o.node,o.mesh,o.primitive},o.material);
            now.push_back(std::move(mapped));
        }
        if(!d.stale){
            if(!d.pending.empty() && now!=d.targetBindings)d.bindingConflict=true;
            else d.targetBindings=std::move(now);
            const auto& poses=doc.Find(d.request.targets.front())->model->nodeEdits;
            if(!std::ranges::equal(poses,v.poses,[](const auto& a,const auto& b){return a.node==b.node && a.transform==b.transform;})){
                v.poses=poses;
            }
        }
    }
    d.sceneRevision=doc.Revision();
    v.materials=d.request.instances && !d.targetBindings.empty()?d.targetBindings.front():d.value;
    if(d.request.instances)for(const auto& [key,ref]:d.pending){if(ref)v.materials[key]=*ref;else v.materials.erase(key);}
    std::set<std::string_view> seen;
    d.effectiveMaterials.clear();
    for(const auto& slot:d.slots){
        const auto& base=d.request.instances && d.saved.contains(slot.key)?d.saved.at(slot.key):slot.imported;
        auto add=[&](const SceneAssetRef& ref){if(seen.insert(ref.uri).second)d.effectiveMaterials.push_back(ref);};
        if(!d.request.instances){
            auto draft=d.value.find(slot.key);
            if(draft!=d.value.end())add(draft->second);
            else {
                add(slot.imported);
                // A removed draft remap must override the studio's still-published default until Save.
                if(d.saved.contains(slot.key))v.materials.emplace(slot.key,slot.imported);
            }
            continue;
        }
        if(auto it=d.pending.find(slot.key);it!=d.pending.end()){add(it->second?*it->second:base);continue;}
        for(const auto& target:d.targetBindings){auto it=target.find(slot.key);add(it==target.end()?base:it->second);}
    }
    IndexModelMaterials(d);
    ++v.revision;++v.bindingRevision;
}

bool ProjectContent::State::InspectModel(ModelDocument& d,const ModelCache::Published& published)
{
    const auto& r=published.record;const auto& model=r.model;
    std::vector<ModelDocument::Mesh> info;info.reserve(model.meshes.size());
    for(auto handle:published.meshes){
        auto g=doc.Resources().GeometrySource(handle);if(!g){modelMessage=DescribeSceneResourceError(g.error());return false;}
        const auto& mesh=*g->source;
        bool uv=std::ranges::any_of(mesh.Layout().attributes,[](const auto& a){return a.semantic==VertexSemantic::TexCoord0;});
        size_t triangles=0;for(auto part:mesh.Submeshes())triangles+=part.elementCount/3;
        info.push_back({mesh.VertexCount(),triangles,g->geometry.bounds,uv});
    }
    d.nodeLabels.reserve(model.nodes.size());
    for(const auto& node:model.nodes){
        auto label=node.name;bool word=true;
        for(char& ch:label){
            if(ch=='_')ch=' ';
            if(word && ch>='a' && ch<='z')ch=char(ch-'a'+'A');
            word=ch==' ';
        }
        d.nodeLabels.push_back(label.empty()?"Unnamed node":std::move(label));
    }
    d.meshes=std::move(info);d.children.resize(model.nodes.size()+1);d.hidden.resize(model.nodes.size());
    for(const auto& mesh:d.meshes){d.vertices+=mesh.vertices;d.triangles+=mesh.triangles;}
    std::vector<Mat4> world;world.reserve(model.nodes.size());
    for(unsigned n=0;n<model.nodes.size();++n){
        const auto& source=model.nodes[n];const auto& t=source.transform;
        world.push_back((source.parent?world[*source.parent]:Mat4(1))*glm::translate(Mat4(1),t.translation)*glm::mat4_cast(t.rotation)*glm::scale(Mat4(1),t.scale));
        const auto& node=model.nodes[n];d.children[node.parent.value_or(model.nodes.size())].push_back(n);
        for(auto index:node.meshes){
            auto g=doc.Resources().GeometrySource(published.meshes[index]);const auto parts=g->source->Submeshes();
            const auto& box=d.meshes[index].bounds;
            if(!box.empty)for(unsigned corner=0;corner<8;++corner){
                Vec4f local{0,0,0,1};for(int a=0;a<3;++a)local[a]=float(corner&(1<<a)?box.maximum[a]:box.minimum[a]);
                const Vec3f p=world[n]*local;d.minimum=glm::min(d.minimum,p);d.maximum=glm::max(d.maximum,p);
            }
            for(unsigned k=0;k<parts.size();++k){
                auto slot=parts[k].materialSlot;auto mat=ImportedMaterial(r,slot);
                d.slots.push_back({{n,static_cast<unsigned>(index),k},slot,mat,std::format("{} / {}  ·  {}",node.name,model.meshes[index].name,k+1)});d.submitted+=parts[k].elementCount/3;
                d.dependencies.try_emplace(mat.uri,Item{mat,Kind::Material,model.materials[slot].name,0,{}, {},d.request.item.collection});
            }
        }
    }
    for(const auto& ref:r.textureAssets){
        auto i=SourceItem(ref,d.request.item.collection);
        if(i!=items.end())d.dependencies.try_emplace(ref.uri,*i);
        else {
            const auto* t=thumbs.PreparedTexture(ref);
            d.dependencies.try_emplace(ref.uri,Item{ref,Kind::Texture,t?t->name:"Imported texture",0,{}, {},d.request.item.collection});
        }
    }
    if(d.node>=int(model.nodes.size()))d.node=d.mesh=-1;
    for(const auto& [uri,asset]:d.dependencies)d.importedDependencies.push_back(uri);
    d.saved=d.value=r.defaults;d.history.push_back(d.saved);
    d.built=true;IncludeModelDependencies();UpdateModelSelection(d,model,true);UpdateModelBindings(d);return true;
}
void ProjectContent::State::IncludeModelDependencies()
{
    if(!modelDoc || !modelDoc->built || !modelDoc->request.item.collection)return;
    bool added=false;
    for(auto& [uri,asset]:modelDoc->dependencies){
        if(SourceItem(asset.ref,asset.collection)!=items.end())continue;
        const auto relative=PathFromUtf8(Descriptor::NativeUri(uri).substr(10)).parent_path();
        asset.folder=Utf8(fs::path("Installed Collections")/"StarterAssetLibrary"/relative);
        asset.semantic="Model dependency";items.push_back(asset);++counts[int(asset.kind)];
        ++generation;added=true;
        if(!std::ranges::contains(directories,asset.folder))directories.push_back(asset.folder);
    }
    if(added){std::ranges::sort(directories);std::ranges::sort(items,{},&Item::label);++generation;}
}

void ProjectContent::State::UpdateModelSelection(ModelDocument& d,const PreparedModel& model,bool chooseSlot)
{
    auto& v=d.view;v.visible.resize(model.nodes.size());v.selected.resize(model.nodes.size());
    for(unsigned n=0;n<model.nodes.size();++n){
        auto parent=model.nodes[n].parent;
        v.selected[n]=int(n)==d.node || (parent && v.selected[*parent]);
        v.visible[n]=!d.hidden[n] && (!parent || v.visible[*parent]);
    }
    if(d.isolate)for(size_t n=0;n<v.visible.size();++n)v.visible[n]&=v.selected[n];
    v.selectedMesh=d.mesh;v.isolatedMesh=d.isolate?d.mesh:-1;
    d.filtered.clear();
    for(size_t i=0;i<d.slots.size();++i){
        const auto& key=d.slots[i].key;
        if(d.node<0 || (v.selected[key[0]] && (d.mesh<0 || int(key[1])==d.mesh)))d.filtered.push_back(i);
    }
    if(d.filtered.empty())d.scope.clear();
    if(!d.filtered.empty() && (chooseSlot || !std::ranges::contains(d.filtered,d.slot))){d.slot=d.filtered.front();d.scope={d.slot};}
    ++v.revision;
}
const AssetItem& ProjectContent::State::BindingItem(ModelDocument& d,const SceneAssetRef& ref)
{
    auto known=SourceItem(ref,d.request.item.collection);if(known!=items.end())return *known;
    if(auto it=d.dependencies.find(ref.uri);it!=d.dependencies.end())return it->second;
    auto read=ReadMaterial(d.request.item.collection?*d.request.item.collection:doc.Project(),ref.uri);
    Item result{ref,Kind::Material,read?read->name:"Unresolved material",0,{}, {},d.request.item.collection};
    return d.dependencies.emplace(ref.uri,std::move(result)).first->second;
}
void ProjectContent::State::StageModelSlots(ModelDocument& d,std::optional<SceneAssetRef> choice)
{
    if(d.scope.empty())return;
    if(d.request.instances){
        for(auto i:d.scope)d.pending[d.slots[i].key]=choice;
    }else{
        auto next=d.value;
        for(auto i:d.scope){
            const auto& s=d.slots[i];
            if(choice && *choice!=s.imported)next[s.key]=*choice;else next.erase(s.key);
        }
        if(next==d.value)return;
        d.value=std::move(next);d.history.resize(d.cursor+1);
        if(d.history.size()==64)d.history.erase(d.history.begin());
        d.history.push_back(d.value);d.cursor=d.history.size()-1;
    }
    modelMessage.clear();UpdateModelBindings(d);
}

void ProjectContent::State::DrawModelHierarchy(ModelDocument& d,const PreparedModel& model)
{
    if(d.page!=ModelPage::Materials)D::Header("Model hierarchy","Imported source nodes",D::Icon::Models);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if(ImGui::InputTextWithHint("##node search","Search nodes or meshes",d.search.data(),d.search.size()) || d.searchMatch.size()!=model.nodes.size()){
        d.searchMatch.assign(model.nodes.size(),0);
        for(size_t i=model.nodes.size();i-- >0;){
            const auto& node=model.nodes[i];
            if(!d.search[0] || ImStristr(d.nodeLabels[i].c_str(),nullptr,d.search.data(),nullptr) || ImStristr(node.name.c_str(),nullptr,d.search.data(),nullptr) ||
                std::ranges::any_of(node.meshes,[&](auto m){return ImStristr(model.meshes[m].name.c_str(),nullptr,d.search.data(),nullptr)!=nullptr;}))d.searchMatch[i]=1;
            if(d.searchMatch[i] && node.parent)d.searchMatch[*node.parent]=1;
        }
    }
    if(ImGui::Selectable("Entire model",d.node<0)){d.node=d.mesh=-1;d.isolate=false;UpdateModelSelection(d,model,true);}
    auto tree=[&](auto&& self,unsigned n)->void{
        if(!d.searchMatch[n])return;
        const auto& node=model.nodes[n];ImGui::PushID(int(n));
        auto flags=ImGuiTreeNodeFlags_OpenOnArrow|ImGuiTreeNodeFlags_SpanAvailWidth;
        if(d.node==int(n) && d.mesh<0)flags|=ImGuiTreeNodeFlags_Selected;
        if(node.meshes.empty() && d.children[n].empty())flags|=ImGuiTreeNodeFlags_Leaf;
        if(d.search[0])ImGui::SetNextItemOpen(true);
        if(d.hidden[n])ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        const auto start=ImGui::GetCursorScreenPos();
        const bool open=ImGui::TreeNodeEx("##source node",flags,"      %s",d.nodeLabels[n].c_str());
        D::Glyph(*ImGui::GetWindowDrawList(),node.meshes.empty()?D::Icon::Folder:D::Icon::Models,
            {start.x+ImGui::GetTreeNodeToLabelSpacing()+E::Px(7),ImGui::GetItemRectMin().y+ImGui::GetItemRectSize().y*.5f},E::Px(12),D::Muted);
        if(d.hidden[n])ImGui::PopStyleColor();
        if(ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()){d.node=int(n);d.mesh=-1;UpdateModelSelection(d,model,true);}
        if(open){
            for(auto mesh:node.meshes){
                ImGui::PushID(int(mesh));const auto& name=model.meshes[mesh].name;
                if(ImGui::Selectable(name.empty()?"Unnamed mesh":name.c_str(),d.node==int(n)&&d.mesh==int(mesh))){
                    d.node=int(n);d.mesh=int(mesh);UpdateModelSelection(d,model,true);
                }
                ImGui::PopID();
            }
            for(auto child:d.children[n])self(self,child);
            ImGui::TreePop();
        }
        ImGui::PopID();
    };
    for(auto n:d.children.back())tree(tree,n);
}

void ProjectContent::State::DrawModelDetails(ModelDocument& d,const ModelRecord& record)
{
    const auto& model=record.model;
    D::Header(d.node<0?"Model details":"Node details",d.node<0?d.request.item.label.c_str():d.nodeLabels[d.node].c_str(),D::Icon::Models);
    if(d.node<0){
        D::Label("Geometry summary",D::Type::Semibold);
        E::ReadOnly("Nodes / meshes",std::format("{} / {}",model.nodes.size(),model.meshes.size()).c_str());
        E::ReadOnly("Unique vertices",std::to_string(d.vertices).c_str());
        E::ReadOnly("Unique triangles",std::to_string(d.triangles).c_str());
        E::ReadOnly("Draw triangles",std::to_string(d.submitted).c_str());
        E::ReadOnly("Imported materials",std::to_string(model.materials.size()).c_str());
        E::ReadOnly("Draw assignments",std::to_string(d.slots.size()).c_str());
        if(d.minimum.x<=d.maximum.x)E::ReadOnly("Model bounds (m)",E::DecimalVector(d.maximum-d.minimum).c_str());
        if(D::Section("Source and resources",D::Icon::Folder,false)){
            ImGui::TextWrapped("%s",record.uri.c_str());ImGui::TextDisabled("%s",model.decoder.c_str());
            for(const auto& src:model.sources)ImGui::TextWrapped("%s",src.relativePath.c_str());
            if(auto* live=thumbs.Model(d.request.item.ref);live && ImGui::TreeNode("Published mesh resources")){
                for(size_t i=0;i<live->meshes.size();++i)ImGui::Text("%s   %u / %llu",model.meshes[i].name.c_str(),live->meshes[i].index,static_cast<unsigned long long>(live->meshes[i].generation));
                ImGui::TreePop();
            }
        }
        return;
    }
    const auto& node=model.nodes[d.node];
    if(D::Section("Imported local transform",D::Icon::Transform,true)){
        E::ReadOnly("Position (m)",E::DecimalVector(node.transform.translation).c_str());
        E::ReadOnly("Rotation (deg)",E::DecimalVector(glm::degrees(glm::eulerAngles(node.transform.rotation))).c_str());
        E::ReadOnly("Scale",E::DecimalVector(node.transform.scale).c_str());
    }
    if(d.request.instances && d.request.targets.size()==1 && !d.stale && D::Section("Instance node transform",D::Icon::Transform,false)){
        const auto target=d.request.targets.front();const auto* entity=doc.Find(target);
        if(entity && entity->model){
            if(d.poseNode!=d.node || d.poseRevision!=doc.Revision()){
                d.pose=node.transform;
                for(const auto& edit:entity->model->nodeEdits)if(edit.node==d.node)d.pose=edit.transform;
                d.degrees=glm::degrees(glm::eulerAngles(d.pose.rotation));d.poseNode=d.node;d.poseRevision=doc.Revision();
            }
            ImGui::BeginDisabled(d.Dirty());
            E::XYZ("Local position",glm::value_ptr(d.pose.translation),0);
            E::XYZ("Local rotation (degrees)",glm::value_ptr(d.degrees),0,.25f);
            E::XYZ("Local scale",glm::value_ptr(d.pose.scale),1);
            if(D::Button("Apply node transform")){d.pose.rotation=glm::normalize(glm::quat(glm::radians(d.degrees)));
                if(Check(doc.SetModelNodeTransform(target,d.node,d.pose),modelMessage))modelMessage="Updated this scene instance's node pose.";}
            if(D::Button("Restore imported pose"))Check(doc.SetModelNodeTransform(target,d.node,node.transform),modelMessage);
            ImGui::EndDisabled();
        }
    }
    if(D::Section("Geometry",D::Icon::Geometry,true)){
        if(node.meshes.empty())ImGui::TextWrapped("This node groups descendants and has no direct mesh.");
        for(auto index:node.meshes){
            if(d.mesh>=0 && d.mesh!=int(index))continue;
            ImGui::PushID(int(index));const auto& m=d.meshes[index];
            D::Label(model.meshes[index].name.c_str(),D::Type::Medium);
            E::ReadOnly("Vertices / triangles",std::format("{} / {}",m.vertices,m.triangles).c_str());
            E::ReadOnly("Published UV channels",m.uv?"1  (UV0)":"0");
            if(!m.bounds.empty){
                E::ReadOnly("Local minimum (m)",E::DecimalVector(Vec3f(m.bounds.minimum[0],m.bounds.minimum[1],m.bounds.minimum[2])).c_str());
                E::ReadOnly("Local maximum (m)",E::DecimalVector(Vec3f(m.bounds.maximum[0],m.bounds.maximum[1],m.bounds.maximum[2])).c_str());
            }
            ImGui::PopID();
        }
    }
    if(D::Section("Source identities",D::Icon::Settings,false)){
        ImGui::TextWrapped("%s",node.name.c_str());ImGui::Text("Node %d",d.node);
        if(node.parent)ImGui::Text("Parent node %zu",*node.parent);else ImGui::TextUnformatted("Root node");
        for(auto m:node.meshes)ImGui::Text("Mesh %zu",m);
    }
}
#include "ModelCollision.inl"
#include "ModelPages.inl"

void ProjectContent::State::DrawModelWorkspace()
{
    if(!modelDoc){modelWorkspace=false;return;}
    auto& d=*modelDoc;const auto* vp=ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);ImGui::SetNextWindowSize(vp->Size);ImGui::SetNextWindowViewport(vp->ID);
    ImGui::Begin("Model Editor###ModelDocument",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoSavedSettings);
    auto action=[](const char* label,D::Icon icon,bool enabled,bool primary=false){
        ImGui::BeginDisabled(!enabled);bool click=D::Action(label,icon,D::ButtonKind::Compact,false,primary&&enabled);ImGui::EndDisabled();return click;
    };
    auto next=[](const char* label){if(ImGui::GetItemRectMax().x+D::ActionSize(label,D::ButtonKind::Compact).x+ImGui::GetStyle().ItemSpacing.x<=ImGui::GetWindowPos().x+ImGui::GetWindowContentRegionMax().x)ImGui::SameLine();};
    if(action("Scene Editor",D::Icon::Back,true))modelWorkspace=false;
    next("Model Editor");D::Label("Model Editor",D::Type::PanelHeading);
    next(d.request.item.label.c_str());ImGui::PushTextWrapPos(0);D::Label(d.request.item.label.c_str(),D::Type::Medium);ImGui::PopTextWrapPos();
    const bool collisionPage=d.page==ModelPage::Collision;
    const char* scope=collisionPage?(d.request.instances && d.request.targets.size()==1?"Scene instance / Collider":"Model asset / Inspection"):d.request.instances?"Scene instances / Overrides":d.request.item.collection?"Installed model / Defaults":"Model asset / Defaults";
    next(scope);D::Label(scope,D::Type::Caption,D::Muted);
    next("Close");if(action("Close",D::Icon::Stop,true))closeModel=true;
    next("Import Assets");if(action("Import Assets",D::Icon::Open,true))ResumeImports();
    ImGui::Separator();
    auto* published=thumbs.Model(d.request.item.ref);
    if(!published){thumbs.RequestModel(d.request.item);modelMessage=*thumbs.Error(d.request.item)?thumbs.Error(d.request.item):"Preparing model geometry...";}
    else if(!d.built && InspectModel(d,*published))modelMessage.clear();
    if(d.built && d.sceneRevision!=doc.Revision())UpdateModelBindings(d);
    const bool shortcut=ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput &&
        !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel) && ImGui::GetIO().KeyCtrl;
    const bool editable=d.built && !d.stale && !d.bindingConflict && (!d.request.item.collection || d.request.instances);
    if(!collisionPage){
        if(action(d.request.instances?"Apply overrides":"Save model",D::Icon::Save,editable && d.MaterialDirty() && !d.collision.dirty,d.MaterialDirty()) ||
            (editable && d.MaterialDirty() && !d.collision.dirty && shortcut && ImGui::IsKeyPressed(ImGuiKey_S,false)))CommitModel();
        if(!d.request.instances){
            const char* copyLabel=d.request.item.collection?"Copy to Project":"Save As";next(copyLabel);
            if(d.request.item.collection && action(copyLabel,D::Icon::Plus,true))CopyToProject(d.request.item);
            else if(!d.request.item.collection && action(copyLabel,D::Icon::Plus,d.built)){
                std::snprintf(modelCopyName.data(),modelCopyName.size(),"%s Copy",d.request.item.label.c_str());ImGui::OpenPopup("Save model as");
            }
        }
        next("Revert");if(action("Revert",D::Icon::Reset,d.MaterialDirty() || d.bindingConflict))RevertModel();
    }else if(shortcut && ImGui::IsKeyPressed(ImGuiKey_S,false) && d.collision.dirty)ApplyCollision(d);
    auto history=[&](bool redo){
        if(d.request.instances){
            if(d.Dirty()){modelMessage="Apply or revert pending assignments before using Scene Undo or Redo.";return;}
            auto changed=redo?doc.Redo():doc.Undo();
            if(Check(changed,modelMessage)){modelMessage=redo?"Scene edit reapplied.":"Scene edit undone.";UpdateModelBindings(d);}
        }else if((redo && d.cursor+1<d.history.size()) || (!redo && d.cursor)){
            d.cursor=redo?d.cursor+1:d.cursor-1;d.value=d.history[d.cursor];UpdateModelBindings(d);modelMessage.clear();
        }
    };
    next("Undo");if(action("Undo",D::Icon::Undo,editable && (d.request.instances?!d.Dirty():d.cursor>0)) || (shortcut && ImGui::IsKeyPressed(ImGuiKey_Z,false)))history(false);
    next("Redo");if(action("Redo",D::Icon::Redo,editable && (d.request.instances?!d.Dirty():d.cursor+1<d.history.size())) || (shortcut && ImGui::IsKeyPressed(ImGuiKey_Y,false)))history(true);
    next("Browse");if(action("Browse",D::Icon::Folder,true))Browse(d.request.item);
    if(d.page==ModelPage::Materials && !d.request.targets.empty()){
        const char* context=d.request.instances?"Open model defaults":"Edit instance overrides";
        next(context);if(action(context,D::Icon::Models,!d.stale)){
            auto request=d.request;request.instances=!request.instances;request.page=ModelPage::Materials;
            nextModel=std::move(request);closeModel=true;
        }
    }
    ImGui::Separator();
    if(d.stale)ImGui::TextWrapped("Instance target unavailable. Return to the scene and reopen the intended selection.");
    else if(d.bindingConflict)ImGui::TextWrapped("A target's assignments changed. Revert to reload the scene values.");
    else if(!modelMessage.empty())ImGui::TextWrapped("%s",modelMessage.c_str());
    else if(collisionPage && d.request.instances && !d.request.targets.empty()){
        const auto* e=doc.Find(d.request.targets.front());
        if(e)ImGui::TextDisabled("Collider on %s",e->name.c_str());
    }else if(collisionPage)ImGui::TextDisabled("Asset inspection");
    else if(d.collision.dirty)ImGui::TextWrapped("A collider draft is pending on the Collision page.");
    else if(d.request.instances){
        const auto* target=doc.Find(d.request.targets.front());
        if(d.request.targets.size()>1){
            if(D::Button("Targets",D::ButtonKind::Compact))ImGui::OpenPopup("Instance targets");
            if(ImGui::BeginPopup("Instance targets")){
                for(auto id:d.request.targets)if(auto* e=doc.Find(id))ImGui::Text("%s   %s",e->name.c_str(),FormatId(id).c_str());
                ImGui::EndPopup();
            }
            ImGui::SameLine();
        }
        ImGui::TextWrapped("Preview: %s  ·  %zu target%s  ·  %s",target?target->name.c_str():"Unavailable",d.request.targets.size(),d.request.targets.size()==1?"":"s",
            d.Dirty()?"Apply commits pending overrides.":"Overrides affect only these targets.");
    }else ImGui::TextWrapped("%s",d.request.item.collection?"Read-only installed model. Copy to Project includes its dependencies.":d.Dirty()?
        "Unsaved model default assignments. Save model updates inheriting instances.":"Default assignments are inherited by scene instances.");
    if(!d.built || !published){
        const auto a=ImGui::GetCursorScreenPos();const auto room=ImGui::GetContentRegionAvail();
        const auto side=std::max(1.f,std::min(room.x,room.y));
        const ImVec2 lo{a.x+(room.x-side)*.5f,a.y};
        thumbs.DrawModel(lo,{lo.x+side,lo.y+side});ImGui::Dummy({1,side});
    }
    if(d.built && published)DrawModelPages(d,*published);
    if(ImGui::BeginPopupModal("Save model as",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
        ImGui::TextWrapped("Create a project model descriptor sharing this import's geometry and texture files.");
        ImGui::InputText("Project model name",modelCopyName.data(),modelCopyName.size());
        if(D::Button("Create project model",D::ButtonKind::Primary)){
            auto valid=ValidateName(modelCopyName.data());const auto source=d.request.item;
            if(Check(valid,modelMessage) && !source.collection){
                auto ref=WriteModelSettings(doc.Project(),source.ref,d.saved,d.value,modelCopyName.data());
                if(Check(ref,modelMessage)){
                    auto pos=ref->uri.rfind('/');Item copy{*ref,Kind::Model,modelCopyName.data(),0,ref->uri.substr(10,pos-10),"Project model"};
                    thumbs.Adopt(source.ref);
                    if(auto settings=ReadModelSettings(doc.Project(),ref->uri))thumbs.ReuseModel(*settings);
                    items.push_back(copy);++counts[int(Kind::Model)];++generation;refresh=true;
                    nextModel=ModelRequest{std::move(copy)};ImGui::CloseCurrentPopup();
                    // Replace after drawing this frame; the pending bindings were saved into the copy.
                    d.saved=d.value;closeModel=true;
                }
            }
        }
        ImGui::SameLine();if(D::Button("Cancel"))ImGui::CloseCurrentPopup();
        if(!modelMessage.empty())ImGui::TextWrapped("%s",modelMessage.c_str());ImGui::EndPopup();
    }
    if(std::exchange(closeModel,false)){
        if(d.Dirty())ImGui::OpenPopup("Unsaved Model Editor changes");else FinishModelClose();
    }
    ImGui::SetNextWindowPos(vp->GetCenter(),ImGuiCond_Appearing,{.5f,.5f});
    if(ImGui::BeginPopupModal("Unsaved Model Editor changes",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
        const bool instance=modelDoc->request.instances;
        ImGui::TextUnformatted(modelDoc->collision.dirty?"Apply the validated collider draft before leaving this instance?":instance?"Apply the pending instance overrides before leaving this context?":"Save the pending model defaults before leaving this context?");
        if(D::Button(modelDoc->collision.dirty?"Apply Collider":instance?"Apply overrides":"Save model",D::ButtonKind::Primary) && CommitModel()){FinishModelClose();ImGui::CloseCurrentPopup();}
        ImGui::SameLine();if(D::Button("Discard",D::ButtonKind::Destructive)){FinishModelClose();ImGui::CloseCurrentPopup();}
        ImGui::SameLine();if(D::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)){nextModel.reset();ImGui::CloseCurrentPopup();}
        if(!modelMessage.empty())ImGui::TextWrapped("%s",modelMessage.c_str());ImGui::EndPopup();
    }
    ImGui::End();
}
