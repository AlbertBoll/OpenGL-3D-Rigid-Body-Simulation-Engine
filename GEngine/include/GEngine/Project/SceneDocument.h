#pragma once

#include "Project/ProjectDescriptor.h"
#include "Mesh/GeometryTemplates.h"
#include "Scene/_Scene.h"
#include "Renderer/ShadowQuality.h"
#include "Renderer/BloomSettings.h"
#include "Renderer/DiffuseIrradianceSample.h"
#include <memory>
#include <map>
#include <array>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace GEngine
{
    class EngineContext;
    class SceneRenderResources;
    enum class IndirectReceiver;
}

namespace GEngine::Asset {class TextureResource;}

namespace GEngine {
    struct EnvironmentGeneration;
    struct FrameSubmissionDesc;
    struct PreparedDirectionalLightmap;
    struct PreparedReflectionVisibility;
    struct DirectionalLightmap;
    struct HighFidelityLighting;
    struct LightmapDrawRange;
}
namespace GEngine::Project
{
    struct MaterialRecord;
    struct PreviewBindings;
    struct TextureRecord;
    struct ModelInstanceBinding;
    struct ModelRecord;
    struct ModelReimport;
    struct ModelCache;
    struct MaterialCache;
    struct SceneAssetRef
    {
        std::uint64_t id = 0;
        std::string uri;
        bool operator==(const SceneAssetRef&) const = default;
    };
    using ModelSlotKey = std::array<std::uint32_t,3>; // Imported node, mesh and primitive ordinals.
    using ModelDefaults = std::map<ModelSlotKey,SceneAssetRef>;
    struct AssemblyRecipeInfo { std::uint64_t id; std::string name; };
    Result<std::vector<AssemblyRecipeInfo>> AssemblyRecipeCatalog(const Descriptor&,std::string* catalogUri=nullptr);
    struct ProjectMesh
    {
        GeometryTemplates::Request geometry = GeometryTemplates::Cube{};
        SceneAssetRef material{0, "engine://materials/default"};
        bool castShadows = true, receiveShadows = true, pickable = true;
        bool unique = false;
        Vec3f bakedScale{1.f};
        std::uint64_t variation = 0;
    };
    struct ModelColliderFit {
        unsigned vertexLimit=64, sourceVertices{},sourceTriangles{},sourceDraws{},faces{};
        float tolerance=.001f;
        bool limited{};
        bool operator==(const ModelColliderFit&) const = default;
    };
    struct ColliderSource {
        std::vector<Vec3f> vertices;
        unsigned triangles{}, draws{};
        Vec3f scale{1};
    };
    struct FittedCollider { CollisionShapeDesc shape; ModelColliderFit recipe; double milliseconds{}; };
    class SceneDocument;
    Result<ColliderSource> ReadColliderSource(SceneDocument&,std::uint64_t);
    Result<FittedCollider> FitCollider(const ColliderSource&,size_t shapeKind,ModelColliderFit);
    struct ProjectBody
    {
        PhysicsBodyProperties properties;
        Vec3f linearVelocity{}, angularVelocity{};
        std::uint32_t layer = 1, mask = ~std::uint32_t{0};
        CollisionShapeDesc collider = BoxShapeDesc{};
        std::optional<ModelColliderFit> fit;
        bool rigidAttached=true, colliderAttached=true;
        bool Bound() const { return rigidAttached && colliderAttached; }
    };
    // Project boxes use mesh-local dimensions. Live collider admission takes an
    // effective body-space shape, whereas scene construction applies Transform scale.
    CollisionShapeDesc BoxScaledForReplacement(const CollisionShapeDesc& authored, const Vec3f& scale);

    CollisionShapeDesc EffectiveProjectCollider(const ProjectBody&,Vec3f scale);
    bool SameCollider(const CollisionShapeDesc&,const CollisionShapeDesc&);
    Result<void> CheckColliderScale(const CollisionShapeDesc&,bool modelFit,Vec3f scale);

