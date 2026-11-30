// Collider drafts belong to a named scene instance. The studio never owns a Physics World.
void ProjectContent::State::SyncCollision(ModelDocument& d,bool reload)
{
    auto& c=d.collision;
    const auto* e=d.request.instances && d.request.targets.size()==1?doc.Find(d.request.targets.front()):nullptr;
    if(!e || !e->model || e->model->asset!=d.request.item.ref || !e->body || !e->body->colliderAttached){
        if(c.loaded || reload){const bool pending=c.dirty && !reload;c=CollisionDraft{};c.conflict=c.dirty=pending;d.view.colliderLines.clear();++d.view.revision;}
        return;
    }
    if(!reload && c.loaded && c.revision==doc.Revision())return;
    auto& scene=doc.Scene();auto* physics=scene.GetPhysicsSystem();
    const auto body=scene.GetBodyBinding(scene.GetEntityByUUID(e->id));
    const auto handle=body?std::optional{*body}:std::nullopt;
    std::uintptr_t identity{};std::uint64_t shapeRevision{};
    if(physics && body)if(auto actual=physics->ReadBodyCollider(*body)){identity=actual->identity;shapeRevision=actual->revision;}
    bool eligible=true;
    for(auto* parent=doc.Find(e->parent);parent;parent=doc.Find(parent->parent))
        if((parent->body && parent->body->Bound()) || parent->transform!=EditorTransformValue{}){eligible=false;break;}
    const bool same=c.loaded && SameCollider(c.saved,e->body->collider) && c.savedFit==e->body->fit && c.scale==e->transform.scale &&
        std::ranges::equal(c.poses,e->model->nodeEdits,[](const auto& a,const auto& b){return a.node==b.node && a.transform==b.transform;}) &&
        c.bodyIdentity==identity && c.shapeRevision==shapeRevision && c.boundBody==handle && c.parent==e->parent && c.fitSourceEligible==eligible;
    if(!reload && same){c.revision=doc.Revision();return;}
    if(!reload && c.loaded && (c.dirty || c.future.valid())){
        c.queued.reset();c.future={};c.conflict=true;c.valid=false;c.revision=doc.Revision();c.confirmation.reset();
        c.status="The target shape, scale or bindings changed. Revert to inspect the current collider.";return;
    }
    auto savedOutline=same?std::move(c.savedOutline):std::vector<FrameDebugLine>{};
    const auto mode=c.mode;c=CollisionDraft{};c.mode=mode;c.loaded=true;c.revision=doc.Revision();
    c.boundBody=handle;c.parent=e->parent;c.fitSourceEligible=eligible;c.bodyIdentity=identity;c.shapeRevision=shapeRevision;c.scale=e->transform.scale;c.poses=e->model->nodeEdits;
    c.saved=c.input=e->body->collider;c.savedFit=c.fit=e->body->fit;c.settings=c.fit.value_or(ModelColliderFit{});
    ++d.view.revision;
    if(!savedOutline.empty()){
        c.savedOutline=std::move(savedOutline);d.view.colliderLines=c.savedOutline;c.valid=true;c.published=body && identity;return;
    }
    d.view.colliderLines.clear();
    if(physics && body && identity){
        std::array<FrameDebugLine,1024> storage;DebugGeometry wire(storage);
        if(physics->AppendPresentationGeometry(wire,*body,Vec3f(0),Quat(1,0,0,0))){
            d.view.colliderLines.assign(wire.Lines().begin(),wire.Lines().end());
            for(auto& line:d.view.colliderLines){line.color={.28f,1.f,.54f,1};line.depth=DebugDepth::Overlay;}
            c.savedOutline=d.view.colliderLines;c.published=c.valid=true;return;
        }
        c.status="The published shape outline is unavailable.";return;
    }
    if(e->body->Bound()){c.status="The runtime body binding is unavailable.";return;}
    PrepareCollision(d,false);
}

