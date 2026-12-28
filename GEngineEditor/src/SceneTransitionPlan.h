#pragma once

#include "../../GEngine/src/Assets/TextureBackend.h"
#include "../../GEngine/src/Project/SceneResourceInventory.h"
#include "../../GEngine/src/Project/DerivedTextureCache.h"
#include "../../GEngine/src/Renderer/EnvironmentProcessing.h"
#include "../../GEngine/src/Renderer/StaticLightingDevice.h"
#include "../../GEngine/src/Renderer/DirectionalLightmap.h"
#include "Renderer/FrameSubmission.h"
#include "Renderer/ShadowQuality.h"
#include <set>

namespace GEngine::Editor
{
    // Additional physical stores over the live ledger, never a second allowance.
    // The active document, caches, shared claims, outstanding readers and retiring
    // generations stay in Usage().live until their actual storage owners release them.
    struct SceneTransitionPlan
    {
        struct Views { size_t bytes{}; unsigned count{}; size_t sampleOwners{}; };
        Project::SceneResourceInventory inventory;
        std::map<std::string, Project::MaterialCache::Image> retained;
        std::set<Asset::TextureHandle> shared;
        size_t images{}, expanded{}, sharedBytes{}, lighting{}, geometry{}, staging{};
        size_t products{}, environmentScratch{}, shadows{}, views{}, firstSpot{};
        size_t expected{}, upper{}, floor{};
        bool optionalRepresentation{};

        size_t EnvironmentPeak() const { return products + environmentScratch; }
        size_t FirstFramePeak() const { return products + shadows + views; }
        size_t AfterUploads() const { return std::max(EnvironmentPeak(), FirstFramePeak()); }

        void EstimateSkies(Project::SceneDocument* owner)
        {
            std::set<unsigned> luts;
            for (const auto& [uri, record] : inventory.skies) {
                if (!record.IsHdr()) {
                    products += size_t(record.edge) * record.edge * 24;
                    continue;
                }
                if (owner) if (auto live = owner->EnvironmentProducts({record.id, uri})) {
                    auto sizes = record.Sizes();
                    sizes.panorama = std::min(sizes.panorama, record.width);
                    if (live->SourceRevision() == record.panorama.revision && live->Sizes() == sizes) {
                        shared.emplace(live->Sky());
                        continue;
                    }
                }
                const auto estimate = EstimateEnvironmentMemory(record);
                // RGB16F can consume four channels. Each serialized bake has its own source and upload ring.
                products += estimate.products + estimate.products / 3;
                if (luts.emplace(record.brdfEdge).second) products += estimate.sharedLut;
                environmentScratch = std::max(environmentScratch, estimate.source + estimate.transfer);
            }
        }

        static size_t EstimateShadows(std::span<const Project::EntityRecord> entities,
                                      unsigned resolution, unsigned views, size_t& firstSpot)
        {
            using Kind = Component::RenderLightKind;
            size_t total{};
            std::map<size_t, unsigned> used;
            for (const auto& e : entities) {
                if (!e.light || !e.lightEnabled || !e.light->castShadows || e.light->intensity <= 0) continue;
                const auto bytes = FrameSubmission::ProjectShadowBytes(*e.light, resolution);
                if (e.light->kind == Kind::Spot) {
                    if (!firstSpot) firstSpot = bytes;
                    if (used[bytes]++ % SpotShadowPageLayers) continue;
                }
                total += bytes * (e.light->kind == Kind::Directional ? views : 1);
            }
            return total;
        }

        using Digest = Project::MaterialCache::Digest;
        using Image = Project::SceneResourceInventory::Image;
        struct Resident {
            Project::MaterialCache::Image image;
            size_t bytes{};
            bool packed{};
            std::array<Asset::TextureHandle,3> group{};
        };
        using ResidentImages = std::multimap<Digest, Resident>;

        // Snapshot only stable identity and format data for worker-side preview
        // planning. The GL owner verifies the live revision again before sharing.
        static ResidentImages Snapshot(Project::SceneDocument* owner)
        {
            ResidentImages candidates;
            std::map<Asset::TextureHandle,std::array<Asset::TextureHandle,3>> groups;
            if (owner) for (const auto& [uri, old] : owner->MaterialAssets().textures) {
                if (!old.digest || !old.residentRevision) continue;
                auto view = owner->Resources().ProjectImageView(old.handle);
                if (!view || view->Revision() != old.residentRevision) continue;
                using Backend=Asset::AssetDetail::TextureBackend;
                auto layout = Backend::DescribeStoredImage(*view);
                if (!layout) continue;
                if (layout->planes[0]) {
                    const auto& p=layout->planes;
                    auto blue=owner->Resources().ProjectImageView(p[0]);
                    auto green=owner->Resources().ProjectImageView(p[1]);
                    if(!blue || !green || !Backend::MatchesPlanes(*view,*blue,*green))continue;
                    const std::array group{old.handle,p[0],p[1]};
                    for(auto handle:group)groups.emplace(handle,group);
                }
                candidates.emplace(*old.digest, Resident{old, layout->ResidentBytes(),
                    layout->opaque || layout->desc.format == Asset::TextureFormat::PackedMaterialBG8});
            }
            for(auto& [digest,entry]:candidates)
                if(auto found=groups.find(entry.image.handle);found!=groups.end())entry.group=found->second;
            return candidates;
        }