    struct ModelSlotOverride
    {
        std::uint32_t node = 0, mesh = 0, primitive = 0;
        SceneAssetRef material;
    };
    struct ModelNodeEdit
    {
        std::uint32_t node = 0;
        EditorTransformValue transform;
    };
    struct ProjectModelInstance
    {
        SceneAssetRef asset;
        std::vector<ModelSlotOverride> overrides;
        std::vector<ModelNodeEdit> nodeEdits;
    };
    enum class BatchComponent { Visibility, Renderer, Material, ModelSlot, Geometry, Body, Collider, Binding, Camera, Light };
    Result<void> ValidateBodyDraft(const ProjectBody&,Vec3f scale);
    enum class InstalledVisual { DaySky, NightSky, Axis, Grid, PointLight, CourtyardDay, CourtyardNight, Count };
    const char* InstalledSkyDirectory(InstalledVisual visual);
    bool InstalledVisualAvailable(InstalledVisual visual);
    struct EntityRecord
    {
        std::uint64_t id = 0, parent = 0;
        std::string name;
        EditorTransformValue transform;
        Component::VisibilityComponent visibility;
        std::optional<ProjectMesh> mesh;
        std::optional<ProjectModelInstance> model;
        std::optional<Component::RenderLightComponent> light;
        std::optional<Component::RenderCameraComponent> camera;
        std::optional<ProjectBody> body;
        std::optional<InstalledVisual> visual;
        bool lightEnabled = true;
        std::optional<SceneAssetRef> environment;
        bool IsSky() const { return environment.has_value() || (visual && InstalledSkyDirectory(*visual)); }
    };
    struct SceneJoint
    {
        std::uint64_t id = 0, bodyA = 0, bodyB = 0;
        JointDescriptor parameters; // Runtime endpoint handles are resolved at publication.
    };
    struct SceneMover
    {
        std::uint64_t id = 0, platform = 0, rider = 0;
        PhysicsMoverPath path;
    };
    struct SceneAssembly
    {
        std::uint64_t id = 0;
        std::string name;
        std::vector<std::uint64_t> members;
        std::vector<SceneJoint> joints;
        std::optional<SceneMover> mover;
    };
    enum class BackgroundType { None, Solid, Gradient, Skybox };
    struct SecondaryDiffuseCapture
    {
        DiffuseIrradianceSample lighting;
        std::string parentCaptureRevision;
        bool enabled = true;
        bool operator==(const SecondaryDiffuseCapture&) const = default;
    };
    struct LocalLightingProbe
    {
        SceneAssetRef environment;
        std::string captureRevision;
        Vec3f origin{},minimum{-3.f,-1.5f,-3.f},maximum{3.f,1.5f,3.f};
        float blendDistance=.5f;
        float captureGain=1.f;
        bool enabled=true,specular=true,diffuse=false,boxProjection=true;
        std::optional<SecondaryDiffuseCapture> secondaryDiffuse;
        std::optional<SecondaryDiffuseCapture> roomDiffuse;
        bool Active() const noexcept { return enabled && (specular || diffuse); }
        bool operator==(const LocalLightingProbe&) const=default;
        bool Valid() const noexcept;
    };
    struct IrradianceFieldReference
    {
        std::string uri, sha256;
        bool enabled=true,showUnsupported{};
        bool operator==(const IrradianceFieldReference&) const = default;
    };
    struct ReflectionVisibilityReference
    {
        std::string uri, sha256;
        std::string radianceSha256;
        std::string RadianceUri() const {
            if(radianceSha256.empty() || !uri.starts_with("project://Assets/") || !uri.ends_with(".gerv"))return {};
            return uri.substr(0,uri.size()-5)+".gerc";
        }
        bool operator==(const ReflectionVisibilityReference&) const = default;
    };
    struct DirectionalLightmapReference
    {
        std::string uri, sha256;
        float fallbackSkyScale=1.f;
        // A missing optional indirect return leaves live lighting intact.
        bool analyticIndirect{};
        // GELM0008 is a directory only. Its live fallback has no baked term.
        bool mixedSurface{}, diagnostic{};
        bool ValidScale() const noexcept { return fallbackSkyScale>=0.f && fallbackSkyScale<=1.f; }
        bool operator==(const DirectionalLightmapReference&) const = default;
    };
    enum class LightingQuality { Standard, HighFidelity, Balanced };
    enum class TextureDetail { Full, Half, Quarter };
    struct SceneViewSettings
    {
        static constexpr std::array<unsigned,5> SampleLevels{1,2,4,8,16};
        static bool ValidSamples(unsigned value) { return std::ranges::find(SampleLevels,value)!=SampleLevels.end(); }
        static constexpr std::array<unsigned,5> AnisotropyLevels{1,2,4,8,16};
        static bool ValidAnisotropy(unsigned value) { return std::ranges::find(AnisotropyLevels,value)!=AnisotropyLevels.end(); }
        unsigned samples=4;
        unsigned anisotropy=16;
        BackgroundType background=BackgroundType::None;
        float skyDegrees{},skyIntensity=1.f;
        bool skyVisible=true, iblEnabled=false;
        float iblIntensity=1.f;
        std::optional<LocalLightingProbe> localProbe;
        std::optional<IrradianceFieldReference> irradianceField;
        std::optional<ReflectionVisibilityReference> reflectionVisibility;
        std::optional<DirectionalLightmapReference> directionalLightmap;
        bool correlatedDirectSpecular{};
        bool localDiffuseBounce{}; // Additional live diffuse transfer in an otherwise unbaked view.
        bool UsesIrradianceField() const noexcept {return irradianceField && irradianceField->enabled;}
        // Correlated direct specular uses a receiver variant, but supplies no diffuse transport.
        bool AllowsLocalDiffuseBounce() const noexcept {
            return !directionalLightmap && !localProbe && !UsesIrradianceField() &&
                   !reflectionVisibility && lightingSha256.empty();
        }
        bool NeedsIndirectReceiver() const noexcept {return UsesIrradianceField() || reflectionVisibility || directionalLightmap || correlatedDirectSpecular;}
        Vec3f backgroundColor{.147f,.160f,.184f}, gradientTop{.16f,.25f,.38f}, gradientBottom{.045f,.054f,.076f};
        ShadowQualityDesc shadows{};
        std::array<float,5> cascadeSplits{20,40,100,320,1000};
        std::uint32_t visibleLayers=~std::uint32_t{0};
        std::array<BloomSettings,4> bloom{};
        std::array<float,4> exposureEV{}; // Independent free views. A piloted scene camera supplies its own EV.
        std::array<ToneMapping,4> toneMapping{};
        LightingQuality lightingQuality=LightingQuality::Standard;
        // Only an explicitly selected supplement belongs in the saved scene.
        std::string lightingSha256;
        // These describe the view. The authored texture and light records
        // remain independent and can be restored without a material reload.
        TextureDetail textureDetail=TextureDetail::Full;
        Component::LightShadowFilter shadowFilter=Component::LightShadowFilter::Profile;
        bool ValidFilters() const noexcept {
            return textureDetail>=TextureDetail::Full && textureDetail<=TextureDetail::Quarter &&
                   shadowFilter<=Component::LightShadowFilter::Hard;
        }
        std::string LightingUri() const {
            if(!directionalLightmap || !directionalLightmap->uri.starts_with("project://Assets/") ||
               !directionalLightmap->uri.ends_with(".gelm"))return {};
            const auto& uri=directionalLightmap->uri;
            return uri.substr(0,uri.size()-5)+".gehf";
        }
        bool MixedSurface() const noexcept { return directionalLightmap && directionalLightmap->mixedSurface; }
        bool ValidLighting() const noexcept {
            if(directionalLightmap && directionalLightmap->diagnostic && !MixedSurface())return false;
            if(MixedSurface() && (directionalLightmap->analyticIndirect || directionalLightmap->fallbackSkyScale!=1.f ||
               localProbe || reflectionVisibility || UsesIrradianceField() || localDiffuseBounce ||
               lightingQuality==LightingQuality::Balanced))return false;
            if(directionalLightmap && directionalLightmap->analyticIndirect)
                return lightingQuality==LightingQuality::Standard && lightingSha256.empty() &&
                    directionalLightmap->fallbackSkyScale==1.f && !localProbe && !reflectionVisibility &&
                    !UsesIrradianceField() && !localDiffuseBounce;
            if(lightingQuality==LightingQuality::Standard)return lightingSha256.empty();
            return (lightingQuality==LightingQuality::HighFidelity || lightingQuality==LightingQuality::Balanced) &&
                directionalLightmap && !UsesIrradianceField() &&
                lightingSha256.size()==64 && lightingSha256.find_first_not_of("0123456789abcdef")==std::string::npos;
        }
        bool operator==(const SceneViewSettings&) const = default;
    };
    struct ProjectSolverDefaults {
        int velocitySteps=10,positionSteps=2,collisionSteps=1;
        bool allowSleeping=true;
        static ProjectSolverDefaults Read(const PhysicsJoltSettings& p){return {p.velocitySteps,p.positionSteps,p.collisionSteps,p.allowSleeping};}
        void ApplyTo(PhysicsJoltSettings& p) const {p.velocitySteps=velocitySteps;p.positionSteps=positionSteps;p.collisionSteps=collisionSteps;p.allowSleeping=allowSleeping;}
        bool operator==(const ProjectSolverDefaults&) const = default;
    };
    struct SceneContents
    {
        std::uint64_t id = 0;
        Vec3f gravity{0,-9.81f,0};
        PhysicsWorldSleepSettings sleep{};
        std::optional<ProjectSolverDefaults> solver;
        SceneViewSettings view{};
        std::vector<EntityRecord> entities;
        std::vector<SceneAssembly> assemblies;
    };

