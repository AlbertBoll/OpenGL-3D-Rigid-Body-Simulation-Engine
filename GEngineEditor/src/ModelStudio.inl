// Model inspection shares the thumbnail studio, renderer and publication queue.
bool ThumbnailService::ReuseModel(const ModelSettings& settings)
{
    if(Model(settings.asset))return true;
    auto& s=*state;auto& live=s.doc.ModelAssets();
    for(const auto& [uri,source]:live.models)
        if(ShareModelGeometry(source,settings,live))return true;
    for(const auto& [uri,source]:s.models.models)if(source.record.geometryKey==settings.geometryKey){
        auto donor=SceneAssetRef{source.record.id,uri};Adopt(donor);
        return ShareModelGeometry(live.models.at(donor.uri),settings,live);
    }
    return false;
}
void ThumbnailService::CloseModel()
{
    auto& s=*state;
    if(s.modelStage.root)(void)s.studio.DestroyEntity(s.modelStage.root);
    s.modelStage={};s.trim=true;
}
void ThumbnailService::DrawModel(ImVec2 a,ImVec2 b,const SceneAssetRef* expected) const
{
    if(expected && state->modelStage.asset!=*expected)return;
    if(auto& image=state->modelStage.image;image)UI::DrawImage(&*image,a,b,{0,1},{1,0},{1,1,1,1});
}
const std::string& ThumbnailService::ModelStatus() const{return state->modelStage.status;}
size_t ThumbnailService::ModelFrames() const{return state->modelStage.frames;}
double ThumbnailService::ModelSubmitMs() const{return state->modelStage.submitMs;}

std::vector<BackgroundTask> ThumbnailService::ImportPreviewTasks(const AssetItem& item) const
{
    const auto& s=*state;
    std::vector<BackgroundTask> tasks;
    if(!item.stageLease || item.kind!=AssetKind::Model)return tasks;
    if(s.active && s.active->item.ref==item.ref && s.pending){
        const auto& work=*s.pending;
        auto count=[&](const char* name,size_t done,size_t total){
            if(total)tasks.push_back(PreparationStep(name,done==total ? TaskState::Completed :
                TaskState::Running,done,total));
        };
        if(auto i=work.staging.models.find(item.ref.uri);i!=work.staging.models.end())
            count("Geometry",i->second.meshes.size(),i->second.record.model.meshes.size());
        count("Textures",work.imageIndex,work.images.size());
        count("Materials",work.materialIndex,work.materials.size());
        const bool rendered=s.modelStage.asset==item.ref && s.modelStage.image;
        tasks.push_back(PreparationStep("Shaders",work.materialIndex==work.materials.size() && rendered ?
            TaskState::Completed : TaskState::Running,0,0,0,rendered && work.materialIndex<work.materials.size() ? "Preview ready" : ""));
        tasks.push_back(PreparationStep("Studio light",rendered ? TaskState::Completed : TaskState::Queued));
    }else if(!Model(item.ref) || s.modelStage.asset!=item.ref || !s.modelStage.image){
        tasks.push_back(PreparationStep("Geometry",TaskState::Running));
    }
    return tasks;
}

