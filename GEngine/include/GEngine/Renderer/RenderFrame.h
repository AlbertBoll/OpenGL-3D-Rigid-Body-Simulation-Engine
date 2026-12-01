#pragma once

#include "Component/RenderComponents.h"
#include "Camera/CameraSnapshot.h"
#include "Mesh/GpuMesh.h"
#include "Material/MaterialBinding.h"
#include <glm/glm.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <variant>
#include <type_traits>
#include <span>
#include <optional>

namespace GEngine
{
    namespace RenderCpu { struct DrawStorage; struct FrameAccess; }
    namespace RenderBackend { struct ViewLightData; }
    // CPU frame limit across all three types, independent of any shader layout.
    inline constexpr std::size_t MaxFrameLights = 256;
    struct LightShadowSettings { bool castShadows = false;
        SpotShadowSettings spot; Component::ShadowAppearance appearance; };
    // Linear nonnegative color; intensity is a positive, unitless authored multiplier
    // (no new photometric model). Positions/ranges are world-space distances. Directions
    // are normalized world-space ray directions. Revision is the scene light counter
    // for this entity; identity + revision detects changes, never a native GPU name.
    struct DirectionalLightData
    {
        EntityRenderId entity;
        std::uint64_t revision{};
        glm::vec3 direction{0,0,-1}, color{1.f};
        float intensity = 1.f;
        LightShadowSettings shadows;
        std::uint32_t layers = ~0u;
    };
    struct PointLightData
    {
        EntityRenderId entity;
        std::uint64_t revision{};
        glm::vec3 position{}, color{1.f};
        float intensity = 1.f, range = 10.f;
        LightShadowSettings shadows;
        Component::LightAttenuation attenuation;
        std::uint32_t layers = ~0u;
    };
    struct SpotLightData
    {
        EntityRenderId entity;
        std::uint64_t revision{};
        glm::vec3 position{}, direction{0,0,-1}, color{1.f};
        float intensity = 1.f, range = 10.f;
        // Half-angles from the ray axis, radians: 0 <= inner <= outer < pi.
        // Equality is a hard edge, including zero-width cones; no implicit clamping.
        float innerConeRadians = .4f, outerConeRadians = .6f;
        LightShadowSettings shadows;
        Component::LightAttenuation attenuation;
        std::uint32_t layers = ~0u;
    };
    // Renderer compatibility values. Modern callers derive these from a validated
    // CameraSnapshot; any subsequent disagreement is rejected before frame publication.
    // Legacy callers may still supply their existing presentation matrices explicitly.
    struct FrameCamera
    {
        FrameCamera() = default;
        FrameCamera(EntityRenderId identity, const glm::mat4& viewMatrix,
                    const glm::mat4& projectionMatrix, glm::vec3 position, std::uint32_t x,
                    std::uint32_t y, std::uint32_t width, std::uint32_t height,
                    std::uint32_t layers = ~std::uint32_t{0}) noexcept;
        static FrameCamera FromSnapshot(EntityRenderId, const CameraSnapshot&) noexcept;
        const CameraSnapshot* Snapshot() const noexcept
        {
            return m_Snapshot ? &*m_Snapshot : nullptr;
        }
        bool MatchesSnapshot() const noexcept;

        EntityRenderId entity;
        glm::mat4 view{1.f}, projection{1.f};
        glm::vec3 worldPosition{};
        std::uint32_t viewportX{}, viewportY{}, viewportWidth{}, viewportHeight{};
        std::uint32_t visibleLayers = ~std::uint32_t{0};
        // Project views use the authored finite cutoff. Legacy hosts retain their
        // original light model. An optional immutable seed may accelerate preparation.
        bool rangeLimitedLights{};
        std::weak_ptr<const RenderBackend::ViewLightData> previousLights;

    private:
        std::optional<CameraSnapshot> m_Snapshot;
    };

    struct DrawItem
    {
        Asset::MeshHandle mesh;
        SubmeshRange submesh;
        Asset::PipelineHandle pipeline;
        Asset::MaterialInstanceHandle material;
        glm::mat4 worldTransform{1.f};
        EntityRenderId entity;
        std::uint64_t sortKey{};
        std::size_t resources{}; // Frame-local table ordinal, never resource identity.
        std::uint32_t layers = ~std::uint32_t{0};
        bool castShadows = true, receiveShadows = true, pickable = true; // Shadow intent is intersected with the template policy.
    };

    enum class DebugDepth { Tested, Overlay };
    // A world-space line, linear RGBA, one-pixel width. No borrowed Geometry/text.
    // Default entity means an unassociated diagnostic, never a picking pixel ID.
    struct FrameDebugLine
    {
        glm::vec3 start{}, end{};
        glm::vec4 color{1.f};
        EntityRenderId entity;
        DebugDepth depth = DebugDepth::Tested;
    };