    Result<void> InstantiateSandbox(const Descriptor&, const std::filesystem::path& templateRoot);

    class SceneDocument final
    {
    public:
        static Result<std::unique_ptr<SceneDocument>> Open(const Descriptor&, EngineContext&);
        // The caller owns the unpublished candidate until admission completes.
        static Result<std::unique_ptr<SceneDocument>> BeginOpen(const Descriptor&, EngineContext&);
        // Stage only saved contents and empty resource registries. The Editor
        // inventories this document before preparing the first GPU payload.
        static Result<std::unique_ptr<SceneDocument>> StageOpen(const Descriptor&, EngineContext&);
        static Result<std::unique_ptr<SceneDocument>> StageSandbox(Descriptor, EngineContext&);
        Result<void> AdmitOpeningView(std::shared_ptr<PreparedDirectionalLightmap> lightmap = {},
                                      bool optionalMapUnavailable = false);
        // Optional, after the Editor has admitted an inspection-only preview.
        Result<void> BeginOpeningPreview();
        // Supply the immutable inputs on the first step only. Until completion
        // the staged document owns every pending store. Only the neutral
        // inspection path may use the hierarchy before lighting completes.
        Result<bool> AdvanceOpeningView(std::shared_ptr<PreparedDirectionalLightmap> = {},
            bool optionalMapUnavailable = false, std::shared_ptr<PreparedReflectionVisibility> = {});
        // Zero steps keeps the surface file estimate until verified transfers.
        struct OpeningPreviewSlice {
            unsigned pageSteps{};
            size_t remainingPeak{}, verifiedBytes{}, totalBytes{};
        };
        std::optional<OpeningPreviewSlice> OpeningPreviewWork() const noexcept;
        // Installed payload of this view, for first-use planning only.
        size_t LightingStorageBytes() const noexcept;
        bool StopOpeningView() noexcept;
        // Read saved authoring on a worker. Only the graphics owner admits the isolated preview.
        static Result<SceneContents> ReadPreview(const Descriptor&,std::string_view uri);
        Result<std::unique_ptr<SceneDocument>> BeginPreview(std::string uri,SceneContents&& saved,
            std::shared_ptr<PreparedDirectionalLightmap> lightmap={}) const;
        // Staged callers finish the hierarchy first, then admit one entity
        // per step in saved order. The final step rejects unresolved previews.
        Result<bool> AdmitOpeningHierarchyStep(PreviewBindings&);
        Result<void> AdmitOpeningLights();
        // Only for a fenced, suspended document. Poll until ready. Zero
        // means keep this generation resident. On cancellation restore
        // before resuming the document, including a partial preparation.
        struct ParkedLighting { size_t gpu{}, backing{}; };
        std::optional<ParkedLighting> ParkOpeningLighting(size_t backingLimit);
        Result<bool> RestoreOpeningLighting();
        Result<bool> AdmitOpeningStep(bool includePhysics=true, PreviewBindings* preview=nullptr);
        ~SceneDocument();
        SceneDocument(const SceneDocument&) = delete;
        SceneDocument& operator=(const SceneDocument&) = delete;

