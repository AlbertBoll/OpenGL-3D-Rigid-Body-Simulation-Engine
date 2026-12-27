#include "gepch.h"
#include "Project/ProjectAsset.h"
#include "Scene/_Entity.h"
#include <set>

namespace GEngine::Project
{
    namespace
    {
        auto Failed(const Descriptor& p,std::string message)
        {return std::unexpected(Error{ErrorCode::InvalidDocument,p.file,std::move(message)});}

        Result<MeshAsset> ReverseWinding(const Descriptor& p,const MeshAsset& source)
        {
            const auto stride=source.IndexFormat()==MeshIndexFormat::UInt16?2u:4u;
            if (source.IndexFormat()==MeshIndexFormat::None || source.IndexCount()%3)
                return Failed(p,"Mirrored model requires indexed triangle geometry.");
            std::vector<std::byte> indices(source.Indices().begin(),source.Indices().end());
            for (size_t i=0;i<source.IndexCount();i+=3) {
                auto second=indices.begin()+(i+1)*stride;
                std::swap_ranges(second,second+stride,second+stride);
            }
            auto mesh=MeshAsset::Create({source.Layout(),source.Vertices(),source.VertexCount(),source.IndexFormat(),
                indices,source.IndexCount(),source.Submeshes(),source.MaterialSlotCount(),source.UpdateIntent()});
            if (!mesh) return Failed(p,"Cannot create mirrored mesh index variant.");
            return std::move(*mesh);
        }

        struct InstanceTransaction
        {
            _Scene& scene;
            SceneRenderResources& resources;
            std::vector<_Entity> children;
            std::vector<Asset::MeshHandle> meshes;
            bool committed=false;
            ~InstanceTransaction(){
                if (committed) return;
                for (auto it=children.rbegin();it!=children.rend();++it) if (*it) (void)scene.DestroyEntity(*it);
                for (auto handle:meshes) (void)resources.RetireProjectMesh(handle);
            }
        };
    }

    SceneAssetRef ImportedMaterial(const ModelRecord& record,std::uint32_t slot)
    {
        const auto id=record.materialIds.at(slot);
        return {id,record.uri.substr(0,record.uri.rfind('/')+1)+"Materials/"+FormatId(id)+".gematerial"};
    }
    bool ShareModelGeometry(const ModelCache::Published& source,const ModelSettings& settings,ModelCache& destination)
    {
        if(settings.geometryKey.empty() || source.record.geometryKey!=settings.geometryKey ||
            source.meshes.size()!=source.record.model.meshes.size())return false;
        if(destination.models.contains(settings.asset.uri))return true;
        ModelCache::Published alias;
        const auto& src=source.record;auto& dst=alias.record;
        dst.id=settings.asset.id;dst.uri=settings.asset.uri;dst.defaults=settings.defaults;dst.geometryKey=settings.geometryKey;
        dst.materialIds=src.materialIds;dst.imageIds=src.imageIds;dst.textureAssets=src.textureAssets;
        auto& model=dst.model;const auto& original=src.model;
        model.name=original.name;model.decoder=original.decoder;model.nodes=original.nodes;model.materials=original.materials;model.peakRequestBytes=original.peakRequestBytes;
        for(const auto& image:original.images)model.images.push_back({image.name,image.sourceKey,image.width,image.height,{}});
        for(const auto& entry:original.sources)model.sources.push_back({entry.relativePath,{}});
        for(const auto& mesh:original.meshes)model.meshes.push_back({mesh.name,std::nullopt});
        alias.meshes=source.meshes;alias.mirrored=source.mirrored;
        destination.models.emplace(dst.uri,std::move(alias));return true;
    }

    void CacheImportedModel(ModelCache& cache,ModelRecord&& imported)
    {
        cache.pendingImport.emplace(std::move(imported));
    }

    Result<ModelCache::Published*> FindModelGeometry(const Descriptor& project,const SceneAssetRef& asset,ModelCache& models)
    {
        auto found=models.models.find(asset.uri);
        if(found==models.models.end()){
            const auto directory=asset.uri.substr(0,asset.uri.rfind('/')+1);
            const auto sibling=models.models.lower_bound(directory);
            if(sibling!=models.models.end() && sibling->first.starts_with(directory)){
                auto settings=ReadModelSettings(project,asset.uri);
                if(!settings)return std::unexpected(settings.error());
                if(settings->asset!=asset)return Failed(project,"Model asset ID mismatch.");
                for(auto i=sibling;i!=models.models.end() && i->first.starts_with(directory);++i)
                    if(ShareModelGeometry(i->second,*settings,models)){found=models.models.find(asset.uri);break;}
            }
        }
        if(found!=models.models.end() && found->second.record.id!=asset.id)return Failed(project,"Model asset ID mismatch.");
        return found==models.models.end()?nullptr:&found->second;
    }

