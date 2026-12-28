#include "gepch.h"
#include "Core/Utf8Path.h"
#include "Project/SceneDocument.h"
#include "Renderer/FrameSubmission.h"
#include "../Renderer/EnvironmentProcessing.h"
#include "../Renderer/IrradianceField.h"
#include "../Renderer/ReflectionVisibility.h"
#include "../Renderer/DirectionalLightmap.h"
#include "../Renderer/StaticLightingDevice.h"
#include "Core/InitializationProgress.h"
#include "Core/Log.h"
#include "Core/RuntimeAssets.h"
#include "Project/ProjectAsset.h"
#include "Scene/_Entity.h"
#include "Scene/EditorTransformBudget.h"
#include "Core/GEngine.h"
#include "Camera/CameraSnapshot.h"
#include "Managers/AssetsManager.h"
#include "Managers/ShapeManager.h"
#include "Shapes/Box.h"
#include "Shapes/AxisHelper.h"
#include "Shapes/GridHelper.h"
#include "Shapes/PointLightHelper.h"
#include "Physics/PhysicsSystem.h"
#include <algorithm>
#include <format>
#include <unordered_set>
#include <bcrypt.h>
#include <thread>
#include <atomic>
#include <chrono>
#include "../Core/OpeningTrace.h"
#include "../Renderer/HighFidelityLighting.inl"

namespace GEngine::Project
{
    const char* InstalledSkyDirectory(InstalledVisual visual)
        {
            switch (visual) {
            case InstalledVisual::DaySky: return "SkyBox/Day/";
            case InstalledVisual::NightSky: return "SkyBox/Night/";
            case InstalledVisual::CourtyardDay: return "SkyBox/CourtyardDay/";
            case InstalledVisual::CourtyardNight: return "SkyBox/CourtyardNight/";
            default: return nullptr;
            }
        }

    bool InstalledVisualAvailable(InstalledVisual visual)
    {
        const char* sky=InstalledSkyDirectory(visual);
        if (!sky) return static_cast<unsigned>(visual)<static_cast<unsigned>(InstalledVisual::Count);
        for (const char* face:{"posx.png","negx.png","posy.png","negy.png","posz.png","negz.png"}) {
            auto path=RuntimeAssets::TryFile(std::string("Images/")+sky+face);
            std::error_code ec;
            if (!path || !std::filesystem::is_regular_file(PathFromUtf8(*path),ec)) return false;
        }
        return true;
    }
    struct SceneDocument::Runtime
    {
        std::unique_ptr<_Scene> scene = std::make_unique<_Scene>();
        std::unordered_map<std::uint64_t, ModelInstanceBinding> models;
        std::vector<std::pair<std::uint64_t,SceneAssetRef>> pendingSkies;
    };
    struct SceneDocument::Providers
    {
        std::shared_ptr<const IrradianceField> irradianceField;
        std::shared_ptr<const ReflectionVisibility> reflectionVisibility;
        std::map<std::tuple<Asset::MeshHandle,uint64_t,unsigned>,ReflectionVisibility::Digest> reflectionShapes;
        std::vector<EntityRenderId> movingShadowBoxes;
        std::uint64_t checkedReflectionRevision{};
        bool reflectionMatches{};
        std::shared_ptr<const DirectionalLightmap> lightmap;
        std::shared_ptr<const HighFidelityLighting> highFidelity;
        std::vector<LightmapDrawRange> lightmapDraws;
        std::uint64_t checkedLightmapRevision{};
        bool lightmapInputsCurrent{}, lightmapInputsDirty{};
        bool highFidelityCurrent=true, assetReloadPending{};
        std::uint64_t inputEpoch{};
        // One pending selection per document. The UI thread keeps both
        // immutable generations alive. The worker has no graphics context.
        struct OpeningBackup {
            Descriptor project;
            std::filesystem::path basePath,visibilityPath;
            std::string visibilityPin;
            std::optional<ReflectionVisibility::RadianceFile> radiance;
            size_t limit{};
            std::shared_ptr<PreparedDirectionalLightmap> base;
            std::shared_ptr<const std::vector<unsigned char>> visibility;
            void Prepare(std::string_view pin,std::stop_token stop) {
                if(!basePath.empty()){
                    auto prepared=DirectionalLightmap::Prepare(project,basePath,pin,limit,
                        [&]{return stop.stop_requested();});
                    if(prepared && DirectionalLightmap::RecoverableBytes(**prepared))base=std::move(*prepared);
                }
                if(visibilityPath.empty() || stop.stop_requested())return;
                auto retain=[&](const auto& path,const auto& key,size_t available)
                    -> std::shared_ptr<const std::vector<unsigned char>> {
                    if(stop.stop_requested())return {};
                    std::ifstream file(path,std::ios::binary|std::ios::ate);
                    const std::streamoff n=file.tellg();
                    if(!file || n<=0 || size_t(n)>available)return {};
                    auto bytes=std::make_shared<std::vector<unsigned char>>(size_t(n));
                    SurfaceFile::Digest digest{};
                    file.seekg(0);
                    if(file.read(reinterpret_cast<char*>(bytes->data()),n) && file.peek()==EOF &&
                       BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,bytes->data(),ULONG(n),digest.data(),32)>=0 &&
                       SurfaceFile::Hex(digest)==key)return bytes;
                    return {};
                };
                // The two headers and all 32 origin and emitter records fit
                // in 2 KiB. Only park a complete, recoverable pair.
                const auto total=limit+2048;
                visibility=retain(visibilityPath,visibilityPin,total);
                if(visibility && radiance){
                    radiance->bytes=retain(radiance->path,radiance->sha256,total-visibility->size());
                    if(!radiance->bytes)visibility.reset();
                }
            }
        };
        struct LightingChange {
            using Clock=std::chrono::steady_clock;
            Clock::time_point started=Clock::now();
            LightingQuality quality{};
            std::uint64_t revision{},epoch{};
            IndirectReceiver receiver{};
            std::shared_ptr<const DirectionalLightmap> map;
            std::shared_ptr<const HighFidelityLighting> previous;
            bool programsReady{},publishing{};
            // Read the worker outputs only after the completion flag.
            bool inputsCurrent{};
            std::shared_ptr<HighFidelityLighting::Prepared> prepared;
            std::unique_ptr<OpeningBackup> backup;
            std::unique_ptr<HighFidelityLighting::Upload> restoring;
            std::optional<Error> error;
            std::atomic<bool> stagingReserved{},done{};
            // Destroy first. A cancel or document close joins before releasing
            // immutable inputs, worker outputs or the last GPU owner.
            std::jthread worker;
            void Start(std::filesystem::path path,std::string pin,std::string basePin,bool preferCompact,
                       bool opening=false) {
                worker=std::jthread([this,path=std::move(path),pin=std::move(pin),basePin=std::move(basePin),preferCompact,opening]
                                    (std::stop_token stop){
                    try {
                        if(quality!=LightingQuality::Standard){
                            const auto* shared=previous && previous->base==map && previous->grid ? previous.get() : nullptr;
                            auto result=HighFidelityLighting::Prepare(path,pin,basePin,*map,
                                quality==LightingQuality::Balanced,shared,stop,preferCompact,opening ? &stagingReserved : nullptr);
                            if(result)prepared=std::move(*result);
                            else error=result.error();
                        }
                        // A rollback pins the already published generation.
                        // Its identity comes from the verified file digests,
                        // independent of any subsequent edits to source assets.
                        if(backup && prepared && !stop.stop_requested())backup->Prepare(basePin,stop);
                        // During opening the verified GELM carries inputsCurrent
                        // and the transaction watches its dependencies through publication.
                        if(!opening && !backup && !error && !stop.stop_requested()){
                            inputsCurrent=map->InputsMatch([&]{return stop.stop_requested();});
                            if(!inputsCurrent && quality!=LightingQuality::Standard)
                                error=Error{ErrorCode::Conflict,path,"Surface lighting needs the current baked assets."};
                        }
                    } catch(const std::exception& e) {
                        error=Error{ErrorCode::Limit,path,e.what()};
                    }
                    done.store(true,std::memory_order_release);
                });
            }
        };
        std::unique_ptr<LightingChange> lightingChange, outgoingLighting, mixed;
        struct OpeningView {
            std::uint64_t revision{},epoch{};
            bool optionalMapUnavailable{}, previewOnly{};
            std::shared_ptr<PreparedDirectionalLightmap> directory;
            std::shared_ptr<PreparedReflectionVisibility> depth;
            std::shared_ptr<const ReflectionVisibility> visibility;
            std::shared_ptr<const IrradianceField> field;
            std::unique_ptr<LightingChange> lighting;
            std::unique_ptr<HighFidelityLighting::Upload> upload;
        };
        std::unique_ptr<OpeningView> openingView;
        bool mixedPending{};
        struct Sky {
            SceneRenderResources* resources{};
            Asset::TextureHandle texture;
            std::shared_ptr<EnvironmentGeneration> processed;
            Component::MeshRendererComponent renderer;
            SceneAssetRef ref;
            size_t bytes{};
            ~Sky(){
                if(!resources)return;
                if(renderer.material){auto publication=resources->Publication().BeginPublication();
                    (void)resources->Materials().Destroy(publication,renderer.material);resources->Materials().Collect(publication);}
                if(texture && !processed)(void)resources->RetireProjectImage(texture);
            }
        };
        std::map<std::string,std::shared_ptr<Sky>,std::less<>> skies;
        MaterialCache materials;
        ModelCache models;
        MaterialHandle defaultMaterial;
        struct Variation { GeometryTemplates::Key key; Vec3f bakedScale; Asset::MeshHandle mesh; };
        std::unordered_map<std::uint64_t,Variation> variations;
        std::array<std::optional<Component::MeshRendererComponent>,static_cast<unsigned>(InstalledVisual::Count)> installedVisuals;
    };
    struct SceneDocument::History
    {
        template<class T> struct Change { std::size_t index; T record; };
        struct Placement { std::uint64_t id, parent; std::size_t index; EditorTransformValue local; };
        struct Transform { std::uint64_t id; EditorTransformValue value; };
        struct AssetEdit { std::string uri; std::variant<MaterialRecord,TextureRecord> record; };
        struct Side
        {
            std::vector<Change<EntityRecord>> entities;
            std::vector<Change<SceneAssembly>> assemblies;
            std::optional<std::pair<Vec3f,PhysicsWorldSleepSettings>> world;
            std::optional<SceneViewSettings> view;
            std::optional<BackgroundType> placedBackground;
            std::optional<ProjectSolverDefaults> solver;
            bool explicitSolver=false;
            std::optional<Placement> placement;
            std::optional<std::pair<unsigned,std::string>> layerName;
            bool visibilityNames=false;
            std::vector<Transform> transforms;
            std::optional<AssetEdit> asset;
            std::optional<Component::MeshRendererComponent> renderer;
            std::uint64_t revision{};
        };
        struct Item
        {
            std::optional<Edit> edit;
            std::optional<BatchComponent> batch;
            EditorTransformHierarchy hierarchy=EditorTransformHierarchy::Roots;
            Side before,after;
        };
        static constexpr std::size_t Limit=128;
        std::vector<Item> done,undone;
        History(){done.reserve(Limit);undone.reserve(Limit);}
        bool NeedsSky(const SceneAssetRef& ref) const{
            auto side=[&](const Side& s){return (s.view && s.view->localProbe && s.view->localProbe->environment==ref) ||
                std::ranges::any_of(s.entities,[&](const auto& e){return e.record.environment==ref;});};
            auto item=[&](const Item& i){return side(i.before) || side(i.after);};
            return std::ranges::any_of(done,item) || std::ranges::any_of(undone,item);
        }
        void Remember(Item item){
            if(done.size()==Limit)done.erase(done.begin());
            done.push_back(std::move(item));undone.clear();
        }
    };
    namespace
    {
        template<class Range> auto ById(Range& data,std::uint64_t id)
        {
            return std::find_if(data.begin(),data.end(),[&](const auto& r){return r.id==id;});
        }
        bool Reflected(Vec3f scale)
        {
            return std::signbit(scale.x)^std::signbit(scale.y)^std::signbit(scale.z);
        }
        bool ContainsModel(const SceneDocument& doc,std::uint64_t id)
        {
            for(const auto& model:doc.Entities())if(model.model)
                for(const EntityRecord* e=&model;e;e=e->parent?doc.Find(e->parent):nullptr)
                    if(e->id==id)return true;
            return false;
        }
        bool ReflectedParent(const SceneDocument& doc,std::uint64_t id)
        {
            bool parity=false;
            for(const auto* e=doc.Find(id);e;e=e->parent?doc.Find(e->parent):nullptr)parity^=Reflected(e->transform.scale);
            return parity;
        }
        std::optional<std::string> ValidateLight(const Component::RenderLightComponent& v)
        {
            using Kind=Component::RenderLightKind;
            if(v.kind!=Kind::Directional&&v.kind!=Kind::Point&&v.kind!=Kind::Spot)return "Unknown light kind.";
            if(!v.shadow.Valid(v.kind))return "Choose a supported shadow filter and a valid source size.";
            for(auto c:v.color)if(!std::isfinite(c)||c<0||c>1)return "Light color must be finite linear RGB in [0,1].";
            if(!std::isfinite(v.intensity)||v.intensity<0)return "Light strength must be finite and nonnegative.";
            if(v.kind!=Kind::Directional&&(!std::isfinite(v.range)||v.range<=0))return "Local-light range must be finite and positive.";
            if(v.kind!=Kind::Directional&&!v.attenuation.Valid())return "Choose a supported falloff and a fade start from 0% to below 100%.";
            if(v.kind==Kind::Point&&v.castShadows&&v.range<=.1f)return "Point shadow range must exceed its near plane.";
            if(v.kind==Kind::Spot){
                if(!std::isfinite(v.innerConeRadians)||!std::isfinite(v.outerConeRadians)||v.innerConeRadians<0||
                    v.outerConeRadians<v.innerConeRadians||v.outerConeRadians>=glm::pi<float>())return "Invalid Spot cone half-angles.";
                if(auto invalid=ValidateSpotShadow(v.spotShadow))return invalid;
                if(v.castShadows&&!SpotShadowMatrix({},Vec3f(0,0,-1),v.range,v.outerConeRadians))
                    return "Spot shadow requires a finite projection and outer half-angle between 0 and 90 degrees.";
            }
            return {};
        }
        bool CameraDisplayOnly(const EntityRecord& before,const EntityRecord& after)
        {
            if(!before.camera || !after.camera)return false;
            auto lens=*after.camera;
            lens.exposureEV=before.camera->exposureEV;lens.toneMapping=before.camera->toneMapping;
            return lens==*before.camera;
        }
        auto CameraDisplayBatch(const auto& from,const auto& to)
        {
            return std::ranges::equal(from.entities,to.entities,[](const auto& a,const auto& b){
                return a.index==b.index && CameraDisplayOnly(a.record,b.record);
            });
        }
        bool ValidCamera(const Component::RenderCameraComponent& c)
        {
            CameraSnapshotDesc d;d.exposureEV=c.exposureEV;d.toneMapping=c.toneMapping;d.projection=c.projection;d.verticalFovRadians=c.verticalFovRadians;d.shiftY=c.shiftY;
            d.orthographicHeight=c.orthographicHeight;d.nearPlane=c.nearPlane;d.farPlane=c.farPlane;
            return bool(CameraSnapshot::Create(d));
        }
        Result<void> CheckEntityColliderScale(const EntityRecord& entity,const Vec3f& scale)
        {
            if(!entity.body || !entity.body->colliderAttached)return {};
            return CheckColliderScale(entity.body->collider,entity.body->fit.has_value(),scale);
        }
        Result<void> CheckContents(const Descriptor& project,const SceneContents& c)
        {
            auto fail=[&](std::string message){return std::unexpected(Error{ErrorCode::InvalidDocument,project.file,std::move(message)});};
            std::unordered_map<std::uint64_t,std::uint64_t> parents;
            std::unordered_set<std::uint64_t> ids,bodyIds;
            if(!c.id || !ids.insert(c.id).second)return fail("Invalid scene ID.");
            for(const auto& e:c.entities){
                if(!e.id||!ids.insert(e.id).second||e.name.empty())return fail("Invalid or duplicate entity identity/name.");
                if(e.environment && (e.visual || e.model || e.mesh || !e.environment->id || !e.environment->uri.starts_with("project://Assets/") || !e.environment->uri.ends_with(".geenvironment")))return fail(e.name+": invalid environment reference or conflicting renderer.");
                if(e.mesh&&e.model)return fail(e.name+": a model root cannot also own a primitive renderer");
                if(e.visual && (e.mesh || e.model || static_cast<unsigned>(*e.visual)>=static_cast<unsigned>(InstalledVisual::Count)))
                    return fail(e.name+": an installed visual requires its own renderer");
                if(e.body){
                    if(auto scale=CheckEntityColliderScale(e,e.transform.scale);!scale)return scale;
                    if(e.body->Bound())bodyIds.insert(e.id);
                    if(const auto* hull=std::get_if<ConvexHullShapeDesc>(&e.body->collider);
                       hull&&(hull->points.size()<4||hull->points.size()>256||
                       !std::ranges::all_of(hull->points,[](const Vec3f& point){return Math::IsFinite(point);})))
                        return fail(e.name+": a convex collider requires 4 through 256 finite local points");
                }
                parents.emplace(e.id,e.parent);
                if(e.light)if(auto invalid=ValidateLight(*e.light))return fail(e.name+": "+*invalid);
                if(e.camera&&!ValidCamera(*e.camera))return fail(e.name+": invalid camera projection");
            }
            std::unordered_set<std::uint64_t> finished;
            for(const auto& e:c.entities){
                std::unordered_set<std::uint64_t> path;
                auto p=e.id;
                while(p&&!finished.contains(p)){
                    if(!path.insert(p).second)return fail(e.name+": hierarchy cycle");
                    auto it=parents.find(p);if(it==parents.end())return fail(e.name+": missing parent "+FormatId(p));
                    p=it->second;
                }
                finished.insert(path.begin(),path.end());
            }
            bool hasMover=false;
            for(const auto& a:c.assemblies){
                if(!a.id||!ids.insert(a.id).second||a.name.empty()||a.members.empty())return fail("Invalid assembly identity or members.");
                std::unordered_set<std::uint64_t> members;
                for(auto id:a.members)if(!parents.contains(id)||!members.insert(id).second)return fail(a.name+": missing or repeated member");
                auto endpoint=[&](auto id){return members.contains(id)&&bodyIds.contains(id);};
                for(const auto& j:a.joints){
                    if(!j.id||!ids.insert(j.id).second||j.bodyA==j.bodyB||!endpoint(j.bodyA)||!endpoint(j.bodyB))
                        return fail(a.name+": unresolved or duplicate joint/endpoint identity");
                }
                if(a.mover){
                    const auto& m=*a.mover;
                    if(hasMover||!m.id||!ids.insert(m.id).second||m.platform==m.rider||!endpoint(m.platform)||!endpoint(m.rider))
                        return fail(a.name+": only one registered mover with distinct bound members is supported");
                    hasMover=true;
                }
            }
            return {};
        }
    }

    SceneDocument::SceneDocument(Descriptor project,EngineContext& context)
        :project_(std::move(project)),context_(context),providers_(std::make_unique<Providers>()),history_(std::make_unique<History>()) {}
    SceneDocument::~SceneDocument()=default;
    _Scene& SceneDocument::Scene() const {return *runtime_->scene;}
    SceneRenderResources& SceneDocument::Resources() const {return *resources_;}
    const EntityRecord* SceneDocument::Find(std::uint64_t id) const
    {
        auto it=ById(contents_.entities,id);return it==contents_.entities.end()?nullptr:&*it;
    }
    std::optional<EntityRenderId> SceneDocument::Resolve(std::uint64_t id) const
    {
        auto entity=Scene().GetEntityByUUID(id);if(!entity)return {};
        auto handle=Scene().RenderData().Identify(static_cast<entt::entity>(entity));if(!handle)return {};
        return *handle;
    }
    Result<void> SceneDocument::EnsurePaused() const
    {
        if(!Scene().IsPaused()||!resources_->Publication().CanPublish())
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Pause Simulation and finish the active frame before authoring."});
        return {};
    }
    Result<void> SceneDocument::EnsureEditable(std::uint64_t id) const
    {
        if(auto safe=EnsurePaused();!safe)return safe;
        if(!Find(id)||!Resolve(id))return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"The selected entity has retired."});
        return {};
    }
    Result<void> SceneDocument::BindMesh(_Scene& scene,const EntityRecord& record,PreviewBindings* preview)
    {
        const auto& m=*record.mesh;
        auto entity=scene.GetEntityByUUID(record.id);
        auto fail=[&](std::string detail){return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,record.name+": "+detail});};
        MaterialHandle material;
        if(!m.material.id&&m.material.uri=="engine://materials/default"){
            if(!providers_->defaultMaterial){
                auto created=resources_->CreateMaterial(MaterialAuthoringDesc{});if(!created)return fail(created.error().operation);
                providers_->defaultMaterial=*created;
            }
            material=providers_->defaultMaterial;
        }else{
            auto resolved=preview ? preview->Resolve(project_,m.material,record.id,*resources_,providers_->materials) :
                ResolveMaterial(project_,m.material.id,m.material.uri,*resources_,providers_->materials);
            if(!resolved)return std::unexpected(resolved.error());material=*resolved;
        }
        Providers::Variation* variation=nullptr;
        if(m.unique){
            const auto key=GeometryTemplates::KeyFor(m.geometry);if(!key)return fail("Invalid local mesh recipe.");
            variation=&providers_->variations[m.variation?m.variation:record.id];
            if(variation->mesh){
                if(variation->key!=*key||variation->bakedScale!=m.bakedScale)return fail("Conflicting local mesh variation recipes.");
                Component::MeshRendererComponent r{variation->mesh,material,0,m.castShadows,m.receiveShadows,m.pickable};
                if(auto assigned=resources_->AssignRenderable(entity,r);!assigned)return fail(assigned.error().operation);
                return {};
            }
            variation->key=*key;variation->bakedScale=m.bakedScale;
        }
        auto mesh=resources_->PublishGeometry(m.geometry);if(!mesh)return fail(mesh.error().operation);
        Component::MeshRendererComponent renderer{*mesh,material,0,m.castShadows,m.receiveShadows,m.pickable};
        auto assigned=resources_->AssignRenderable(entity,renderer);if(!assigned)return fail(assigned.error().operation);
        if(m.unique){
            auto unique=resources_->MakeGeometryUnique(entity);if(!unique)return fail(unique.error().operation);
        }
        if(m.bakedScale!=Vec3f(1.f)){
            if(!m.unique)return fail("A baked mesh must retain a unique-source recipe.");
            if(!scene.SetLocalScale(entity,m.bakedScale))return fail("Invalid bake recipe scale.");
            auto baked=resources_->BakeGeometry(entity);if(!baked)return fail(baked.error().operation);
            if(!scene.SetLocalScale(entity,record.transform.scale))return fail("Invalid authored scale after bake.");
        }
        if(variation)variation->mesh=std::as_const(entity).GetComponent<Component::MeshRendererComponent>().mesh;
        return {};
    }
    Result<void> SceneDocument::InstantiateEntity(Runtime& runtime,const EntityRecord& record,PreviewBindings* preview)
    {
        auto& scene=*runtime.scene;
        auto fail=[&](std::string detail){return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,record.name+": "+detail});};
        auto e=scene.CreateEntityWithUUID(record.id,record.name);if(!e)return fail("Entity identity was rejected.");
        auto id=scene.RenderData().Identify(static_cast<entt::entity>(*e));if(!id)return fail("No runtime render identity.");
        auto& d=scene.RenderData();
        if(!scene.SetLocalPose(*e,record.transform.translation,record.transform.rotation)||!scene.SetLocalScale(*e,record.transform.scale))
            return fail("Invalid transform.");
        if(!d.Add(*id,record.visibility))return fail("Visibility binding was rejected.");
        if(record.camera&&!d.Add(*id,*record.camera))return fail("Camera binding was rejected.");
        if(!preview && record.light && record.lightEnabled && !d.Add(*id,*record.light))return fail("Light binding was rejected.");
        if(record.mesh)return BindMesh(scene,record,preview);
        if(record.environment && !HasSky(*record.environment)){runtime.pendingSkies.emplace_back(record.id,*record.environment);return {};}
        if(record.visual || record.environment)return BindVisual(scene,record);
        return {};
    }
    bool SceneDocument::OwnsPrivateSky(const SceneAssetRef& ref) const
    {
        auto it = providers_->skies.find(ref.uri);
        return it != providers_->skies.end() && it->second->ref == ref && it->second.use_count() == 1 &&
               it->second->processed.use_count() == 1 && it->second->processed->storage.use_count() == 1;
    }

    std::shared_ptr<void> SceneDocument::SkyLease(const SceneAssetRef& ref) const
    {
        auto i=providers_->skies.find(ref.uri);
        return i!=providers_->skies.end() && i->second->ref==ref?i->second:nullptr;
    }
    std::shared_ptr<const EnvironmentGeneration> SceneDocument::LocalProbeProducts(const LocalLightingProbe& probe) const
    {
        auto generation=EnvironmentProducts(probe.environment);
        if(generation && !probe.captureRevision.empty() && generation->SourceRevision()!=probe.captureRevision)return {};
        return generation;
    }
    static IndirectReceiver ReceiverFor(const std::shared_ptr<const IrradianceField>& field,
        const std::shared_ptr<const ReflectionVisibility>& visibility,
        const std::shared_ptr<const DirectionalLightmap>& lightmap,bool direct)
    {
        const auto diffuse=!field ? IndirectReceiver::LocalProbe : field->classifiedCells ?
            IndirectReceiver::ClassifiedCells : IndirectReceiver::DirectionalField;
        // Both mapped and unmapped draws can sample a radiance volume.
        // Current geometry and lightmap inputs are still checked at submission.
        auto reflection=ReflectionReceiver::None;
        if(visibility)
            reflection=lightmap && visibility->planes && visibility->panorama ?
                ReflectionReceiver::Radiance : ReflectionReceiver::Depth;
        const auto base=LightingReceiver(diffuse,reflection,direct);
        if(lightmap && lightmap->mixedSurface)return base;
        if(lightmap && lightmap->analyticIndirect)
            return WithDirectionalLightmap(base,lightmap->sparseIndex ?
                LightmapLayout::PagedAnalytic : LightmapLayout::AnalyticIndirect);
        if(lightmap && lightmap->spatial)
            return WithDirectionalLightmap(base,LightmapLayout::Spatial);
        return WithDirectionalLightmap(base,bool(lightmap),lightmap && lightmap->sparseIndex,lightmap && lightmap->hasCells);
    }
    IndirectReceiver SceneDocument::ActiveIndirectReceiver() const
    {
        const auto receiver=ReceiverFor(providers_->irradianceField,providers_->reflectionVisibility,
                                        providers_->lightmap,contents_.view.correlatedDirectSpecular);
        const auto& surface=providers_->highFidelity;
        return surface ? WithDirectionalLightmap(receiver,surface->layout) : receiver;
    }