        _Scene& Scene() const;
        SceneRenderResources& Resources() const;
        Result<void> BindPreviewSky(_Scene&,std::uint64_t previewEntity,InstalledVisual);
        Result<void> BindProjectSky(_Scene&,std::uint64_t,const SceneAssetRef&);
        Result<void> RememberSky(const SceneAssetRef&,Asset::TextureResource&&,
            std::shared_ptr<EnvironmentGeneration> processed={},const std::function<Result<void>()>& persist={});
        std::shared_ptr<const EnvironmentGeneration> EnvironmentProducts(const SceneAssetRef&) const;
        Result<bool> ReusePreviewEnvironment(const SceneDocument& owner,const SceneAssetRef&);
        std::shared_ptr<void> SkyLease(const SceneAssetRef&) const;
        bool OwnsPrivateSky(const SceneAssetRef&) const;
        bool HasSky(const SceneAssetRef& ref) const {return bool(SkyLease(ref));}
        bool UsesProjectSky(float* radianceScale=nullptr,
            std::shared_ptr<const EnvironmentGeneration>* lighting=nullptr) const;
        std::uint64_t SkyGeneration() const{return skyGeneration_;}
        void ApplyLocalProbe(FrameSubmissionDesc&) const;
        bool PreviewChangesLightmap(std::span<const EditorTransformEdit>) const;
        IndirectReceiver ActiveIndirectReceiver() const;
        std::shared_ptr<const EnvironmentGeneration> LocalProbeProducts(const LocalLightingProbe&) const;
        void ForgetSky(const SceneAssetRef&);
        std::span<const std::pair<std::uint64_t,SceneAssetRef>> PendingSkies() const;
        void FinishSky(std::uint64_t);
        const Descriptor& Project() const { return project_; }
        std::uint64_t SceneId() const { return contents_.id; }
        const std::vector<EntityRecord>& Entities() const { return contents_.entities; }
        const std::vector<SceneAssembly>& Assemblies() const { return contents_.assemblies; }
        const EntityRecord* Find(std::uint64_t id) const;
        std::optional<EntityRenderId> Resolve(std::uint64_t id) const;
        std::uint64_t Revision() const { return revision_; }
        std::uint64_t SceneRenderRevision() const { return revision_==postRevision_ ? postSourceRevision_ : revision_; }
        bool Dirty() const { return revision_ != savedRevision_; }
        bool Untitled() const { return project_.startupScene.empty(); }
        Result<void> SaveAs(std::string name);
        Result<void> Save();

