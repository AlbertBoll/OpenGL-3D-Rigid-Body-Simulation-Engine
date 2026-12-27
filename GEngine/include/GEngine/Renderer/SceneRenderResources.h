#pragma once

#include "Scene/RenderState.h"
#include "Mesh/AsyncMesh.h"
#include "Mesh/GeometryTemplates.h"
#include <string_view>
#include <variant>

namespace GEngine
{
    class EngineContext;
    struct SceneShaderRecipe;
    class _Entity;
    class _Scene;
    // Each diffuse provider has three reflection variants, for each direct
    // kernel and each lightmap state. Only requested receivers are linked.
    enum class ReflectionReceiver { None, Depth, Radiance };
    enum class LightmapLayout {
        None, Dense, Sparse, Cells, Spatial,
        SurfaceSpatial, SurfaceRegions, SurfaceSparse,
        SurfaceOpponent, SurfaceOpponentPanels, SurfaceSparsePanels,
        EmissiveSurface, EmissiveSurfaceReflections, AnalyticIndirect, PagedAnalytic, MixedSurface, Count
    };
    enum class IndirectReceiver { LocalProbe, DirectionalField, ClassifiedCells,
                                  Count=18u*static_cast<unsigned>(LightmapLayout::Count) };
    constexpr LightmapLayout LayoutOf(IndirectReceiver kind)
    {
        return static_cast<LightmapLayout>(static_cast<unsigned>(kind)/18u);
    }
    constexpr bool UsesDirectionalLightmap(IndirectReceiver kind) { return LayoutOf(kind)!=LightmapLayout::None; }
    constexpr bool UsesSparseLightmap(IndirectReceiver kind) {
        return LayoutOf(kind)==LightmapLayout::MixedSurface || LayoutOf(kind)==LightmapLayout::PagedAnalytic ||
               (LayoutOf(kind)>=LightmapLayout::Sparse && LayoutOf(kind)<=LightmapLayout::EmissiveSurfaceReflections);
    }
    constexpr bool UsesSurfaceLighting(IndirectReceiver kind) {
        return LayoutOf(kind)==LightmapLayout::MixedSurface ||
               (LayoutOf(kind)>=LightmapLayout::SurfaceSpatial && LayoutOf(kind)<=LightmapLayout::EmissiveSurfaceReflections);
    }
    constexpr bool UsesLightmapCells(IndirectReceiver kind) { return LayoutOf(kind)==LightmapLayout::Cells; }
    constexpr IndirectReceiver WithDirectionalLightmap(IndirectReceiver base,LightmapLayout layout)
    {
        return static_cast<IndirectReceiver>(static_cast<unsigned>(base)%18u+18u*static_cast<unsigned>(layout));
    }
    constexpr IndirectReceiver WithDirectionalLightmap(IndirectReceiver base,bool enabled,bool sparse=false,bool cells=false)
    {
        return WithDirectionalLightmap(base,!enabled ? LightmapLayout::None : !sparse ? LightmapLayout::Dense :
                                       cells ? LightmapLayout::Cells : LightmapLayout::Sparse);
    }
    constexpr IndirectReceiver LightingReceiver(IndirectReceiver diffuse,ReflectionReceiver reflection,bool correlatedDirect)
    {
        return static_cast<IndirectReceiver>(static_cast<unsigned>(diffuse)+3u*static_cast<unsigned>(reflection)+(correlatedDirect?9u:0u));
    }
    constexpr IndirectReceiver DiffuseReceiver(IndirectReceiver kind)
    {
        return static_cast<IndirectReceiver>(static_cast<unsigned>(kind)%3u);
    }
    constexpr ReflectionReceiver ReflectionFor(IndirectReceiver kind)
    {
        return static_cast<ReflectionReceiver>((static_cast<unsigned>(kind)/3u)%3u);
    }
    constexpr bool UsesReflectionDepth(IndirectReceiver kind) { return ReflectionFor(kind)!=ReflectionReceiver::None; }
    constexpr bool UsesCorrelatedDirect(IndirectReceiver kind) { return static_cast<unsigned>(kind)%18u>=9u; }
    enum class SceneAssignmentError;
    struct SceneAssignmentChange;
    namespace Manager
    {
        class ShapeManager;
    }