void ProjectContent::State::PrepareCollision(ModelDocument& d,bool fit)
{
    auto& c=d.collision;
    if(!c.loaded || c.conflict || d.request.targets.size()!=1)return;
    const auto* entity=doc.Find(d.request.targets.front());
    if(!entity || !entity->body || !entity->body->colliderAttached || !entity->model || entity->model->asset!=d.request.item.ref)return;
    c.queued.reset();c.future={};c.confirmation.reset();c.valid=false;c.manual=false;
    std::optional<ColliderSource> source;
    if(fit){
        c.dirty=true;
        auto input=ReadColliderSource(doc,entity->id);
        if(!input){c.status=input.error().detail;return;}source=std::move(*input);
    }
    const auto scale=entity->transform.scale;auto recipe=c.fit;
    if(!fit && !c.generated && c.input.index()!=c.saved.index())recipe.reset();
    c.reservation=1024*1024+(source?source->vertices.size()*64:0);
    if(c.reservation>DefaultModelRequestBytes){c.status="Source geometry exceeds the fitting worker budget.";return;}
    c.queued=std::make_shared<CollisionDraft::Task>([source=std::move(source),shape=c.input,settings=c.settings,recipe,scale]() mutable -> Result<ColliderCandidate>{
        ColliderCandidate out;
        if(source){
            auto generated=FitCollider(*source,shape.index(),settings);if(!generated)return std::unexpected(generated.error());
            out.fitted=true;out.shape=std::move(generated->shape);out.fit=generated->recipe;out.milliseconds=generated->milliseconds;
        }else{out.shape=std::move(shape);out.fit=recipe;}
        ProjectBody draft;draft.collider=out.shape;draft.fit=out.fit;
        if(auto check=CheckColliderScale(draft.collider,draft.fit.has_value(),scale);!check)return std::unexpected(check.error());
        auto prepared=CreateCollisionShape(EffectiveProjectCollider(draft,scale));
        if(!prepared)return std::unexpected(Error{ErrorCode::InvalidDocument,{},std::string(prepared.error().message)});
        std::array<FrameDebugLine,1024> storage;DebugGeometry lines(storage);
        if(!PhysicsSystem::AppendColliderPreview(lines,**prepared,{},Quat(1,0,0,0),{.3f,1.f,.56f,1}))
            return std::unexpected(Error{ErrorCode::Limit,{},"The shape exceeds the outline budget."});
        out.outline.assign(lines.Lines().begin(),lines.Lines().end());
        for(auto& line:out.outline)line.depth=DebugDepth::Overlay;
        return out;
    });
    c.future=c.queued->get_future();c.status=fit?"Fitting the model geometry…":"Validating the collider…";
}