        Result<std::uint64_t> Create(EntityRecord record);
        Result<SceneContents> CopyEntities(std::span<const std::uint64_t>) const;
        Result<std::uint64_t> PasteEntities(const SceneContents&, std::vector<std::uint64_t>* newRoots=nullptr);
        Result<void> DeleteEntities(std::span<const std::uint64_t>);
        Result<std::uint64_t> Duplicate(std::uint64_t id);
        Result<void> RenameLayer(unsigned bit, std::string name, bool visibility=false);
        Result<void> RenameCollisionLayer(unsigned bit,std::string name){return RenameLayer(bit,std::move(name));}
        Result<void> RemoveCamera(std::uint64_t);
        Result<void> RemoveLight(std::uint64_t);
        Result<void> Delete(std::uint64_t id);
        Result<void> Rename(std::uint64_t id, std::string name);
        Result<void> SetTransform(std::uint64_t id, const EditorTransformValue&);
        Result<void> SetTransforms(std::span<const EditorTransformEdit>,EditorTransformHierarchy=EditorTransformHierarchy::Roots);
        Result<void> SetVisibility(std::uint64_t id, const Component::VisibilityComponent&);
        Result<void> SetGeometry(std::uint64_t id, const GeometryTemplates::Request&);
        Result<void> MakeGeometryUnique(std::uint64_t id);
        Result<void> BakeScale(std::uint64_t id);
        Result<void> SetMaterial(std::uint64_t id, const SceneAssetRef&);
        Result<void> EditComponents(std::span<const std::uint64_t>,BatchComponent,const std::function<Result<void>(EntityRecord&)>&);
        Result<void> SetMeshFlags(std::uint64_t id, bool casts, bool receives, bool pickable);
        Result<void> SetDimensions(std::uint64_t id, const std::array<double,3>&);
        const ModelInstanceBinding* ModelBinding(std::uint64_t id) const;
        MaterialCache& MaterialAssets();
        ModelCache& ModelAssets();
        struct ModelChild { std::uint64_t root; std::uint32_t node; std::optional<std::uint32_t> mesh, primitive; };
        std::optional<ModelChild> IdentifyModelChild(EntityRenderId) const;
        Result<void> SaveModelDefaults(const SceneAssetRef&,const ModelDefaults& expected,const ModelDefaults& next);
        Result<void> SetModelOverride(std::uint64_t root, std::uint32_t node, std::uint32_t mesh,
                                      std::uint32_t primitive, std::optional<SceneAssetRef> material);
        Result<void> SetModelNodeTransform(std::uint64_t root, std::uint32_t node, const EditorTransformValue&);
        Result<void> ApplyMaterial(std::string_view uri, const MaterialRecord&);
        Result<void> ApplyTexture(std::string_view uri, const TextureRecord&);
        Result<void> ReplaceTextureSource(std::string_view uri, const std::filesystem::path& source);
        Result<void> ReloadTexture(std::string_view uri);
        Result<void> ReloadModel(ModelRecord&, ModelReimport&);
        // The worker receives file identities only. It never borrows lighting storage.
        using BakeInputs = std::vector<std::pair<std::filesystem::path, std::array<unsigned char, 32>>>;
        BakeInputs AssetBakeInputs() const;
        void SetAssetInputsCurrent(bool current);
        void RecheckLightingFiles();
        Result<std::uint64_t> PlaceEnvironment(EntityRecord, bool useSkyboxBackground=true);
        Result<void> SetEnvironment(std::uint64_t id,InstalledVisual);
        Result<void> SetLight(std::uint64_t id, const Component::RenderLightComponent&, std::optional<bool> enabled = std::nullopt);
        Result<void> SetCamera(std::uint64_t id, const Component::RenderCameraComponent&);
        Result<void> SetBody(std::uint64_t id, std::optional<ProjectBody>);
        Result<void> Reparent(std::uint64_t id, std::uint64_t parent, std::size_t siblingIndex);
        Result<void> SetCollider(std::uint64_t id, const CollisionShapeDesc&,
                                 const ModelColliderFit* fit=nullptr);
        Result<std::uint64_t> PlaceAssembly(std::string_view recipe, Vec3f translation);
        Result<void> SetAssembly(const SceneAssembly&);
        Vec3f WorldGravity() const { return contents_.gravity; }
        PhysicsWorldSleepSettings WorldSleep() const { return contents_.sleep; }
        Result<void> SetWorld(Vec3f, PhysicsWorldSleepSettings);
        Result<void> SetSolverDefaults(const ProjectSolverDefaults&);
        const SceneViewSettings& ViewSettings() const { return contents_.view; }
        float EffectiveAnisotropy() const { return effectiveAnisotropy_; }
        float MaximumAnisotropy() const { return maximumAnisotropy_; }
        Result<void> SetViewSettings(const SceneViewSettings&);
        // Advance a live selection while the old lighting is displayed.
        // On success true means published. Cancel when abandoning a request.
        bool MixedLightingPending() const;
        Result<bool> AdvanceMixedLighting();
        Result<bool> AdvanceLightingQuality(LightingQuality);
        void CancelLightingQuality();
        Result<void> SetLightingQuality(LightingQuality);
        // The host applies viewport storage outside rendering, before an edit or history item is committed.
        using PrepareShadow=std::function<Result<void>(EntityRenderId,const Component::RenderLightComponent&)>;
        void BindShadowTarget(PrepareShadow prepare) { prepareShadow_=std::move(prepare); }
        void BindSpotShadowTarget(PrepareShadow prepare) {
            BindShadowTarget([fn=std::move(prepare)](EntityRenderId id,const Component::RenderLightComponent& light)->Result<void>{
                if(fn && light.kind==Component::RenderLightKind::Spot)return fn(id,light);
                return {};
            });
        }
        void BindLightShadowTarget(std::function<Result<void>(Component::RenderLightKind)> prepare) { prepareLight_=std::move(prepare); }
        void BindViewportSamples(std::function<Result<void>(unsigned)> apply) { applySamples_=std::move(apply); }
        void BindViewportTargets(std::function<Result<void>(const SceneViewSettings&)> apply) { applyTargets_=std::move(apply); }
        Result<void> Undo();
        Result<void> Redo();
        Result<void> Replay(bool redo, bool& changedAsset, std::string* changedTextureUri=nullptr);

