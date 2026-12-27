#pragma once
#include "DirectionalLightmap.h"
#include "Renderer/SceneRenderResources.h"
#include "StaticLightingStorage.h"
#include <stop_token>

namespace GEngine
{
    // An immutable supplement belongs to exactly one live base map. Each
    // frame keeps that generation alive through its final submitted draw.
    struct HighFidelityLighting final
    {
        static constexpr unsigned Geometry = 9, Coefficients = 10, Detail = 11;
        static constexpr unsigned MaskAddress = 0x40000000u;
        struct Store {
            StaticLighting::Reservation reservation;
            GpuMemoryCharge charge;
            unsigned buffer{};
            ~Store();
            bool Upload(std::span<const unsigned> words, std::span<const unsigned> tail = {});
        };
        // A switch between the two surface tiers can share the exact
        // authenticated grid. The last submitted frame keeps it alive.
        struct Grid { Store geometry, coefficients; };
        std::shared_ptr<const Grid> grid;
        Store detail;
        bool panelsOnly{};
        LightmapLayout layout{};
        std::shared_ptr<const DirectionalLightmap> base;
        DirectionalLightmap::Input companion;
        std::array<unsigned char,32> baseDigest{};
        // Supplemental addresses are disjoint from every GELM primitive.
        // Opaque and masked owners share the same triangle-side table.
        struct Side : DirectionalLightmap::Draw { bool opaque{}; };
        std::vector<Side> sides;
        std::vector<DirectionalLightmap::Draw> overlays;
        std::vector<EntityRenderId> proxies;

        // Contains CPU data only. Never owns a GL generation or a live reservation.
        struct Prepared;
        // A hint for incremental program preparation. No file addresses or
        // GPU allocations are accepted until Load authenticates the whole file.
        static Project::Result<LightmapLayout> Preview(const std::filesystem::path&,bool panelsOnly);
        static Project::Result<std::string> Pin(const std::filesystem::path&);
        static Project::Result<std::shared_ptr<Prepared>> Prepare(
            const std::filesystem::path&,std::string_view pin,std::string_view basePin,
            const DirectionalLightmap&,bool panelsOnly,const HighFidelityLighting* shared,
            std::stop_token stop,bool preferCompact);
        static Project::Result<std::shared_ptr<const HighFidelityLighting>> Load(
            const std::filesystem::path&, std::string_view pin, std::string_view basePin,
            std::shared_ptr<const DirectionalLightmap>,bool panelsOnly,
            const std::shared_ptr<const HighFidelityLighting>& previous,
            std::shared_ptr<Prepared> prepared,bool preferCompact);
    };
}