void ThumbnailService::RenderModel(const AssetItem& item,const ModelStudioView& view,MousePickFrameBuffer& picking,
    PointShadowFrameBuffer& point,CascadeShadowFrameBuffer& sun)
{
    auto& s=*state;auto& stage=s.modelStage;
    const bool newSession=stage.session!=view.session;
    // The job keeps its single staged model private until the complete card
    // can be published. Redraw it in the interactive studio as bindings arrive.
    ModelCache* staging=nullptr;
    if(item.stageLease && s.active && s.active->item.ref==item.ref && s.pending && !s.obsolete){
        const auto candidate=s.pending->staging.models.find(item.ref.uri);
        if(candidate!=s.pending->staging.models.end() &&
           candidate->second.meshes.size()==candidate->second.record.model.meshes.size()){
            staging=&s.pending->staging;
            QueueRequest(item,true,true);
        }
    }
    if(!newSession && stage.asset==item.ref && stage.revision==view.revision && stage.camera==view.camera &&
        stage.anisotropy==s.doc.EffectiveAnisotropy()){
        stage.RefreshPost(s.doc.ViewSettings().bloom[0],stage.status);return;
    }
    auto* model=staging?&staging->models.at(item.ref.uri):Model(item.ref);
    if(!model){
        const auto* failure=Error(item);
        if(*failure)stage.status=failure;
        else {RequestModel(item);stage.status="Preparing model geometry...";}
        return;
    }
    const bool live=s.doc.ModelAssets().models.contains(item.ref.uri);
    auto& mats=live?s.doc.MaterialAssets():s.surfaces;
    if(staging){
        if(!stage.preview.neutral){
            auto handle=s.doc.Resources().NeutralPreviewMaterial();
            if(!handle){stage.status=DescribeSceneResourceError(handle.error());return;}
            if(!*handle){stage.status="Preparing preview shaders...";return;}
            stage.preview.neutral=*handle;
        }
        if(stage.asset!=item.ref || newSession){
            stage.retainedMaterials.clear();
            for(const auto& [uri,material]:s.pending->materials)stage.retainedMaterials.insert(uri);
        }
    }else if(newSession || stage.asset!=item.ref || stage.bindings!=view.bindingRevision){
        stage.retainedMaterials.clear();
        auto ready=[&](const SceneAssetRef& ref){
            stage.retainedMaterials.insert(ref.uri);
            if(!ref.id || mats.materials.contains(ref.uri))return true;
            if(live){s.AdoptMaterial(ref.uri);if(mats.materials.contains(ref.uri))return true;}
            else if(auto from=s.doc.MaterialAssets().materials.find(ref.uri);from!=s.doc.MaterialAssets().materials.end()){
                mats.materials.emplace(ref.uri,from->second);return true;
            }
            AssetItem mat{ref,AssetKind::Material,{},0,{},{},item.collection,item.stageLease};
            const char* error=Error(mat);stage.status=*error?error:"Preparing material bindings...";
            if(!*error)QueueRequest(mat,true,true);return false;
        };
        for(unsigned i=0;i<model->record.materialIds.size();++i)if(!ready(ImportedMaterial(model->record,i)))return;
        for(const auto& [k,ref]:model->record.defaults)if(!ready(ref))return;
        for(const auto& [k,ref]:view.materials)if(!ready(ref))return;
    }
    if(stage.asset!=item.ref || !std::ranges::equal(stage.poses,view.poses,[](const auto& a,const auto& b){return a.node==b.node && a.transform==b.transform;})){
        if(stage.root)(void)s.studio.DestroyEntity(stage.root);
        stage.root={};stage.binding={};stage.parts.clear();stage.assigned.clear();stage.bindings=0;stage.asset=item.ref;stage.poses=view.poses;
        stage.preview.pending.clear();
        if(!staging)stage.preview.neutral={};
    }
    if(newSession){stage.bindings=stage.revision=0;stage.session=view.session;}
    const auto start=std::chrono::steady_clock::now();
    Card result;s.Render(item,result,s.doc.Resources(),mats,staging?*staging:live?s.doc.ModelAssets():s.models,picking,point,sun,&view.camera,&view);
    stage.submitMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    stage.status=std::move(result.error);if(s.preparingEnvironment)return;stage.revision=view.revision;stage.camera=view.camera;
    stage.anisotropy=s.doc.EffectiveAnisotropy();
    if(stage.status.empty()){
        ++stage.frames;
        if(item.stageLease && LoadingTrace())LoadingEvent("import-view",stage.preview.pending.empty()?"authored":"preview",
            std::format("{},{},{},{},{}",stage.binding.draws.size(),stage.preview.pending.size(),stage.submitMs,view.camera.azimuth,item.ref.uri));
    }
}

