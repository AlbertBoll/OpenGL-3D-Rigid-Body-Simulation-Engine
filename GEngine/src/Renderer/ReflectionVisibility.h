#pragma once

#include "Core/GpuMemoryBudget.h"
#include "Project/ProjectDescriptor.h"
#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace GEngine
{
    struct ReflectionVisibility final
    {
        GpuMemoryCharge charge;
        unsigned texture{}, layers{};
        std::array<float,3> center{}, halfExtent{}, capture{};
        using Digest = std::array<unsigned char,32>;
        std::optional<Digest> staticGeometry;
        float reach{};
        // GERV0003 optionally supplies three premultiplied radiance layers for
        // a planar reflector and one roughness-filtered volume point sample.
        unsigned planes{}, panorama{};
        std::array<float,28> projection{};
        static bool SupportsRadiance();
        ~ReflectionVisibility();
        static Project::Result<std::shared_ptr<const ReflectionVisibility>> Load(
            const std::filesystem::path& path, std::string_view sha256,
            std::shared_ptr<const std::vector<unsigned char>> pinned = {});
    };
}