    // One-call immutable owner groups. Scene caches never retain these.
    // The wrapper preserves independent mesh ownership when a material packet is consumed.
    class FrameMeshReference final
    {
    public:
        FrameMeshReference() = default;
        explicit FrameMeshReference(std::shared_ptr<const MeshView> owner) : m_Owner(std::move(owner)) {}
        explicit operator bool() const noexcept { return m_Owner && bool(*m_Owner); }
        const GpuMesh* Get() const noexcept { return m_Owner ? m_Owner->Get() : nullptr; }
        const GpuMesh* operator->() const noexcept { return Get(); }
        const GpuMesh& operator*() const { return **m_Owner; }
        Asset::MeshHandle Identity() const noexcept { return m_Owner ? m_Owner->Identity() : Asset::MeshHandle{}; }
        std::uint64_t Revision() const noexcept { return m_Owner ? m_Owner->Revision() : 0; }
        const std::shared_ptr<const MeshView>& Owner() const noexcept { return m_Owner; }
    private:
        std::shared_ptr<const MeshView> m_Owner;
    };
    using FrameMaterialReference = std::shared_ptr<const PreparedMaterialBinding>;

    // The builder derives identity/range from these exact ready versions. Moving a
    // prepared packet transfers its buffers; no mesh, texture or material is copied.
    class FrameResources final
    {
    public:
        FrameResources(const FrameResources&) = delete;
        FrameResources& operator=(const FrameResources&) = delete;
        FrameResources(FrameResources&&) noexcept = default;
        FrameResources& operator=(FrameResources&&) noexcept = default;
        const MeshView& Mesh() const noexcept
        {
            if (const auto* direct = std::get_if<DirectOwners>(&m_Owners)) return direct->mesh;
            const auto& shared = *std::get_if<SharedOwners>(&m_Owners);
            static const MeshView empty;
            return shared.mesh ? *shared.mesh : empty;
        }
        const PreparedMaterialBinding& Material() const noexcept
        {
            if (const auto* direct = std::get_if<DirectOwners>(&m_Owners)) return direct->material;
            return *std::get_if<SharedOwners>(&m_Owners)->material;
        }
    private:
        friend class RenderFrameBuilder;
        struct SharedOwners
        {
            std::shared_ptr<const MeshView> mesh;
            FrameMaterialReference material;
        };
        struct DirectOwners
        {
            DirectOwners(const MeshView& sourceMesh, PreparedMaterialBinding&& sourceMaterial) noexcept
                : mesh(sourceMesh), material(std::move(sourceMaterial)) {}
            MeshView mesh;
            PreparedMaterialBinding material;
        };
        static_assert(std::is_nothrow_copy_constructible_v<MeshView>
            && std::is_nothrow_move_constructible_v<PreparedMaterialBinding>
            && std::is_nothrow_move_assignable_v<PreparedMaterialBinding>);
        FrameResources() = default;
        // Exactly one owning representation is active. Generic insertion remains
        // allocation-free; shared insertion retains the current per-call owners.
        std::variant<SharedOwners, DirectOwners> m_Owners;
    };

    struct FrameCapacity
    {
        std::size_t cameras{}, draws{}, debugLines{}, resources{};
        std::size_t directionalLights{}, pointLights{}, spotLights{};
    };
    struct FrameStorageAccounting
    {
        std::size_t usedBytes{}, capacityBytes{}, storageAllocations{};
        // sizeof(record) accounting for the seven frame arrays only, excluding
        // allocator overhead and existing prepared-packet/resource backing storage.
    };
    enum class FrameErrorCode
    {
        CapacityOverflow, AllocationFailed, CapacityExceeded, Finalized,
        InvalidCamera, InvalidResources, InvalidDraw, InvalidSubmesh, InvalidDebugLine,
        InvalidLight, InvalidLightDirection, InvalidLightRange, InvalidLightCone, LightLimitExceeded
    };
    enum class FrameSection { Cameras, Draws, DebugLines, Resources, Frame, DirectionalLights, PointLights, SpotLights, Lights };
    struct FrameError
    {
        FrameErrorCode code;
        FrameSection section;
        std::size_t element{}; // Offending ordinal or requested capacity.
    };

