#pragma once

#include "Core/GpuMemoryBudget.h"
#include "Project/ProjectDescriptor.h"
#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace GEngine
{
    struct PreparedReflectionVisibility;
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
        // GERV0004 appends octahedral, normalized radial depths for stationary
        // Points. Each layer is pinned to its world origin and cutoff in metres.
        static constexpr unsigned PointLayerBase=15, MaxPointLayers=32;
        std::vector<std::array<float,4>> pointOrigins;
        // Optional GERC0001 companion of a GERV0004. The capture index
        // is (height * 5 + strip) * columns + column. Each emitter has
        // geometry and radiance records in stationary depth order.
        struct RadianceFile {
            std::filesystem::path path;
            std::string sha256;
            std::shared_ptr<const std::vector<unsigned char>> bytes;
        };
        unsigned returns{}, apertures{}, columns{};
        Digest baseDigest{},surfaceDigest{};
        std::array<float,4> spacing{}, strips{};
        // On a proven unobstructed horizontal patch, the last lanes
        // hold the X half-width and signed Z run from the emitter.
        // Projection entries hold world origin and source index.
        std::vector<std::array<float,4>> fixtures,patches;
        std::array<float,2> paneHalfExtents{};
        static bool SupportsRadiance();
        ~ReflectionVisibility();
        // Only Prepare may run on the opening worker. Consume its validated
        // private image once, under fresh owner-thread device limits.
        static Project::Result<std::shared_ptr<PreparedReflectionVisibility>> Prepare(
            const std::filesystem::path&,std::string_view sha256,size_t ceiling,
            std::shared_ptr<const std::vector<unsigned char>> pinned = {},
            const RadianceFile* companion = nullptr);
        static Project::Result<std::shared_ptr<const ReflectionVisibility>> Load(
            const std::filesystem::path& path, std::string_view sha256,
            std::shared_ptr<const std::vector<unsigned char>> pinned = {},
            const RadianceFile* companion = nullptr,
            std::shared_ptr<PreparedReflectionVisibility> prepared = {});
    };
}