    enum class SceneResourceCode
    {
        Allocation,
        MissingShape,
        UnsupportedShape,
        InvalidMaterial,
        InvalidEntity,
        PublicationBusy,
        TemplateCapacity,
        ReloadBusy,
        ReloadStale,
        ReloadCancelled,
        ReloadSchema
    };
    enum class GeometryAuthoringCode
    {
        Allocation, SourceUnavailable, SourceVersionMismatch, SourceCapacity,
        InvalidEntity, MissingTransform, InvalidBounds, EmptyBounds,
        InvalidDimensions, DegenerateExtent, InvalidScale, UnsupportedLayout,
        InvalidBasis, GeometryNotUnique, OwnershipUnavailable,
        LiveScaleBinding, ScaleCallbackUnsupported
    };
    using SceneResourceCause =
        std::variant<SceneResourceCode, GeometryAuthoringCode, SceneAssignmentError, PlatformError, MeshError,
                     GpuMeshError, GeometryTemplates::Error, Asset::RegistryError,
                     Asset::ShaderError, Asset::TextureError, Asset::SamplerError,
                     MaterialDeclarationError, MaterialInstanceError>;
    struct SceneResourceError
    {
        std::string operation;
        SceneResourceCause cause;
    };
    // Terminal application diagnostics retain the domain/code and original details.
    std::string DescribeSceneResourceError(const SceneResourceError&);

    enum class SceneMaterialKind
    {
        Lit,
        Helper,
        PointLight,
        Sky,
        Unlit
    };
    struct ScenePipeline
    {
        Asset::PipelineHandle pipeline;
        SceneMaterialKind kind;
        float lineWidth = 1.f;
        // Lit coverage uses albedoMap alpha and u_tiling in every raster pass.
        float opacity = 1.f;
        bool typedMaterial = false;
    };
    struct LocalProbeReceiver
    {
        Asset::ShaderProgramHandle materialProgram;
        Asset::ShaderProgram shader;
    };
    struct SceneMaterialDesc
    {
        SceneMaterialKind kind = SceneMaterialKind::Lit;
        std::span<const MaterialParameterDecl> parameters;
        std::span<const MaterialTextureAssignment> textures;
        bool doubleSided = false;
        float lineWidth = 1.f;
        AlphaMode alpha = AlphaMode::Opaque;
        float alphaCutoff = .5f, opacity = 1.f;
        TransparentBlend transparentBlend = TransparentBlend::StraightAlpha;
    };

    // Semantic authoring over the existing material-instance identity and owner.
    using MaterialHandle = Asset::MaterialInstanceHandle;
    enum class MaterialKind { Standard, Unlit, Masked, Transparent, Debug };
    enum class TextureMappingMode { UV, Triplanar };
    enum class MaterialTextureSemantic { BaseColor, Normal, Metallic, Roughness, AO, Emissive };
    enum class NormalMapConvention { NegativeY, PositiveY };
    struct TriplanarProjectionScale
    {
        float value = 1.f; // Repeats per mesh-local length unit; [0.001, 1024].
        bool operator==(const TriplanarProjectionScale&) const = default;
    };
    struct TriplanarBlendSharpness
    {
        float value = 4.f; // [1, 8].
        bool operator==(const TriplanarBlendSharpness&) const = default;
    };
    // Applied after texture filtering in scene-linear space. Transmission
    // replaces the same fraction of the entire reflecting closure.
    struct SurfaceResponse
    {
        std::array<float,3> colorGain{1,1,1};
        float colorCeiling=1, roughnessBias=0, roughnessFloor=0;
        float sheen=0, sheenRoughness=.5f, diffuseTransmission=0;
        bool operator==(const SurfaceResponse&) const = default;
    };
    struct MaterialAuthoringDesc
    {
        MaterialKind kind = MaterialKind::Standard;
        std::array<float, 4> baseColor{1, 1, 1, 1};
        float metallic = 0.f, roughness = 1.f, normalStrength = 1.f, aoStrength = 1.f;
        std::array<float, 3> emissive{0, 0, 0}, dielectricReflectance{.04f, .04f, .04f};
        float opacity = 1.f, alphaCutoff = .5f;
        std::array<float, 2> uvTiling{1, 1};
        TextureMappingMode mapping = TextureMappingMode::UV;
        TriplanarProjectionScale projectionScale;
        TriplanarBlendSharpness blendSharpness;
        NormalMapConvention normalConvention = NormalMapConvention::NegativeY;
        bool doubleSided = false;
        TransparentBlend blend = TransparentBlend::StraightAlpha;
        // Semantic ordinal above. Empty slots use shader constants, not new images.
        // Metallic/roughness are scalar values when unbound, factors when bound.
        std::array<std::optional<MaterialTextureValue>, 6> textures{};
        // Metallic, roughness and occlusion respectively. R/G/B/A are 0/1/2/3.
        std::array<std::uint8_t, 3> scalarChannels{};
        bool useMeshTangents=false;
        std::optional<SurfaceResponse> response;
        bool operator==(const MaterialAuthoringDesc&) const = default;
    };
    struct MaterialAuthoringWork
    {
        std::uint64_t programCreations = 0, clones = 0, publications = 0;
        std::size_t templates = 0;
    };
    struct SceneShaderWork
    {
        std::size_t programs = 0;
        std::uint64_t cacheHits = 0, cacheMisses = 0, packingPasses = 0;
    };
    struct ShaderReloadTicket
    {
        MaterialHandle target;
        std::uint64_t serial = 0;
        bool operator==(const ShaderReloadTicket&) const = default;
    };
    enum class ShaderReloadState { Idle, Prepared, Applied, Cancelled, Stale, Failed };
    struct ShaderReloadStatus
    {
        ShaderReloadState state = ShaderReloadState::Idle;
        ShaderReloadTicket ticket;
        std::size_t materials = 0;
        bool changed = false;
    };

