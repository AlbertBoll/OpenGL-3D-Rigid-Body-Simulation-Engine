#pragma once

#include "Renderer/FrameSubmission.h"
#include "ShadowCulling.h"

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
    };
    struct ShadowProjection
    {
        EntityRenderId light, view;
        bool point{};
        unsigned resolution{}, layers{}, receiverLayers{};
        unsigned record{};
        std::array<glm::mat4,6> matrix{};
        glm::vec3 position{}, direction{};
        float range{};
        Component::ShadowAppearance appearance;
    };
    struct ShadowWork
    {
        ShadowProjection projection;
        ShadowVisibilityStats visibility;
        FrameBuffer* depth{};
        unsigned dirtyMask{};
        bool reused{};
        std::size_t cache{};
        std::vector<std::size_t> draws;
        std::vector<unsigned> masks;
    };
    class ShadowPool final
    {
    public:
        // Two of each type per view. Dormant views and externally pinned older
        // generations also count against the same byte limit.
        static constexpr unsigned MaxOwners=4, MaxGenerations=32;
        std::array<ShadowWork,MaxOwners> work;
        std::vector<ShadowCasterInput> casters;
        std::vector<ShadowCasterInput> priorCasters;
        struct Fit
        {
            EntityRenderId light,view;
            glm::vec3 direction{};
            glm::mat4 cameraView{},projection{};
            double nearPlane{},farPlane{};
            std::array<float,5> splits{};
            unsigned resolution{};
            std::uint64_t casters{};
            bool operator==(const Fit&) const = default;
        };
        std::array<Fit,2> fits;
        std::array<std::array<glm::mat4,6>,2> fittedMatrices;
        std::uint64_t casterRevision{};
        void Begin();
        void FinishCasters();
        std::expected<void,SubmissionError> Prepare(unsigned slot,const ShadowProjection&,
            std::uint64_t budget,std::uint64_t externalBytes,bool cull);
        void Commit(unsigned slot,FrameSubmissionStats::OwnedShadow&,bool retain);
        void Invalidate() noexcept;
        std::uint64_t Bytes() const noexcept;
        std::expected<void,SubmissionError> CheckBudget(std::uint64_t budget,std::uint64_t externalBytes);
        void RetireViews() noexcept;
        void RetireView(EntityRenderId) noexcept;
    private:
        struct Layer
        {
            glm::mat4 matrix{1.f};
            std::vector<DepthCaster> keys, next;
        };
        struct Cache
        {
            EntityRenderId light,view;
            bool point{},valid{},used{};
            unsigned resolution{},layers{};
            unsigned casterLayers{};
            glm::vec3 pointOrigin{};
            float pointRange{};
            bool culled{};
            std::uint64_t casterRevision{};
            ShadowVisibilityStats visibility;
            std::shared_ptr<FrameBuffer> image;
            std::array<Layer,6> layer;
            std::uint64_t touched{};
        };
        std::array<Cache,MaxGenerations> cache_;
        std::uint64_t serial_{};
        // Project sessions may overlap on this graphics owner during replacement.
        inline static thread_local std::uint64_t liveDepthBytes_{};
    };
}