void ProjectContent::State::PollCollision(ModelDocument& d)
{
    auto& c=d.collision;if(!c.future.valid())return;
    if(c.queued && thumbs.ScheduleAuthoring([task=c.queued]{(*task)();},c.reservation))c.queued.reset();
    if(c.future.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
    try{
        auto result=c.future.get();
        if(!result){c.status=result.error().detail;return;}
        c.generated=result->fitted || c.generated;c.input=std::move(result->shape);c.fit=std::move(result->fit);
        if(result->fitted)c.milliseconds=result->milliseconds;
        c.valid=true;c.published=false;c.dirty=!SameCollider(c.saved,c.input) || c.fit!=c.savedFit;
        d.view.colliderLines=std::move(result->outline);if(!c.dirty)c.savedOutline=d.view.colliderLines;++d.view.revision;
        c.status=c.dirty?"Validated draft. Apply updates this entity.":"Validated authored collider.";
    }catch(const std::exception& ex){c.status=ex.what();}
}

bool ProjectContent::State::ApplyCollision(ModelDocument& d,bool confirmed)
{
    SyncCollision(d);auto& c=d.collision;
    if(!c.dirty)return true;
    if(!c.loaded || c.conflict || !c.valid || c.future.valid() || d.request.targets.size()!=1){
        modelMessage="Revert the stale collider or validate its draft before applying.";return false;
    }
    const auto id=d.request.targets.front();
    const auto* recipe=c.generated && c.fit?&*c.fit:nullptr;
    auto result=doc.SetCollider(id,c.input,confirmed && c.confirmation?&*c.confirmation:nullptr,recipe);
    if(!result){
        c.status=modelMessage=result.error().detail;
        auto& scene=doc.Scene();auto entity=scene.GetEntityByUUID(id);auto handle=scene.GetBodyBinding(entity);
        auto* sys=scene.GetPhysicsSystem();
        if(!confirmed && handle && sys && c.input.index()!=3 && c.saved.index()!=3){
            auto body=*doc.Find(id)->body;body.collider=c.input;body.fit=c.fit;
            auto assessment=scene.AssessBodyColliderReplacement(entity,EffectiveProjectCollider(body,c.scale));
            if(sys->CanConfirmColliderRisk(assessment))
                if(auto token=sys->PrepareColliderConfirmation(assessment))c.confirmation.emplace(std::move(*token));
        }
        return false;
    }
    modelMessage="Applied collider to "+doc.Find(id)->name+".";SyncCollision(d,true);return true;
}

void ProjectContent::State::DrawCollisionDetails(ModelDocument& d)
{
    auto& c=d.collision;
    D::Header("Collision details","Scene instance component",D::Icon::Physics);
    if(!c.loaded){
        if(c.conflict)ImGui::TextWrapped("This collider target is no longer available.");
        else ImGui::TextWrapped("Open Collision Editor from the Collider on one scene model instance. A model asset has no collider of its own.");
        if(c.dirty && D::Button("Discard stale draft"))SyncCollision(d,true);
        return;
    }
    const auto* entity=doc.Find(d.request.targets.front());if(!entity)return;
    D::Label(entity->name.c_str());ImGui::TextDisabled("Entity %s",FormatId(entity->id).c_str());
    constexpr std::array modes{"Mesh only","Collider only","Mesh + Collider"};
    {E::PropertyRow row("Preview");if(ImGui::BeginCombo("##mode",modes[c.mode])){
        for(int i=0;i<3;++i)if(ImGui::Selectable(modes[i],i==c.mode)){c.mode=i;d.view.collisionMode=i;++d.view.revision;}
        ImGui::EndCombo();
    }}
    ImGui::Separator();
    if(d.MaterialDirty())ImGui::TextWrapped("Apply or revert the pending material bindings before editing collision.");
    const bool busy=c.future.valid();
    ImGui::BeginDisabled(c.conflict || d.MaterialDirty() || busy);
    if(ColliderFields(c.input)){
        c.manual=c.dirty=true;c.valid=c.generated=false;c.fit=c.saved.index()==c.input.index()?c.savedFit:std::nullopt;
        if(c.fit){c.fit->sourceVertices=c.fit->sourceTriangles=c.fit->sourceDraws=c.fit->faces=0;c.fit->limited=false;}
        c.confirmation.reset();
    }
    const bool hull=c.input.index()==3;
    if(hull){
        constexpr std::array<unsigned,3> limits{24,64,128};int quality=3;
        for(int i=0;i<3;++i)if(limits[i]==c.settings.vertexLimit && c.settings.tolerance==.001f)quality=i;
        {E::PropertyRow row("Hull quality");if(ImGui::Combo("##quality",&quality,"Low\0Balanced\0High\0Custom\0")){
            if(quality<3){c.settings.vertexLimit=limits[quality];c.settings.tolerance=.001f;}
            else if(std::ranges::find(limits,c.settings.vertexLimit)!=limits.end())++c.settings.vertexLimit;
        }}
        if(quality==3){int n=int(c.settings.vertexLimit);
            if(E::Number("Vertex limit",n,1.f,"Requested maximum vertices",E::Numeric::Closed(4,256)))c.settings.vertexLimit=unsigned(n);
            E::Number("Tolerance (m)",c.settings.tolerance,.0001f,"Requested hull simplification tolerance",E::Numeric::Closed(.000001f,1.f),E::Numeric::Accept{},E::Numeric::PreciseFormat);}
    }
    if(D::Action(hull?"Generate hull":"Fit to Model",D::Icon::Geometry,D::ButtonKind::Primary))PrepareCollision(d,true);
    else if(c.manual && !ImGui::IsAnyItemActive() && !E::Numeric::HasError()){
        c.manual=false;if(!hull || std::get<ConvexHullShapeDesc>(c.input).points.size()>=4)PrepareCollision(d,false);
        else c.status="Generate a hull or supply at least four non-coplanar points.";
    }
    ImGui::EndDisabled();
    if(busy && D::Button("Cancel preparation",D::ButtonKind::Compact)){SyncCollision(d,true);c.status="Preparation cancelled.";}
    ImGui::Separator();D::Label("Displayed shape");
    D::Label(d.view.colliderLines.empty()?"Preparing outline":c.published?"Published Physics collider":c.valid?(c.dirty?"Validated draft":"Validated authored collider"):"Last valid outline",D::Type::Medium,D::Muted);
    if(c.valid && ImGui::TreeNode("Effective geometry")){
        ProjectBody body;body.collider=c.input;body.fit=c.fit;
        const auto effective=EffectiveProjectCollider(body,c.scale);
        std::visit([&](const auto& shape){
            if constexpr(requires{shape.halfExtents;}){
                E::ReadOnly("Full size (m)",E::DecimalVector(2.f*shape.halfExtents).c_str());
                E::ReadOnly("Local offset (m)",E::DecimalVector(shape.center).c_str());
            }
            if constexpr(requires{shape.radius;})E::ReadOnly("Radius (m)",std::format("{:.4g}",shape.radius).c_str());
            if constexpr(requires{shape.halfLength;})E::ReadOnly("End-to-end (m)",std::format("{:.4g}",2*(shape.halfLength+shape.radius)).c_str());
            if constexpr(requires{shape.points;})ImGui::Text("%zu hull vertices",shape.points.size());
        },effective);
        E::ReadOnly("Instance scale",E::DecimalVector(c.scale).c_str());ImGui::TreePop();
    }
    if(c.fit && c.fit->sourceVertices && c.valid){
        const auto& r=*c.fit;ImGui::TextWrapped("%u source vertices   ·   %u triangles   ·   %u draws",r.sourceVertices,r.sourceTriangles,r.sourceDraws);
        if(auto* h=std::get_if<ConvexHullShapeDesc>(&c.input)){
            ImGui::TextWrapped("%zu hull vertices   ·   %u polygon faces",h->points.size(),r.faces);
            ImGui::TextWrapped("Requested limit %u   ·   tolerance %.6g m",r.vertexLimit,r.tolerance);
            if(r.limited)ImGui::TextWrapped("Vertex limit reached before the requested tolerance.");
        }
    }
    if(c.milliseconds>0 && c.valid)ImGui::Text("Last fit %.2f ms",c.milliseconds);
    if(hull && ImGui::TreeNode("Hull limitations")){
        ImGui::TextWrapped("One convex hull bridges holes, gaps and concavities. A simplified hull may leave source vertices outside the requested tolerance.");ImGui::TreePop();
    }
    if(!c.status.empty())ImGui::TextWrapped("%s",c.status.c_str());
    ImGui::BeginDisabled(!c.valid || !c.dirty || c.conflict || busy || d.MaterialDirty());
    if(D::Action("Apply Collider",D::Icon::Check,D::ButtonKind::Primary))ApplyCollision(d);
    ImGui::EndDisabled();if(D::Action("Revert",D::Icon::Reset,D::ButtonKind::Compact)){SyncCollision(d,true);modelMessage.clear();}
    if(c.confirmation){
        if(D::Button("Confirm added overlap"))ApplyCollision(d,true);
        if(D::Button("Cancel replacement"))c.confirmation.reset();
    }
}