#include "ReflectionBakeDependencies.inl"

    bool SceneDocument::ResolveLightmapRanges(const DirectionalLightmap& map,
        const HighFidelityLighting* surface,std::vector<LightmapDrawRange>& ranges) const
    {
        ranges.clear();
        if(surface && map.mixedSurface)for(const auto& row:surface->overlays){
            // Authenticate the authored transparent owners, but never issue
            // opaque lightmap addresses or change their draw order.
            const auto* model=ModelBinding(row.owner);
            const auto* owner=Find(row.owner);
            if(!model || !owner || !owner->model)return false;
            const auto draw=std::ranges::find_if(model->draws,[&](const ModelDrawBinding& part){
                return part.node==row.node && part.mesh==row.mesh && part.primitive==row.primitive;
            });
            if(draw==model->draws.end() || !Resolve(draw->entity))return false;
            const auto& models=providers_->models.models;
            const auto it=models.find(owner->model->asset.uri);
            if(it==models.end() || row.mesh>=it->second.meshes.size() ||
               MeshDepthShape(Resources(),it->second.meshes[row.mesh],row.primitive,providers_->reflectionShapes)!=row.geometry)return false;
        }
        for(const auto& row:map.draws){
            // Template meshes have a live renderer on the owner itself.
            // Their indexed positions must match the bake just like imported draws.
            if(row.node==UINT32_MAX && row.mesh==UINT32_MAX){
                const auto id=Resolve(row.owner);
                const auto* owner=Find(row.owner);
                if(!id || !owner || !owner->mesh || row.primitive!=0)return false;
                const auto renderer=Scene().RenderData().Get<Component::MeshRendererComponent>(*id);
                if(!renderer || MeshDepthShape(Resources(),renderer->mesh,0,
                                              providers_->reflectionShapes)!=row.geometry)return false;
                ranges.push_back({*id,0,row.first,row.triangles,row.cells});
                continue;
            }
            const auto* instance=ModelBinding(row.owner);
            if(!instance)return false;
            auto d=std::ranges::find_if(instance->draws,[&](const ModelDrawBinding& draw){
                return draw.node==row.node && draw.mesh==row.mesh && draw.primitive==row.primitive;
            });
            if(d==instance->draws.end())return false;
            auto id=Resolve(d->entity);
            const auto* owner=Find(row.owner);
            if(!id || !owner || !owner->model)return false;
            const auto model=providers_->models.models.find(owner->model->asset.uri);
            if(model==providers_->models.models.end() || row.mesh>=model->second.meshes.size())return false;
            if(MeshDepthShape(Resources(),model->second.meshes[row.mesh],row.primitive,
                              providers_->reflectionShapes)!=row.geometry)return false;
            ranges.push_back({*id,row.primitive,row.first,row.triangles,row.cells});
        }
        if(surface)for(const auto& row:surface->sides){
            // A supplemental side never acquires an ordinary chart address.
            // Authenticate the exact bounded draw and its material before
            // extending the sorted submission directory.
            const auto* instance=ModelBinding(row.owner);
            const auto* owner=Find(row.owner);
            if(!owner || !owner->model || !instance)return false;
            // Each model primitive has its own render entity. Siblings can
            // use different material classes or have no lighting address.
            const ModelDrawBinding* match=nullptr;
            for(const auto& part:instance->draws){
                if(part.node!=row.node || part.mesh!=row.mesh || part.primitive!=row.primitive)continue;
                if(match)return false;
                match=&part;
            }
            if(!match)return false;
            const auto& draw=*match;
            const auto id=Resolve(draw.entity);
            if(!id)return false;
            const auto* uri=&draw.defaultMaterialUri;
            for(const auto& change:owner->model->overrides)
                if(change.node==draw.node && change.mesh==draw.mesh && change.primitive==draw.primitive){
                    uri=&change.material.uri;
                    break;
                }
            const auto& materials=providers_->materials.materials;
            const auto material=materials.find(*uri);
            const auto expected=row.opaque ? MaterialKind::Standard : MaterialKind::Masked;
            if(material==materials.end() || material->second.record.factors.kind!=expected)return false;
            const auto& models=providers_->models.models;
            const auto model=models.find(owner->model->asset.uri);
            if(model==models.end() || row.mesh>=model->second.meshes.size())return false;
            const auto mesh=model->second.meshes[row.mesh];
            if(MeshDepthShape(Resources(),mesh,row.primitive,providers_->reflectionShapes)!=row.geometry)return false;
            const auto source=Resources().GeometrySource(mesh);
            if(!source || !source->source || row.primitive>=source->source->Submeshes().size() ||
               source->source->Submeshes()[row.primitive].elementCount!=3ull*row.triangles)return false;
            ranges.push_back({*id,row.primitive,HighFidelityLighting::MaskAddress+row.first,row.triangles,false});
        }
        std::ranges::sort(ranges,{},&LightmapDrawRange::entity);
        if(surface)for(size_t i=1;i<ranges.size();i++)if(ranges[i-1].entity==ranges[i].entity)return false;
        // Authenticate every supplemental owner above, even when this tier
        // leaves those draws on their original Standard receiver.
        if(surface && surface->panelsOnly)
            std::erase_if(ranges,[](const auto& r){return r.first>=HighFidelityLighting::MaskAddress;});
        return !ranges.empty();
    }

    void SceneDocument::ApplyLocalProbe(FrameSubmissionDesc& target) const
    {
        target.preferCompact=project_.editor.preferCompact;
        target.localProbe.reset();
        target.irradianceField=providers_->irradianceField;
        target.reflectionVisibility=target.environmentLighting ? providers_->reflectionVisibility : nullptr;
        target.reflectionGeometryCurrent=false;
        target.movingShadowBoxes={};
        if(target.reflectionVisibility && target.reflectionVisibility->staticGeometry){
            if(providers_->checkedReflectionRevision!=revision_){
                providers_->reflectionMatches=ReflectionBakeMatches(*this,providers_->models,providers_->materials,
                    *target.reflectionVisibility->staticGeometry,providers_->reflectionShapes,providers_->movingShadowBoxes);
                providers_->checkedReflectionRevision=revision_;
            }
            target.reflectionGeometryCurrent=providers_->reflectionMatches;
            if(target.reflectionGeometryCurrent && target.reflectionVisibility->returns)
                target.movingShadowBoxes=providers_->movingShadowBoxes;
        }
        const bool hasField=bool(target.irradianceField);
        const auto receiver=ActiveIndirectReceiver();
        const auto base=WithDirectionalLightmap(receiver,false);
        // Leave unmapped draws on their original material program, including
        // two-sided cutouts and their projected views.
        const bool replacesDiffuse=providers_->lightmap && !providers_->lightmap->analyticIndirect;
        target.fieldReceivers=(hasField || target.reflectionVisibility || replacesDiffuse || contents_.view.correlatedDirectSpecular)?
            Resources().LocalProbeReceivers(base):std::span<const LocalProbeReceiver>{};
        target.directionalLightmap.reset();
        target.highFidelity.reset();
        target.lightmapReceivers={};
        target.cellLightmapReceivers={};
        target.lightmapDraws={};
        if(const auto& map=providers_->lightmap; map && (map->texture ||
            (map->mixedSurface && providers_->highFidelity && providers_->highFidelity->base==map))){
            if(providers_->lightmapInputsDirty){
                providers_->lightmapInputsCurrent=map->InputsMatch();
                providers_->lightmapInputsDirty=false;
                providers_->checkedLightmapRevision=0;
            }
            if(providers_->checkedLightmapRevision!=revision_){
                auto& ranges=providers_->lightmapDraws;
                if(!providers_->lightmapInputsCurrent || (map->analyticIndirect && providers_->assetReloadPending) ||
                   (providers_->highFidelity &&
                   (!providers_->highFidelityCurrent || providers_->assetReloadPending)) ||
                   !MatchesLightmapScene(map->sourceScene,contents_.view) ||
                   !ResolveLightmapRanges(*map,providers_->highFidelity.get(),ranges))ranges.clear();
                if(auto& logger=Log::GetCoreLogger()){
                    if(ranges.empty())logger->warn("Directional lightmap is stale. Using the scene diffuse provider.");
                    else logger->info("Directional lightmap bound {} static draws ({} GPU bytes).",ranges.size(),map->charge.Bytes());
                }
                providers_->checkedLightmapRevision=revision_;
            }
            if(!providers_->lightmapDraws.empty()){
                target.directionalLightmap=map;
                target.highFidelity=providers_->highFidelity;
                target.lightmapFallbackSkyScale=contents_.view.directionalLightmap->fallbackSkyScale;
                // Only legacy mixed cell maps have a second mapped program.
                target.lightmapReceivers=Resources().LocalProbeReceivers(map->hasCells ?
                    WithDirectionalLightmap(receiver,LightmapLayout::Sparse) : receiver);
                if(map->hasCells)target.cellLightmapReceivers=Resources().LocalProbeReceivers(receiver);
                target.lightmapDraws=providers_->lightmapDraws;
            }
        }
        target.showUnsupportedIrradiance=hasField && contents_.view.irradianceField->showUnsupported;
        const auto& probe=contents_.view.localProbe;
        if(!target.environmentLighting || !probe || !probe->Active())return;
        // A static scene capture also encodes the authored sources. Do not
        // fall back to the old single capture when those inputs are stale.
        if(target.reflectionVisibility && target.reflectionVisibility->returns &&
           (!target.reflectionGeometryCurrent || !target.directionalLightmap ||
            providers_->assetReloadPending))return;
        auto receivers=Resources().LocalProbeReceivers(base);
        if(receivers.empty())return;
        if(auto generation=LocalProbeProducts(*probe)){
            target.localProbe.emplace(LocalProbeLighting{std::move(generation),receivers,probe->origin,probe->minimum,
                probe->maximum,probe->blendDistance,probe->captureGain,probe->specular,probe->diffuse,probe->boxProjection,{},{}});
            if(!probe->diffuse)return;
            const auto bind=[&](const std::optional<SecondaryDiffuseCapture>& sample,auto& slot){
                if(sample && sample->enabled && sample->parentCaptureRevision==probe->captureRevision)
                    slot=sample->lighting;
            };
            bind(probe->secondaryDiffuse,target.localProbe->secondaryDiffuse);
            bind(probe->roomDiffuse,target.localProbe->roomDiffuse);
        }
    }
    bool SceneDocument::UsesProjectSky(float* scale,std::shared_ptr<const EnvironmentGeneration>* lighting) const
    {
        if(scale)*scale=1.f;
        if(lighting)lighting->reset();
        const auto i=std::ranges::find_if(contents_.entities,[](const EntityRecord& e){return e.environment.has_value();});
        if(i==contents_.entities.end())return false;
        if(scale || lighting)if(auto product=EnvironmentProducts(*i->environment)){
            if(scale)*scale=product->RadianceScale();
            if(lighting)*lighting=std::move(product);
        }
        return true;
    }
    std::span<const std::pair<std::uint64_t,SceneAssetRef>> SceneDocument::PendingSkies() const {return runtime_->pendingSkies;}
    void SceneDocument::FinishSky(std::uint64_t id){std::erase_if(runtime_->pendingSkies,[&](const auto& e){return e.first==id;});}
    void SceneDocument::ForgetSky(const SceneAssetRef& ref)
    {
        auto i=providers_->skies.find(ref.uri);
        if(i!=providers_->skies.end() && i->second->ref==ref && i->second.use_count()==1 && !history_->NeedsSky(ref) &&
            (!contents_.view.localProbe || contents_.view.localProbe->environment!=ref) &&
            std::ranges::none_of(contents_.entities,[&](const auto& e){return e.environment==ref;}))providers_->skies.erase(i);
    }
    std::shared_ptr<const EnvironmentGeneration> SceneDocument::EnvironmentProducts(const SceneAssetRef& ref) const
    {
        const auto i=providers_->skies.find(ref.uri);
        return i!=providers_->skies.end() && i->second->ref==ref?i->second->processed:nullptr;
    }
    Result<bool> SceneDocument::ReusePreviewEnvironment(const SceneDocument& owner,const SceneAssetRef& ref)
    {
        if(&context_!=&owner.context_ || project_.id!=owner.project_.id || project_.file!=owner.project_.file)return false;
        auto it=owner.providers_->skies.find(ref.uri);
        if(it==owner.providers_->skies.end() || it->second->ref!=ref || !it->second->processed)return false;
        if(HasSky(ref))return true;
        // Each document retires its own registry lease. The immutable products
        // can now survive either document during a transactional replacement.
        auto lease=it->second->processed->RetainFor(*resources_);
        if(!lease)return std::unexpected(lease.error());
        if(auto r=RememberSky(ref,{},std::move(*lease));!r)return std::unexpected(r.error());
        return true;
    }
    Result<void> SceneDocument::RememberSky(const SceneAssetRef& ref,Asset::TextureResource&& image,std::shared_ptr<EnvironmentGeneration> processed,const std::function<Result<void>()>& persist)
    {
        if(!processed && HasSky(ref))return {};
        auto fail=[&](std::string why){return std::unexpected(Error{ErrorCode::Limit,project_.file,std::move(why)});};
        auto& cache=providers_->skies;
        const auto existing=cache.find(ref.uri);
        if(existing!=cache.end() && existing->second->ref!=ref)return fail("A different environment already owns this reference.");
        const size_t bytes=processed?processed->Bytes():size_t(image.Description().width)*image.Description().height*24;
        size_t total=bytes;for(const auto& entry:cache)total+=entry.second->bytes;
        const bool replacing=existing!=cache.end();
        for(auto it=cache.begin();(total>128u*1024*1024 || (!replacing && cache.size()>=16)) && it!=cache.end();){
            auto victim=it++;const auto& old=*victim->second;
            if(victim!=existing && victim->second.use_count()==1 && !history_->NeedsSky(old.ref) &&
                (!contents_.view.localProbe || contents_.view.localProbe->environment!=old.ref) &&
                std::ranges::none_of(contents_.entities,[&](const auto& e){return e.environment==old.ref;})){
                total-=old.bytes;cache.erase(victim);
            }
        }
        // The 128 MiB retention target trims idle entries. A processed HDR generation
        // already owns physical reservations, including overlap with the current sky.
        if((!processed && total>128u*1024*1024) || (!replacing && cache.size()>=16))
            return fail("Environment storage is in use. Close an unused sky preview.");
        auto sky=std::make_shared<Providers::Sky>();sky->resources=resources_.get();sky->ref=ref;sky->bytes=bytes;
        auto meshSource=Manager::ShapeManager::_GetShape<Shape::SkyBox>("SkyBox");
        if(!meshSource)return fail("The skybox geometry is unavailable.");
        auto mesh=resources_->PublishShape("SkyBox");if(!mesh)return fail(mesh.error().operation);
        if(processed){sky->texture=processed->Sky();sky->processed=std::move(processed);}
        else{
            auto texture=resources_->PublishProjectImage(std::move(image));if(!texture)return fail(texture.error().operation);
            sky->texture=*texture;
        }
        Asset::SamplerDesc s;s.wrapU=s.wrapV=s.wrapW=Asset::SamplerWrap::ClampToEdge;
        auto sampler=Manager::AssetsManager::GetSampler(s);if(!sampler)return fail("The cubemap sampler is unavailable.");
        MaterialTextureAssignment input{"u_skyBoxDay",{sky->texture,*sampler}};
        SceneMaterialDesc desc;desc.kind=SceneMaterialKind::Sky;desc.doubleSided=true;desc.textures={&input,1};
        auto material=resources_->PublishMaterial(desc);if(!material)return fail(material.error().operation);
        sky->renderer={*mesh,*material,0,false,false,false};
        if(existing!=cache.end()){
            // The authored sky entity owns the reference. Old frame packets retain
            // exact resource versions independently of this cache entry.
            std::vector<std::uint64_t> owners;
            for(const auto& e:contents_.entities)if(e.environment==ref)owners.push_back(e.id);
            auto restore=[&](size_t count){while(count)(void)resources_->AssignRenderable(Scene().GetEntityByUUID(owners[--count]),existing->second->renderer);};
            for(size_t n=0;n<owners.size();++n){
                auto binding=resources_->AssignRenderable(Scene().GetEntityByUUID(owners[n]),sky->renderer);
                if(!binding){restore(n);return fail(binding.error().operation);}
            }
            if(persist){auto saved=persist();if(!saved){restore(owners.size());return saved;}}
            existing->second=std::move(sky);
        }else{
            auto inserted=cache.emplace(ref.uri,std::move(sky)).first;
            if(persist){auto saved=persist();if(!saved){cache.erase(inserted);return saved;}}
        }
        // Only a generation used by this scene changes its rendered presentation.
        // Unassigned previews live in the same bounded cache without expiring the viewport.
        if((contents_.view.localProbe && contents_.view.localProbe->environment==ref) ||
           std::ranges::any_of(contents_.entities,[&](const auto& entity){return entity.environment==ref;}))++skyGeneration_;
        return {};
    }
    Result<void> SceneDocument::BindProjectSky(_Scene& scene,std::uint64_t id,const SceneAssetRef& ref)
    {
        if(!HasSky(ref))return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The cubemap is not ready."});
        auto assigned=resources_->AssignRenderable(scene.GetEntityByUUID(id),providers_->skies.at(ref.uri)->renderer);
        if(!assigned)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,assigned.error().operation});return {};
    }
    Result<void> SceneDocument::BindPreviewSky(_Scene& studio,std::uint64_t id,InstalledVisual sky)
    {
        if(&studio==&Scene() || !InstalledSkyDirectory(sky) || !studio.GetEntityByUUID(id))
            return std::unexpected(Error{ErrorCode::InvalidDocument,{},"Invalid preview sky target."});
        EntityRecord record;record.id=id;record.visual=sky;record.name="Studio sky";
        return BindVisual(studio,record);
    }
    Result<void> SceneDocument::BindVisual(_Scene& scene,const EntityRecord& record)
    {
        const auto fail=[&](std::string detail){return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,record.name+": "+detail});};
        {
            if(record.environment)return BindProjectSky(scene,record.id,*record.environment);
            const auto visual=*record.visual;
            const auto index=static_cast<unsigned>(visual);
            auto& renderer=providers_->installedVisuals[index];
            if(!renderer){
                using namespace Asset;
                constexpr std::array shapes{"SkyBox","SkyBox","AxisHelper","GridHelper","PointLightHelper","SkyBox","SkyBox"};
                static_assert(shapes.size()==static_cast<unsigned>(InstalledVisual::Count));
                const char* sky=InstalledSkyDirectory(visual);
                const bool helper=visual==InstalledVisual::Grid || visual==InstalledVisual::Axis;
                auto source=[&]() -> Manager::ShapeManager::ShapeResult {
                    if(sky)return Manager::ShapeManager::_GetShape<Shape::SkyBox>(shapes[index]);
                    if(visual==InstalledVisual::Axis)return Manager::ShapeManager::_GetShape<Shape::AxisHelper>(shapes[index]);
                    if(visual==InstalledVisual::Grid)return Manager::ShapeManager::_GetShape<Shape::GridHelper>(shapes[index]);
                    return Manager::ShapeManager::_GetShape<Shape::PointLightHelper>(shapes[index]);
                }();
                if(!source)return fail("Unable to initialize installed shape "+std::string(shapes[index]));
                const auto mesh=resources_->PublishShape(shapes[index]);
                if(!mesh)return fail(mesh.error().operation);
                SceneMaterialDesc material;
                const MaterialParameterDecl helperInputs[]{
                    {"u_baseColor",MaterialParameterType::Float4,std::array<float,4>{1,1,1,1}},
                    {"u_useVertexColor",MaterialParameterType::Boolean,true}};
                MaterialTextureAssignment skyInput;
                if(sky){
                    if(!InstalledVisualAvailable(visual))return fail(std::string("Missing installed cubemap faces in Images/")+sky);
                    TextureDesc desc;desc.kind=TextureKind::Cube;desc.colorSpace=TextureColorSpace::Linear;
                    desc.mips=TextureMipIntent::None;desc.orientation=ImageOrientation::TopLeft;
                    auto texture=Manager::AssetsManager::GetTexture(sky,"u_skyBoxDay",".png",desc);
                    if(!texture)return fail(std::string("Unable to open installed cubemap ")+sky);
                    auto sampled=Manager::AssetsManager::SampleTexture((*texture)->View());
                    if(!sampled)return fail("Unable to sample the installed cubemap.");
                    skyInput={"u_skyBoxDay",{sampled->TextureIdentity(),sampled->SamplerIdentity()}};
                    material.kind=SceneMaterialKind::Sky;material.textures={&skyInput,1};
                } else if(helper){
                    material.kind=SceneMaterialKind::Helper;material.parameters=helperInputs;
                    material.lineWidth=visual==InstalledVisual::Axis ? 3.f : 1.f;
                } else material.kind=SceneMaterialKind::PointLight;
                material.doubleSided=helper||sky;
                auto instance=resources_->PublishMaterial(material);
                if(!instance)return fail(instance.error().operation);
                renderer=Component::MeshRendererComponent{*mesh,*instance,0,false,false,!sky};
            }
            auto assigned=resources_->AssignRenderable(scene.GetEntityByUUID(record.id),*renderer);
            if(!assigned)return fail(assigned.error().operation);
        }
        return {};
    }
    Result<void> SceneDocument::BindModel(Runtime& runtime,const EntityRecord& record,PreviewBindings* preview)
    {
        auto& scene=*runtime.scene;
        auto result=InstantiateModel(project_,scene,scene.GetEntityByUUID(record.id),*record.model,record.visibility,
                                     *resources_,providers_->materials,providers_->models,preview);
        if(!result)return std::unexpected(result.error());
        runtime.models.emplace(record.id,std::move(*result));return {};
    }
    Result<void> SceneDocument::InitializeOpening()
    {
        if(auto valid=CheckContents(project_,contents_);!valid)return valid;
        auto created=SceneRenderResources::Create(context_,{},{},{},project_.editor.preferCompact);
        if(!created)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,created.error().operation});
        resources_=std::move(*created);
        maximumAnisotropy_=Asset::GpuSampler::MaximumAnisotropy();
        return {};
    }

    Result<void> SceneDocument::AdmitOpeningView(std::shared_ptr<PreparedDirectionalLightmap> lightmap,
                                                  bool optionalMapUnavailable)
    {
        if(providers_->openingView)
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"An incremental opening is already active."});
        auto done=StepOpeningView(std::move(lightmap),optionalMapUnavailable);
        if(!done)return std::unexpected(done.error());
        return {};
    }

    Result<void> SceneDocument::BeginOpeningPreview()
    try {
        const auto& view=contents_.view;
        if(!resources_ || runtime_ || providers_->openingView || view.MixedSurface() ||
           view.lightingQuality==LightingQuality::Standard || !view.ValidLighting() || !view.ValidFilters())
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"No staged inspection view."});
        auto sampler=Manager::AssetsManager::GetSampler(WorldTextureSampler(view.anisotropy,unsigned(view.textureDetail)));
        if(!sampler)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,sampler.error().message});
        auto actual=Manager::AssetsManager::ResolveSampler(*sampler);
        if(!actual)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,actual.error().message});
        auto state=std::make_unique<Providers::OpeningView>();
        state->revision=revision_;
        state->epoch=providers_->inputEpoch;
        state->previewOnly=true;
        runtime_=std::make_unique<Runtime>();
        resources_->SetWorldTextureSampler(*sampler);
        effectiveAnisotropy_=(*actual)->Description().maxAnisotropy;
        providers_->openingView=std::move(state);
        return {};
    } catch(const std::exception& e) {
        return std::unexpected(Error{ErrorCode::Limit,project_.file,e.what()});
    }

    Result<bool> SceneDocument::AdvanceOpeningView(std::shared_ptr<PreparedDirectionalLightmap> lightmap,
        bool optionalMapUnavailable,std::shared_ptr<PreparedReflectionVisibility> depth)
    try {
        auto& state=providers_->openingView;
        if(state && (revision_!=state->revision || providers_->inputEpoch!=state->epoch))
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Opening lighting inputs changed."});
        if(!state || state->previewOnly){
            if(!state)state=std::make_unique<Providers::OpeningView>();
            state->revision=revision_;
            state->epoch=providers_->inputEpoch;
            state->previewOnly=false;
            state->optionalMapUnavailable=optionalMapUnavailable;
            state->directory=std::move(lightmap);
            state->depth=std::move(depth);
        }else if(lightmap || depth || optionalMapUnavailable)
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Opening lighting inputs changed."});
        if(state->lighting && !state->lighting->done.load(std::memory_order_acquire))return false;
        // Resume the same pinned bytes without resolving paths, looking up
        // samplers or recomputing the view for every transfer page.
        if(state->upload){
            OpeningTrace::Scope timer{"surface-slice"};
            auto ready=state->upload->Advance(true);
            if(!ready || !*ready)return ready;
            OpeningTrace::Mark("surface-complete",unsigned(state->upload->total));
        }
        auto done=StepOpeningView({},state->optionalMapUnavailable);
        if(done && *done)state.reset();
        return done;
    } catch(const std::exception& e) {
        return std::unexpected(Error{ErrorCode::Limit,project_.file,e.what()});
    }

    std::optional<SceneDocument::OpeningPreviewSlice> SceneDocument::OpeningPreviewWork() const noexcept
    {
        const auto& state=providers_->openingView;
        if(!runtime_ || !state || revision_!=state->revision || providers_->inputEpoch!=state->epoch)return {};
        if(state->previewOnly)return OpeningPreviewSlice{};
        if(!state->lighting ||
           !state->lighting->stagingReserved.load(std::memory_order_acquire))return {};
        if(!state->upload)return OpeningPreviewSlice{};
        const auto& upload=*state->upload;
        // Give an allocation-only tick to the driver. All acquired stores
        // are already charged. Retain the remaining peak including scratch.
        if(!upload.pageSteps)return {};
        // A store is charged in full on allocation. Only its compared
        // prefix counts as verified while a copy or fence is pending.
        const size_t unchecked=upload.page ? upload.jobs[upload.current].Bytes()-upload.page->offset : 0;
        return OpeningPreviewSlice{upload.pageSteps,upload.peak-upload.acquired,
                                   upload.acquired-unchecked,upload.total};
    }

    size_t SceneDocument::LightingStorageBytes() const noexcept
    {
        const auto& p=*providers_;
        // The surface retains the same base map. Include its grid and
        // detail once, without counting either reference to the base twice.
        return (p.lightmap ? p.lightmap->charge.Bytes() : 0) +
               (p.highFidelity ? p.highFidelity->DeviceBytes() : 0) +
               (p.reflectionVisibility ? p.reflectionVisibility->charge.Bytes() : 0) +
               (p.irradianceField ? p.irradianceField->charge.Bytes() : 0);
    }

    bool SceneDocument::StopOpeningView() noexcept
    {
        const auto& state=providers_->openingView;
        if(!state || !state->lighting)return true;
        state->lighting->worker.request_stop();
        return state->lighting->done.load(std::memory_order_acquire);
    }

    Result<bool> SceneDocument::StepOpeningView(std::shared_ptr<PreparedDirectionalLightmap> lightmap,
                                                bool optionalMapUnavailable)
    {
        const auto& state=providers_->openingView;
        if (!resources_ || (runtime_ && !state))
            return std::unexpected(Error{ErrorCode::Conflict, project_.file, "No staged scene view."});
        if(contents_.view.MixedSurface()){
            if(!contents_.view.ValidLighting())
                return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Invalid mixed lighting request."});
            auto live=contents_.view;
            live.directionalLightmap.reset();
            live.lightingQuality=LightingQuality::Standard;
            live.lightingSha256.clear();
            if(auto applied=StepViewResources(live,true);!applied || !*applied)return applied;
            providers_->mixedPending=contents_.view.lightingQuality==LightingQuality::HighFidelity;
            if(auto& logger=Log::GetCoreLogger();logger && providers_->mixedPending)
                logger->info("Mixed surface pending outgoing retirement. Live lighting in trial view.");
        }else if(optionalMapUnavailable && contents_.view.ValidLighting() && contents_.view.directionalLightmap &&
           contents_.view.directionalLightmap->analyticIndirect){
            // Keep the authored reference for inspection, save and reopen.
            auto live=contents_.view;
            live.directionalLightmap.reset();
            if(auto applied=StepViewResources(live,true);!applied || !*applied)return applied;
        }else if (auto applied = StepViewResources(contents_.view, true, std::move(lightmap)); !applied || !*applied) return applied;
        if (!runtime_) runtime_ = std::make_unique<Runtime>();
        return true;
    }

    Result<bool> SceneDocument::AdmitOpeningHierarchyStep(PreviewBindings& preview)
    {
        const auto end = 2 * contents_.entities.size();
        if (openingCursor_ < end) {
            auto step = AdmitOpeningStep(true, &preview);
            if (!step) return std::unexpected(step.error());
        }
        return openingCursor_ >= end;
    }

    Result<void> SceneDocument::AdmitOpeningLights()
    {
        // Keep extraction on the inspection light until full geometry, alpha
        // coverage and the shadow budget are available on the staged scene.
        if (!runtime_ || openingCursor_ <= 3 * contents_.entities.size())
            return std::unexpected(Error{ErrorCode::Conflict, project_.file, "Opening geometry is incomplete."});
        for (const auto& e : contents_.entities) if (e.light && e.lightEnabled) {
            auto owner = Resolve(e.id);
            if (!owner || !Scene().RenderData().Add(*owner,*e.light))
                return std::unexpected(Error{ErrorCode::InvalidDocument, project_.file, e.name + ": light binding was rejected."});
        }
        return {};
    }

    Result<bool> SceneDocument::AdmitOpeningStep(bool includePhysics,PreviewBindings* preview)
    {
        try {
            if (!runtime_) return std::unexpected(Error{ErrorCode::Conflict, project_.file, "Scene view not admitted."});
            const auto n=contents_.entities.size();
            const auto index=openingCursor_;
            if(providers_->openingView && (!preview || index>=3*n || !OpeningPreviewWork()))
                return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Opening lighting is still pending."});
            if(index>3*n)return true;
            Result<void> step;
            if(index==3*n){
                if (preview && !preview->pending.empty())
                    return std::unexpected(Error{ErrorCode::Conflict, project_.file, "Unresolved preview material " + preview->pending.begin()->first});
                if(providers_->highFidelity){
                    OpeningTrace::Scope timer{"baked-ranges"};
                    if(!ResolveLightmapRanges(*providers_->lightmap,providers_->highFidelity.get(),providers_->lightmapDraws))
                        return std::unexpected(Error{ErrorCode::Conflict,project_.file,"High Fidelity geometry or material does not match the bake."});
                }
                if(includePhysics){
                    OpeningTrace::Scope timer{"opening-physics"};
                    step=InitializePhysics(Scene(),contents_);
                }
                providers_->checkedReflectionRevision=0;
                providers_->checkedLightmapRevision=0;
            }
            else if(index<n)step=InstantiateEntity(*runtime_,contents_.entities[index],preview);
            else if(index<2*n){
                const auto& e=contents_.entities[index-n];
                if(e.parent && !Scene().SetParent(Scene().GetEntityByUUID(e.id),Scene().GetEntityByUUID(e.parent)))
                    return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,e.name+": invalid parent"});
            }else{
                const auto& e=contents_.entities[index-2*n];
                if(e.model){
                    step=BindModel(*runtime_,e,preview);
                    // Spread indexed-position authentication across the existing
                    // timed model slices. The final range and reflection checks
                    // still resolve every draw, including its current revision.
                    if(step && preview && (providers_->lightmap || providers_->openingView ||
                        (providers_->reflectionVisibility && providers_->reflectionVisibility->staticGeometry))){
                        const auto start=OpeningTrace::Tick();
                        const auto& meshes=providers_->models.models.at(e.model->asset.uri).meshes;
                        for(const auto& draw:runtime_->models.at(e.id).draws)
                            if(draw.mesh<meshes.size())
                                (void)MeshDepthShape(Resources(),meshes[draw.mesh],draw.primitive,providers_->reflectionShapes);
                        if(start)OpeningTrace::Write("mesh-digest",start,OpeningTrace::Tick(),unsigned(index-2*n));
                    }
                }
            }
            if(!step)return std::unexpected(step.error());
            ++openingCursor_;
            return index==3*n;
        } catch(const std::exception& e){return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,e.what()});}
    }

    Result<void> SceneDocument::BuildScene(const SceneContents& data)
    {
        if(auto valid=CheckContents(project_,data);!valid)return valid;
        if(!resources_){
            auto created=SceneRenderResources::Create(context_,{},{},{},project_.editor.preferCompact);
            if(!created)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,created.error().operation});
            resources_=std::move(*created);
        }
        auto candidate=std::make_unique<Runtime>();
        auto& scene=*candidate->scene;
        std::uint64_t completedEntities{};
        for(const auto& e:data.entities){
            InitializationProgress::Report(InitializationProgress::Stage::Scene,"Binding authored entities",completedEntities,data.entities.size());
            if(auto r=InstantiateEntity(*candidate,e);!r)return r;
            ++completedEntities;
        }
        InitializationProgress::Report(InitializationProgress::Stage::Scene,"Binding authored entities",completedEntities,data.entities.size());
        for(const auto& e:data.entities)if(e.parent)
            if(!scene.SetParent(scene.GetEntityByUUID(e.id),scene.GetEntityByUUID(e.parent)))
                return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,e.name+": invalid parent"});
        for(const auto& e:data.entities)if(e.model)
            if(auto r=BindModel(*candidate,e);!r)return r;
        if(auto physics=InitializePhysics(scene,data);!physics)return physics;
        runtime_=std::move(candidate);
        providers_->checkedReflectionRevision=0;
        providers_->checkedLightmapRevision=0;
        return {};
    }

    Result<void> SceneDocument::ApplyRuntimeTransform(EntityRenderId id,const EditorTransformValue& value)
    {
        auto& scene=Scene();
        auto before=scene.ReadEditorTransform(id);
        auto resolved=scene.RenderData().Resolve(id);
        if(!before||!resolved)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The transform target has retired."});
        auto entity=_Entity{*resolved,&scene};
        if(*before==value){
            auto physics=scene.ReadBodyTransform(entity);
            if(!physics||(physics->authored.translation==value.translation&&physics->authored.rotation==value.rotation))return {};
        }
        const auto parent=entity.GetParent();
        const auto parentId=parent?scene.RenderData().Identify(parent).value_or(EntityRenderId{}):EntityRenderId{};
        EditorTransformEdit edit{id,parentId,scene.GetBodyBinding(entity).value_or(PhysicsBodyHandle{}),*before,value};
        if(auto r=scene.ApplyEditorTransforms(std::span(&edit,1));!r)
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,std::format("Transform rejected by the scene ({}).",int(r.error().code))});
        return {};
    }
    Result<void> SceneDocument::PublishEdit(const EntityRecord& before,const EntityRecord& after,Edit op)
    {
        auto& scene=Scene();auto id=*Resolve(after.id);auto e=scene.GetEntityByUUID(after.id);
        auto fail=[&](std::string detail){return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,std::move(detail)});};
        auto& data=scene.RenderData();
        auto render=[&]<class T>(const std::optional<T>& old,const std::optional<T>& next)->Result<void>{
            if(!next&&!old)return {};
            auto r=!next?data.Remove<T>(id):old?data.Replace<T>(id,*next):data.Add<T>(id,*next);
            if(!r)return fail("Render component mutation was rejected.");
            return {};
        };
        switch(op){
        case Edit::Name: if(auto r=scene.RenameEntity(e,after.name);!r)return fail("Entity name rejected.");break;
        case Edit::PhysicsDraft:return {};
        case Edit::Transform: return ApplyRuntimeTransform(id,after.transform);
        case Edit::Visibility: {
            std::vector<EntityRenderId> visible{id};
            if(auto model=ModelBinding(after.id)){
                for(const auto& d:model->draws){
                    auto child=scene.GetEntityByUUID(d.entity);
                    if(!child)return fail("Model visibility target retired.");
                    auto drawId=data.Identify(static_cast<entt::entity>(child));
                    if(!drawId||!data.Get<Component::VisibilityComponent>(*drawId))return fail("Model visibility binding is stale.");
                    visible.push_back(*drawId);
                }
            }
            for(auto target:visible)if(!data.Replace(target,after.visibility))return fail("Visibility binding is stale.");
            break;
        }
        case Edit::Environment:return BindVisual(scene,after);
        case Edit::Camera:
            if(after.camera&&!ValidCamera(*after.camera))return fail("The camera projection is invalid.");
            return render(before.camera,after.camera);
        case Edit::Light:
            if(after.light)if(auto issue=ValidateLight(*after.light))return fail(*issue);
            if(prepareLight_ && after.light && after.lightEnabled && after.light->intensity>0 && after.light->castShadows &&
                after.light->kind!=Component::RenderLightKind::Spot){
                if(auto ready=prepareLight_(after.light->kind);!ready)return ready;
            }
            // Reserve the actual replacement before publishing a shadow owner.
            // A refusal must leave the document, undo stack and live frame usable.
            if(prepareShadow_ && after.light && after.lightEnabled && after.light->intensity>0 && after.light->castShadows &&
                after.visibility.enabled && (after.visibility.layers & contents_.view.visibleLayers) &&
                (!before.light || before.light->kind!=after.light->kind || !before.lightEnabled ||
                 !before.light->castShadows || before.light->intensity<=0 ||
                 (after.light->kind==Component::RenderLightKind::Spot &&
                  before.light->spotShadow.resolution!=after.light->spotShadow.resolution) ||
                 before.light->shadow.quality!=after.light->shadow.quality)){
                if(auto ready=prepareShadow_(id,*after.light);!ready)return ready;
            }
            return render(before.lightEnabled ? before.light : std::nullopt,after.lightEnabled ? after.light : std::nullopt);
        case Edit::Material:
        case Edit::MeshFlags: {
            auto renderer=data.Get<Component::MeshRendererComponent>(id);
            if(!renderer||!after.mesh)return fail("The mesh renderer has retired.");
            const auto& mesh=*after.mesh;
            if(op==Edit::Material){
                if(!mesh.material.id&&mesh.material.uri=="engine://materials/default"){
                    if(!providers_->defaultMaterial){
                        auto made=resources_->CreateMaterial(MaterialAuthoringDesc{});if(!made)return fail(made.error().operation);
                        providers_->defaultMaterial=*made;
                    }
                    renderer->material=providers_->defaultMaterial;
                }else{
                    auto m=ResolveMaterial(project_,mesh.material.id,mesh.material.uri,*resources_,providers_->materials);
                    if(!m)return std::unexpected(m.error());renderer->material=*m;
                }
            }
            renderer->castShadows=mesh.castShadows;renderer->receiveShadows=mesh.receiveShadows;renderer->pickable=mesh.pickable;
            if(auto r=resources_->AssignRenderable(e,*renderer);!r)return fail(r.error().operation);
            break;
        }
        case Edit::Geometry: {
            auto r=resources_->RegenerateGeometry(e,after.mesh->geometry);
            if(!r)return fail(r.error().operation);break;
        }
        case Edit::MakeUnique:{
            auto r=resources_->MakeGeometryUnique(e);if(!r)return fail(r.error().operation);break;
        }
        case Edit::Bake:{
            auto r=resources_->BakeGeometry(e);if(!r)return fail(r.error().operation);break;
        }
        case Edit::Body:case Edit::Collider:return PublishBodyEdit(after,op);
        case Edit::Model:return PublishModelEdit(before,after);
        }
        return {};
    }
    Result<void> SceneDocument::ApplyEdit(std::uint64_t id,EntityRecord after,Edit op)
    {
        if(auto ok=EnsureEditable(id);!ok)return ok;
        auto it=ById(contents_.entities,id);
        const auto index=static_cast<std::size_t>(it-contents_.entities.begin());
        History::Item command;command.edit=op;
        command.before.entities.push_back({index,*it});command.after.entities.push_back({index,after});
        command.before.revision=revision_;command.after.revision=nextRevision_;
        const bool meshHistory=op==Edit::Geometry||op==Edit::MakeUnique||op==Edit::Bake;
        if(meshHistory)command.before.renderer=Scene().RenderData().Get<Component::MeshRendererComponent>(*Resolve(id)).value();
        const bool newVariation=op==Edit::MakeUnique||op==Edit::Bake;
        if(newVariation)providers_->variations.emplace(after.mesh->variation,
            Providers::Variation{*GeometryTemplates::KeyFor(after.mesh->geometry),after.mesh->bakedScale,{}});
        auto published=PublishEdit(*it,after,op);
        if(!published){if(newVariation)providers_->variations.erase(after.mesh->variation);return published;}
        if(meshHistory)command.after.renderer=Scene().RenderData().Get<Component::MeshRendererComponent>(*Resolve(id)).value();
        if(newVariation)providers_->variations.at(after.mesh->variation).mesh=command.after.renderer->mesh;
        if(op==Edit::Camera && CameraDisplayOnly(*it,after))MarkPostRevision(nextRevision_);
        *it=std::move(after);revision_=nextRevision_++;history_->Remember(std::move(command));
        return {};
    }
    Result<void> SceneDocument::Rename(std::uint64_t id,std::string name)
    {
        if(auto r=EnsureEditable(id);!r)return r;
        auto e=*Find(id);if(name.empty()||name.find('\0')!=std::string::npos)return std::unexpected(Error{ErrorCode::InvalidName,project_.file,"An entity needs a nonempty display name."});
        if(e.name==name)return {};
        e.name=name;NameNewEntities({&e,1});
        if(e.name!=name)return std::unexpected(Error{ErrorCode::Conflict,{},
            std::format("A sibling is already named '{}'. Try '{}'.",name,e.name)});
        return ApplyEdit(id,std::move(e),Edit::Name);
    }
    Result<void> SceneDocument::SetTransform(std::uint64_t id,const EditorTransformValue& value)
    {
        if(auto r=EnsureEditable(id);!r)return r;auto e=*Find(id);
        if(e.transform.scale!=value.scale)if(auto ok=CheckEntityColliderScale(e,value.scale);!ok)return ok;
        if(Reflected(e.transform.scale)!=Reflected(value.scale)&&ContainsModel(*this,id))
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Reversing a model hierarchy's handedness requires a mesh winding change."});
        if(e.transform==value)return {};e.transform=value;return ApplyEdit(id,std::move(e),Edit::Transform);
    }
    Result<void> SceneDocument::SetTransforms(std::span<const EditorTransformEdit> edits,EditorTransformHierarchy hierarchy)
    {
        if(auto safe=EnsurePaused();!safe)return safe;
        if(edits.empty()||edits.size()>EditorTransformBudget::Roots)
            return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Invalid transform selection size."});
        History::Item item;item.before.revision=revision_;item.after.revision=nextRevision_;
        item.hierarchy=hierarchy;
        item.before.transforms.reserve(edits.size());item.after.transforms.reserve(edits.size());
        bool changed=false;
        for(const auto& edit:edits){
            auto live=Scene().RenderData().Resolve(edit.entity);
            auto record=live?Find(_Entity{*live,&Scene()}.GetUUID()):nullptr;
            if(!record||record->transform!=edit.before)
                return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The authored selection changed. Commit or reset a simulated pose before editing."});
            if(edit.before.scale!=edit.after.scale)if(auto ok=CheckEntityColliderScale(*record,edit.after.scale);!ok)return ok;
            if(Reflected(edit.before.scale)!=Reflected(edit.after.scale)&&ContainsModel(*this,record->id))
                return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Reversing a model hierarchy's handedness requires a mesh winding change."});
            item.before.transforms.push_back({record->id,record->transform});
            item.after.transforms.push_back({record->id,edit.after});
            changed|=edit.before!=edit.after;
        }
        if(!changed)return {};
        if(auto r=Scene().ApplyEditorTransforms(edits,hierarchy);!r){
            if(r.error().code==TransformMutationErrorCode::InvalidParent)
                return std::unexpected(Error{ErrorCode::Conflict,project_.file,"This transform crosses a changed parent or a Physics world-space anchor. Edit that branch separately."});
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,std::format("The scene rejected the transform group ({}).",int(r.error().code))});
        }
        for(std::size_t i=0;i<edits.size();++i){
            auto& entry=item.after.transforms[i];
            entry.value=*Scene().ReadEditorTransform(edits[i].entity);
            ById(contents_.entities,entry.id)->transform=entry.value;
        }
        revision_=nextRevision_++;history_->Remember(std::move(item));return {};
    }
    Result<void> SceneDocument::EditComponents(std::span<const std::uint64_t> ids,BatchComponent kind,
        const std::function<Result<void>(EntityRecord&)>& update)
    {
        if(auto ok=EnsurePaused();!ok)return ok;
        if(ids.empty() || ids.size()>4096)return std::unexpected(Error{ErrorCode::Limit,{},"Select between one and 4,096 entities."});
        std::unordered_set<std::uint64_t> wanted(ids.begin(),ids.end());
        History::Item item;item.batch=kind;item.before.revision=revision_;item.after.revision=nextRevision_;
        std::vector<EntityRecord> proposed;proposed.reserve(ids.size());
        for(size_t i=0;i<contents_.entities.size();++i){
            const auto& e=contents_.entities[i];if(!wanted.contains(e.id))continue;
            if(!Resolve(e.id))return std::unexpected(Error{ErrorCode::Conflict,{},"A group member has retired."});
            auto& next=proposed.emplace_back(e);
            if(auto ok=update(next);!ok)return ok;
            item.before.entities.push_back({i,e});item.after.entities.push_back({i,next});
        }
        if(proposed.size()!=ids.size())return std::unexpected(Error{ErrorCode::Conflict,{},"The selected group changed."});
        if(auto ok=PublishComponents(proposed,kind);!ok)return ok;
        if(kind==BatchComponent::Camera && CameraDisplayBatch(item.before,item.after))MarkPostRevision(nextRevision_);
        revision_=nextRevision_++;history_->Remember(std::move(item));return {};
    }

    Result<void> SceneDocument::PublishComponents(std::span<const EntityRecord> records,BatchComponent kind)
    {
        auto error=[](std::string detail){return std::unexpected(Error{ErrorCode::Conflict,{},std::move(detail)});};
        std::unordered_map<std::uint64_t,size_t> index;index.reserve(contents_.entities.size());
        for(size_t i=0;i<contents_.entities.size();++i)index.emplace(contents_.entities[i].id,i);
        auto next=contents_;
        bool reconstruct=false;
        std::vector<PhysicsBodyPropertyEdit> bodyEdits;
        auto* system=Scene().GetPhysicsSystem();auto* world=system?system->GetPhysicsWorld():nullptr;
        for(const auto& after:records){
            auto where=index.find(after.id);
            if(where==index.end() || !Resolve(after.id))return error("The batch contains a retired entity.");
            const auto& before=contents_.entities[where->second];
            next.entities[where->second]=after;
            if(kind==BatchComponent::Geometry && (!before.mesh || !after.mesh || before.mesh->unique || before.mesh->bakedScale!=Vec3f(1) ||
                before.mesh->geometry.index()!=after.mesh->geometry.index() || !GeometryTemplates::KeyFor(after.mesh->geometry)))
                return error("Every selected primitive must admit the proposed geometry parameters.");
            if(kind!=BatchComponent::Binding && kind!=BatchComponent::Body && kind!=BatchComponent::Collider)continue;
            if(kind==BatchComponent::Binding && bool(before.body&&before.body->Bound())!=bool(after.body&&after.body->Bound()))reconstruct=true;
            if(after.body)if(auto ok=ValidateBodyDraft(*after.body,after.transform.scale);!ok)return ok;
            if(!after.body || !after.body->Bound())continue;
            if(!before.body || !before.body->Bound()){
                for(auto parent=after.parent;parent;){
                    const auto& e=next.entities[index.at(parent)];
                    if((e.body && e.body->Bound()) || e.transform!=EditorTransformValue{})
                        return error("Unparent the selected physics children before binding them.");
                    parent=e.parent;
                }
            }else if(kind==BatchComponent::Collider){
                reconstruct=true;
            }else if(kind==BatchComponent::Body){
                const auto& a=*before.body;const auto& b=*after.body;
                const auto& p=a.properties;const auto& q=b.properties;
                if(a.layer!=b.layer || a.mask!=b.mask || a.linearVelocity!=b.linearVelocity || a.angularVelocity!=b.angularVelocity ||
                    p.type!=q.type || p.mass!=q.mass || p.sleep!=q.sleep || p.material.spinResistanceLength!=q.material.spinResistanceLength ||
                    p.material.rollingResistanceLength!=q.material.rollingResistanceLength)reconstruct=true;
                if(p!=q){
                    auto handle=Scene().GetBodyBinding(Scene().GetEntityByUUID(after.id));
                    if(!world || !handle)return error("A selected body has no published Physics binding.");
                    auto current=world->ReadBodyProperties(*handle);if(!current)return error("Could not read a selected body.");
                    // The backend can canonicalize an unrelated authored value (for example, mass via inverse mass).
                    // Publish only the fields edited by this command against the exact current body snapshot.
                    auto desired=*current;
                    auto assign=[&](auto member){if(p.*member!=q.*member)desired.*member=q.*member;};
                    assign(&PhysicsBodyProperties::linearDamping);assign(&PhysicsBodyProperties::angularDamping);
                    assign(&PhysicsBodyProperties::gravityFactor);assign(&PhysicsBodyProperties::continuousCollision);
                    assign(&PhysicsBodyProperties::allowSleeping);assign(&PhysicsBodyProperties::velocityStepsOverride);
                    assign(&PhysicsBodyProperties::positionStepsOverride);
                    if(p.material.friction!=q.material.friction)desired.material.friction=q.material.friction;
                    if(p.material.restitution!=q.material.restitution)desired.material.restitution=q.material.restitution;
                    bodyEdits.push_back({*handle,*current,desired});
                }
            }
        }
        if(auto ok=CheckContents(project_,next);!ok)return ok;
        if(reconstruct){
            auto working=FirstWorkingPose();if(!working)return std::unexpected(working.error());
            if(*working){poseConflict_=true;return error("Resolve the retained working poses before changing Physics bindings.");}
            if(kind==BatchComponent::Binding)for(const auto& after:records)if(after.body && after.body->Bound()){
                for(auto id=after.parent;id;){const auto& p=next.entities[index.at(id)];
                    if((p.body&&p.body->Bound())||p.transform!=EditorTransformValue{})return error("The selected physics hierarchy cannot be bound in world space.");id=p.parent;}
            }
            // BuildScene installs the group only after every proposed binding succeeds.
            if(auto ok=BuildScene(next);!ok)return ok;
        }else if(kind==BatchComponent::Binding || kind==BatchComponent::Body || kind==BatchComponent::Collider){
            if(!bodyEdits.empty())if(auto ok=world->UpdateBodyPropertiesBatch(bodyEdits);!ok)return error(std::string(ok.error().operation));
        }else{
            const auto op=kind==BatchComponent::Visibility?Edit::Visibility:kind==BatchComponent::Renderer?Edit::MeshFlags:
                kind==BatchComponent::Geometry?Edit::Geometry:kind==BatchComponent::Material?Edit::Material:kind==BatchComponent::ModelSlot?Edit::Model:kind==BatchComponent::Light?Edit::Light:Edit::Camera;
            size_t applied=0;
            for(const auto& after:records){
                const auto& old=contents_.entities[index.at(after.id)];
                if(auto ok=PublishEdit(old,after,op);!ok){
                    while(applied){const auto& prior=records[--applied];
                        if(auto reverted=PublishEdit(prior,contents_.entities[index.at(prior.id)],op);!reverted)
                            return error("Could not restore a previously published component: "+reverted.error().detail);
                    }
                    return ok;
                }
                ++applied;
            }
        }
        contents_=std::move(next);return {};
    }

    Result<void> SceneDocument::SetVisibility(std::uint64_t id,const Component::VisibilityComponent& value)
    {
        if(auto r=EnsureEditable(id);!r)return r;auto e=*Find(id);
        if(e.visibility==value)return {};e.visibility=value;return ApplyEdit(id,std::move(e),Edit::Visibility);
    }
    Result<std::uint64_t> SceneDocument::PlaceEnvironment(EntityRecord asset,bool useSkyboxBackground)
    {
        if(!asset.IsSky() || (asset.environment && !HasSky(*asset.environment)))
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Select a supported skybox asset."});
        auto id=asset.id;
        if(id){
            const auto* previous=Find(id);
            if(!previous)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The skybox entity has retired."});
            if(previous->visual==asset.visual && previous->environment==asset.environment){
                if(!useSkyboxBackground)return id;
                auto view=contents_.view;view.background=BackgroundType::Skybox;
                if(auto ok=SetViewSettings(view);!ok)return std::unexpected(ok.error());
                return id;
            }
            if(!previous->IsSky())return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The selected environment has retired."});
            auto next=*previous;next.visual=asset.visual;next.environment=asset.environment;
            if(auto ok=ApplyEdit(id,std::move(next),Edit::Environment);!ok)return std::unexpected(ok.error());
        }else{
            auto placed=Create(std::move(asset));if(!placed)return placed;id=*placed;
        }
        if(!useSkyboxBackground)return id;
        auto& command=history_->done.back();
        command.before.placedBackground=contents_.view.background;
        command.after.placedBackground=BackgroundType::Skybox;
        contents_.view.background=BackgroundType::Skybox;
        return id;
    }
    Result<void> SceneDocument::SetEnvironment(std::uint64_t id,InstalledVisual sky)
    {
        if(auto r=EnsureEditable(id);!r)return r;
        auto record=*Find(id);
        if(!record.visual || !InstalledSkyDirectory(*record.visual) || !InstalledSkyDirectory(sky))
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Select an installed sky environment."});
        if(*record.visual==sky)return {};
        record.visual=sky;
        return ApplyEdit(id,std::move(record),Edit::Environment);
    }
    Result<void> SceneDocument::RemoveCamera(std::uint64_t id)
    {
        if(auto ok=EnsureEditable(id);!ok)return ok;
        auto e=*Find(id);e.camera.reset();return ApplyEdit(id,std::move(e),Edit::Camera);
    }
    Result<void> SceneDocument::RemoveLight(std::uint64_t id)
    {
        if(auto ok=EnsureEditable(id);!ok)return ok;
        auto e=*Find(id);e.light.reset();return ApplyEdit(id,std::move(e),Edit::Light);
    }
    Result<void> SceneDocument::RenameLayer(unsigned bit,std::string name,bool visibility)
    {
        if(auto ok=EnsurePaused();!ok)return ok;
        if(bit>=32)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Unknown collision bit."});
        const auto& names=project_.LayerNames(visibility);
        if(name==names[bit])return {};
        History::Item item;item.before.revision=revision_;item.after.revision=nextRevision_;
        item.before.visibilityNames=item.after.visibilityNames=visibility;
        item.before.layerName={{bit,names[bit]}};item.after.layerName={{bit,name}};
        if(auto r=WriteLayerName(project_,bit,std::move(name),visibility);!r)return r;
        revision_=nextRevision_++;history_->Remember(std::move(item));return {};
    }
    Result<void> SceneDocument::SetLight(std::uint64_t id,const Component::RenderLightComponent& value,std::optional<bool> enabled)
    {
        if(auto r=EnsureEditable(id);!r)return r;auto e=*Find(id);
        const bool active=enabled.value_or(e.lightEnabled);
        if(e.light==value && e.lightEnabled==active)return {};
        e.light=value;e.lightEnabled=active;return ApplyEdit(id,std::move(e),Edit::Light);
    }
    Result<void> SceneDocument::SetCamera(std::uint64_t id,const Component::RenderCameraComponent& value)
    {
        if(auto r=EnsureEditable(id);!r)return r;auto e=*Find(id);
        if(e.camera==value)return {};e.camera=value;return ApplyEdit(id,std::move(e),Edit::Camera);
    }
    Result<void> SceneDocument::SetGeometry(std::uint64_t id,const GeometryTemplates::Request& value)
    {
        if(auto r=EnsureEditable(id);!r)return r;auto e=*Find(id);
        if(!e.mesh)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Select a primitive mesh."});
        auto key=GeometryTemplates::KeyFor(value);if(!key)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Invalid geometry parameters."});
        auto oldKey=GeometryTemplates::KeyFor(e.mesh->geometry);
        if(oldKey && *oldKey==*key && e.mesh->bakedScale==Vec3f(1))return {};
        e.mesh->geometry=value;e.mesh->bakedScale=Vec3f(1);
        e.mesh->unique=false;e.mesh->variation=0;return ApplyEdit(id,std::move(e),Edit::Geometry);
    }
    Result<void> SceneDocument::MakeGeometryUnique(std::uint64_t id)
    {
        if(auto r=EnsureEditable(id);!r)return r;auto e=*Find(id);
        if(!e.mesh)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Select a primitive mesh."});
        if(e.mesh->unique){
            auto current=Scene().RenderData().Get<Component::MeshRendererComponent>(*Resolve(id));
            if(!current)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The mesh binding retired."});
            auto ownership=resources_->GeometryOwners(current->mesh);
            if(!ownership)return std::unexpected(Error{ErrorCode::Conflict,project_.file,ownership.error().operation});
            if(ownership->IsUnique())return {};
        }
        e.mesh->unique=true;e.mesh->variation=NewId();return ApplyEdit(id,std::move(e),Edit::MakeUnique);
    }
    Result<void> SceneDocument::BakeScale(std::uint64_t id)
    {
        if(auto r=EnsureEditable(id);!r)return r;auto e=*Find(id);
        if(!e.mesh||!e.mesh->unique)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Make the primitive mesh unique before baking scale."});
        if(e.transform.scale==Vec3f(1))return {};
        e.mesh->bakedScale*=e.transform.scale;e.mesh->variation=NewId();
        e.transform.scale=Vec3f(1);return ApplyEdit(id,std::move(e),Edit::Bake);
    }
    Result<void> SceneDocument::SetDimensions(std::uint64_t id,const std::array<double,3>& size)
    {
        if(auto r=EnsureEditable(id);!r)return r;
        auto current=resources_->Dimensions(Scene().GetEntityByUUID(id));
        if(!current)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,current.error().operation});
        auto scale=ResolveDimensionScale(*current,size);
        if(!scale)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Dimensions cannot be resolved for this mesh."});
        auto x=Find(id)->transform;x.scale=*scale;return SetTransform(id,x);
    }
    Result<void> SceneDocument::SetMaterial(std::uint64_t id,const SceneAssetRef& value)
    {
        if(auto r=EnsureEditable(id);!r)return r;auto e=*Find(id);
        if(!e.mesh)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Select a primitive mesh or edit an instance slot."});
        if(e.mesh->material==value)return {};e.mesh->material=value;return ApplyEdit(id,std::move(e),Edit::Material);
    }
    Result<void> SceneDocument::SetMeshFlags(std::uint64_t id,bool casts,bool receives,bool pickable)
    {
        if(auto r=EnsureEditable(id);!r)return r;auto e=*Find(id);
        if(!e.mesh)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"No primitive renderer is bound."});
        if(e.mesh->castShadows==casts && e.mesh->receiveShadows==receives && e.mesh->pickable==pickable)return {};
        e.mesh->castShadows=casts;e.mesh->receiveShadows=receives;e.mesh->pickable=pickable;
        return ApplyEdit(id,std::move(e),Edit::MeshFlags);
    }

    const ModelInstanceBinding* SceneDocument::ModelBinding(std::uint64_t id) const
    {
        auto it=runtime_->models.find(id);return it==runtime_->models.end()?nullptr:&it->second;
    }
    MaterialCache& SceneDocument::MaterialAssets(){return providers_->materials;}
    ModelCache& SceneDocument::ModelAssets(){return providers_->models;}
    std::optional<SceneDocument::ModelChild> SceneDocument::IdentifyModelChild(EntityRenderId live) const
    {
        auto target=Scene().RenderData().Resolve(live);if(!target)return {};
        const auto uuid=static_cast<std::uint64_t>(_Entity(*target,&Scene()).GetUUID());
        for(const auto& [root,binding]:runtime_->models){
            for(const auto& draw:binding.draws)if(draw.entity==uuid)return ModelChild{root,draw.node,draw.mesh,draw.primitive};
            auto node=std::find(binding.nodes.begin(),binding.nodes.end(),uuid);
            if(node!=binding.nodes.end())return ModelChild{root,static_cast<std::uint32_t>(node-binding.nodes.begin()),{},{}};
        }
        return {};
    }
    Result<void> SceneDocument::SaveModelDefaults(const SceneAssetRef& asset,const ModelDefaults& expected,const ModelDefaults& next)
    {
        if(auto safe=EnsurePaused();!safe)return safe;
        auto fail=[&](std::string message){return std::unexpected(Error{ErrorCode::Conflict,project_.file,std::move(message)});};
        auto source=providers_->models.models.find(asset.uri);
        if(source==providers_->models.models.end() || source->second.record.id!=asset.id || source->second.record.defaults!=expected)
            return fail("The model document is stale. Reopen or revert it.");
        auto& record=source->second.record;
        struct Change { ModelDrawBinding* binding; SceneAssetRef next; _Entity entity; Component::MeshRendererComponent before,after; bool inherited; };
        std::vector<Change> changes;
        for(const auto& e:contents_.entities)if(e.model && e.model->asset==asset){
            auto instance=runtime_->models.find(e.id);if(instance==runtime_->models.end())return fail("An instance binding has retired.");
            for(auto& draw:instance->second.draws){
                const ModelSlotKey key{draw.node,draw.mesh,draw.primitive};
                if(!expected.contains(key) && !next.contains(key))continue;
                auto geometry=resources_->GeometrySource(source->second.meshes.at(draw.mesh));
                if(!geometry)return fail("An imported mesh is unavailable.");
                auto desired=next.contains(key)?next.at(key):ImportedMaterial(record,geometry->source->Submeshes()[draw.primitive].materialSlot);
                if(desired.id==draw.defaultMaterialId && desired.uri==draw.defaultMaterialUri)continue;
                const bool inherited=std::ranges::none_of(e.model->overrides,[&](const auto& o){return key==ModelSlotKey{o.node,o.mesh,o.primitive};});
                auto entity=Scene().GetEntityByUUID(draw.entity);
                auto identity=Scene().RenderData().Identify(static_cast<entt::entity>(entity));
                if(!identity)return fail("An instance draw has retired.");
                auto renderer=Scene().RenderData().Get<Component::MeshRendererComponent>(*identity);
                if(!renderer)return fail("An instance renderer has retired.");
                Change change{&draw,desired,entity,*renderer,*renderer,inherited};
                if(inherited){
                    auto material=ResolveMaterial(project_,desired.id,desired.uri,*resources_,providers_->materials);
                    if(!material)return std::unexpected(material.error());
                    change.after.material=*material;
                }
                changes.push_back(std::move(change));
            }
        }
        ModelDefaults committed=next;
        size_t applied=0;
        auto restore=[&](){while(applied){const auto& c=changes[--applied];if(c.inherited)(void)resources_->AssignRenderable(c.entity,c.before);}};
        for(const auto& c:changes){
            if(c.inherited)if(auto r=resources_->AssignRenderable(c.entity,c.after);!r){restore();return fail(DescribeSceneResourceError(r.error()));}
            ++applied;
        }
        auto disk=ReadModelSettings(project_,asset.uri);
        if(!disk || disk->asset!=asset || disk->geometryKey!=record.geometryKey){restore();return fail("The model identity or source inventory changed. Reopen the project.");}
        if(disk->defaults!=next){
            auto saved=WriteModelSettings(project_,asset,expected,next);
            if(!saved){restore();return std::unexpected(saved.error());}
        }
        record.defaults.swap(committed);
        for(auto& c:changes){c.binding->defaultMaterialId=c.next.id;c.binding->defaultMaterialUri.swap(c.next.uri);}
        providers_->checkedReflectionRevision=0;
        return {};
    }

    Result<void> SceneDocument::SetModelOverride(std::uint64_t root,std::uint32_t node,std::uint32_t mesh,
                                                std::uint32_t primitive,std::optional<SceneAssetRef> material)
    {
        if(auto r=EnsureEditable(root);!r)return r;
        auto e=*Find(root);const auto* binding=ModelBinding(root);
        const auto same=[&](const auto& v){return v.node==node&&v.mesh==mesh&&v.primitive==primitive;};
        if(!binding||std::none_of(binding->draws.begin(),binding->draws.end(),same))
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The selected model slot has retired."});
        auto& o=e.model->overrides;auto it=std::find_if(o.begin(),o.end(),same);
        if(it!=o.end()){if(material&&it->material==*material)return {};if(material)it->material=*material;else o.erase(it);}
        else if(material)o.push_back({node,mesh,primitive,*material});else return {};
        return ApplyEdit(root,std::move(e),Edit::Model);
    }
    Result<void> SceneDocument::SetModelNodeTransform(std::uint64_t root,std::uint32_t node,const EditorTransformValue& pose)
    {
        if(auto r=EnsureEditable(root);!r)return r;
        auto e=*Find(root);const auto* binding=ModelBinding(root);
        if(!binding||node>=binding->nodes.size())return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Model node has retired."});
        auto& v=e.model->nodeEdits;auto it=std::find_if(v.begin(),v.end(),[&](const auto& x){return x.node==node;});
        const auto old=it==v.end()?binding->defaults[node].scale:it->transform.scale;
        const auto parity=[](Vec3f scale){return std::signbit(scale.x)^std::signbit(scale.y)^std::signbit(scale.z);};
        if(parity(old)!=parity(pose.scale))return std::unexpected(Error{ErrorCode::Conflict,project_.file,
            "Reversing a model node's handedness requires a mesh winding change."});
        const bool reset=pose==binding->defaults[node];
        if(it==v.end()){if(reset)return {};v.push_back({node,pose});}
        else if(reset)v.erase(it);else{if(it->transform==pose)return {};it->transform=pose;}
        return ApplyEdit(root,std::move(e),Edit::Model);
    }
    Result<void> SceneDocument::PublishModelEdit(const EntityRecord& previous,const EntityRecord& next)
    {
        const auto& b=*ModelBinding(next.id);
        for(std::size_t i=0;i<b.nodes.size();++i){
            auto pose=[&](const EntityRecord& e){for(const auto& p:e.model->nodeEdits)if(p.node==i)return p.transform;return b.defaults[i];};
            const auto value=pose(next);if(value==pose(previous))continue;
            auto entity=Scene().GetEntityByUUID(b.nodes[i]);auto id=Scene().RenderData().Identify(static_cast<entt::entity>(entity));
            if(!id)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Model transform is stale."});
            return ApplyRuntimeTransform(*id,value);
        }
        struct Assignment { _Entity entity; Component::MeshRendererComponent before,after; };
        std::vector<Assignment> changes;
        for(const auto& d:b.draws){
            auto value=[&](const EntityRecord& e){
                for(const auto& o:e.model->overrides)if(o.node==d.node&&o.mesh==d.mesh&&o.primitive==d.primitive)return o.material;
                return SceneAssetRef{d.defaultMaterialId,d.defaultMaterialUri};
            };
            const auto material=value(next);if(material==value(previous))continue;
            auto m=ResolveMaterial(project_,material.id,material.uri,*resources_,providers_->materials);
            if(!m)return std::unexpected(m.error());
            auto e=Scene().GetEntityByUUID(d.entity);auto id=Scene().RenderData().Identify(static_cast<entt::entity>(e));
            if(!id)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Model draw binding is stale."});
            auto draw=Scene().RenderData().Get<Component::MeshRendererComponent>(*id);
            if(!draw)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Model mesh renderer has retired."});
            changes.push_back({e,*draw,*draw});changes.back().after.material=*m;
        }
        for(size_t i=0;i<changes.size();++i){
            auto& change=changes[i];auto r=resources_->AssignRenderable(change.entity,change.after);
            if(!r){
                while(i){auto& old=changes[--i];(void)resources_->AssignRenderable(old.entity,old.before);}
                return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,r.error().operation});
            }
        }
        return {};
    }
    Result<void> SceneDocument::ApplyMaterial(std::string_view uri,const MaterialRecord& record)
    {
        if(auto r=EnsurePaused();!r)return r;
        auto before=ReadMaterial(project_,uri);if(!before)return std::unexpected(before.error());
        if(*before==record)return {};
        const auto current=providers_->materials.materials.find(std::string(uri));
        if(current!=providers_->materials.materials.end()&&current->second.record!=*before)
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The material changed outside this document."});
        History::Item item;item.before.revision=revision_;item.after.revision=nextRevision_;
        item.before.asset=History::AssetEdit{std::string(uri),std::move(*before)};
        item.after.asset=History::AssetEdit{std::string(uri),record};
        if(auto r=::GEngine::Project::ApplyMaterial(project_,uri,record,*resources_,providers_->materials);!r)return r;
        providers_->lightmapInputsDirty=true;
        revision_=nextRevision_++;history_->Remember(std::move(item));return {};
    }
    Result<void> SceneDocument::ApplyTexture(std::string_view uri,const TextureRecord& record)
    {
        if(auto r=EnsurePaused();!r)return r;
        auto before=ReadTexture(project_,uri);if(!before)return std::unexpected(before.error());
        if(*before==record)return {};
        const auto current=providers_->materials.textures.find(std::string(uri));
        if(current!=providers_->materials.textures.end()&&current->second.record!=*before)
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The texture changed outside this document."});
        History::Item item;item.before.revision=revision_;item.after.revision=nextRevision_;
        item.before.asset=History::AssetEdit{std::string(uri),std::move(*before)};
        item.after.asset=History::AssetEdit{std::string(uri),record};
        if(auto r=::GEngine::Project::ApplyTexture(project_,uri,record,*resources_,providers_->materials);!r)return r;
        providers_->lightmapInputsDirty=true;
        revision_=nextRevision_++;history_->Remember(std::move(item));return {};
    }
    SceneDocument::BakeInputs SceneDocument::AssetBakeInputs() const
    {
        BakeInputs inputs;
        if (const auto& map = providers_->lightmap)
            for (const auto& input : map->inputs) inputs.emplace_back(input.path, input.digest);
        return inputs;
    }

    void SceneDocument::RecheckLightingFiles()
    {
        ++providers_->inputEpoch;
        if(providers_->lightmap && providers_->lightmap->analyticIndirect){
            providers_->lightmapInputsDirty=true;
            providers_->checkedLightmapRevision=0;
        }
        // The watcher reports both sides of an atomic rename. Compare the
        // active pins, never load an unrequested replacement from disk.
        if(const auto& surface=providers_->highFidelity){
            const auto base=ResolveProjectUri(project_.Root(),contents_.view.directionalLightmap->uri);
            providers_->highFidelityCurrent=base && AssetSourceDigest(*base)==surface->baseDigest &&
                AssetSourceDigest(surface->companion.path)==surface->companion.digest;
            providers_->checkedLightmapRevision=0;
        }
    }

    void SceneDocument::SetAssetInputsCurrent(bool current)
    {
        ++providers_->inputEpoch;
        providers_->assetReloadPending=!current;
        providers_->checkedReflectionRevision = 0;
        providers_->checkedLightmapRevision = 0;
        providers_->lightmapInputsDirty = false;
        providers_->lightmapInputsCurrent = current;
    }

    // Change only the mesh of each existing draw. Entity identities, default
    // and overridden materials, authored poses and the undo stack stay put.
    Result<void> SceneDocument::ReloadModel(ModelRecord& model, ModelReimport& job)
    {
        if (auto safe = EnsurePaused(); !safe) return safe;
        auto fail = [&](std::string message) { return std::unexpected(Error{ErrorCode::Conflict,project_.file,std::move(message)}); };
        auto found = providers_->models.models.find(model.uri);
        if (found == providers_->models.models.end()) {
            if (job.save) return job.save(job.emitted);
            return {};
        }
        auto& active = found->second;
        auto& old = active.record;
        if (old.id != model.id) return fail("Model identity changed.");
        if (!job.save && old.geometryKey == model.geometryKey) {
            if (old.defaults == model.defaults) return {};
            for (const auto& [key,ref] : model.defaults) {
                if (auto it=old.defaults.find(key); it!=old.defaults.end() && it->second==ref) continue;
                if (ref.id && !providers_->materials.materials.contains(ref.uri))
                    return fail("The new default needs a material outside the active scene. Reopen the scene.");
            }
            for (const auto& [key,ref] : old.defaults)
                if (!model.defaults.contains(key)) return fail("Reopen the scene to restore imported material defaults.");
            return SaveModelDefaults({model.id,model.uri}, old.defaults, model.defaults);
        }
        if (old.defaults != model.defaults || old.materialIds != model.materialIds ||
            old.imageIds != model.imageIds || old.textureAssets != model.textureAssets ||
            old.model.nodes.size() != model.model.nodes.size() || active.meshes.size() != job.replacements.size())
            return fail("The model hierarchy or material inventory changed. Import as a new asset.");
        for (size_t i=0; i<model.model.nodes.size(); ++i) {
            const auto& a = old.model.nodes[i];
            const auto& b = model.model.nodes[i];
            if (a.name != b.name || a.meshes != b.meshes || a.parent != b.parent || a.localMatrix != b.localMatrix)
                return fail("Model node identity or pose changed. Import as a new asset.");
        }
        for (const auto& [uri, sibling] : providers_->models.models)
            if (uri != model.uri && sibling.meshes == active.meshes)
                return fail("Another model shares this geometry. Reopen the shared package together.");
        if (std::ranges::any_of(active.mirrored, [](auto h) { return bool(h); }))
            return fail("Mirrored geometry is in use. Reopen the scene to replace both windings.");
        std::vector<size_t> owners(active.meshes.size());
        struct Draw { _Entity entity; Component::MeshRendererComponent before, after; };
        std::vector<Draw> draws;
        for (const auto& e : contents_.entities) if (e.model && e.model->asset.uri == model.uri) {
            if (e.body && e.body->fit) return fail("The model has a fitted collider. Refit it before changing geometry.");
            auto binding = ModelBinding(e.id);
            if (!binding) return fail("Model instance has retired.");
            for (const auto& draw : binding->draws) {
                auto entity = Scene().GetEntityByUUID(draw.entity);
                auto id = Resolve(draw.entity);
                if (!id || draw.mesh >= active.meshes.size()) return fail("Model draw has retired.");
                auto renderer = Scene().RenderData().Get<Component::MeshRendererComponent>(*id);
                if (!renderer || renderer->mesh != active.meshes[draw.mesh])
                    return fail("Model geometry was independently reassigned.");
                draws.push_back({entity,*renderer,*renderer});
                draws.back().after.mesh = job.replacements[draw.mesh];
                ++owners[draw.mesh];
            }
        }
        for (size_t i=0; i<active.meshes.size(); ++i) {
            auto actual = resources_->GeometryOwners(active.meshes[i]);
            auto before = resources_->GeometrySource(active.meshes[i]);
            auto after = resources_->GeometrySource(job.replacements[i]);
            if (!actual || actual->entityOwners != owners[i] || !before || !after ||
                old.model.meshes[i].name != model.model.meshes[i].name ||
                !std::ranges::equal(before->source->Submeshes(), after->source->Submeshes(),
                    [](const auto& a, const auto& b) { return a.materialSlot == b.materialSlot; }))
                return fail("Mesh ownership or primitive slots changed. Import as a new asset.");
        }
        for (auto& image : model.model.images) std::vector<std::byte>().swap(image.rgba);
        for (auto& source : model.model.sources) std::vector<std::byte>().swap(source.bytes);
        size_t applied = 0;
        struct Restore {
            SceneRenderResources& resources;
            std::vector<Draw>& draws;
            size_t& count;
            ~Restore() {
                while (count) {
                    auto& draw = draws[--count];
                    Asset::AssetDetail::RequireInvariant(bool(resources.AssignRenderable(draw.entity, draw.before)));
                }
            }
        } undo{*resources_,draws,applied};
        for (auto& draw : draws) {
            auto result = resources_->AssignRenderable(draw.entity,draw.after);
            if (!result) return fail(DescribeSceneResourceError(result.error()));
            ++applied;
        }
        if (job.save) if (auto saved = job.save(job.emitted); !saved) return saved;
        static_assert(std::is_nothrow_move_assignable_v<ModelRecord>);
        old = std::move(model);
        active.meshes.swap(job.replacements);
        applied = 0;
        providers_->reflectionShapes.clear();
        providers_->checkedReflectionRevision = providers_->checkedLightmapRevision = 0;
        return {};
    }

    Result<void> SceneDocument::ReloadTexture(std::string_view uri)
    {
        if(auto r=EnsurePaused();!r)return r;
        auto result=::GEngine::Project::ReloadTexture(project_,uri,*resources_,providers_->materials);
        if(result)providers_->lightmapInputsDirty=true;
        return result;
    }
    Result<void> SceneDocument::ReplaceTextureSource(std::string_view uri,const std::filesystem::path& source)
    {
        if(auto r=EnsurePaused();!r)return r;
        auto previous=ReadTexture(project_,uri);if(!previous)return std::unexpected(previous.error());
        const auto current=providers_->materials.textures.find(std::string(uri));
        if(current!=providers_->materials.textures.end()&&current->second.record!=*previous)
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The texture changed outside this document."});
        History::Item item;item.before.revision=revision_;item.after.revision=nextRevision_;
        item.before.asset=History::AssetEdit{std::string(uri),std::move(*previous)};
        item.after.asset=History::AssetEdit{std::string(uri),TextureRecord{}};
        auto& published=std::get<TextureRecord>(item.after.asset->record);
        if(auto r=::GEngine::Project::ReplaceTextureSource(project_,uri,source,*resources_,providers_->materials,&published);!r)return r;
        providers_->lightmapInputsDirty=true;
        revision_=nextRevision_++;history_->Remember(std::move(item));return {};
    }

    Result<void> SceneDocument::PublishStructure(const SceneContents& data,std::uint64_t changed)
    {
        if(auto safe=EnsurePaused();!safe)return safe;
        if(auto valid=CheckContents(project_,data);!valid)return valid;
        const auto old=Find(changed);auto next=ById(data.entities,changed);
        if(!old && next!=data.entities.end() && !next->body && data.entities.size()==contents_.entities.size()+1){
            auto retire=[&](){auto e=Scene().GetEntityByUUID(changed);if(e)(void)Scene().DestroyEntity(e);runtime_->models.erase(changed);};
            try {
                auto created=InstantiateEntity(*runtime_,*next);
                if(!created){retire();return created;}
                if(next->parent&&!Scene().SetParent(Scene().GetEntityByUUID(changed),Scene().GetEntityByUUID(next->parent))){
                    retire();return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Parent was rejected."});
                }
                if(next->model)if(auto r=BindModel(*runtime_,*next);!r){retire();return r;}
            } catch(...) {retire();throw;}
            return {};
        }
        if(old && !old->body && next==data.entities.end() && data.entities.size()+1==contents_.entities.size()){
            if(!Scene().DestroyEntity(Scene().GetEntityByUUID(changed)))
                return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The selected entity could not be removed."});
            runtime_->models.erase(changed);return {};
        }
        // Clipboard commands add or retire a whole visual forest. Keep the running world's body handles and poses.
        if(!changed && data.entities.size()!=contents_.entities.size() && data.assemblies.size()==contents_.assemblies.size()){
            const bool adding=data.entities.size()>contents_.entities.size();
            const auto& larger=adding?data.entities:contents_.entities;
            const auto& smaller=adding?contents_.entities:data.entities;
            std::unordered_set<std::uint64_t> kept;for(const auto& e:smaller)kept.insert(e.id);
            std::vector<const EntityRecord*> delta;
            for(const auto& e:larger)if(!kept.contains(e.id))delta.push_back(&e);
            const bool pure=delta.size()==larger.size()-smaller.size() && std::ranges::none_of(delta,[](auto* e){return e->body && e->body->Bound();});
            if(pure){
                auto retire=[&](std::uint64_t id){runtime_->models.erase(id);return Scene().DestroyEntity(Scene().GetEntityByUUID(id));};
                if(adding){
                    std::vector<std::uint64_t> created;created.reserve(delta.size());
                    auto rollback=[&](){for(auto id:created)(void)retire(id);};
                    try{
                        for(auto* e:delta){
                            created.push_back(e->id);
                            if(auto r=InstantiateEntity(*runtime_,*e);!r){rollback();return r;}
                        }
                        for(auto* e:delta){
                            if(e->parent && !Scene().SetParent(Scene().GetEntityByUUID(e->id),Scene().GetEntityByUUID(e->parent))){
                                rollback();return std::unexpected(Error{ErrorCode::Conflict,{},"Could not attach the copied subtree."});
                            }
                            if(e->model)if(auto r=BindModel(*runtime_,*e);!r){rollback();return r;}
                        }
                    }catch(...){rollback();throw;}
                }else{
                    for(auto* e:delta)if(!Resolve(e->id))
                        return std::unexpected(Error{ErrorCode::Conflict,{},"A subtree member has retired."});
                    for(auto* e:delta)if(auto retired=retire(e->id);!retired)
                        return std::unexpected(Error{ErrorCode::Conflict,{},std::string(retired.error().message)});
                }
                return {};
            }
        }
        auto working=FirstWorkingPose();
        if(!working)return std::unexpected(working.error());
        if(*working){
            poseConflict_=true;
            return std::unexpected(Error{ErrorCode::Conflict,{},"Physics bindings require a decision about retained simulation poses."});
        }
        return BuildScene(data);
    }
    Result<void> SceneDocument::CommitContents(SceneContents next,std::uint64_t changed)
    {
        if(auto safe=EnsurePaused();!safe)return safe;
        History::Item item;item.before.revision=revision_;item.after.revision=nextRevision_;
        auto collect=[&](const auto& source,const auto& other,auto& out){
            for(std::size_t i=0;i<source.size();++i)
                if(source[i].id==changed||ById(other,source[i].id)==other.end())out.push_back({i,source[i]});
        };
        collect(contents_.entities,next.entities,item.before.entities);collect(next.entities,contents_.entities,item.after.entities);
        collect(contents_.assemblies,next.assemblies,item.before.assemblies);collect(next.assemblies,contents_.assemblies,item.after.assemblies);
        auto r=PublishStructure(next,changed);if(!r)return r;
        contents_=std::move(next);revision_=nextRevision_++;history_->Remember(std::move(item));return {};
    }
    Result<std::uint64_t> SceneDocument::Create(EntityRecord e)
    {
        if(auto r=EnsurePaused();!r)return std::unexpected(r.error());
        if(!e.id)e.id=NewId();
        if(e.mesh&&e.mesh->unique&&!e.mesh->variation)e.mesh->variation=NewId();
        NameNewEntities({&e,1});
        auto id=e.id;auto next=contents_;next.entities.push_back(std::move(e));
        if(auto r=CommitContents(std::move(next),id);!r)return std::unexpected(r.error());return id;
    }
    Result<std::uint64_t> SceneDocument::DuplicateVisual(const EntityRecord& original)
    {
        EntityRecord record=original;NameNewEntities({&record,1});
        const auto source=Scene().GetEntityByUUID(record.id);
        contents_.entities.reserve(contents_.entities.size()+1);
        History::Item change;change.before.revision=revision_;change.after.revision=nextRevision_;
        change.after.entities.push_back({contents_.entities.size(),record});
        auto created=Scene().DuplicateEntity(source);
        if(!created)return std::unexpected(Error{ErrorCode::Conflict,project_.file,std::string(created.error().message)});
        record.id=created->GetUUID();change.after.entities.front().record.id=record.id;
        auto retire=[&]{runtime_->models.erase(record.id);(void)Scene().DestroyEntity(*created);};
        try{
            if(!Scene().RenameEntity(*created,record.name)){retire();return std::unexpected(Error{ErrorCode::InvalidName,project_.file,"Duplicate name was rejected."});}
            if(record.model)if(auto bound=BindModel(*runtime_,record);!bound){retire();return std::unexpected(bound.error());}
            const auto id=record.id;
            contents_.entities.push_back(std::move(record));revision_=nextRevision_++;
            history_->Remember(std::move(change));return id;
        }catch(...){retire();throw;}
    }
    Result<void> SceneDocument::Delete(std::uint64_t id)
    {
        if(auto r=EnsurePaused();!r)return r;
        std::unordered_set<std::uint64_t> removed;auto a=ById(contents_.assemblies,id);
        if(a!=contents_.assemblies.end())removed.insert(a->members.begin(),a->members.end());
        else if(Find(id))removed.insert(id);
        else return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The selected object is unavailable."});
        for(bool added=true;added;){
            added=false;for(const auto& e:contents_.entities)if(removed.contains(e.parent))added|=removed.insert(e.id).second;
        }
        for(const auto& assembly:contents_.assemblies)
            if(assembly.id!=id&&std::any_of(assembly.members.begin(),assembly.members.end(),[&](auto m){return removed.contains(m);}))
                return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Remove the connected assembly as a unit."});
        auto next=contents_;std::erase_if(next.entities,[&](const auto& e){return removed.contains(e.id);});
        std::erase_if(next.assemblies,[&](const auto& v){return v.id==id;});return CommitContents(std::move(next),id);
    }
    Result<void> SceneDocument::SetAssembly(const SceneAssembly& value)
    {
        if(auto r=EnsurePaused();!r)return r;
        auto data=contents_;auto a=ById(data.assemblies,value.id);
        if(a==data.assemblies.end())return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The assembly has retired."});
        *a=value;return CommitContents(std::move(data),value.id);
    }
    Result<void> SceneDocument::PublishPlacement(std::uint64_t id,std::uint64_t parent,std::size_t index,const EditorTransformValue& local)
    {
        auto& objects=contents_.entities;
        const auto old=ById(objects,id);
        if(old==objects.end()||index>=objects.size()||(parent&&!Find(parent)))
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The hierarchy destination has retired."});
        if(ReflectedParent(*this,old->parent)!=ReflectedParent(*this,parent)&&ContainsModel(*this,id))
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"This parent changes model winding. Choose a parent with matching handedness."});
        auto entity=Scene().GetEntityByUUID(id);
        auto destination=parent?Scene().GetEntityByUUID(parent):_Entity{};
        if(auto result=Scene().SetParent(entity,destination);!result)
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The scene rejected a stale or cyclic hierarchy link."});
        if(old->transform!=local){
            if(auto r=ApplyRuntimeTransform(*Resolve(id),local);!r){
                (void)Scene().SetParent(entity,old->parent?Scene().GetEntityByUUID(old->parent):_Entity{});
                return r;
            }
            old->transform=local;
        }
        old->parent=parent;
        auto target=objects.begin()+index;
        if(target<old)std::rotate(target,old,old+1);
        else if(target>old)std::rotate(old,old+1,target+1);
        if(destination){
            // SetParent has already validated and installed this relationship.
            // Borrowing only its sibling list preserves renderer ownership accounting.
            auto& links=destination.GetComponent<Component::RelationshipComponent>().Children;
            auto current=std::find(links.begin(),links.end(),id);
            auto sibling=std::find_if(target+1,objects.end(),[&](const auto& e){return e.parent==parent;});
            const auto next=sibling==objects.end()?links.end():std::find(links.begin(),links.end(),sibling->id);
            if(next<current)std::rotate(next,current,current+1);
            else if(next>current)std::rotate(current,current+1,next);
        }
        return {};
    }
    Result<void> SceneDocument::Reparent(std::uint64_t id,std::uint64_t parent,std::size_t siblingIndex)
    {
        if(auto ok=EnsureEditable(id);!ok)return ok;
        const auto& objects=contents_.entities;
        auto current=ById(objects,id);
        const auto prior=static_cast<std::size_t>(current-objects.begin());
        std::size_t target=prior,count=0,position=0,oldSiblingIndex=0;
        for(const auto& e:objects){
            if(e.id==id){oldSiblingIndex=count;continue;}
            if(e.parent==parent){
                if(count==siblingIndex)target=position;
                else if(count<siblingIndex)target=position+1;
                ++count;
            }
            ++position;
        }
        if(siblingIndex>count)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Sibling index exceeds the destination group."});
        if(parent==current->parent&&siblingIndex==oldSiblingIndex)return {};
        auto local=current->transform;
        if(parent!=current->parent){
            auto fail=[&](const char* message){return std::unexpected(Error{ErrorCode::Conflict,project_.file,message});};
            for(auto ancestor=parent;ancestor;){
                auto* e=Find(ancestor);
                if(!e||e->id==id)return fail("Choose an existing parent outside this subtree.");
                ancestor=e->parent;
            }
            if(current->body && current->body->Bound())return fail("Remove the operational Physics binding before changing its parent.");
            auto matrix=[](const EditorTransformValue& t){
                return glm::translate(Mat4(1),t.translation)*glm::mat4_cast(t.rotation)*glm::scale(Mat4(1),t.scale);
            };
            auto world=[&](std::uint64_t child){
                Mat4 result{1};for(auto* e=Find(child);e;e=Find(e->parent)){
                    auto t=e->transform;
                    if(e->body && e->body->Bound()){
                        if(auto pose=Scene().ReadBodyTransform(Scene().GetEntityByUUID(e->id))){
                            t.translation=pose->current.translation;t.rotation=pose->current.rotation;
                        }
                        return matrix(t)*result;
                    }
                    result=matrix(t)*result;
                }
                return result;
            };
            const auto destination=world(parent);
            if(std::abs(glm::determinant(destination))<1.e-8f)return fail("The destination transform is singular.");
            const auto m=glm::inverse(destination)*world(id);
            local.translation=Vec3f(m[3]);local.scale={glm::length(Vec3f(m[0])),glm::length(Vec3f(m[1])),glm::length(Vec3f(m[2]))};
            if(glm::any(glm::lessThan(local.scale,Vec3f(1.e-6f))))return fail("Cannot preserve a singular world transform.");
            if(glm::determinant(Mat3(m))<0)local.scale.x=-local.scale.x;
            Mat3 basis{m};for(int i=0;i<3;++i)basis[i]/=local.scale[i];
            local.rotation=glm::normalize(glm::quat_cast(basis));
            const auto test=matrix(local);
            for(int c=0;c<4;++c)for(int r=0;r<4;++r)
                if(!std::isfinite(test[c][r])||std::abs(test[c][r]-m[c][r])>1.e-5f*std::max(1.f,std::abs(m[c][r])))
                    return fail("This parent would introduce shear. Choose a parent with compatible scale.");
        }
        History::Item change;
        change.before.revision=revision_;change.after.revision=nextRevision_;
        change.before.placement=History::Placement{id,current->parent,prior,current->transform};
        change.after.placement=History::Placement{id,parent,target,local};
        if(auto placed=PublishPlacement(id,parent,target,local);!placed)return placed;
        revision_=nextRevision_++;history_->Remember(std::move(change));return {};
    }
    Result<void> SceneDocument::PublishWorld(Vec3f gravity,PhysicsWorldSleepSettings sleep)
    {
        auto* world=Scene().GetPhysicsSystem()->GetPhysicsWorld();
        if(!world||!Math::IsFinite(gravity))return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Gravity must be finite and the world must be live."});
        if(auto r=world->UpdateWorldSleepSettings(sleep);!r)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,std::string(r.error().operation)});
        world->SetGravity(gravity);return {};
    }
    Result<void> SceneDocument::SetSolverDefaults(const ProjectSolverDefaults& value)
    {
        if(auto ok=EnsurePaused();!ok)return ok;
        auto* w=Scene().GetPhysicsSystem()->GetPhysicsWorld();
        auto settings=w->ReadJoltSettings();if(!settings)return std::unexpected(Error{ErrorCode::Conflict,{},"Solver iteration defaults require Jolt."});
        auto old=ProjectSolverDefaults::Read(*settings);
        if(value==old)return {};
        value.ApplyTo(*settings);
        if(auto r=w->UpdateJoltSettings(*settings);!r)return std::unexpected(Error{ErrorCode::InvalidDocument,{},std::string(r.error().operation)});
        History::Item item;item.before.revision=revision_;item.after.revision=nextRevision_;
        item.before.solver=old;item.before.explicitSolver=contents_.solver.has_value();item.after.solver=value;item.after.explicitSolver=true;
        contents_.solver=value;revision_=nextRevision_++;history_->Remember(std::move(item));return {};
    }
    Result<void> SceneDocument::SetWorld(Vec3f gravity,PhysicsWorldSleepSettings sleep)
    {
        if(auto safe=EnsurePaused();!safe)return safe;
        if(contents_.gravity==gravity && contents_.sleep==sleep)return {};
        History::Item item;item.before.revision=revision_;item.after.revision=nextRevision_;
        item.before.world=std::pair{contents_.gravity,contents_.sleep};item.after.world=std::pair{gravity,sleep};
        if(auto r=PublishWorld(gravity,sleep);!r)return r;
        contents_.gravity=gravity;contents_.sleep=sleep;revision_=nextRevision_++;history_->Remember(std::move(item));return {};
    }
    std::optional<SceneDocument::ParkedLighting> SceneDocument::ParkOpeningLighting(size_t backingLimit)
    try {
        auto& p=*providers_;
        auto& job=p.outgoingLighting;
        auto& surface=p.highFidelity;
        const auto& view=contents_.view;
        auto keep=[&]{job.reset();return ParkedLighting{};};
        if(!surface || surface.use_count()!=1 || surface->grid.use_count()!=1 ||
           p.lightingChange || !p.lightmap || surface->base!=p.lightmap ||
           !view.directionalLightmap || view.lightingQuality==LightingQuality::Standard)return keep();
        if(!job){
            std::error_code ec;
            const auto length=std::filesystem::file_size(surface->companion.path,ec);
            if(ec || !length || length>backingLimit/2)return keep();
            job=std::make_unique<Providers::LightingChange>();
            job->quality=view.lightingQuality;
            job->revision=revision_;
            job->map=p.lightmap;
            job->backup=std::make_unique<Providers::OpeningBackup>();
            auto& backup=*job->backup;
            backup.project=project_;
            backup.limit=StaticLighting::Device().Ceiling();
            if(length*2+2*(backup.limit+(16u<<20))<=backingLimit){
                if(auto path=ResolveProjectUri(project_.Root(),view.directionalLightmap->uri))
                    backup.basePath=std::move(*path);
                if(view.reflectionVisibility && p.reflectionVisibility.use_count()==1){
                    if(auto path=ResolveProjectUri(project_.Root(),view.reflectionVisibility->uri)){
                        backup.visibilityPath=std::move(*path);
                        backup.visibilityPin=view.reflectionVisibility->sha256;
                        if(!view.reflectionVisibility->radianceSha256.empty()){
                            if(auto file=ResolveProjectUri(project_.Root(),view.reflectionVisibility->RadianceUri())){
                                backup.radiance.emplace();
                                backup.radiance->path=std::move(*file);
                                backup.radiance->sha256=view.reflectionVisibility->radianceSha256;
                            }else backup.visibilityPath.clear();
                        }
                    }
                }
            }
            // No previous generation is offered for sharing. The CPU result
            // must be self-contained even when the original grid was shared.
            job->Start(surface->companion.path,view.lightingSha256,view.directionalLightmap->sha256,project_.editor.preferCompact);
        }
        if(!job->done.load(std::memory_order_acquire))return std::nullopt;
        const auto& data=job->prepared;
        size_t gpu=surface->DeviceBytes();
        if(job->error || !data || data->reuse || job->revision!=revision_ || job->map!=p.lightmap ||
           job->quality!=view.lightingQuality || data->panelsOnly!=surface->panelsOnly ||
           data->companion.digest!=surface->companion.digest || data->baseDigest!=surface->baseDigest ||
           !gpu || data->DeviceBytes()!=gpu)return keep();
        data->proxies=surface->proxies;
        size_t backing=data->fileBytes+data->sides.capacity()*sizeof(HighFidelityLighting::Side)+
            data->overlays.capacity()*sizeof(DirectionalLightmap::Draw)+data->proxies.capacity()*sizeof(EntityRenderId)+
            data->proxyOwners.capacity()*sizeof(std::uint64_t);
        auto& backup=*job->backup;
        // The active map, its surface supplement and this acknowledged
        // worker must be the only readers. Never release a shared base.
        if(p.lightmap.use_count()!=3)backup.base.reset();
        if(p.reflectionVisibility.use_count()!=1)backup.visibility.reset();
        if(backup.base)backing+=DirectionalLightmap::RecoverableBytes(*backup.base);
        if(backup.visibility){
            backing+=backup.visibility->capacity();
            if(backup.radiance)backing+=backup.radiance->bytes->capacity();
        }else backup.radiance.reset();
        if(backing>backingLimit)return keep();
        // Last owner, after the scene transfer fence. Destruction drains
        // and retires both the GL ledger and static lighting reservations.
        surface.reset();
        if(backup.base){
            gpu+=p.lightmap->charge.Bytes();
            job->map.reset();p.lightmap.reset();
        }
        if(backup.visibility){
            gpu+=p.reflectionVisibility->charge.Bytes();
            p.reflectionVisibility.reset();
        }
        return ParkedLighting{gpu,backing};
    } catch(const std::exception&) {
        providers_->outgoingLighting.reset();
        return ParkedLighting{}; // Voluntary retirement, original still live.
    }

    Result<bool> SceneDocument::RestoreOpeningLighting()
    try {
        auto& p=*providers_;
        auto& job=p.outgoingLighting;
        if(!job)return true;
        if(!job->done.load(std::memory_order_acquire)){
            job->worker.request_stop();
            return false;
        }
        if(!p.highFidelity){
            const auto& view=contents_.view;
            if(job->revision!=revision_ || p.lightmap!=job->map || job->quality!=view.lightingQuality ||
               !job->prepared || !view.directionalLightmap)
                return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The suspended lighting owner changed."});
            auto& backup=*job->backup;
            // A suspended document is not drawn. Keep successfully restored
            // stores charged across a pressure retry and resume at the first
            // missing store. No reads from a mutable file during recovery.
            if(backup.visibility && !p.reflectionVisibility){
                auto loaded=ReflectionVisibility::Load(backup.visibilityPath,backup.visibilityPin,backup.visibility,
                    backup.radiance ? &*backup.radiance : nullptr);
                if(!loaded)return std::unexpected(loaded.error());
                p.reflectionVisibility=std::move(*loaded);
                return false;
            }
            if(backup.base && !p.lightmap){
                const size_t reserved=p.reflectionVisibility?p.reflectionVisibility->charge.Bytes():0;
                const auto budget=StaticLighting::Device().Ceiling();
                auto loaded=DirectionalLightmap::Load(project_,backup.basePath,view.directionalLightmap->sha256,
                    budget-std::min(budget,reserved),backup.base);
                if(!loaded)return std::unexpected(loaded.error());
                job->map=p.lightmap=std::move(*loaded);
                return false;
            }
            // Same allocation, limits, paged upload and full readback as
            // first admission. Failure leaves the pinned CPU data retryable.
            if(!job->restoring){
                auto upload=HighFidelityLighting::Upload::Begin(job->prepared->companion.path,view.lightingSha256,
                    view.directionalLightmap->sha256,job->map,job->quality==LightingQuality::Balanced,{},job->prepared,
                    project_.editor.preferCompact);
                if(!upload)return std::unexpected(upload.error());
                job->restoring=std::move(*upload);
            }
            auto result=job->restoring->Advance(true);
            if(!result){job->restoring.reset();return std::unexpected(result.error());}
            if(!*result)return false;
            p.highFidelity=std::move(job->restoring->candidate);
        }
        job.reset();
        return true;
    } catch(const std::exception& e) {
        return std::unexpected(Error{ErrorCode::Limit,project_.file,e.what()});
    }

    bool SceneDocument::MixedLightingPending() const { return providers_->mixedPending; }

    // Only the published document advances this work. Neither the trial frame
    // nor an opening preview can borrow space against an unsignalled fence.
    Result<bool> SceneDocument::AdvanceMixedLighting()
    try {
        auto& p=*providers_;
        if(!p.mixedPending)return true;
        auto& pending=p.mixed;
        const auto& view=contents_.view;
        auto finish=[&](Result<bool> result){
            if(!result || *result){pending.reset();p.mixedPending=false;}
            return result;
        };
        auto fail=[&](const char* message){
            return finish(std::unexpected(Error{ErrorCode::Conflict,project_.file,message}));
        };
        if(!view.MixedSurface() || view.lightingQuality!=LightingQuality::HighFidelity || p.assetReloadPending)
            return fail("Mixed lighting inputs changed. Using live lighting.");
        const auto& ref=*view.directionalLightmap;
        if(!pending){
            auto base=ResolveProjectUri(project_.Root(),ref.uri);
            auto file=ResolveProjectUri(project_.Root(),view.LightingUri());
            if(!base || !file)return fail("Missing mixed lighting pair.");
            std::error_code ec;
            const auto bytes=std::filesystem::file_size(*file,ec);
            if(ec || bytes<88 || bytes>UINT32_MAX)return fail("Missing or invalid mixed surface companion.");
            auto directory=DirectionalLightmap::Prepare(project_,*base,ref.sha256,StaticLighting::Device().Ceiling());
            if(!directory)return finish(std::unexpected(directory.error()));
            const auto table=DirectionalLightmap::MixedBytes(**directory);
            if(!table)return fail("Missing, stale or incompatible mixed directory.");
            const auto peak=std::max(2ull*table,table+bytes-88+StaticLighting::SurfaceTransfer(bytes));
            const auto room=GpuMemoryCharge::Forecast(peak);
            if(auto& log=Log::GetCoreLogger())log->info(
                "Mixed admission peak={} logical={} device={} reserve={} available={} managed={}",
                peak,room.logical,room.device,room.reserve,room.available,GpuMemoryCharge::Usage().live);
            if(!room.sampled || peak>room.available || !StaticLighting::Device().AllowsSurface(
               StaticLighting::liveBytes.load(),table+bytes-88,true))
                return fail("Insufficient GPU headroom for the complete mixed generation. Using live lighting.");
            auto map=DirectionalLightmap::Load(project_,*base,ref.sha256,StaticLighting::Device().Ceiling(),std::move(*directory));
            if(!map)return finish(std::unexpected(map.error()));
            if(!(*map)->mixedSurface || !(*map)->inputsCurrent || !MatchesLightmapScene((*map)->sourceScene,view))
                return fail("Mixed directory or scene inputs are stale. Using live lighting.");
            auto job=std::make_unique<Providers::LightingChange>();
            job->revision=revision_;job->epoch=p.inputEpoch;
            job->map=std::move(*map);job->quality=view.lightingQuality;
            job->receiver=WithDirectionalLightmap(ReceiverFor({}, {}, {},view.correlatedDirectSpecular),
                                                   LightmapLayout::MixedSurface);
            job->Start(*file,view.lightingSha256,ref.sha256,false);
            pending=std::move(job);
        }
        auto& job=*pending;
        if(job.revision!=revision_ || job.epoch!=p.inputEpoch)return fail("Mixed lighting inputs changed during preparation.");
        if(!job.programsReady){
            auto linked=resources_->PrepareLocalProbeReceivers(job.receiver,true);
            if(!linked)return finish(std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,DescribeSceneResourceError(linked.error())}));
            job.programsReady=*linked;
        }
        if(!job.done.load(std::memory_order_acquire))return false;
        if(job.error)return finish(std::unexpected(*job.error));
        if(!job.programsReady)return false;
        if(!job.prepared || job.prepared->diagnostic!=ref.diagnostic)
            return fail("The requested mixed generation has different diagnostic coverage.");
        for(auto id:job.prepared->proxyOwners){
            if(!id){job.prepared->proxies.emplace_back();continue;}
            const auto* entity=Find(id);
            auto resolved=Resolve(id);
            if(!resolved || !entity || !entity->light || !entity->lightEnabled || entity->light->intensity<=0 ||
               entity->light->kind==Component::RenderLightKind::Directional)
                return fail("Mixed emitter proxy has no active local light.");
            job.prepared->proxies.push_back(*resolved);
        }
        job.publishing=true;
        auto result=ApplyViewResources(view);
        if(!result)return finish(std::unexpected(result.error()));
        if(auto& log=Log::GetCoreLogger())log->info("Mixed surface active. {} measured sites of {}. {}",
            job.prepared->measured,job.prepared->sites,ref.diagnostic?"Diagnostic only":"Complete");
        return finish(true);
    } catch(const std::exception& e) {
        providers_->mixed.reset();providers_->mixedPending=false;
        return std::unexpected(Error{ErrorCode::Limit,project_.file,e.what()});
    }

    void SceneDocument::CancelLightingQuality()
    {
        providers_->lightingChange.reset();
    }

    Result<bool> SceneDocument::AdvanceLightingQuality(LightingQuality quality)
    try {
        if(auto safe=EnsurePaused();!safe)return std::unexpected(safe.error());
        const auto& view=contents_.view;
        auto& pending=providers_->lightingChange;
        if(quality==view.lightingQuality){pending.reset();return true;}
        if(view.MixedSurface()){
            if(auto changed=SetLightingQuality(quality);!changed)return std::unexpected(changed.error());
            return true;
        }
        if(!providers_->lightmap || view.LightingUri().empty() || view.UsesIrradianceField())
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Surface lighting needs a compatible directional lightmap."});
        if(!pending){
            auto job=std::make_unique<Providers::LightingChange>();
            job->quality=quality;
            job->revision=revision_;
            job->epoch=providers_->inputEpoch;
            job->map=providers_->lightmap;
            job->previous=providers_->highFidelity;
            job->receiver=ReceiverFor(providers_->irradianceField,providers_->reflectionVisibility,
                                      job->map,view.correlatedDirectSpecular);
            if(quality==LightingQuality::Standard)job->Start({}, {}, {},project_.editor.preferCompact);
            else {
                auto path=ResolveProjectUri(project_.Root(),view.LightingUri());
                if(!path)return std::unexpected(path.error());
                auto hint=HighFidelityLighting::Preview(*path,quality==LightingQuality::Balanced);
                if(!hint)return std::unexpected(hint.error());
                auto pin=HighFidelityLighting::Pin(*path);
                if(!pin)return std::unexpected(pin.error());
                job->receiver=WithDirectionalLightmap(job->receiver,*hint);
                job->Start(*path,*pin,view.directionalLightmap->sha256,project_.editor.preferCompact);
            }
            pending=std::move(job);
        }
        auto& job=*pending;
        if(job.quality!=quality || job.revision!=revision_ || job.epoch!=providers_->inputEpoch ||
           job.map!=providers_->lightmap || job.previous!=providers_->highFidelity)
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Lighting change cancelled because the scene or assets changed."});
        if(!job.programsReady){
            auto ready=resources_->PrepareLocalProbeReceivers(job.receiver,true);
            if(!ready)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,DescribeSceneResourceError(ready.error())});
            job.programsReady=*ready;
        }
        if(!job.done.load(std::memory_order_acquire))return false;
        if(job.error)return std::unexpected(*job.error);
        if(!job.programsReady)return false;
        // Only this synchronous commit may consume the prepared quality change.
        // Direct edits and incremental opens use the same verified GL transfer.
        using Clock=Providers::LightingChange::Clock;
        const auto begin=Clock::now();
        auto result=[&] {
            struct Publish {
                bool& flag;
                ~Publish(){flag=false;}
            } guard{job.publishing};
            job.publishing=true;
            return SetLightingQuality(quality);
        }();
        if(!result)return std::unexpected(result.error());
        if(auto& log=Log::GetCoreLogger()){
            const auto end=Clock::now();
            log->info("Lighting change applied. Prepare {:.2f} ms, publish {:.2f} ms.",
                std::chrono::duration<double,std::milli>(begin-job.started).count(),
                std::chrono::duration<double,std::milli>(end-begin).count());
        }
        pending.reset();
        return true;
    } catch(const std::exception& e) {
        return std::unexpected(Error{ErrorCode::Limit,project_.file,e.what()});
    }

    Result<void> SceneDocument::SetLightingQuality(LightingQuality quality)
    {
        if(auto safe=EnsurePaused();!safe)return safe;
        auto next=contents_.view;
        if(next.lightingQuality==quality)return {};
        next.lightingQuality=quality;
        next.lightingSha256.clear();
        if(quality!=LightingQuality::Standard){
            if(next.LightingUri().empty())
                return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Surface lighting needs a baked directional lightmap."});
            auto path=ResolveProjectUri(project_.Root(),next.LightingUri());
            if(!path)return std::unexpected(path.error());
            auto digest=HighFidelityLighting::Pin(*path);
            if(!digest)return std::unexpected(digest.error());
            next.lightingSha256=std::move(*digest);
        }
        return SetViewSettings(next);
    }

    Result<void> SceneDocument::CheckLightingForSave() const
    {
        const auto& view=contents_.view;
        if(view.lightingQuality==LightingQuality::Standard)return {};
        const auto& surface=providers_->highFidelity;
        const auto& map=providers_->lightmap;
        std::vector<LightmapDrawRange> ranges;
        const auto base=ResolveProjectUri(project_.Root(),view.directionalLightmap->uri);
        if(!surface || !map || !base || providers_->assetReloadPending || !providers_->highFidelityCurrent ||
           !MatchesLightmapScene(map->sourceScene,view) ||
           !ResolveLightmapRanges(*map,surface.get(),ranges) || !map->InputsMatch() ||
           AssetSourceDigest(*base)!=surface->baseDigest ||
           AssetSourceDigest(surface->companion.path)!=surface->companion.digest)
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,
                "Surface lighting is out of date. Restore the baked scene and files or select Standard before saving."});
        return {};
    }

    Result<void> SceneDocument::ApplyViewResources(const SceneViewSettings& value)
    {
        auto applied=StepViewResources(value,false);
        if(!applied)return std::unexpected(applied.error());
        return {};
    }

    Result<bool> SceneDocument::StepViewResources(const SceneViewSettings& value,bool opening,
        std::shared_ptr<PreparedDirectionalLightmap> prepared)
    {
        if(!value.ValidLighting() || !value.ValidFilters())
            return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Invalid lighting quality or bake identity."});
        const auto* deferred=providers_->mixed.get();
        const bool committing=deferred && deferred->publishing;
        if(value.MixedSurface() && !committing &&
           (value.lightingQuality==LightingQuality::Standard || !providers_->highFidelity ||
            value.directionalLightmap!=contents_.view.directionalLightmap ||
            value.lightingSha256!=contents_.view.lightingSha256)){
            auto live=value;
            live.directionalLightmap.reset();
            live.lightingQuality=LightingQuality::Standard;
            live.lightingSha256.clear();
            if(auto applied=StepViewResources(live,opening);!applied || !*applied)return applied;
            providers_->mixedPending=value.lightingQuality==LightingQuality::HighFidelity;
            return true;
        }
        Asset::SamplerHandle sampler{};
        float effective=effectiveAnisotropy_;
        if(opening || value.anisotropy!=contents_.view.anisotropy || value.textureDetail!=contents_.view.textureDetail){
            auto cached=Manager::AssetsManager::GetSampler(WorldTextureSampler(value.anisotropy,unsigned(value.textureDetail)));
            if(!cached)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,cached.error().message});
            auto actual=Manager::AssetsManager::ResolveSampler(*cached);
            if(!actual)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,actual.error().message});
            sampler=*cached;effective=(*actual)->Description().maxAnisotropy;
        }
        auto* progress=opening ? providers_->openingView.get() : nullptr;
        auto visibility=progress ? progress->visibility : providers_->reflectionVisibility;
        if(!value.reflectionVisibility)visibility.reset();
        else if(!visibility || value.reflectionVisibility!=contents_.view.reflectionVisibility){
            const auto& item=*value.reflectionVisibility;
            auto path=ResolveProjectUri(project_.Root(),item.uri);
            if(!path)return std::unexpected(path.error());
            std::optional<ReflectionVisibility::RadianceFile> companion;
            if(!item.radianceSha256.empty()){
                auto file=ResolveProjectUri(project_.Root(),item.RadianceUri());
                if(!file)return std::unexpected(file.error());
                companion.emplace();
                companion->path=std::move(*file);
                companion->sha256=item.radianceSha256;
            }
            OpeningTrace::Scope timer{"visibility"};
            auto loaded=ReflectionVisibility::Load(*path,item.sha256,{},companion ? &*companion : nullptr,
                                                   progress ? std::move(progress->depth) : nullptr);
            if(!loaded)return std::unexpected(loaded.error());
            visibility=std::move(*loaded);
            if(progress){
                progress->visibility=std::move(visibility);
                return false; // Never stack two large texture allocations on one tick.
            }
        }
        auto field=progress ? progress->field : providers_->irradianceField;
        const auto& ref=value.irradianceField;
        const auto& old=contents_.view.irradianceField;
        if(!value.UsesIrradianceField())field.reset();
        else if(!field || !old || ref->uri!=old->uri || ref->sha256!=old->sha256){
            if(!ref->uri.starts_with("project://Assets/") || !ref->uri.ends_with(".geirr"))
                return std::unexpected(Error{ErrorCode::InvalidPath,project_.file,"Expected a portable project irradiance asset."});
            auto path=ResolveProjectUri(project_.Root(),ref->uri);
            if(!path)return std::unexpected(path.error());
            auto loaded=IrradianceField::Load(*path,ref->sha256);
            if(!loaded)return std::unexpected(loaded.error());
            field=std::move(*loaded);
            if(progress)progress->field=field;
        }
        const size_t lightingBudget=(field || visibility || value.directionalLightmap) ?
            StaticLighting::Device().Ceiling() : 0;
        const size_t reserved=(field?field->charge.Bytes():0)+(visibility?visibility->charge.Bytes():0);
        if(reserved>lightingBudget)
            return std::unexpected(Error{ErrorCode::Limit,project_.file,"Combined static lighting exceeds the configured device allowance."});
        auto lightmap=progress && progress->lighting ? progress->lighting->map : providers_->lightmap;
        if(committing)lightmap=deferred->map;
        else if(!value.directionalLightmap)lightmap.reset();
        else if(!lightmap || !contents_.view.directionalLightmap ||
                value.directionalLightmap->uri!=contents_.view.directionalLightmap->uri ||
                value.directionalLightmap->sha256!=contents_.view.directionalLightmap->sha256){
            const auto& item=*value.directionalLightmap;
            auto path=ResolveProjectUri(project_.Root(),item.uri);
            if(!path)return std::unexpected(path.error());
            if(progress)prepared=std::move(progress->directory);
            OpeningTrace::Scope timer{"lightmap"};
            auto loaded=DirectionalLightmap::Load(project_,*path,item.sha256,lightingBudget-reserved,std::move(prepared));
            if(!loaded){
                if(!item.analyticIndirect)return std::unexpected(loaded.error());
                lightmap.reset();
                if(auto& logger=Log::GetCoreLogger())logger->warn("Analytic indirect unavailable. Using live lighting for {}.",item.uri);
            }else lightmap=std::move(*loaded);
            if(lightmap && !lightmap->inputsCurrent)
                if(auto& logger=Log::GetCoreLogger())logger->warn("Directional lightmap input assets changed. Re-bake {}.",item.uri);
        }
        if(lightmap && lightmap->mixedSurface!=value.MixedSurface())
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Mixed lighting needs explicit pair ownership."});
        if(lightmap && lightmap->analyticIndirect!=value.directionalLightmap->analyticIndirect){
            if(!value.directionalLightmap->analyticIndirect)
                return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Analytic indirect requires explicit scene ownership."});
            lightmap.reset();
            if(auto& logger=Log::GetCoreLogger())logger->warn("Wrong lightmap ownership. Using live lighting.");
        }
        if(lightmap && lightmap->charge.Bytes()>lightingBudget-reserved)
            return std::unexpected(Error{ErrorCode::Limit,project_.file,"Combined static lighting exceeds the configured device allowance."});
        // Keep the old generation alive while staging and linking. Never
        // release it to create room for an uncommitted replacement.
        auto surface=providers_->highFidelity;
        const auto* change=committing ? deferred : providers_->lightingChange.get();
        if(change && !change->publishing)change=nullptr;
        if(value.lightingQuality==LightingQuality::Standard){
            // A corrupt companion must never prevent returning to a good
            // base. A replaced base, however, would not survive a reopen.
            if(surface && lightmap==surface->base){
                const auto base=ResolveProjectUri(project_.Root(),value.directionalLightmap->uri);
                if(!base || AssetSourceDigest(*base)!=surface->baseDigest)
                    return std::unexpected(Error{ErrorCode::Conflict,project_.file,
                        "Restore the original .gelm before returning to Standard."});
            }
            surface.reset();
        }
        else if(!surface || lightmap!=surface->base || value.lightingSha256!=contents_.view.lightingSha256 ||
                value.lightingQuality!=contents_.view.lightingQuality){
            auto path=ResolveProjectUri(project_.Root(),value.LightingUri());
            if(!path)return std::unexpected(path.error());
            if(!lightmap || !MatchesLightmapScene(lightmap->sourceScene,value) ||
               (opening ? !lightmap->inputsCurrent : providers_->assetReloadPending ||
                !(change?change->inputsCurrent:lightmap->InputsMatch())))
                return std::unexpected(Error{ErrorCode::Conflict,*path,"Surface lighting needs a current bake for this scene."});
            const bool panels=value.lightingQuality==LightingQuality::Balanced;
            const auto& basePin=value.directionalLightmap->sha256;
            if(progress){
                // Reuse the quality-change CPU worker. Its immutable map stays
                // charged and owned here through the final verified upload.
                auto& job=progress->lighting;
                if(!job){
                    auto next=std::make_unique<Providers::LightingChange>();
                    next->map=lightmap;
                    next->quality=value.lightingQuality;
                    next->Start(*path,value.lightingSha256,basePin,project_.editor.preferCompact,true);
                    job=std::move(next);
                    // Only the staged runtime and its checked sampler are needed
                    // for geometry. Publish lighting providers together below,
                    // after the full verified transfer, keeping this hierarchy.
                    resources_->SetWorldTextureSampler(sampler);
                    effectiveAnisotropy_=effective;
                    if(!runtime_)runtime_=std::make_unique<Runtime>();
                    OpeningTrace::Mark("surface-queued");
                    return false;
                }
                if(job->error)return std::unexpected(*job->error);
                if(!progress->upload){
                    OpeningTrace::Mark("surface-ready");
                    if(!job->prepared)return std::unexpected(Error{ErrorCode::Conflict,*path,"Surface preparation cancelled."});
                    auto upload=HighFidelityLighting::Upload::Begin(*path,value.lightingSha256,basePin,
                        lightmap,panels,surface,std::move(job->prepared),project_.editor.preferCompact);
                    if(!upload)return std::unexpected(upload.error());
                    progress->upload=std::move(*upload);
                    return false;
                }
                surface=std::move(progress->upload->candidate);
            }else{
                auto loaded=HighFidelityLighting::Load(*path,value.lightingSha256,basePin,lightmap,panels,
                    surface,change?change->prepared:nullptr,project_.editor.preferCompact);
                if(!loaded)return std::unexpected(loaded.error());
                surface=std::move(*loaded);
            }
            if(!opening){
                const auto base=ResolveProjectUri(project_.Root(),value.directionalLightmap->uri);
                std::vector<LightmapDrawRange> checked;
                if(!base || AssetSourceDigest(*base)!=surface->baseDigest ||
                   AssetSourceDigest(surface->companion.path)!=surface->companion.digest ||
                   !ResolveLightmapRanges(*lightmap,surface.get(),checked))
                    return std::unexpected(Error{ErrorCode::Conflict,*path,"Surface lighting does not match the lightmap or live draws."});
            }
        }
        if(!opening && (field || visibility || lightmap || value.correlatedDirectSpecular) &&
           (field!=providers_->irradianceField || visibility!=providers_->reflectionVisibility ||
            lightmap!=providers_->lightmap || surface!=providers_->highFidelity ||
            value.correlatedDirectSpecular!=contents_.view.correlatedDirectSpecular)){
            auto receiver=ReceiverFor(field,visibility,lightmap,value.correlatedDirectSpecular);
            if(surface)receiver=WithDirectionalLightmap(receiver,surface->layout);
            for(;;){
                auto ready=resources_->PrepareLocalProbeReceivers(receiver);
                if(!ready)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,DescribeSceneResourceError(ready.error())});
                if(*ready)break;
            }
        }
        if(applyTargets_ && (value.samples!=contents_.view.samples || value.bloom!=contents_.view.bloom ||
                            value.shadows!=contents_.view.shadows)){
            if(auto applied=applyTargets_(value);!applied)return std::unexpected(applied.error());
        }else if(value.samples!=contents_.view.samples && applySamples_)
            if(auto applied=applySamples_(value.samples);!applied)return std::unexpected(applied.error());
        if(!value.MixedSurface()){providers_->mixed.reset();providers_->mixedPending=false;}
        if(sampler){resources_->SetWorldTextureSampler(sampler);effectiveAnisotropy_=effective;}
        providers_->irradianceField=std::move(field);
        if(providers_->reflectionVisibility!=visibility)providers_->checkedReflectionRevision=0;
        providers_->reflectionVisibility=std::move(visibility);
        if(surface!=providers_->highFidelity){
            providers_->checkedLightmapRevision=0;
            providers_->highFidelityCurrent=true;
            providers_->lightmapInputsDirty=!surface && !change && !providers_->assetReloadPending;
            if(surface)providers_->lightmapInputsCurrent=true;
            else if(change)providers_->lightmapInputsCurrent=change->inputsCurrent && !providers_->assetReloadPending;
            providers_->highFidelity=std::move(surface);
        }
        if(lightmap!=providers_->lightmap){
            providers_->checkedLightmapRevision=0;
            providers_->lightmapInputsDirty=false;
            providers_->lightmapInputsCurrent=lightmap && lightmap->inputsCurrent;
            providers_->lightmap=std::move(lightmap);
        }
        return true;
    }
    Result<void> SceneDocument::SetViewSettings(const SceneViewSettings& value)
    {
        if(auto safe=EnsurePaused();!safe)return safe;
        if(!std::ranges::all_of(value.toneMapping,ValidToneMapping))
            return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Unsupported viewport tone mapping."});
        if(value.directionalLightmap && !value.directionalLightmap->ValidScale())
            return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Invalid diffuse fallback sky fraction."});
        if(value.localProbe && !value.localProbe->Valid())
            return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,
                "Place the capture inside the influence box. Blend distance must be positive and fit within half its shortest side."});
        if(!std::ranges::all_of(value.exposureEV,Component::ValidExposureEV))
            return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Viewport exposure must be between -8 and +8 EV."});
        if(!std::ranges::all_of(value.bloom,&BloomSettings::Valid))
            return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Invalid Bloom strength or radius."});
        if(!std::isfinite(value.skyDegrees) || std::abs(value.skyDegrees)>180 || !std::isfinite(value.skyIntensity) || value.skyIntensity<0 || value.skyIntensity>8)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Invalid skybox display settings."});
        if(!std::isfinite(value.iblIntensity) || value.iblIntensity<0 || value.iblIntensity>8)
            return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"IBL intensity must be between 0 and 8."});
        if(!SceneViewSettings::ValidSamples(value.samples))return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Invalid viewport sample count."});
        if(!SceneViewSettings::ValidAnisotropy(value.anisotropy))return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Invalid texture anisotropy."});
        if(!PlanShadowQuality(value.shadows))return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Invalid shadow quality request."});
        float last=0;
        for(float split:value.cascadeSplits){
            if(!std::isfinite(split)||split<=last)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Cascade distances must be finite, positive and increasing."});
            last=split;
        }
        for(const auto color:{value.backgroundColor,value.gradientTop,value.gradientBottom})
            if(!Math::IsFinite(color)||glm::any(glm::lessThan(color,Vec3f(0)))||glm::any(glm::greaterThan(color,Vec3f(1))))
                return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Background colors must be within [0, 1]."});
        if(value==contents_.view)return {};
        History::Item item;item.before.revision=revision_;item.after.revision=nextRevision_;
        item.before.view=contents_.view;item.after.view=value;
        if(auto applied=ApplyViewResources(value);!applied)return applied;
        ApplyViewRevision(value,nextRevision_);revision_=nextRevision_++;history_->Remember(std::move(item));return {};
    }
    void SceneDocument::MarkPostRevision(std::uint64_t nextRevision)
    {
        postSourceRevision_=SceneRenderRevision();
        postRevision_=nextRevision;
    }
    void SceneDocument::ApplyViewRevision(const SceneViewSettings& value,std::uint64_t nextRevision)
    {
        auto withoutPost=value;
        withoutPost.bloom=contents_.view.bloom;
        withoutPost.exposureEV=contents_.view.exposureEV;
        withoutPost.toneMapping=contents_.view.toneMapping;
        if(withoutPost==contents_.view)MarkPostRevision(nextRevision);
        contents_.view=value;
    }
    Result<void> SceneDocument::Replay(bool redo, bool& changedAsset, std::string* changedTextureUri)
    {
        changedAsset = false;
        if(changedTextureUri)changedTextureUri->clear();
        if(auto ok=EnsurePaused();!ok)return ok;
        auto& src=redo?history_->undone:history_->done;
        auto& dst=redo?history_->done:history_->undone;
        if(src.empty())return std::unexpected(Error{ErrorCode::Conflict,project_.file,redo?"Nothing to redo.":"Nothing to undo."});
        auto& item=src.back();const auto& from=redo?item.before:item.after;const auto& to=redo?item.after:item.before;
        if(item.batch){
            std::vector<EntityRecord> records;records.reserve(to.entities.size());
            for(const auto& e:to.entities)records.push_back(e.record);
            if(auto r=PublishComponents(records,*item.batch);!r)return r;
        }else if(item.edit){
            auto copy=to.entities.front().record;auto id=copy.id;
            if(auto ok=EnsureEditable(id);!ok)return ok;
            if(to.renderer){
                auto entity=Scene().GetEntityByUUID(id);
                if(*item.edit==Edit::Bake){if(auto r=ApplyRuntimeTransform(*Resolve(id),copy.transform);!r)return r;}
                if(auto r=resources_->AssignRenderable(entity,*to.renderer);!r){
                    if(*item.edit==Edit::Bake)(void)ApplyRuntimeTransform(*Resolve(id),from.entities.front().record.transform);
                    return std::unexpected(Error{ErrorCode::Conflict,project_.file,r.error().operation});
                }
            }else if(auto r=PublishEdit(from.entities.front().record,copy,*item.edit);!r)return r;
            *ById(contents_.entities,id)=std::move(copy);
        }else if(to.asset){
            const auto& uri=to.asset->uri;
            auto conflict=[&]{return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The asset changed after this command."});};
            if(auto value=std::get_if<MaterialRecord>(&to.asset->record)){
                auto current=ReadMaterial(project_,uri);if(!current)return std::unexpected(current.error());
                if(*current!=std::get<MaterialRecord>(from.asset->record))return conflict();
                if(auto r=::GEngine::Project::ApplyMaterial(project_,uri,*value,*resources_,providers_->materials);!r)return r;
            }else{
                auto current=ReadTexture(project_,uri);if(!current)return std::unexpected(current.error());
                if(*current!=std::get<TextureRecord>(from.asset->record))return conflict();
                if(auto r=::GEngine::Project::ApplyTexture(project_,uri,std::get<TextureRecord>(to.asset->record),
                                                          *resources_,providers_->materials);!r)return r;
            }
        }else if(!to.transforms.empty()){
            std::vector<EditorTransformEdit> edits;edits.reserve(to.transforms.size());
            for(std::size_t i=0;i<to.transforms.size();++i){
                const auto& t=to.transforms[i];auto identity=Resolve(t.id);
                if(!identity)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"A transform target retired."});
                auto e=Scene().GetEntityByUUID(t.id);auto parent=e.GetParent();
                auto parentId=parent?Scene().RenderData().Identify(parent).value_or(EntityRenderId{}):EntityRenderId{};
                edits.push_back({*identity,parentId,Scene().GetBodyBinding(e).value_or(PhysicsBodyHandle{}),from.transforms[i].value,t.value});
            }
            if(auto r=Scene().ApplyEditorTransforms(edits,item.hierarchy);!r)
                return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The scene rejected transform history for the current selection."});
            for(const auto& t:to.transforms)ById(contents_.entities,t.id)->transform=t.value;
        }else if(to.placement){
            const auto& p=*to.placement;
            if(auto r=PublishPlacement(p.id,p.parent,p.index,p.local);!r)return r;
        }else if(to.layerName){
            if(auto r=WriteLayerName(project_,to.layerName->first,to.layerName->second,to.visibilityNames);!r)return r;
        }else if(to.view){
            if(auto applied=ApplyViewResources(*to.view);!applied)return applied;
            ApplyViewRevision(*to.view,to.revision);
        }else if(to.solver){
            auto* w=Scene().GetPhysicsSystem()->GetPhysicsWorld();auto settings=w->ReadJoltSettings();
            if(!settings)return std::unexpected(Error{ErrorCode::Conflict,{},"Solver defaults require Jolt."});
            to.solver->ApplyTo(*settings);
            if(auto r=w->UpdateJoltSettings(*settings);!r)return std::unexpected(Error{ErrorCode::Conflict,{},std::string(r.error().operation)});
            contents_.solver=to.explicitSolver?to.solver:std::nullopt;
        }else if(to.world){
            if(auto r=PublishWorld(to.world->first,to.world->second);!r)return r;
            contents_.gravity=to.world->first;contents_.sleep=to.world->second;
        }else{
            auto next=contents_;
            auto patch=[](auto& values,const auto& previous,const auto& desired){
                for(const auto& e:previous)std::erase_if(values,[&](const auto& v){return v.id==e.record.id;});
                for(const auto& e:desired)values.insert(values.begin()+e.index,e.record);
            };
            patch(next.entities,from.entities,to.entities);patch(next.assemblies,from.assemblies,to.assemblies);
            const auto single=from.assemblies.empty()&&to.assemblies.empty()&&from.entities.size()+to.entities.size()==1;
            const auto id=single?(from.entities.empty()?to.entities.front():from.entities.front()).record.id:0;
            if(auto r=PublishStructure(next,id);!r)return r;contents_=std::move(next);
        }
        if(to.placedBackground)contents_.view.background=*to.placedBackground;
        changedAsset = to.asset.has_value();
        if(changedAsset)providers_->lightmapInputsDirty=true;
        if(changedTextureUri && to.asset && std::holds_alternative<TextureRecord>(to.asset->record))
            *changedTextureUri=to.asset->uri;
        if((item.edit==Edit::Camera || item.batch==BatchComponent::Camera) && CameraDisplayBatch(from,to))
            MarkPostRevision(to.revision);
        revision_=to.revision;if(dst.size()==History::Limit)dst.erase(dst.begin());
        dst.push_back(std::move(item));src.pop_back();return {};
    }
    Result<void> SceneDocument::Undo(){bool changedAsset;return Replay(false,changedAsset);}
    Result<void> SceneDocument::Redo(){bool changedAsset;return Replay(true,changedAsset);}
}