    struct GeometryIdentity
    {
        Asset::MeshHandle handle;
        std::uint64_t revision = 0;
        LocalBounds bounds;
    };
    // Immutable owner-lifetime borrow. Views/frames are consumers, never Entity owners.
    // Source storage does not move or retire before this resource owner's teardown.
    struct GeometrySourceView
    {
        GeometryIdentity geometry;
        const MeshAsset* source = nullptr;
    };
    struct GeometryOwnership
    {
        std::uint64_t entityOwners = 0;
        bool canonicalCachePinned = false;
        bool IsUnique() const { return entityOwners == 1 && !canonicalCachePinned; }
    };
    enum class GeometryOperation { MakeUnique, Regenerate, Bake };
    struct GeometryChange
    {
        GeometryOperation operation;
        bool changed = false;
        GeometryIdentity previous, geometry;
        std::uint64_t assignmentRevision = 0;
        Math::Vec3f localScale{1.f};
    };
    struct ObjectDimensions
    {
        GeometryIdentity geometry;
        BoundsStatus status = BoundsStatus::Unavailable;
        std::array<double, 3> dimensions{};
        Math::Vec3f localScale{1.f};
    };
    struct ObjectDimensionsChange
    {
        bool changed = false;
        ObjectDimensions value;
    };
    // CPU snapshot calculations; these do not establish registry liveness/ownership.
    std::expected<ObjectDimensions, GeometryAuthoringCode>
        MeasureObjectDimensions(const GeometryIdentity&, const Math::Vec3f&);
    std::expected<Math::Vec3f, GeometryAuthoringCode>
        ResolveDimensionScale(const ObjectDimensions&, const std::array<double, 3>&);
    // CPU preparation only: positive local scale, no publication/identity/assignment.
    std::expected<MeshAsset, SceneResourceError>
        BakeAuthoredGeometry(const MeshAsset&, const Math::Vec3f&);
    struct GeometryAuthoringLimits
    {
        // Lower limits admit bounded failure checks. Defaults are the reviewed policy.
        std::size_t independentSources = 64;
        std::size_t independentPayloadBytes = 64 * 1024 * 1024;
    };
    struct GeometryAuthoringWork
    {
        std::uint64_t ownershipQueries = 0, ownershipKeyComparisons = 0;
        std::uint64_t ownerAdditions = 0, ownerRemovals = 0;
        std::size_t sourceRecords = 0, sourcePayloadBytes = 0;
        std::size_t independentSources = 0, independentPayloadBytes = 0;
        std::size_t peakTemporaryBytes = 0;
    };
    struct MaterialRegistryLimits
    {
        // Independent bounds for focused failure fixtures; defaults are unchanged.
        Asset::AssetRegistryLimits programs{};
        Asset::AssetRegistryLimits materials{};
    };

