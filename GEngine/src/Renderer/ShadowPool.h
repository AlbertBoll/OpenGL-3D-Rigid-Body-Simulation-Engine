#pragma once

#include "Renderer/FrameSubmission.h"
#include "ShadowCulling.h"
#include <sdl2/SDL.h>

namespace GEngine::RenderDetail
{
    // Ordinals live only during Submit. Cache keys contain identities and exact
    // depth-producing values. Material radiance and normal maps never generate depth.
    struct DepthCaster
    {
        EntityRenderId entity;
        Asset::MeshHandle mesh;
        std::uint64_t meshRevision{};
        std::array<std::size_t,3> submesh{};
        std::uint32_t layers{};
        bool cullFaces{};
        glm::mat4 world{1.f};
        std::array<std::uint32_t,12> coverage{};
        Asset::TextureHandle alphaImage;
        Asset::SamplerHandle alphaSampler;
        std::uint64_t imageRevision{}, samplerRevision{};
        bool operator==(const DepthCaster&) const = default;
    };
    struct ShadowCasterInput
    {
        DepthCaster key;
        WorldBounds bounds;
        std::size_t ordinal{};
        std::uint64_t depthVersion{};
    };
    struct ShadowProjection
    {
        EntityRenderId light, view;
        Component::RenderLightKind kind{};
        unsigned resolution{}, layers{}, receiverLayers{};
        unsigned requiredLayers{}; // Leading depth layers reachable by this view's receivers.
        unsigned record{};
        std::array<glm::mat4,6> matrix{};
        glm::vec3 position{}, direction{};
        float range{};
        float nearPlane{}, projectionScale{};
        SpotShadowSettings spot;
        Component::ShadowAppearance appearance;
    };
    struct ShadowWork
    {
        ShadowProjection projection;
        ShadowVisibilityStats visibility;
        FrameBuffer* depth{};
        unsigned dirtyMask{};
        std::array<int,4> rectangle{};
        unsigned imageLayer{},pageBinding{};
        bool reused{};
        std::size_t cache{};
        std::vector<std::size_t> draws;
        std::vector<unsigned> masks;
    };
    class ShadowPool final
    {
    public:
        // Two Directional and two Point slots precede the bounded Spot range.
        // Dormant views and externally held generations share the same byte limit.
        static constexpr unsigned FirstSpot=4, MaxOwners=FirstSpot+MaxViewSpotShadows, MaxGenerations=32;
        std::array<ShadowWork,MaxOwners> work;
        unsigned workCount=FirstSpot;
        std::array<const FrameBuffer*,SpotShadowPageBindings> spotBindings{};
        unsigned spotBindingCount{};
        std::vector<ShadowCasterInput> casters;
        std::vector<ShadowCasterInput> priorCasters;
        struct Fit
        {
            EntityRenderId light,view;
            glm::vec3 direction{};
            glm::mat4 cameraView{},projection{};
            double nearPlane{},farPlane{};
            std::array<float,5> splits{};
            unsigned resolution{}, fittedLayers{};
            std::uint64_t casters{};
            bool operator==(const Fit&) const = default;
        };
        struct ProjectedBounds {
            std::uint64_t version{};
            glm::vec3 center{},radius{};
            bool valid{};
        };
        struct BoundsCache {glm::vec3 direction{};std::vector<ProjectedBounds> rows;};
        std::array<BoundsCache,2> projectionBounds;
        std::array<Fit,2> fits;
        std::array<std::array<glm::mat4,6>,2> fittedMatrices;
        struct CascadeFit {
            glm::vec2 center{};
            float extent{}, low{}, high{};
        };
        std::array<std::array<CascadeFit,5>,2> cascadeFits{};
        std::uint64_t casterRevision{};
        void Begin();
        void FinishCasters();
        std::expected<void,SubmissionError> Prepare(unsigned slot,const ShadowProjection&,
            std::uint64_t budget,std::uint64_t externalBytes,bool cull);
        std::expected<void,SubmissionError> Reserve(const ShadowProjection&,
            std::uint64_t budget,std::uint64_t externalBytes,bool stageQuality);
        void FinishQuality(bool publish) noexcept;
        void Commit(unsigned slot,FrameSubmissionStats::OwnedShadow&,bool retain);
        void Invalidate() noexcept;
        std::uint64_t Bytes() const noexcept;
        std::expected<void,SubmissionError> CheckBudget(std::uint64_t budget,std::uint64_t externalBytes);
        std::uint64_t ReclaimForViewport(EntityRenderId view,std::uint64_t requested) noexcept;
        void RetireScene(std::uint64_t registry) noexcept;
        void RetireViews() noexcept;
        void RetireView(EntityRenderId) noexcept;
    private:
        struct Layer
        {
            glm::mat4 matrix{1.f};
            std::vector<std::uint64_t> keys, next;
        };
        struct Cache
        {
            EntityRenderId light,view;
            Component::RenderLightKind kind{};
            bool valid{},used{},staged{},newTarget{};
            unsigned resolution{},layers{},validLayers{};
            unsigned imageLayer{};
            unsigned casterLayers{};
            glm::vec3 pointOrigin{};
            float pointRange{};
            bool culled{};
            std::uint64_t casterRevision{};
            std::vector<std::uint16_t> masks,pendingMasks;
            ShadowVisibilityStats visibility;
            std::shared_ptr<FrameBuffer> image;
            std::array<Layer,6> layer;
            std::uint64_t touched{};
        };
        std::array<Cache,MaxGenerations> cache_;
        struct SpotPage;
        std::array<std::weak_ptr<SpotPage>,MaxGenerations> spotPages_;
        std::expected<Cache*,SubmissionError> Acquire(const ShadowProjection&,Cache* previous,
            std::uint64_t budget,std::uint64_t externalBytes,bool preserve=false);
        std::uint64_t serial_{}, nextDepthVersion_{},priorRevision_{};
        std::array<std::size_t,8> changes_{};
        std::size_t changedCount_{};
        std::vector<std::size_t> membership;
        // Project sessions may overlap on this graphics owner during replacement.
        inline static thread_local std::uint64_t liveDepthBytes_{};
    };
}
