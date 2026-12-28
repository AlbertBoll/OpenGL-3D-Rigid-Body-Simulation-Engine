// GERV0002. Keep the serialization paired with static_geometry_key in the offline baker.
namespace
{
    using DepthDigest = ReflectionVisibility::Digest;
    using DepthShapes = std::map<std::tuple<Asset::MeshHandle,uint64_t,unsigned>,DepthDigest>;
    using DepthBytes = std::vector<unsigned char>;

    std::optional<DepthDigest> DepthHash(std::span<const unsigned char> bytes)
    {
        DepthDigest result{};
        if(bytes.size()>ULONG_MAX || BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
            const_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),result.data(),ULONG(result.size()))<0)
            return {};
        return result;
    }

    void DepthFloat(DepthBytes& out,float value)
    {
        const auto bytes=std::bit_cast<std::array<unsigned char,4>>(value==0.f ? 0.f : value);
        out.insert(out.end(),bytes.begin(),bytes.end());
    }

    std::optional<DepthDigest> MeshDepthShape(const SceneRenderResources& resources,Asset::MeshHandle handle,
                                               unsigned part,DepthShapes& cache)
    {
        auto view=resources.GeometrySource(handle);
        if(!view || !view->source)return {};
        const auto key=std::tuple{handle,view->geometry.revision,part};
        if(auto found=cache.find(key);found!=cache.end())return found->second;
        const auto& mesh=*view->source;
        auto layout=mesh.Layout();
        const auto pos=std::ranges::find(layout.attributes,VertexSemantic::Position,&VertexAttribute::semantic);
        if(pos==layout.attributes.end() || pos->scalar!=VertexScalarFormat::Float32 || pos->components<3 ||
           part>=mesh.Submeshes().size())return {};
        const auto range=mesh.Submeshes()[part];
        // MeshAsset already checked the index ranges. Stream indexed XYZ in bounded chunks.
        BCRYPT_HASH_HANDLE hash{};
        if(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash,nullptr,0,nullptr,0,0)<0)return {};
        std::array<float,3*1024> xyz;
        bool ok=true;
        for(size_t start=0;ok && start<range.elementCount;start+=1024){
            const auto count=std::min<size_t>(1024,range.elementCount-start);
            for(size_t i=0;i<count;++i){
                const size_t elem=range.firstElement+start+i;
                size_t index=elem;
                if(mesh.IndexFormat()==MeshIndexFormat::UInt16){
                    uint16_t v;std::memcpy(&v,mesh.Indices().data()+2*elem,2);index=v;
                }else if(mesh.IndexFormat()==MeshIndexFormat::UInt32){
                    uint32_t v;std::memcpy(&v,mesh.Indices().data()+4*elem,4);index=v;
                }
                auto* vertex=xyz.data()+3*i;
                std::memcpy(vertex,mesh.Vertices().data()+index*layout.strideBytes+pos->offsetBytes,12);
                for(int axis=0;axis<3;++axis)if(vertex[axis]==0.f)vertex[axis]=0.f;
            }
            ok=BCryptHashData(hash,reinterpret_cast<PUCHAR>(xyz.data()),ULONG(count*12),0)>=0;
        }
        DepthDigest result{};
        ok=ok && BCryptFinishHash(hash,result.data(),ULONG(result.size()),0)>=0;
        BCryptDestroyHash(hash);
        if(!ok)return {};
        cache.emplace(key,result);
        return result;
    }

    std::optional<bool> DepthOpaque(const MaterialCache& materials,const std::string& uri)
    {
        if(uri=="engine://materials/default")return true;
        auto m=materials.materials.find(uri);
        if(m==materials.materials.end())return {};
        return m->second.record.factors.kind==MaterialKind::Standard;
    }

    bool ReflectionBakeMatches(const SceneDocument& doc,const ModelCache& models,const MaterialCache& materials,
                               const DepthDigest& expected,DepthShapes& shapes,std::vector<EntityRenderId>& boxes)
    {
        boxes.clear();
        std::vector<DepthDigest> rows;
        std::unordered_map<uint64_t,const EntityRecord*> entities;
        for(const auto& entity:doc.Entities())entities.emplace(entity.id,&entity);
        for(const auto& entity:doc.Entities()){
            if((!entity.mesh && !entity.model) || !entity.visibility.enabled ||
               !(entity.visibility.layers & doc.ViewSettings().visibleLayers))continue;
            DepthBytes placement;
            bool movable=false;
            for(auto e=&entity;e;e=e->parent?entities.at(e->parent):nullptr){
                if(e->body && e->body->rigidAttached && e->body->properties.type!=Component::BodyType::Static){
                    movable=true;break;
                }
                const auto& t=e->transform;
                if(t==EditorTransformValue{})continue;
                placement.push_back('T');
                for(float v:{t.translation.x,t.translation.y,t.translation.z,t.rotation.x,t.rotation.y,t.rotation.z,
                             t.rotation.w,t.scale.x,t.scale.y,t.scale.z})DepthFloat(placement,v);
            }
            if(movable){
                // A mesh bound is not in general an occluder. The generated
                // Cube is exactly its local box, including non-central pivots.
                if(entity.mesh && entity.mesh->castShadows &&
                   std::holds_alternative<GeometryTemplates::Cube>(entity.mesh->geometry))
                    if(auto id=doc.Resolve(entity.id))boxes.push_back(*id);
                continue;
            }
            const auto add=[&](const DepthDigest& shape,const DepthBytes& nodes){
                DepthBytes row(shape.begin(),shape.end());
                row.insert(row.end(),nodes.begin(),nodes.end());
                row.insert(row.end(),placement.begin(),placement.end());
                auto digest=DepthHash(row);
                if(digest)rows.push_back(*digest);
                return digest.has_value();
            };
            if(entity.mesh){
                const auto& mesh=*entity.mesh;
                const auto opaque=DepthOpaque(materials,mesh.material.uri);
                if(!opaque)return false;
                if(!*opaque)continue;
                DepthBytes bytes;
                if(auto box=std::get_if<GeometryTemplates::Cube>(&mesh.geometry)){
                    if(box->Options.Pivot!=GeometryTemplates::PivotLocation::Center)return false;
                    bytes={'B','o','x'};
                    for(float v:{box->width*mesh.bakedScale.x,box->height*mesh.bakedScale.y,box->depth*mesh.bakedScale.z})
                        DepthFloat(bytes,v);
                }else if(auto plane=std::get_if<GeometryTemplates::Plane>(&mesh.geometry)){
                    if(plane->Options.Pivot!=GeometryTemplates::PivotLocation::Center)return false;
                    bytes={'P','l','a','n','e'};
                    DepthFloat(bytes,plane->width*mesh.bakedScale.x);DepthFloat(bytes,plane->depth*mesh.bakedScale.z);
                }else return false;
                auto digest=DepthHash(bytes);
                if(!digest || !add(*digest,{}))return false;
                continue;
            }
            const auto* instance=doc.ModelBinding(entity.id);
            auto model=models.models.find(entity.model->asset.uri);
            if(!instance || model==models.models.end())return false;
            const auto& nodes=model->second.record.model.nodes;
            for(const auto& draw:instance->draws){
                const std::string* uri=&draw.defaultMaterialUri;
                for(const auto& o:entity.model->overrides)
                    if(o.node==draw.node && o.mesh==draw.mesh && o.primitive==draw.primitive){uri=&o.material.uri;break;}
                const auto opaque=DepthOpaque(materials,*uri);
                if(!opaque)return false;
                if(!*opaque)continue;
                DepthBytes chain;
                for(std::optional<size_t> n=draw.node;n;n=nodes[*n].parent){
                    // Node edits on an opaque draw's ancestor are outside the baker's supported inputs.
                    if(std::ranges::any_of(entity.model->nodeEdits,[&](const auto& edit){return edit.node==*n;}))return false;
                    static constexpr std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
                    if(nodes[*n].localMatrix==identity)continue;
                    chain.push_back('M');
                    for(float v:nodes[*n].localMatrix)DepthFloat(chain,v);
                }
                auto digest=MeshDepthShape(doc.Resources(),model->second.meshes[draw.mesh],draw.primitive,shapes);
                if(!digest || !add(*digest,chain))return false;
            }
        }
        std::ranges::sort(rows);
        return DepthHash({reinterpret_cast<const unsigned char*>(rows.data()),rows.size()*sizeof(DepthDigest)})==expected;
    }
}
