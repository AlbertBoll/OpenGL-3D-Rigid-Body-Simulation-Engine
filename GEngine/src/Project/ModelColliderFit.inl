// Included by the project Physics authoring provider. Only explicit fits read render geometry.
namespace GEngine::Project
{
    namespace
    {
        auto FitError(std::string reason) {return std::unexpected(Error{ErrorCode::InvalidDocument,{},std::move(reason)});}
    }
    Result<ColliderSource> ReadColliderSource(SceneDocument& doc,std::uint64_t id)
    {
        const auto* record=doc.Find(id);
        if(!record || (!record->mesh && !record->model))return FitError("Choose a mesh or model instance.");
        ColliderSource source;source.scale=record->transform.scale;
        if(!Math::IsFinite(source.scale) || glm::any(glm::lessThanEqual(source.scale,Vec3f(0))))
            return FitError("Collider fitting requires positive, finite entity scale.");
        for(auto parent=record->parent;parent;){
            auto* e=doc.Find(parent);
            if(!e || (e->body && e->body->Bound()) || e->transform!=EditorTransformValue{})
                return FitError("Unparent the instance before fitting Physics under a transformed or body-bound ancestor.");
            parent=e->parent;
        }
        const auto owner=doc.Scene().GetEntityByUUID(id);
        auto append=[&](_Entity draw)->Result<void>{
            if(!draw || !draw.HasAllComponents<Component::MeshRendererComponent>())return FitError("A model draw is unavailable.");
            Mat4 local(1);auto parent=draw;
            while(parent && parent!=owner){local=std::as_const(parent).GetComponent<Component::Transform3DComponent>().GetTransform()*local;parent=parent.GetParent();}
            if(!parent)return FitError("A model draw no longer belongs to this instance.");
            const auto& renderer=std::as_const(draw).GetComponent<Component::MeshRendererComponent>();
            auto view=doc.Resources().GeometrySource(renderer.mesh);
            if(!view || !view->source)return FitError("The retained CPU geometry is unavailable.");
            const auto& mesh=*view->source;
            if(renderer.submesh>=mesh.Submeshes().size())return FitError("The rendered submesh is unavailable.");
            const auto layout=mesh.Layout();
            auto position=std::ranges::find(layout.attributes,VertexSemantic::Position,&VertexAttribute::semantic);
            if(position==layout.attributes.end() || position->scalar!=VertexScalarFormat::Float32 || position->components<3)
                return FitError("The position stream cannot be fitted.");
            const auto range=mesh.Submeshes()[renderer.submesh];
            constexpr size_t maxVertices=1024*1024,maxTriangles=2*1024*1024;
            if(range.elementCount%3 || mesh.VertexCount()>maxVertices || range.elementCount/3>maxTriangles-source.triangles)
                return FitError("The mesh exceeds the bounded collider source budget.");
            std::vector<unsigned char> used(mesh.VertexCount());
            const size_t endElement=size_t(range.firstElement)+range.elementCount;
            for(size_t elem=range.firstElement;elem<endElement;++elem){
                size_t index=elem;
                if(mesh.IndexFormat()==MeshIndexFormat::UInt16){uint16_t i;std::memcpy(&i,mesh.Indices().data()+2*elem,2);index=i;}
                else if(mesh.IndexFormat()==MeshIndexFormat::UInt32){uint32_t i;std::memcpy(&i,mesh.Indices().data()+4*elem,4);index=i;}
                if(index>=used.size())return FitError("A draw references a vertex outside its position stream.");
                if(used[index])continue;
                used[index]=1;
                Vec3f v;std::memcpy(&v,mesh.Vertices().data()+index*layout.strideBytes+position->offsetBytes,sizeof(float)*3);
                v=Vec3f(local*glm::vec4(v,1));
                if(!Math::IsFinite(v) || !Math::IsFinite(v*source.scale))return FitError("A transformed vertex is nonfinite.");
                if(source.vertices.size()==maxVertices)return FitError("The instance exceeds one million referenced vertices.");
                source.vertices.push_back(v);
            }
            source.triangles+=unsigned(range.elementCount/3);++source.draws;return {};
        };
        if(record->model){
            auto* model=doc.ModelBinding(id);if(!model)return FitError("The model has no published mesh draws.");
            for(const auto& draw:model->draws)if(auto ok=append(doc.Scene().GetEntityByUUID(draw.entity));!ok)return std::unexpected(ok.error());
        }else if(auto ok=append(owner);!ok)return std::unexpected(ok.error());
        if(source.vertices.empty())return FitError("There are no referenced vertices to fit.");
        return source;
    }