    Result<MaterialHandle> PreviewBindings::Resolve(const Descriptor& project, const SceneAssetRef& ref,
        std::uint64_t entity, SceneRenderResources& resources, MaterialCache& cache)
    {
        if (!ref.id || cache.materials.contains(ref.uri))
            return ResolveMaterial(project, ref.id, ref.uri, resources, cache);
        if (!neutral) return Failed(project, "The preview material is unavailable.");
        pending[ref.uri].push_back({entity, ref.id});
        return neutral;
    }

    Result<void> PreviewBindings::Install(const Descriptor& project, _Scene& scene, SceneRenderResources& resources,
        const MaterialCache& cache, const std::string& uri)
    {
        auto work = pending.find(uri);
        if (work == pending.end()) return {};
        auto ready = cache.materials.find(uri);
        if (ready == cache.materials.end()) return Failed(project, "Missing prepared material " + uri);
        for (const auto& draw : work->second) {
            if (ready->second.record.id != draw.material) return Failed(project, "Material identity changed at " + uri);
            auto entity = scene.GetEntityByUUID(draw.entity);
            if (!entity) return Failed(project, "Preview entity retired at " + uri);
            auto id = scene.RenderData().Identify(static_cast<entt::entity>(entity));
            if (!id) return Failed(project, "Preview identity retired at " + uri);
            auto renderer = scene.RenderData().Get<Component::MeshRendererComponent>(*id);
            if (!renderer || renderer->material != neutral) return Failed(project, "Preview binding changed at " + uri);
            renderer->material = ready->second.handle;
            auto assigned = resources.AssignRenderable(entity, *renderer);
            if (!assigned) return Failed(project, DescribeSceneResourceError(assigned.error()));
        }
        pending.erase(work);
        return {};
    }

