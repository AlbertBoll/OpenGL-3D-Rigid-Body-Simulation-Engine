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
        std::map<std::string, Image> images;
        std::map<std::string, EnvironmentRecord> skies;
        size_t geometry{}, lighting{}, largestLighting{}, procedural{};
    };

    Result<SceneResourceInventory> InventoryScene(const Descriptor&, std::span<const EntityRecord>,
        const SceneViewSettings&, const std::function<bool()>& cancelled);
}