    // Bounded application resource publisher. The root outlives this owner; scenes
    // (including their presentation caches) and all frames retire before it. All
    // creation occurs at the serial publication safe point, outside FrameAccess.
    // This adapter exports the existing shapes' CPU data; it never reads GPU data.
    class SceneRenderResources final
    {
    public:
        static std::expected<std::unique_ptr<SceneRenderResources>, SceneResourceError>
        Create(EngineContext&, GeometryAuthoringLimits = {}, Asset::AssetRegistryLimits meshLimits = {},
               MaterialRegistryLimits = {}, bool preferCompact = false);
        ~SceneRenderResources();
        SceneRenderResources(const SceneRenderResources&) = delete;
        SceneRenderResources& operator=(const SceneRenderResources&) = delete;
        std::expected<Asset::MeshHandle, SceneResourceError> PublishShape(std::string_view);
        std::expected<Asset::MeshHandle, SceneResourceError>
        PublishGeometry(const GeometryTemplates::Request&);
        std::uint64_t AuthoredMeshUploads() const {return m_AuthoredMeshUploads;}
        std::expected<GeometryIdentity, SceneResourceError> PublishProjectMesh(MeshAsset);
        std::expected<void, SceneResourceError> RetireProjectMesh(Asset::MeshHandle);

        // Project images use the shared registry and may retire with a reader.
        // A registry owned by the scene itself must first be quiescent.
        // At the GPU boundary, collect previously retired shared versions and
        // verify the remaining scene-local registry graph before teardown.
        bool PrepareRetirement();