bool ThumbnailService::State::PrepareModelSubject(const AssetItem& item,const ModelStudioView& view,
    SceneRenderResources& resources,MaterialCache& mats,ModelCache& cache,Vec3f& lo,Vec3f& hi,std::string& error)
{
    auto& stage=modelStage;const auto& record=cache.models.at(item.ref.uri);
    const auto& project=item.collection?*item.collection:doc.Project();
    if(stage.binding.nodes.empty()){
        ProjectModelInstance instance;instance.asset=item.ref;instance.nodeEdits=view.poses;
        Component::VisibilityComponent visible;visible.layers=2;
        const bool preview=item.stageLease && pending && &cache==&pending->staging;
        auto result=InstantiateModel(project,studio,stage.root,instance,visible,resources,mats,cache,preview?&stage.preview:nullptr);
        if(!result){error=result.error().detail;return false;}
        stage.binding=std::move(*result);
        // Import settings have no draft slot edits. The normal instance binder
        // has already resolved the model defaults, including any fallback.
        if(preview)stage.bindings=view.bindingRevision;
    }
    if(stage.parts.empty() || stage.scale!=view.rootScale){
        if(!studio.SetLocalScale(stage.root,view.rootScale)){error="The model scale is unavailable.";return false;}
        stage.scale=view.rootScale;stage.parts.clear();
        stage.parts.reserve(stage.binding.draws.size());
        for(const auto& draw:stage.binding.draws){
            auto e=studio.GetEntityByUUID(draw.entity);
            auto id=studio.RenderData().Identify(static_cast<entt::entity>(e));
            auto world=EditorCore::GizmoWorldMatrix(studio,e);
            auto geometry=resources.GeometrySource(record.meshes.at(draw.mesh));
            if(!id || !world || !geometry || geometry->geometry.bounds.empty){error="Model draw bounds are unavailable.";return false;}
            const auto& box=geometry->geometry.bounds;Vec3f a(FLT_MAX),b(-FLT_MAX);
            for(int i=0;i<8;++i){
                glm::vec4 local{0,0,0,1};for(int j=0;j<3;++j)local[j]=float((i&(1<<j))?box.maximum[j]:box.minimum[j]);
                Vec3f v=*world*local;a=glm::min(a,v);b=glm::max(b,v);
            }
            stage.parts.push_back({*id,a,b});
        }
        stage.assigned.resize(stage.parts.size());
    }
    if(stage.parts.size()!=stage.binding.draws.size()){error="Incomplete preview geometry.";return false;}
    if(stage.revision==view.revision && stage.bindings==view.bindingRevision){lo=stage.focusMin;hi=stage.focusMax;return true;}
    stage.hidden.clear();stage.highlight.clear();stage.guides.clear();
    Vec3f allLo(FLT_MAX),allHi(-FLT_MAX),selLo(FLT_MAX),selHi(-FLT_MAX);
    auto flag=[](const auto& values,size_t n){return n<values.size() && values[n]!=0;};
    for(size_t i=0;i<stage.parts.size();++i){
        const auto& draw=stage.binding.draws[i];const auto& part=stage.parts[i];
        const bool hidden=view.collisionPage?view.collisionMode==1:(!view.visible.empty() && !flag(view.visible,draw.node)) || (view.isolatedMesh>=0 && draw.mesh!=view.isolatedMesh);
        const bool selected=!view.collisionPage && flag(view.selected,draw.node) && (view.selectedMesh<0 || draw.mesh==view.selectedMesh);
        const bool framed=flag(view.framed,draw.node) && (view.framedMesh<0 || draw.mesh==view.framedMesh);
        if(stage.bindings!=view.bindingRevision){
            const ModelSlotKey key{draw.node,draw.mesh,draw.primitive};
            SceneAssetRef binding{draw.defaultMaterialId,draw.defaultMaterialUri};
            if(auto it=record.record.defaults.find(key);it!=record.record.defaults.end())binding=it->second;
            else {
                auto g=resources.GeometrySource(record.meshes[draw.mesh]);if(!g){error="Mesh unavailable.";return false;}
                binding=ImportedMaterial(record.record,g->source->Submeshes()[draw.primitive].materialSlot);
            }
            if(auto it=view.materials.find(key);it!=view.materials.end())binding=it->second;
            auto handle=ResolveMaterial(project,binding.id,binding.uri,resources,mats);
            if(!handle){error=handle.error().detail;return false;}
            if(stage.assigned[i]!=*handle){
                auto renderer=studio.RenderData().Get<Component::MeshRendererComponent>(part.id);
                if(!renderer){error="Preview draw has retired.";return false;}
                renderer->material=*handle;
                auto assigned=resources.AssignRenderable(studio.GetEntityByUUID(draw.entity),*renderer);
                if(!assigned){error=DescribeSceneResourceError(assigned.error());return false;}
                stage.assigned[i]=*handle;
            }
        }
        allLo=glm::min(allLo,part.lo);allHi=glm::max(allHi,part.hi);
        if(hidden){stage.hidden.push_back(part.id);continue;}
        if(selected){stage.highlight.push_back(part.id);selLo=glm::min(selLo,part.lo);selHi=glm::max(selHi,part.hi);}
        if(view.collisionPage || view.framed.empty() || framed){lo=glm::min(lo,part.lo);hi=glm::max(hi,part.hi);}
    }
    stage.bindings=view.bindingRevision;
    std::ranges::sort(stage.hidden);std::ranges::sort(stage.highlight);
    stage.minimum=allLo;stage.maximum=allHi;
    if(lo.x>hi.x){lo=allLo;hi=allHi;}
    if(lo.x>hi.x){error="No admitted model geometry.";return false;}
    if(view.collisionPage){
        for(const auto& line:view.colliderLines){lo=glm::min(lo,glm::min(line.start,line.end));hi=glm::max(hi,glm::max(line.start,line.end));}
        if(view.collisionMode!=0)stage.guides.insert(stage.guides.end(),view.colliderLines.begin(),view.colliderLines.end());
    }
    stage.focusMin=lo;stage.focusMax=hi;
    const bool hasSelection=selLo.x<=selHi.x;
    if(view.bounds || stage.highlight.size()>FrameSubmissionDesc::SelectionCapacity){
        const auto a=hasSelection?selLo:allLo,b=hasSelection?selHi:allHi;
        Vec3f corners[8];for(int i=0;i<8;++i)for(int j=0;j<3;++j)corners[i][j]=(i&(1<<j))?b[j]:a[j];
        for(int i=0;i<8;++i)for(int j=0;j<3;++j)if(!(i&(1<<j)))
            stage.guides.push_back({corners[i],corners[i|(1<<j)],{.94f,.72f,.26f,1}});
    }
    if(stage.highlight.size()>FrameSubmissionDesc::SelectionCapacity)stage.highlight.clear();
    if(view.pivot){
        Mat4 world(1);
        auto chosen=std::ranges::find(view.selected,1);
        if(chosen!=view.selected.end()){
            auto pivot=EditorCore::GizmoWorldMatrix(studio,studio.GetEntityByUUID(stage.binding.nodes[chosen-view.selected.begin()]));
            if(pivot)world=*pivot;
        }
        const Vec3f origin=world[3];const float len=std::max(.001f,glm::length(hi-lo)*.14f);
        constexpr Vec4f colors[]={{1,.25f,.2f,1},{.3f,.95f,.45f,1},{.25f,.56f,1,1}};
        for(int i=0;i<3;++i)stage.guides.push_back({origin,origin+glm::normalize(Vec3f(world[i]))*len,colors[i]});
    }
    return true;
}