        void EstimateImages(const ResidentImages& candidates)
        {
            // One physical store can serve multiple URI, role and sampler aliases.
            // Resolve the strictest border requirement before retaining any alias.
            using Entry = decltype(inventory.images)::value_type;
            struct Group {
                std::vector<const Entry*> aliases;
                bool border{};
                const Resident* match{};
            };
            std::multimap<Digest, Group> groups;
            optionalRepresentation = SDL_getenv("GENGINE_MATERIAL_COOK_CACHE") != nullptr;
            for (const auto& entry : inventory.images) {
                const auto& next = entry.second;
                auto [it, end] = groups.equal_range(next.source);
                while (it != end && !Project::DerivedTexture::SamePixels(
                    it->second.aliases.front()->second.texture, next.texture)) ++it;
                if (it == end) it = groups.emplace(next.source, Group{});
                it->second.aliases.push_back(&entry);
                it->second.border |= next.border;
            }
            std::set<Asset::TextureHandle> matches;
            for (auto& [key, group] : groups) {
                const auto& image = group.aliases.front()->second;
                auto [first, last] = candidates.equal_range(key);
                const auto found = std::find_if(first, last, [&](const auto& candidate) {
                    const auto& prior = candidate.second;
                    return (!group.border || !prior.packed) &&
                           Project::DerivedTexture::SamePixels(prior.image.record, image.texture);
                });
                if (found != last) {
                    group.match=&found->second;
                    matches.emplace(group.match->image.handle);
                }
            }
            // A scalar-only match would retain two entire RGBA images. Equally,
            // retaining one parent could block safe retirement of its sibling.
            // Transfer the complete group, or let the new document admit its
            // own images with the original representations as fallback.
            for (const auto& [key, group] : groups) {
                const auto& image = group.aliases.front()->second;
                if (group.match && std::ranges::all_of(group.match->group,
                        [&](auto h){return !h || matches.contains(h);})){
                    const auto& prior = *group.match;
                    for (const auto* alias : group.aliases) retained.emplace(alias->first, prior.image);
                    if (shared.emplace(prior.image.handle).second) sharedBytes += prior.bytes;
                    continue;
                }
                size_t minimum = image.bytes, forecast = image.bytes;
                for (const auto* alias : group.aliases) {
                    minimum = std::min(minimum, alias->second.bytes);
                    forecast = std::max(forecast, alias->second.bytes);
                }
                images += group.border ? image.expandedBytes : forecast;
                expanded += image.expandedBytes;
                // The header cannot prove that a packed image needs its own
                // allocation. Keep the full forecast for retirement. An actual
                // upload (even one used only during packing) still has to fit.
                if (!group.border && image.texture.mips == Asset::TextureMipIntent::Generate &&
                    minimum < image.expandedBytes) minimum = 0;
                if (!optionalRepresentation) floor += minimum;
                if (image.texture.mips == Asset::TextureMipIntent::Generate)
                    staging = std::max(staging, std::min(image.expandedBytes / 4, size_t{32} << 20));
            }
        }

        // The worker has seen every descriptor and image dimension. Assume
        // separate stores, without spending any unverified alias or owner credit.
        void BoundPreview(const Project::SceneResourceInventory& headers)
        {
            inventory.geometry = headers.geometry;
            inventory.procedural = headers.procedural;
            inventory.skies = headers.skies;
            inventory.lighting = headers.lighting;
            inventory.largestLighting = headers.largestLighting;
            inventory.surfaceFileBytes = headers.surfaceFileBytes;
            for (const auto& [uri,image] : headers.images) {
                const bool mips = image.texture.mips == Asset::TextureMipIntent::Generate;
                images += image.bytes;
                expanded += image.expandedBytes;
                if (image.border || !mips || image.bytes == image.expandedBytes) floor += image.bytes;
                if (mips) staging = std::max(staging, std::min(image.expandedBytes / 4, size_t{32} << 20));
            }
        }

        void Build(Project::SceneDocument& incoming, Project::SceneDocument* owner, Views workspace, unsigned resolution)
        {
            if (!inventory.images.empty()) EstimateImages(Snapshot(owner));
            geometry = inventory.geometry + inventory.procedural * 65536;
            views = workspace.bytes;
            shadows = EstimateShadows(incoming.Entities(), resolution, workspace.count, firstSpot);
            EstimateSkies(owner);
            EstimatePeak(inventory.lighting, inventory.largestLighting);
        }

        void EstimatePeak(size_t payload, size_t lightingScratch)
        {
            lighting = payload;
            // Early assets leave the lighting forecast and transfer scratch
            // free. Mip capture drains before sky processing and shadows.
            const auto peak = [&](size_t textures, size_t mesh) {
                return lighting + std::max(lightingScratch,
                    textures + mesh + std::max(staging, AfterUploads()));
            };
            expected = peak(images, geometry);
            upper = peak(expanded, geometry + (size_t{8} * 6 << 20)); // Includes the entire small-mesh arena.
        }
    };
}