        // Suspended meshes retain their exact CPU source and logical handle.
        // Shared arena pages and externally revised meshes stay charged.
        struct MeshResidency
        {
            Asset::MeshHandle handle;
            std::uint64_t revision{}, bytes{};
        };
        std::optional<MeshResidency> ReconstructableMesh(Asset::MeshHandle);
        std::expected<bool, SceneResourceError> SuspendMesh(const MeshResidency&);
        std::expected<void, SceneResourceError> RestoreMesh(const MeshResidency&);
        std::expected<GeometrySourceView, SceneResourceError> GeometrySource(Asset::MeshHandle) const;
        std::expected<GeometryOwnership, SceneResourceError> GeometryOwners(Asset::MeshHandle) const;
        std::expected<GeometryIdentity, SceneResourceError> CloneGeometry(Asset::MeshHandle);
        std::expected<GeometryChange, SceneResourceError> MakeGeometryUnique(_Entity);
        std::expected<ObjectDimensions, SceneResourceError> Dimensions(_Entity) const;
        std::expected<ObjectDimensionsChange, SceneResourceError>
            SetDimensions(_Entity, const std::array<double, 3>&);
        std::expected<GeometryChange, SceneResourceError>
            RegenerateGeometry(_Entity, const GeometryTemplates::Request&);
        std::expected<GeometryChange, SceneResourceError> BakeGeometry(_Entity);
        GeometryAuthoringWork GeometryWork() const;
        // Existing box/convex physics startup still reads legacy CPU Geometry.
        // Preserve that input privately; neither extraction nor submission reads it.
        std::expected<void, SceneResourceError> AttachPhysicsShape(_Entity&, std::string_view);
        std::expected<Asset::MaterialInstanceHandle, SceneResourceError>
        PublishMaterial(const SceneMaterialDesc&);
        std::expected<MaterialHandle, SceneResourceError> CreateMaterial(const MaterialAuthoringDesc&);
        // A null handle means the required standard program is still preparing.
        // This resource belongs to the registry, never to a project asset cache.
        std::expected<MaterialHandle, SceneResourceError> NeutralPreviewMaterial();
        static std::expected<void, SceneResourceError> ValidateMaterialFactors(const MaterialAuthoringDesc&);
        std::expected<Asset::TextureHandle, SceneResourceError> PublishProjectImage(Asset::TextureResource&&);
        std::expected<Asset::TextureHandle, SceneResourceError> PublishProjectImage(
            const Asset::TextureDesc&, std::span<const std::byte> pixels);
        std::expected<void, SceneResourceError> RetireProjectImage(Asset::TextureHandle);
        std::expected<Asset::TextureView,SceneResourceError> ProjectImageView(Asset::TextureHandle);
        bool CanSuspendImage(Asset::TextureHandle, std::uint64_t revision) const;
        // Exchange only a private version with no other document owner, reader or GPU fence.
        std::expected<bool,SceneResourceError> ExchangePrivateImage(Asset::TextureHandle,std::uint64_t revision,Asset::TextureResource&);
        std::expected<void, SceneResourceError> RetainProjectImage(const SceneRenderResources&, Asset::TextureHandle);
        std::expected<void, SceneResourceError> PrepareProjectImageBorder(Asset::TextureHandle);
        // Explicit advanced entry: opaque, unlit, non-shadow-casting material using
        // the same packed submission and exact-version resources as ordinary materials.
        std::expected<MaterialHandle, SceneResourceError>
            CreateMaterial(const MaterialShaderDescription&, Asset::ShaderVariantKey = {});
        std::expected<std::span<const Asset::ShaderReflection>, SceneResourceError>
            ShaderInterface(const MaterialShaderDescription&, Asset::ShaderVariantKey = {}) const;
        SceneShaderWork ShaderWork() const noexcept { return m_ShaderWork; }
        // Prepare at most one linked variant in this call. Only authored probe scenes request it.
        std::expected<bool, SceneResourceError> PrepareMaterialPrograms(const MaterialAuthoringDesc&, bool primary=true);
        std::expected<bool, SceneResourceError> PrepareMaterialPrograms(const MaterialShaderDescription&,
                                                                       Asset::ShaderVariantKey);
        std::expected<bool, SceneResourceError> PrepareLocalProbeReceivers(IndirectReceiver kind=IndirectReceiver::LocalProbe,
                                                                          bool incremental=false);
        std::span<const LocalProbeReceiver> LocalProbeReceivers(IndirectReceiver kind=IndirectReceiver::LocalProbe) const noexcept
        {
            const auto index=static_cast<size_t>(kind);
            return m_LocalProbeReady[index] ? std::span<const LocalProbeReceiver>(*m_LocalProbeReceivers[index])
                                         : std::span<const LocalProbeReceiver>{};
        }
        // Reload the complete current custom-program group, including clones.
        // Preparation and cancellation are context-thread operations. Publication
        // validates the captured group and retains every old exact frame version.
        std::expected<ShaderReloadTicket, SceneResourceError> PrepareShaderReload(
            MaterialHandle, const MaterialShaderDescription&, Asset::ShaderVariantKey = {});
        std::expected<ShaderReloadStatus, SceneResourceError> CommitShaderReload(ShaderReloadTicket);
        std::expected<void, SceneResourceError> CancelShaderReload(ShaderReloadTicket);
        std::expected<ShaderReloadStatus, SceneResourceError> ReloadShader(
            MaterialHandle, const MaterialShaderDescription&, Asset::ShaderVariantKey = {});
        ShaderReloadStatus ReloadStatus() const noexcept { return m_ReloadStatus; }
        std::expected<bool, SceneResourceError> SetMaterialParameter(
            MaterialHandle, std::string_view, MaterialParameterValue);
        std::expected<MaterialAuthoringDesc, SceneResourceError> DescribeMaterial(MaterialHandle) const;
        std::expected<bool, SceneResourceError> EditMaterial(MaterialHandle, const MaterialAuthoringDesc&);
        std::expected<void, SceneResourceError> ReplaceProjectMaterials(
            std::span<const std::pair<MaterialHandle, MaterialAuthoringDesc>>);
        std::expected<MaterialHandle, SceneResourceError> CloneMaterial(MaterialHandle);
        std::expected<bool, SceneResourceError> SetMaterialTexture(
            MaterialHandle, MaterialTextureSemantic, std::optional<MaterialTextureValue>);
        MaterialAuthoringWork MaterialWork() const noexcept { return m_MaterialWork; }
        // Renderer admission of the retained, exact CPU source; no geometry edits.
        static bool SupportsLocalProjection(Asset::MeshHandle, std::uint64_t revision);
        // Conservative lower bound from a retained static triangle interval to the eye.
        static double TriangleBoxDistanceSquared(Asset::MeshHandle, std::uint64_t revision,
            std::size_t first, std::size_t count, const glm::mat4& world, const glm::vec3& eye);
        // Normal authoring passes CPU values/handles. These synchronous operations
        // publish only at the serial safe point; they never advance a frame.
        std::expected<SceneAssignmentChange, SceneResourceError>
        AssignRenderable(_Entity, const Component::MeshRendererComponent&);
        std::expected<MeshAuthoringMetadata, Asset::RegistryError>
            MeshMetadata(Asset::MeshHandle) const;
        std::expected<bool, SceneResourceError> SetMaterialTexture(Asset::MaterialInstanceHandle,
                                                                   std::string_view,
                                                                   MaterialTextureValue);
        std::expected<std::unique_ptr<Asset::AsyncMeshLoader>, Asset::AsyncMeshError>
            CreateMeshLoader(std::filesystem::path, Asset::AsyncMeshLimits = {});