        Result<void> Start();
        void Pause();
        bool WorkingPosesDiffer() const;
        Result<std::uint64_t> FirstWorkingPose() const;
        bool TakePoseConflict() {return std::exchange(poseConflict_,false);}
        Result<void> ResetWorkingPose();
        Result<void> CommitWorkingPose(std::uint64_t id);

    private:
        struct Runtime;
        std::function<Result<void>(unsigned)> applySamples_;
        std::function<Result<void>(const SceneViewSettings&)> applyTargets_;
        void MarkPostRevision(std::uint64_t nextRevision);
        void ApplyViewRevision(const SceneViewSettings&,std::uint64_t nextRevision);
        float maximumAnisotropy_=1.f, effectiveAnisotropy_=1.f;
        Result<void> ApplyViewResources(const SceneViewSettings&);
        Result<bool> StepOpeningView(std::shared_ptr<PreparedDirectionalLightmap>,bool optionalMapUnavailable);
        Result<bool> StepViewResources(const SceneViewSettings&,bool opening,
            std::shared_ptr<PreparedDirectionalLightmap> prepared={});
        bool MatchesLightmapScene(std::string_view bakedScene,const SceneViewSettings&) const;
        bool ResolveLightmapRanges(const DirectionalLightmap&,const HighFidelityLighting*,
                                   std::vector<LightmapDrawRange>&) const;
        Result<void> CheckLightingForSave() const;
        PrepareShadow prepareShadow_;
        std::function<Result<void>(Component::RenderLightKind)> prepareLight_;
        struct Providers;
        struct History;
        enum class Edit { Name, Transform, Visibility, Geometry, MakeUnique, Bake, MeshFlags, Material, Model, Light, Camera, Body, Collider, PhysicsDraft, Environment };
        SceneDocument(Descriptor, EngineContext&);
        Result<void> BuildScene(const SceneContents&);
        Result<void> InitializeOpening();
        std::size_t openingCursor_{};
        Result<void> CommitContents(SceneContents, std::uint64_t changedId = 0);
        Result<void> PublishStructure(const SceneContents&, std::uint64_t changedId);
        Result<void> PublishComponents(std::span<const EntityRecord>,BatchComponent);
        Result<void> PublishWorld(Vec3f, PhysicsWorldSleepSettings);
        Result<void> PublishPlacement(std::uint64_t id, std::uint64_t parent, std::size_t index, const EditorTransformValue& local);
        Result<void> ApplyEdit(std::uint64_t, EntityRecord, Edit);
        Result<void> PublishEdit(const EntityRecord&, const EntityRecord&, Edit);
        Result<void> EnsureEditable(std::uint64_t id) const;
        Result<void> InitializePhysics(_Scene&, const SceneContents&) const;
        Result<void> InstantiateEntity(Runtime&, const EntityRecord&, PreviewBindings* = nullptr);
        Result<void> BindModel(Runtime&, const EntityRecord&, PreviewBindings* = nullptr);
        void NameNewEntities(std::span<EntityRecord>) const;
        Result<std::uint64_t> DuplicateVisual(const EntityRecord&);
        Result<void> BindVisual(_Scene&,const EntityRecord&);
        Result<void> BindMesh(_Scene&, const EntityRecord&, PreviewBindings* = nullptr);
        Result<void> PublishModelEdit(const EntityRecord&, const EntityRecord&);
        Result<void> ApplyRuntimeTransform(EntityRenderId, const EditorTransformValue&);
        Result<void> EnsurePaused() const;
        Result<void> PublishBodyEdit(const EntityRecord&, Edit);

        Descriptor project_;
        EngineContext& context_;
        SceneContents contents_;
        std::unique_ptr<SceneRenderResources> resources_;
        std::unique_ptr<Providers> providers_;
        std::unique_ptr<Runtime> runtime_;
        std::unique_ptr<History> history_;
        bool poseConflict_{};
        std::string diskBytes_;
        std::uint64_t revision_ = 1, savedRevision_ = 1, nextRevision_ = 2, skyGeneration_{};
        std::uint64_t postRevision_{},postSourceRevision_{};
    };
}
