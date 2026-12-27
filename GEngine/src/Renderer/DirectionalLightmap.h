#pragma once

#include "Core/GpuMemoryBudget.h"
#include "Project/ProjectDescriptor.h"
#include <memory>
#include <functional>
#include <vector>

namespace GEngine
{
    struct PreparedDirectionalLightmap;
    struct DirectionalLightmap final
    {
        static constexpr unsigned StorageBinding = 7, TextureUnit = 25;
        struct Draw {
            std::uint64_t owner{};
            unsigned node{}, mesh{}, primitive{}, first{}, triangles{};
            std::array<unsigned char,32> geometry;
            bool cells{}, mixedBack{};
        };
        GpuMemoryCharge charge;
        unsigned texture{}, buffer{}, chartOffset{};
        unsigned indexedSides{};
        // Zero charts and one direct packed texel per present side. Unlike
        // indexedSides, this can omit uncovered front lanes or permute texels.
        unsigned directSides{};
        bool sparseIndex{};
        bool analyticIndirect{}; // GELM0006, RGB SH9 of analytic indirect E/pi only.
        bool mixedSurface{};
        bool hasCells{};
        bool spatial{};
        std::vector<Draw> draws;
        std::string sourceScene;
        struct Input { std::filesystem::path path; std::array<unsigned char,32> digest; };
        std::vector<Input> inputs;
        bool InputsMatch(const std::function<bool()>& cancelled={}) const;
        bool inputsCurrent = true;
        ~DirectionalLightmap();
        // File validation is CPU-only. Only Load may consume the result and publish GL storage.
        static Project::Result<std::shared_ptr<PreparedDirectionalLightmap>> Prepare(
            const Project::Descriptor&, const std::filesystem::path&, std::string_view sha256, size_t budget,
            const std::function<bool()>& cancelled={});
        // Only a fully current CPU package can stand in for a live map.
        static size_t MixedBytes(const PreparedDirectionalLightmap&);
        static size_t RecoverableBytes(const PreparedDirectionalLightmap&);
        static Project::Result<std::shared_ptr<const DirectionalLightmap>> Load(
            const Project::Descriptor&, const std::filesystem::path&, std::string_view sha256, size_t budget,
            std::shared_ptr<PreparedDirectionalLightmap> prepared={});
    };
}