    Result<ModelInstanceBinding> InstantiateModel(const Descriptor& project,_Scene& scene,_Entity root,const ProjectModelInstance& instance,
        const Component::VisibilityComponent& visibility,SceneRenderResources& resources,MaterialCache& materials,ModelCache& models,
        PreviewBindings* preview)
    {
        if (!root || !resources.Publication().CanPublish()) return Failed(project,"Model instantiation requires a live root and a publication safe point.");
        InstanceTransaction tx{scene,resources};
        ModelCache::Published candidate;
        auto found=FindModelGeometry(project,instance.asset,models);
        if(!found)return std::unexpected(found.error());
        auto* model=*found?*found:&candidate;
        if (model==&candidate) {
            if (models.pendingImport && models.pendingImport->id==instance.asset.id && models.pendingImport->uri==instance.asset.uri) {
                candidate.record=std::move(*models.pendingImport); models.pendingImport.reset();
            } else {
                auto record=OpenModel(project,instance.asset.uri); if (!record) return std::unexpected(record.error());
                candidate.record=std::move(*record);
            }
        }
        const auto& record=model->record;
        if (record.id!=instance.asset.id) return Failed(project,"Model asset ID mismatch.");
        const auto& cpu=record.model;
        std::map<std::uint32_t,EditorTransformValue> edits;
        for (const auto& edit:instance.nodeEdits)
            if (edit.node>=cpu.nodes.size() || !edits.emplace(edit.node,edit.transform).second)
                return Failed(project,"Repeated or missing model node edit.");
        using Key=std::tuple<std::uint32_t,std::uint32_t,std::uint32_t>;
        std::map<Key,SceneAssetRef> overrides;
        for (const auto& o:instance.overrides)
            if (!overrides.emplace(Key{o.node,o.mesh,o.primitive},o.material).second) return Failed(project,"Duplicate primitive override.");

        if (model==&candidate) {
            candidate.mirrored.resize(cpu.meshes.size());
            for (auto& mesh:candidate.record.model.meshes) {
                auto published=resources.PublishProjectMesh(std::move(*mesh.geometry));
                mesh.geometry.reset();
                if (!published) return Failed(project,mesh.name+": "+DescribeSceneResourceError(published.error()));
                tx.meshes.push_back(published->handle);
                candidate.meshes.push_back(published->handle);
            }
        }
        auto mirrors=model->mirrored;
        std::vector<bool> reflected(cpu.nodes.size());
        bool rootReflected=false;
        for (auto parent=root; parent; parent=parent.GetParent()) {
            const auto scale=std::as_const(parent).GetComponent<Component::Transform3DComponent>().Scale;
            if (!scale.x || !scale.y || !scale.z) return Failed(project,"Model root has a singular ancestor scale.");
            rootReflected ^= (scale.x<0) ^ (scale.y<0) ^ (scale.z<0);
        }
        ModelInstanceBinding result;
        // The transform graph visits UUIDs in order. Fresh random IDs here
        // made equal-depth imported faces change both pick and color winners
        // after reopening. Keep each model's authored node/primitive order
        // together. The scene still allocates a new runtime identity on every
        // creation and the owning root remains the only serialized ID.
        std::uint64_t nextChild = root.GetUUID();
        nextChild ^= instance.asset.id + 0x9e3779b97f4a7c15ull + (nextChild<<6) + (nextChild>>2);
        auto create=[&](const std::string& name,_Entity parent)->Result<_Entity>{
            // Authored entities already exist. Skip their IDs, any earlier
            // instance's children and the reserved null value, including on wrap.
            do { ++nextChild; } while (!nextChild || scene.GetEntityByUUID(nextChild));
            auto child=scene.CreateEntityWithUUID(nextChild,name);
            if (!child) return Failed(project,"Cannot create model child "+name);
            tx.children.push_back(*child);
            if (!scene.SetParent(*child,parent)) return Failed(project,"Cannot parent model child "+name);
            auto id=scene.RenderData().Identify(static_cast<entt::entity>(*child));
            if (!id || !scene.RenderData().Add(*id,visibility)) return Failed(project,"Cannot set model visibility at "+name);
            return *child;
        };
        for (std::uint32_t n=0;n<cpu.nodes.size();++n) {
            const auto& node=cpu.nodes[n];
            const auto parent=node.parent?scene.GetEntityByUUID(result.nodes.at(*node.parent)):root;
            auto entity=create(node.name,parent); if (!entity) return std::unexpected(entity.error());
            result.nodes.push_back(entity->GetUUID());
            result.defaults.push_back(node.transform);
            const auto edit=edits.find(n);
            const auto& t=edit==edits.end()?node.transform:edit->second;
            if (!t.scale.x || !t.scale.y || !t.scale.z || !scene.SetLocalPose(*entity,t.translation,t.rotation) || !scene.SetLocalScale(*entity,t.scale))
                return Failed(project,"Unsupported local transform at "+node.name);
            reflected[n]=(node.parent?bool(reflected[*node.parent]):rootReflected)^(t.scale.x<0)^(t.scale.y<0)^(t.scale.z<0);
            for (auto meshIndex:node.meshes) {
                auto mesh=model->meshes.at(meshIndex);
                auto source=resources.GeometrySource(mesh);
                if (!source) return Failed(project,node.name+": "+DescribeSceneResourceError(source.error()));
                if (reflected[n]) {
                    if (!mirrors[meshIndex]) {
                        auto reversed=ReverseWinding(project,*source->source); if (!reversed) return std::unexpected(reversed.error());
                        auto published=resources.PublishProjectMesh(std::move(*reversed));
                        if (!published) return Failed(project,node.name+": "+DescribeSceneResourceError(published.error()));
                        mirrors[meshIndex]=published->handle; tx.meshes.push_back(published->handle);
                    }
                    mesh=mirrors[meshIndex];
                }
                const auto parts=source->source->Submeshes();
                for (std::uint32_t k=0;k<parts.size();++k) {
                    auto base=ImportedMaterial(record,parts[k].materialSlot);
                    if(auto mapped=record.defaults.find({n,static_cast<std::uint32_t>(meshIndex),k});mapped!=record.defaults.end())base=mapped->second;
                    SceneAssetRef material=base;
                    if (auto it=overrides.find({n,static_cast<std::uint32_t>(meshIndex),k}); it!=overrides.end()) {
                        material=it->second;overrides.erase(it);
                    }
                    auto draw=create(cpu.meshes[meshIndex].name+" / "+std::to_string(k),*entity);
                    if (!draw) return std::unexpected(draw.error());
                    auto bound=preview ? preview->Resolve(project,material,draw->GetUUID(),resources,materials) :
                        ResolveMaterial(project,material.id,material.uri,resources,materials,model==&candidate?&candidate.record:nullptr);
                    if (!bound) return std::unexpected(bound.error());
                    auto assigned=resources.AssignRenderable(*draw,{mesh,*bound,k});
                    if (!assigned) return Failed(project,node.name+": "+DescribeSceneResourceError(assigned.error()));
                    result.draws.push_back({n,static_cast<std::uint32_t>(meshIndex),k,draw->GetUUID(),base.id,std::move(base.uri)});
                }
            }
        }
        if (!overrides.empty()) return Failed(project,"Instance override refers to a missing node/mesh/primitive.");
        model->mirrored=std::move(mirrors);
        if (model==&candidate) {
            // Keep metadata for inspection; only first-use material binding borrows payloads.
            for (auto& image:candidate.record.model.images) std::vector<std::byte>().swap(image.rgba);
            for (auto& source:candidate.record.model.sources) std::vector<std::byte>().swap(source.bytes);
            models.models.emplace(instance.asset.uri,std::move(candidate));
        }
        tx.committed=true;
        return result;
    }
}
