#pragma once
#include "Renderer/RenderFrame.h"
#include "SubmissionGpuLayout.h"
#include <vector>

namespace GEngine::RenderBackend
{
    inline constexpr unsigned LightTileEdge=16, SparseLocalLights=8;
    inline constexpr std::size_t MaxTileBytes=16u*1024*1024;
    struct LightVersion { EntityRenderId entity; std::uint64_t revision; std::uint32_t layers; };
    struct ViewLightRecords {
        std::vector<LightVersion> versions;
        std::vector<PackedLight> packed;
        unsigned directional{},point{};
        bool sceneVersions{};
    };
    struct ViewLightData {
        EntityRenderId view;
        glm::mat4 projection{},camera{};
        std::array<std::uint32_t,4> viewport{};
        std::shared_ptr<const ViewLightRecords> records;
        // Two uvec4 header lanes followed by uint masks, shared independently of radiometry.
        std::shared_ptr<const std::vector<std::uint32_t>> assignment;
    };
    // Reuse only a validated viewport/count header. The destination
    // after its eight words must be the matching zero-filled mask span.
    void AssignLightVolumes(const ViewLightRecords& records,const glm::mat4& projection,
        const glm::mat4& view,std::span<std::uint32_t> masks);
    // Build only the light packet, with the same primary camera. Draws,
    // selection and the resident scene still belong to the source frame.
    std::expected<RenderFrame,FrameError> IncludeOffscreenLights(const RenderFrame&) noexcept;
    std::expected<std::shared_ptr<const ViewLightData>,FrameError> PrepareViewLights(const RenderFrame&) noexcept;
}
