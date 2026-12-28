#pragma once

#include "Project/ProjectAsset.h"
#include "Project/ProjectEnvironment.h"

namespace GEngine::Project
{
    // CPU-only forecast from saved descriptors and encoded image headers.
    // No model import, pixel decode, driver calls or publication on the worker.
    struct SceneResourceInventory
    {
        struct Image
        {
            TextureRecord texture;
            MaterialCache::Digest source{};
            size_t bytes{}, expandedBytes{};
            bool border{};
        };
        // First use follows the actual node, primitive, override and binding order.
        // Reuse the validated material records on the owner thread.
        std::map<std::string, MaterialRecord> materials;
        std::vector<SceneAssetRef> imageOrder;
        std::map<std::string, Image> images;
        std::map<std::string, EnvironmentRecord> skies;
        size_t geometry{}, lighting{}, largestLighting{}, procedural{};
        // File estimate for the combined static policy, excluding GEHF.
        size_t combinedLighting{}, surfaceFileBytes{};
    };

    // A header hint for resource planning and shader admission only.
    // Loading still authenticates every byte and validates the complete graph.
    struct SurfacePreview {
        size_t bytes{};
        bool sparse{}, regions{}, opponent{}, emissive{};
        size_t fileBytes{};
    };
    Result<SurfacePreview> PreviewSurface(const std::filesystem::path&,bool panelsOnly);

    Result<SceneResourceInventory> InventoryScene(const Descriptor&, std::span<const EntityRecord>,
        const SceneViewSettings&, const std::function<bool()>& cancelled,
        const std::function<void(const SceneResourceInventory&)>& headers);
}