    Result<FittedCollider> FitCollider(const ColliderSource& source,size_t kind,ModelColliderFit recipe)
    {
        const auto began=std::chrono::steady_clock::now();
        if(source.vertices.empty())return FitError("Source geometry is empty.");
        recipe.sourceVertices=unsigned(source.vertices.size());recipe.sourceTriangles=source.triangles;
        recipe.sourceDraws=source.draws;recipe.faces=0;recipe.limited=false;
        FittedCollider result;
        glm::dvec3 lo(source.vertices.front()),hi(lo);
        double sphereRadius=0,radial=0;
        for(const auto& v:source.vertices){
            const glm::dvec3 p(v);lo=glm::min(lo,p);hi=glm::max(hi,p);
            sphereRadius=std::max(sphereRadius,glm::length(p));
            radial=std::max(radial,std::hypot(p.x,p.z));
        }
        if(kind==0){
            BoxShapeDesc b{Vec3f((hi-lo)*.5),Vec3f((hi+lo)*.5)};unsigned flat=0;
            for(int i=0;i<3;++i)if(lo[i]==hi[i]){
                if(++flat>1)return FitError("A line or point cannot form a Box Collider.");
                b.halfExtents[i]=.01f/source.scale[i];b.center[i]-=b.halfExtents[i];
            }
            result.shape=b;
        }else if(kind==1 || kind==2){
            if(source.scale.x!=source.scale.y || source.scale.x!=source.scale.z)
                return FitError("Jolt round-shape editing requires positive uniform scale. Use Box or Convex Hull for this scale.");
            if(kind==1)result.shape=SphereShapeDesc{float(sphereRadius)};
            else {
                if(!(radial>0))return FitError("A Capsule requires stored vertices away from its Y axis.");
                // Shortest origin-centred Y segment for this enclosing radius.
                double half=0;
                for(const auto& v:source.vertices){
                    const double lateral=double(v.x)*v.x+double(v.z)*v.z;
                    half=std::max(half,std::abs(double(v.y))-std::sqrt(std::max(0.,radial*radial-lateral)));
                }
                result.shape=CapsuleShapeDesc{float(radial),float(half)};
            }
        }else if(kind==3){
#ifdef GENGINE_WITH_JOLT
            if(recipe.vertexLimit<4 || recipe.vertexLimit>JPH::ConvexHullShape::cMaxPointsInHull ||
               !(recipe.tolerance>0) || !std::isfinite(recipe.tolerance))return FitError("Choose 4–256 vertices and a positive finite tolerance in metres.");
            JPH::ConvexHullBuilder::Positions points;
            points.reserve(source.vertices.size());
            for(const auto v:source.vertices){const auto p=v*source.scale;points.emplace_back(p.x,p.y,p.z);}
            JPH::ConvexHullBuilder builder(points);const char* error=nullptr;
            auto status=builder.Initialize(int(recipe.vertexLimit),recipe.tolerance,error);
            using Status=JPH::ConvexHullBuilder::EResult;
            if(status!=Status::Success && status!=Status::MaxVerticesReached)
                return FitError(error?error:"Source geometry has no valid three-dimensional hull.");
            JPH::Vec3 center;float volume;builder.GetCenterOfMassAndVolume(center,volume);
            if(!std::isfinite(volume)||volume<=0 || builder.GetFaces().size()<4)return FitError("A planar or degenerate source cannot form a solid convex hull.");
            recipe.limited=status==Status::MaxVerticesReached;
            recipe.faces=unsigned(builder.GetFaces().size());
            std::vector<unsigned char> selected(points.size());ConvexHullShapeDesc hull;
            for(auto* face:builder.GetFaces()){
                auto* edge=face->mFirstEdge;
                do{selected[edge->mStartIdx]=1;edge=edge->mNextEdge;}while(edge!=face->mFirstEdge);
            }
            for(size_t i=0;i<selected.size();++i)if(selected[i])hull.points.push_back(source.vertices[i]);
            if(auto ok=PrepareColliderHull(hull,source.scale);!ok)return FitError(std::string(ok.error().message));
            result.shape=std::move(hull);
#else
            return FitError("This build does not include Jolt hull generation.");
#endif
        }else return FitError("The selected collider type cannot be fitted.");
        result.recipe=recipe;
        result.milliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-began).count();
        return result;
    }
}