        // Renderer/diagnostic compatibility only. FrameScheduler owns normal frame
        // preparation; application authoring uses the operations above. Root service
        // access stays in construction/legacy adapters, not in the authoring chain.
        Asset::AssetPublication& Publication() noexcept
        {
            return m_Publication;
        }
        RenderStateResources ForFrame(const Asset::AssetPublication::FrameAccess& access) const;
        // New frame packets acquire this sampler. Already prepared packets retain their own leases.
        void SetWorldTextureSampler(Asset::SamplerHandle sampler) { m_Bindings->worldSampler = sampler; }
        std::span<const ScenePipeline> Pipelines() const noexcept
        {
            return m_Roles;
        }
        MeshRegistry& Meshes() noexcept
        {
            return m_Meshes;
        }
        MaterialInstanceRegistry& Materials() noexcept
        {
            return m_Materials;
        }

    private:
        friend class _Scene;
        struct CachedProgram
        {
            // The renderer's context cache and scene cache share the exact
            // packed identity of a reloadable built-in program.
            std::shared_ptr<std::string> identity;
            bool custom = false;
            Asset::ShaderProgramHandle handle;
            std::vector<Asset::ShaderReflection> authored, packed;
            std::vector<Asset::ShaderBindingDecl> bindings;
        };
        struct CompiledProgram
        {
            Asset::ShaderProgram shader;
            CachedProgram cache;
        };
        std::expected<CompiledProgram, SceneResourceError> CompileProgram(
            const Asset::ShaderDescription&, Asset::ShaderVariantKey, const MaterialShaderDescription*,
            std::optional<unsigned> surfaceSlot = {}, const SceneShaderRecipe* = nullptr);
        std::expected<Asset::ShaderProgramHandle, SceneResourceError>
            CacheProgram(const Asset::ShaderDescription&, Asset::ShaderVariantKey = {},
                         const MaterialShaderDescription* = nullptr, std::optional<unsigned> surfaceSlot = {},
                         const SceneShaderRecipe* = nullptr);
        std::expected<MaterialHandle, SceneResourceError>
            PublishMaterial(const SceneMaterialDesc&, const MaterialShaderDescription*, Asset::ShaderVariantKey);
        std::array<CachedProgram, 64> m_ProgramCache{};
        SceneShaderWork m_ShaderWork;
        struct PreparedReload
        {
            ShaderReloadTicket ticket;
            Asset::ShaderProgramHandle previousProgram;
            std::uint64_t sourceGeneration{};
            std::size_t cacheCount = 0;
            bool newProgram = false, changed = false;
            CachedProgram cache;
            ShaderProgramRegistry::PreparedVersion program;
            std::vector<PipelineRegistry::PreparedVersion> pipelines;
            std::vector<MaterialTemplateRegistry::PreparedVersion> templates;
            std::vector<MaterialInstanceRegistry::PreparedVersion> materials;
            std::vector<MaterialInstanceView> previous;
        };
        void CollectReloadVersions();
        std::unique_ptr<PreparedReload> m_Reload;
        ShaderReloadStatus m_ReloadStatus;
        std::uint64_t m_ReloadSerial = 0;
        struct BuiltinMaterial
        {
            MaterialKind kind{};
            bool doubleSided = false;
            TransparentBlend blend{};
            Asset::MaterialTemplateHandle declaration;
            bool extendedPbr = false;
        };
        std::expected<void, SceneResourceError> PrepareMaterialTextures(const MaterialAuthoringDesc&);
        std::expected<bool, SceneResourceError> PrepareReceivers(IndirectReceiver kind, bool incremental, bool primary);
        std::expected<MaterialInstance, SceneResourceError> PrepareMaterial(const MaterialAuthoringDesc&);
        std::expected<MaterialInstance, SceneResourceError> PrepareMaterialEdit(MaterialHandle, const MaterialAuthoringDesc&);
        std::array<Asset::ShaderProgramHandle, 4> m_BuiltinPrograms{};
        Asset::ShaderProgramHandle m_OpaqueLitProgram{};
        bool m_OpaqueLitExtended{};
        bool m_HasResponseMaterials{};
        bool m_PreferCompact{};
        std::array<bool,static_cast<size_t>(IndirectReceiver::Count)> m_LocalProbeReady{};
        std::array<std::unique_ptr<std::array<LocalProbeReceiver,3>>,static_cast<size_t>(IndirectReceiver::Count)> m_LocalProbeReceivers;
        std::array<BuiltinMaterial, 20> m_BuiltinMaterials{};
        MaterialAuthoringWork m_MaterialWork;
        MaterialHandle m_NeutralPreview{};
        enum class SourceKind { Template, Legacy, Independent, Imported };
        struct SourceRecord
        {
            Asset::MeshHandle handle;
            std::uint64_t revision = 1, owners = 0;
            SourceKind kind = SourceKind::Independent;
            std::unique_ptr<MeshAsset> source;
            std::optional<bool> localProjection;
        };
        static constexpr std::size_t MaximumPayloadBytes = 8 * 1024 * 1024;
        static constexpr std::size_t MaximumTemporaryBytes = 24 * 1024 * 1024;
        SceneRenderResources(Asset::AssetPublication&, Manager::ShapeManager&, Asset::TextureRegistry&,
                             GeometryAuthoringLimits, Asset::AssetRegistryLimits, MaterialRegistryLimits);
        SourceRecord* FindSource(Asset::MeshHandle, bool ownershipQuery = false) const;
        std::expected<void, SceneResourceError> CheckSourceBudget(const MeshAsset&, SourceKind);
        std::expected<GeometryIdentity, SceneResourceError> PublishAuthored(MeshAsset, SourceKind);
        void DiscardCandidate(Asset::MeshHandle);
        std::expected<GeometrySourceView, SceneResourceError> EntityGeometry(_Entity) const;
        std::expected<void, SceneResourceError> PrepareGeometryAssignment(_Entity, std::size_t);
        void RegisterGeometryObserver(std::uint64_t);
        static SceneRenderResources* GeometryPublisher(Asset::MeshHandle);
        static bool CanAddGeometryOwner(Asset::MeshHandle);
        static bool AddGeometryOwner(Asset::MeshHandle);
        static void RemoveGeometryOwner(Asset::MeshHandle);
        static void IncompleteGeometryScene(bool entering);
        // Auxiliary routing only: existing registry domain -> publisher observer.
        // No resource identity/liveness/free list is maintained here.
        inline static thread_local std::array<SceneRenderResources*, 257> s_GeometryObservers{};
        inline static thread_local std::size_t s_IncompleteGeometryScenes = 0;
        SceneRenderResources* m_NextGeometryObserver = nullptr;
        std::uint64_t m_GeometryDomain = 0;
        GeometryAuthoringLimits m_GeometryLimits;
        mutable std::vector<SourceRecord> m_Sources;
        std::size_t m_LegacySourceCount = 0;
        std::size_t m_ImportedBudget = 0, m_ImportedBytes = 0;
        mutable GeometryAuthoringWork m_GeometryWork;
        Asset::AssetPublication& m_Publication;
        Manager::ShapeManager& m_Shapes;
        Asset::TextureRegistry& m_ProjectImageRegistry;
        // Each document holds one ownership claim per image. Frames still pin exact registry versions.
        std::vector<std::shared_ptr<Asset::TextureHandle>> m_ProjectImages;
        // Reverse destruction follows dependency order; no cached leases here.
        ShaderProgramRegistry m_Programs;
        PipelineRegistry m_Pipelines;
        MaterialTemplateRegistry m_Templates;
        MaterialInstanceRegistry m_Materials;
        std::uint64_t m_AuthoredMeshUploads{};
        MeshRegistry m_Meshes;
        std::optional<MaterialBindingResources> m_Bindings;
        std::vector<std::pair<std::string, Asset::MeshHandle>> m_SharedShapes;
        std::vector<ScenePipeline> m_Roles;
        std::array<std::pair<GeometryTemplates::Key, Asset::MeshHandle>,
                   GeometryTemplates::MaximumSharedTemplates>
            m_SharedTemplates{};
        std::size_t m_SharedTemplateCount = 0;
    };
}
