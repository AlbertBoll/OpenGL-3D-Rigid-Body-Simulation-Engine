#pragma once

// Qualification has an application-owned observer. Never compile that observer's
// imports into the ordinary shared library through an ambient CL definition.
#if (defined(GENGINE_PHASE24_OUTLINE_QUALIFICATION) || defined(GENGINE_PHASE24_COLLIDER_VALIDATION)) && !defined(GENGINE_PHASE24_ISOLATED_BUILD)
#error Phase24 qualification requires the isolated build runner; ordinary GEngine outputs must not be instrumented.
#endif
#if defined(GENGINE_PHASE24_ISOLATED_BUILD) && !defined(GENGINE_PHASE24_OUTLINE_QUALIFICATION) && !defined(GENGINE_PHASE24_COLLIDER_VALIDATION)
#error Phase24 isolated mode requires explicit qualification instrumentation.
#endif
#if defined(GENGINE_PHASE24_OUTLINE_QUALIFICATION) && defined(GENGINE_PHASE24_COLLIDER_VALIDATION)
#error Select exactly one isolated Phase24 qualification mode.
#endif
#ifdef _MSC_VER
#ifdef GENGINE_PHASE24_OUTLINE_QUALIFICATION
#pragma detect_mismatch("GEngine.Phase24BuildMode", "qualification")
#elif defined(GENGINE_PHASE24_COLLIDER_VALIDATION)
#pragma detect_mismatch("GEngine.Phase24BuildMode", "collider-qualification")
#else
#pragma detect_mismatch("GEngine.Phase24BuildMode", "ordinary")
#endif
#endif

#include "Core/FrameBuffer.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/SceneRenderResources.h"
#include "Renderer/DiffuseIrradianceSample.h"
#include "Scene/RenderEcs.h"
#include "Renderer/RenderVisibility.h"
#include <algorithm>