    // Immutable payload after Finalize. Move-only storage owner; moving/replacing/
    // destroying it invalidates borrowed views. Concurrent const readers are safe
    // while the owner stays alive and stationary. There is no live ECS reference.
    // Registries outlive all frames and retire GPU owners on the context thread
    // before context teardown. Dropping a frame only drops CPU storage and leases.
    class RenderFrame final
    {
    public:
        RenderFrame(const RenderFrame&) = delete;
        RenderFrame& operator=(const RenderFrame&) = delete;
        RenderFrame(RenderFrame&&) noexcept;
        RenderFrame& operator=(RenderFrame&&) noexcept;
        ~RenderFrame();
        std::span<const FrameCamera> Cameras() const & noexcept { return {m_Cameras.get(), m_Size.cameras}; }
        std::span<const DrawItem> Draws() const & noexcept;
        std::span<const FrameDebugLine> DebugLines() const & noexcept { return {m_Debug.get(), m_Size.debugLines}; }
        std::span<const FrameResources> Resources() const & noexcept { return {m_Resources.get(), m_Size.resources}; }
        std::span<const DirectionalLightData> DirectionalLights() const & noexcept { return {m_Directional.get(), m_Size.directionalLights}; }
        std::span<const PointLightData> PointLights() const & noexcept { return {m_Point.get(), m_Size.pointLights}; }
        std::span<const SpotLightData> SpotLights() const & noexcept { return {m_Spot.get(), m_Size.spotLights}; }
        // Aggregate scene revision also detects filtered/removed lights and empty frames.
        std::uint64_t LightRevision() const noexcept { return m_LightRevision; }
        const std::shared_ptr<const RenderBackend::ViewLightData>& ViewLights() const & noexcept { return m_ViewLights; }
        std::span<const FrameCamera> Cameras() const && = delete;
        std::span<const DrawItem> Draws() const && = delete;
        std::span<const FrameDebugLine> DebugLines() const && = delete;
        std::span<const FrameResources> Resources() const && = delete;
        std::span<const DirectionalLightData> DirectionalLights() const && = delete;
        std::span<const PointLightData> PointLights() const && = delete;
        std::span<const SpotLightData> SpotLights() const && = delete;
        FrameStorageAccounting Storage() const noexcept;
    private:
        friend class RenderFrameBuilder;
        friend struct RenderCpu::FrameAccess;
        RenderFrame();
        void Swap(RenderFrame&) noexcept;
        std::unique_ptr<FrameCamera[]> m_Cameras;
        std::unique_ptr<RenderCpu::DrawStorage> m_Draws;
        std::unique_ptr<FrameDebugLine[]> m_Debug;
        std::unique_ptr<FrameResources[]> m_Resources;
        std::unique_ptr<DirectionalLightData[]> m_Directional;
        std::unique_ptr<PointLightData[]> m_Point;
        std::unique_ptr<SpotLightData[]> m_Spot;
        std::uint64_t m_LightRevision{};
        std::shared_ptr<const RenderBackend::ViewLightData> m_ViewLights;
        FrameCapacity m_Size, m_Capacity;
    };

    struct FrameDrawDesc
    {
        std::size_t resources{}, submesh{};
        glm::mat4 worldTransform{1.f};
        EntityRenderId entity;
        std::uint64_t sortKey{};
        std::uint32_t layers = ~std::uint32_t{0};
        bool castShadows = true, receiveShadows = true, pickable = true;
    };

    // Single writer. Append order is the authoritative order for cameras, draws
    // (including transparent draws) and debug lines. Producers must use a stable
    // source order, not hash iteration/task completion/native names. sortKey is
    // advisory here: Finalize never sorts or batches. Any later ordering pass must
    // preserve equal-key source order and respect transparent compositing order.
    class RenderFrameBuilder final
    {
    public:
        RenderFrameBuilder(const RenderFrameBuilder&) = delete;
        RenderFrameBuilder& operator=(const RenderFrameBuilder&) = delete;
        RenderFrameBuilder(RenderFrameBuilder&&) noexcept;
        RenderFrameBuilder& operator=(RenderFrameBuilder&&) noexcept;
        [[nodiscard]] static std::expected<RenderFrameBuilder, FrameError> Create(FrameCapacity = {}, std::uint64_t lightRevision = 0) noexcept;
        [[nodiscard]] std::expected<void, FrameError> AddLight(const DirectionalLightData&) noexcept;
        [[nodiscard]] std::expected<void, FrameError> AddLight(const PointLightData&) noexcept;
        [[nodiscard]] std::expected<void, FrameError> AddLight(const SpotLightData&) noexcept;
        [[nodiscard]] std::expected<void, FrameError> AddCamera(const FrameCamera&) noexcept;
        // Consumes the packet only on success. Publication/preparation precede this
        // call. One table entry may serve any number of draws/submeshes.
        [[nodiscard]] std::expected<std::size_t, FrameError> AddResources(
            const MeshView&, PreparedMaterialBinding&&) noexcept;
        // Shares only this call's immutable resource owners. Keeps original row ordinals.
        [[nodiscard]] std::expected<std::size_t, FrameError> AddSharedResources(
            const FrameMeshReference&, const FrameMaterialReference&) noexcept;
        [[nodiscard]] std::expected<void, FrameError> AddDraw(const FrameDrawDesc&) noexcept;
        [[nodiscard]] std::expected<void, FrameError> AddDebugLine(const FrameDebugLine&) noexcept;
        [[nodiscard]] std::expected<RenderFrame, FrameError> Finalize() && noexcept;
    private:
        friend struct RenderCpu::FrameAccess;
        static std::expected<RenderFrameBuilder,FrameError> CreateStorage(FrameCapacity,std::uint64_t,bool) noexcept;
        RenderFrameBuilder() = default;
        RenderFrame m_Frame;
        bool m_Finalized = false;
    };
}