namespace GEngine
{
    struct EnvironmentGeneration;
    struct IrradianceField;
    struct ReflectionVisibility;
    struct DirectionalLightmap;
    struct HighFidelityLighting;
    struct LightmapDrawRange {
        EntityRenderId entity;
        unsigned submesh{},first{},triangles{};
        bool cells{};
    };
    struct LocalProbeLighting
    {
        std::shared_ptr<const EnvironmentGeneration> environment;
        std::span<const LocalProbeReceiver> receivers;
        glm::vec3 origin{},minimum{},maximum{};
        float blendDistance{},captureGain{1.f};
        bool specular{},diffuse{},boxProjection{};
        std::optional<DiffuseIrradianceSample> secondaryDiffuse;
        std::optional<DiffuseIrradianceSample> roomDiffuse;
    };
    enum class FrameStage { BeginFrame, UpdateFrameResources, FreezeFrameInputs, BuildRenderFrame, Pass };
    enum class RenderPass { DirectionalShadow, PointShadow, Picking, Opaque, Masked, Skybox,
        Transparent, Debug, Resolve, EditorUI, Present, LegacyScene,
        PickingReadback, // CPU wait/transfer timing, not a scheduled draw pass.
        SelectionDepth, SelectionMask, SelectionResolve, SelectionComposite, SelectionTotal,
        QualificationFrame, QualificationSubmission, SpotShadow, RectangleSelection,
        BloomDownsample, BloomReconstruct, BloomCompose, ToneDisplay };
    enum class PassTarget { None, DirectionalDepth, PointDepth, Picking, SceneColor, ResolvedColor, Window,
        SelectionMask, SelectionResolved, SpotDepth };
    enum class PassLoad { Load, Clear, Discard };
    enum class PassBoundary { Internal, RestoreAfterLegacy, EstablishBeforeUI, Presentation };
    enum class PassDirtyReason : std::uint32_t
    {
        None = 0, InitialContent = 1, TargetStorage = 2, SceneMembership = 4,
        Transform = 8, Mesh = 16, Material = 32, Camera = 64, Light = 128,
        ShadowSettings = 256, ExternalWrite = 512, RetryAfterFailure = 1024
    };
    constexpr PassDirtyReason operator|(PassDirtyReason a, PassDirtyReason b) noexcept
    { return static_cast<PassDirtyReason>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b)); }
    constexpr bool HasDirtyReason(PassDirtyReason reasons, PassDirtyReason reason) noexcept
    { return (static_cast<std::uint32_t>(reasons) & static_cast<std::uint32_t>(reason)) != 0; }
    struct PassDecision
    {
        RenderPass pass{};
        PassDirtyReason reasons = PassDirtyReason::None;
        bool requested = false, executed = false;
    };
    struct PassViewport { unsigned x{}, y{}, width{}, height{}; };
    // Semantic contracts consumed by the concrete backend; no native state escapes.
    // Fixed baseline: filled CCW rasterization, unit line width, [0,1] depth range,
    // lower-left/negative-one-to-one clip coordinates, linear framebuffer writes,
    // multisampling and seamless cubes on. Stencil test, user clipping, logic ops,
    // primitive restart, offsets, sample overrides and smoothing are off.
    // Material state is applied after this baseline when materialOverrides is set.
    // External callbacks must finish queries/feedback and return on their context;
    // bindings are established by each draw backend, never inherited cache entries.
    struct RenderPassDesc
    {
        RenderPass pass{};
        PassTarget input = PassTarget::None, output = PassTarget::None;
        PassTarget secondaryInput = PassTarget::None;
        PassLoad colorLoad = PassLoad::Load, depthLoad = PassLoad::Load;
        PassLoad stencilLoad = PassLoad::Load;
        PassViewport viewport;
        bool scissor = false, depthTest = false, depthWrite = false, colorWrite = true, stencilWrite = false;
        DepthCompare depthCompare = DepthCompare::Less;
        bool blend = false;
        bool materialOverrides = false; // Validated semantic pipeline state, applied per draw.
        CullMode cull = CullMode::None;
        PassBoundary boundary = PassBoundary::Internal;
    };
    struct FrameEvent { FrameStage stage; RenderPass pass{}; RenderPassDesc contract; };
    struct FrameTrace
    {
        std::array<FrameEvent, 32> events{};
        std::size_t count{};
        void Stage(FrameStage stage) { Asset::AssetDetail::RequireInvariant(count < events.size()); events[count++] = {stage}; }
        void Pass(const RenderPassDesc& pass) { Asset::AssetDetail::RequireInvariant(count < events.size()); events[count++] = {FrameStage::Pass, pass.pass, pass}; }
        std::span<const FrameEvent> Events() const { return {events.data(), count}; }
    };
    class RenderTarget;
    class PointShadowFrameBuffer;
    class CascadeShadowFrameBuffer;
    class MousePickFrameBuffer;

    enum class SubmissionCode { Allocation, Context, Driver, InvalidCamera, InvalidTarget,
        UnsupportedLights, UnsupportedPipeline, InvalidDraw, InvalidShadowSettings };
    using SubmissionCause = std::variant<SubmissionCode, PlatformError, Asset::ShaderError, GpuMeshError,
        FramebufferError, Asset::TextureError, Asset::SamplerError, RenderEcsError, VisibilityError>;
    struct SubmissionError { std::string operation; SubmissionCause cause; };
    std::string DescribeSubmissionError(const SubmissionError&);
    struct RectangleSelectionRequest
    {
        std::uint64_t serial{};
        PassViewport pixels; // Framebuffer bottom-left, clipped half-open rectangle.
        bool through{};
    };
    struct RectangleSelectionResult {std::uint64_t serial{};std::vector<EntityRenderId> entities;std::size_t draws{};};
    // A submission-owned upload may be reused across cameras. The producer keeps
    // these world-space values immutable during Submit and changes the revision
    // whenever vertex contents or membership change.
    struct RetainedDepthLines
    {
        struct Vertex { glm::vec3 position; glm::vec4 color; };
        struct Run { std::size_t endVertex{}; float width{1.f}; };
        std::span<const Vertex> vertices;
        std::array<Run,3> runs{};
        std::uint64_t revision{};
    };
    struct FrameSubmissionDesc
    {
        RenderTarget& color;
        const MousePickFrameBuffer& picking;
        const PointShadowFrameBuffer& pointShadow;
        const CascadeShadowFrameBuffer& cascadeShadow;
        std::span<const ScenePipeline> pipelines;
        std::span<const float> cascadeSplits;
        float cameraFov = glm::radians(45.f), cameraAspect = 1.f;
        float cameraNear = .1f, cameraFar = 1000.f;
        float pointNear = .1f, pointFar = 100.f;
        // Requests a current picking image/readback, independently of image dirtiness.
        // A repeated request may reuse the image and rebuild its matching CPU table.
        bool pickingEnabled = true;
        // Serial fallback/reference uses the same sorted immutable frame.
        bool instancingEnabled = true;
        // Conservative shadow relevance; false retains the broadcast reference.
        bool shadowCullingEnabled = true;
        // Empty selection/hover means no outline work. Identities resolve only
        // against this immutable frame; no scene access or picking request.
        EntityRenderId selectedEntity;
        glm::vec2 selectionPixelsPerDip{1.f};
        // Full presentation selection; the legacy identity remains the active mesh.
        // Caller storage is borrowed only for synchronous Submit. Oversize input fails.
        static constexpr std::size_t SelectionCapacity = 4096;
        std::span<const EntityRenderId> selectedEntities;
        std::span<const EntityRenderId> editorHiddenEntities; // Sorted; Scene View only, never shadow membership.
        bool SceneVisible(EntityRenderId id) const noexcept
        { return !std::binary_search(editorHiddenEntities.begin(),editorHiddenEntities.end(),id); }
        std::optional<RectangleSelectionRequest> rectangleSelection; // One gesture, never a steady-state pass.
        bool measureSubmission = false; // Opt-in existing PassTiming owner; no query when false.
        EntityRenderId hoveredEntity; // Transient presentation only; selection always wins.
        // Optional background for an Editor view, borrowed for synchronous submission.
        const glm::vec4* backgroundColor{};
        bool solidPickOcclusion{}; // Visible opaque/masked solids without a pick ID still occlude the Editor image.
        const glm::vec3* gradientTop{}; // Optional two-color scene background. Bottom comes from backgroundColor.
        bool hideSkybox{};
        float skyDegrees{},skyIntensity=1.f;
        bool projectSkySrgb{};
        bool texelScaledPointShadows{}; // Project view opts into a face-texel footprint for radial depth comparison.
        bool sortedSelection{}; // Caller supplies selectedEntities in EntityRenderId order.
        bool smoothPunctualFalloff{}; // Authored light ranges control illumination independently of shadow intent.
        void* shadowOwner{};
        FramebufferResult (*ensureShadows)(void*,bool cascade,bool point){};
        // Zero selects the existing caller-owned depth targets. Project views
        // supply their effective world profile and full live-generation ceiling.
        unsigned projectShadowResolution{};
        Component::LightShadowFilter shadowFilter=Component::LightShadowFilter::Profile;
        std::uint64_t shadowByteBudget{}, externalShadowBytes{};
        bool retainShadowDepth{}; // A consumer retaining this submission's depth and matrices.
        // Sorted draw IDs can belong to the same authored model. Zero is unselected.
        // A nonzero revision covers the selected set and its authored mapping,
        // including one model with several parts. Zero opts out of coverage reuse.
        std::span<const std::uint16_t> selectedOwners;
        std::uint64_t selectedOwnersRevision{};
        EntityRenderId auxiliaryView{}; // Optional transient owner of independent picking and outline history.
        std::shared_ptr<const EnvironmentGeneration> environmentLighting;
        float iblIntensity{1.f};
        bool localDiffuseBounce{};
        std::optional<LocalProbeLighting> localProbe;
        std::shared_ptr<const IrradianceField> irradianceField;
        std::shared_ptr<const ReflectionVisibility> reflectionVisibility;
        std::shared_ptr<const DirectionalLightmap> directionalLightmap;
        std::shared_ptr<const HighFidelityLighting> highFidelity;
        float lightmapFallbackSkyScale{1.f};
        std::span<const LightmapDrawRange> lightmapDraws;
        std::span<const LocalProbeReceiver> lightmapReceivers;
        std::span<const LocalProbeReceiver> cellLightmapReceivers;
        bool reflectionGeometryCurrent=true;
        // Proven procedural boxes only. Resolve the live pose and shadow
        // eligibility from the same immutable frame as the normal shadow pool.
        std::span<const EntityRenderId> movingShadowBoxes;
        std::span<const LocalProbeReceiver> fieldReceivers;
        bool showUnsupportedIrradiance{};
        const RetainedDepthLines* depthLines{}; // Alternative to frame.DebugLines() for this submission.
        bool reserveOverlay{}; // Primary opening preview, awaiting the first Editor grid draw.
        bool previewBaseColor{}; // Explicit Editor diagnostic. Never a lighting provider.
        bool preferCompact{}; // Per-project preference. Submission still validates the field, hardware and memory.
        // Optional, borrowed only during an Editor trial. Continue to draw
        // the complete forward view until the selected replay is ready.
        struct OpeningPrograms {
            bool pending{};
            std::string failure;
        };
        OpeningPrograms* openingPrograms{};
        unsigned SelectionClass(EntityRenderId entity, unsigned* owner=nullptr) const noexcept
        {
            if (!entity) return 0;
            if (entity == selectedEntity && (!owner || selectedOwners.empty())) return 1;
            if(sortedSelection){
                const auto slot=std::lower_bound(selectedEntities.begin(),selectedEntities.end(),entity);
                if(slot!=selectedEntities.end() && *slot==entity){
                    if(owner && !selectedOwners.empty())*owner=selectedOwners[slot-selectedEntities.begin()];
                    return entity==selectedEntity?1:2;
                }
            }else for (const auto selected : selectedEntities) if (entity == selected) return 2;
            if (entity == selectedEntity) return 1;
            if (entity == hoveredEntity) return 3;
            return 0;
        }
    };
    inline constexpr std::size_t MinimumRenderInstances = 4;
    struct ShadowCasterStats
    {
        // candidates = visible + culled; conservative is a subset of visible.
        // submittedCasters is zero for a reused pass, otherwise equals visible.
        std::size_t candidates{}, visible{}, culled{}, conservative{}, submittedCasters{};
    };
    struct ShadowVisibilityStats
    {
        EntityRenderId light;
        std::size_t layerCount{};
        ShadowCasterStats total; // Union: a caster appears at most once per light.
        std::array<ShadowCasterStats,6> layers{}; // Cascades or cube faces.
    };
    // Three resolution pages can be sampled concurrently within the GL 4.5 fragment
    // sampler budget. Each page owns two independently leased depth layers.
    inline constexpr unsigned SpotShadowPageBindings=3, SpotShadowPageLayers=2;
    inline constexpr unsigned MaxViewSpotShadows=SpotShadowPageBindings*SpotShadowPageLayers;
    // Result of the actual submission, independent of the document request.
    // Pending means that the GPU has not confirmed the new field yet.
    enum class LocalDiffuseState { Off, Pending, Active, Fallback };
    enum class MixedReflectionState : unsigned char {
        Off, Forward, PreparingHybrid, PreparingQueue, Hybrid, Queued, HybridFallback, QueueFallback
    };

    struct FrameSubmissionStats
    {
        struct OwnedShadow
        {
            EntityRenderId light, view;
            FramebufferStorageHandle generation;
            std::array<glm::mat4,6> matrices{};
            unsigned layers{}, dirtyMask{}, resolution{};
            Component::LightShadowFilter filter{};
            unsigned firstLayer{};
            ShadowVisibilityStats visibility;
            std::shared_ptr<const FrameBuffer> retainedDepth;
        };
        // Directional and Point keep their historical slot indices. The Spot
        // prefix is dense and bounded by the separately bound depth pages.
        std::array<OwnedShadow,4+MaxViewSpotShadows> ownedShadows;
        std::uint64_t shadowPoolBytes{};
        struct Lighting {
            unsigned shadowDirections{},shadowPoints{},shadowSpots{};
            unsigned stationaryPoints{},movingShadowBoxes{},stationaryBoxPairs{};
            bool sceneReturn{};
            bool completeReceiver{},profileReceiver{},compactReceiver{};
            std::size_t directional{},local{},tileBytes{},recordUploadBytes{},assignmentUploadBytes{},materialUploadBytes{};
            bool tiled{},recordsReused{},assignmentReused{},materialsReused{};
            MixedReflectionState mixedReflections{};
            LocalDiffuseState localDiffuse{};
            const char* localDiffuseReason{}; // Static lifetime, only for fallback.
        } lighting;
        std::size_t shadowDraws{}, pickDraws{}, colorDraws{}, helperDraws{}, skyDraws{};
        std::size_t opaqueDraws{}, maskedDraws{}, transparentDraws{};
        // Existing draw fields count logical items; these count actual API draws.
        std::size_t submittedDrawCalls{}, instancedDrawCalls{}, submittedInstances{};
        std::uint64_t submittedTriangles{}; // Issued scene passes, including repeated shadow and selection draws.
        VisibilityStats visibility;
        std::array<ShadowVisibilityStats,3> shadowVisibility; // Directional, point, spot.
        FrameTrace trace;
        // Directional shadow, point shadow, picking; includes deferred/clean passes.
        std::array<PassDecision, 4> decisions{}; // Spot appended; historical indices retained.
        std::size_t selectionDrawCalls{}, selectionPasses{}, selectionScratchBytes{};
        std::size_t selectionActiveDraws{}, selectionSecondaryDraws{}, selectionCurrentScratchBytes{}, selectionScratchAllocations{};
        std::size_t selectionHoverDraws{};
        bool selectionSharedVisibility = false; // True only for an active shared-depth/stencil outline.
        std::size_t rectangleSelectionDraws{},rectangleQueryAllocations{};
        PassViewport selectionRegion;
    };
    // Serial owner-context submission only. All scene/resource reads are complete
    // before entry; only immutable frame leases and retained targets are consumed.
    // Supports one directional, one point and one spot light.
    // Additional lights return a typed capability error before drawing.
    // No ECS/manager access or publication occurs. Visibility and explicit pass
    // contracts consume the same immutable frame, with sky before transparency.
    class FrameSubmission final
    {
    public:
        static std::expected<FrameSubmission, SubmissionError> Create();
        // Project opening admits at most one required program per owner step.
        static std::expected<FrameSubmission, SubmissionError> BeginCreate();
        std::expected<bool, SubmissionError> AdvanceCreation();
        FrameSubmission(FrameSubmission&&) noexcept;
        FrameSubmission& operator=(FrameSubmission&&) noexcept;
        ~FrameSubmission();
        FrameSubmission(const FrameSubmission&) = delete;
        FrameSubmission& operator=(const FrameSubmission&) = delete;
        std::expected<FrameSubmissionStats, SubmissionError> Submit(
            const RenderFrame&, const FrameSubmissionDesc&, EntityPickTable&);
        void PrepareProjectLightView(FrameCamera&) const noexcept;
        void RetireEditorDepthLines();
        static RenderPassDesc DescribePass(RenderPass, const FrameSubmissionDesc&);
        // Poll only returns completed queries; never waits for GPU work or reads pixels.
        std::expected<std::optional<RectangleSelectionResult>,SubmissionError> PollRectangleSelection();
        void CancelRectangleSelection() noexcept;
        // This submitter owns cached target contents. External writes (including
        // another submitter) must notify it before reuse. Resizes detect themselves.
        void InvalidatePassContents() noexcept;
        // Forget the previous camera's lighting decisions at a view cut.
        // Keep depth allocations and all their current ownership charges.
        void ResetViewHistory() noexcept;
        // Release only value caches for retired secondary directional targets.
        void RetireCameraCaches() noexcept;
        std::uint64_t ReclaimViewportShadowBytes(EntityRenderId view,std::uint64_t requested) noexcept;
        void RetireSceneShadowDepths(std::uint64_t registry) noexcept;
        void RetireSceneViewCaches(std::uint64_t registry) noexcept;
        void RetireEditorView(EntityRenderId) noexcept;
        static std::size_t NewSpotPageBytes(const Component::RenderLightComponent&) noexcept;
        static std::size_t ProjectShadowBytes(const Component::RenderLightComponent&, unsigned worldResolution) noexcept;
        unsigned AllocatedSpotShadowWidth() const noexcept;
        std::expected<void, SubmissionError> PrepareSelectionPrograms(bool multisample,bool sharedDepth,bool multiple);
        std::expected<bool, SubmissionError> AdvanceSelectionPrograms(bool multisample,bool sharedDepth,bool multiple);
        std::expected<void, SubmissionError> PrepareSpotShadowTarget(const SpotShadowSettings&);
        std::expected<void, SubmissionError> ReserveProjectSpot(EntityRenderId,const Component::RenderLightComponent&,
            std::uint64_t byteBudget,std::uint64_t externalBytes);
        std::expected<void, SubmissionError> ReserveProjectShadow(EntityRenderId,const Component::RenderLightComponent&,
            EntityRenderId view,unsigned worldResolution,std::uint64_t byteBudget,std::uint64_t externalBytes,
            bool stageQuality=false);
        // Pair staged reservations with the viewport target transaction.
        void FinishShadowQuality(bool publish) noexcept;
    private:
        FrameSubmission() = default;
        struct Storage;
        std::unique_ptr<Storage> m_Storage;
    };
#ifdef GENGINE_PHASE24_OUTLINE_QUALIFICATION
    // Qualification-only entry points, identically instrumented in the archived
    // C05 control and revised builds. No production observer service is introduced.
    class PassTiming;
    struct ScheduledFrameStats;
    namespace Phase24Qualification
    {
        void WorkBegin() noexcept;
        void Pacing(bool begin) noexcept;
        void WorkEnd(bool success) noexcept;
        void CollectTimings(const PassTiming&) noexcept;
        void CollectSubmission(const ScheduledFrameStats&) noexcept;
    }
#endif
}
