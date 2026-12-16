#pragma once

#include "ProjectAssetWatch.h"
#include "../../GEngine/src/Project/DerivedTextureCache.h"
#include "../../GEngine/src/Renderer/EnvironmentProcessing.h"
#include "Core/BackgroundTask.h"
#include <atomic>
#include <future>

namespace GEngine::Editor
{
    // CPU-only state passed between the browser and its existing authoring
    // queue. Only cancel is shared while a worker owns the request.
    struct AssetReload
    {
        using Ref = Project::SceneAssetRef;
        using Digest = Project::MaterialCache::Digest;
        using Path = std::filesystem::path;
        using Result = Project::Result<void>;
        struct Source { Path path; Digest digest; };
        struct Picture {
            Ref ref;
            Project::TextureRecord record;
            Project::OpeningImage image;
            Project::DerivedTexture::Request derived;
        };

        Project::Descriptor project;
        std::vector<Ref> targets;
        std::map<std::string, Project::MaterialRecord> materials;
        std::vector<Ref> images;
        std::optional<Picture> picture;
        std::optional<Project::ModelRecord> model;
        Project::ModelReimport reimport;
        MeshDerivedData meshWork;
        Path textures;
        std::vector<Source> inputs;
        Project::SceneDocument::BakeInputs bake;
        std::vector<std::shared_ptr<void>> pins;
        std::atomic_bool cancel{};
        bool manual{}, bakeMatches{};
        size_t imageBudget = std::min(Project::OpeningImageBudget(), EnvironmentCacheJobBytes);

        auto Conflict(const Path& file, std::string detail) const
        {
            return std::unexpected(Project::Error{Project::ErrorCode::Conflict, file, std::move(detail)});
        }
        Result Remember(const std::string& uri)
        {
            auto path = Project::ResolveProjectUri(project.Root(), uri);
            if (!path) return std::unexpected(path.error());
            auto digest = Project::DerivedTexture::SourceDigest(*path, 16u << 20, [&] { return cancel.load(); });
            if (!digest) return Conflict(*path, "Asset descriptor is missing, busy or too large.");
            inputs.push_back({*path,*digest});
            return {};
        }

        Result Plan()
        {
            for (const auto& ref : targets) {
                if (cancel.load()) return Conflict({}, "Cancelled.");
                if (!ref.id || !ref.uri.starts_with("project://Assets/") || project.installedView)
                    return Conflict({}, "Only editable project assets can be reimported.");
                if (ref.uri.ends_with(".getexture")) {
                    images.push_back(ref);
                    continue;
                }
                if (auto saved = Remember(ref.uri); !saved) return saved;
                if (ref.uri.ends_with(".gemodel")) {
                    MeshImportControl control{Project::DefaultModelRequestBytes,&cancel,[](const void* p) noexcept {
                        return static_cast<const std::atomic_bool*>(p)->load();
                    }, &meshWork};
                    auto next = Project::OpenModel(project, ref.uri, control, manual ? &reimport : nullptr);
                    if (!next) return std::unexpected(next.error());
                    if (next->id != ref.id) return Conflict(inputs.front().path,"Model identity changed.");
                    const auto folder = ref.uri.substr(0,ref.uri.rfind('/')+1) + "Source/";
                    for (const auto& source : next->model.sources) {
                        auto path = Project::ResolveProjectUri(project.Root(),folder+source.relativePath);
                        if (!path) return std::unexpected(path.error());
                        auto digest = Project::DerivedTexture::DigestBytes(source.bytes);
                        if (!digest) return Conflict(*path,"Could not identify the imported model source.");
                        inputs.push_back({*path,*digest});
                    }
                    model.emplace(std::move(*next));
                    return {};
                }
                auto material = Project::ReadMaterial(project, ref.uri);
                if (!material) return std::unexpected(material.error());
                if (material->id != ref.id) return Conflict(inputs.back().path,"Material identity changed.");
                materials.emplace(ref.uri,std::move(*material));
            }
            return {};
        }

        Result Decode(size_t i)
        {
            const auto& ref = images.at(i);
            if (auto saved = Remember(ref.uri); !saved) return saved;
            auto record = Project::ReadTexture(project,ref.uri);
            if (!record) return std::unexpected(record.error());
            if (record->id != ref.id) return Conflict(inputs.back().path,"Texture identity changed.");
            auto path = Project::ResolveAssetUri(project,record->source);
            if (!path) return std::unexpected(path.error());
            Picture result{ref,std::move(*record)};
            result.derived.directory = textures;
            result.derived.cancelled = &cancel;
            // Use only the exact level zero product. Generate the full mip
            // chain in the active GL context, just as on uncached import.
            auto pixels = Project::DerivedTexture::Prepare(project,result.record,{},nullptr,true,nullptr,
                imageBudget,&result.derived);
            if (!pixels) return std::unexpected(pixels.error());
            if (!pixels->digest || result.derived.nativeBlocks)
                return Conflict(*path,"This source cannot be reloaded as an editable image.");
            inputs.push_back({*path,*pixels->digest});
            result.image = std::move(*pixels);
            picture.emplace(std::move(result));
            return {};
        }

        Result Verify()
        {
            // A save (including a same-size replacement) may race a decode,
            // shader request or upload. Pin only at the final handoff, not
            // throughout preparation. Failed checks retain the old generation.
            const auto stop = [&] { return cancel.load(); };
            bakeMatches = !reimport.save && std::ranges::all_of(bake,[&](const auto& file) {
                return !stop() && Project::DerivedTexture::SourceDigest(file.first,SIZE_MAX,stop) == file.second;
            });
            for (const auto& input : inputs) {
                if (stop()) return Conflict({}, "Cancelled.");
                HANDLE file = CreateFileW(input.path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                    FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
                if (file == INVALID_HANDLE_VALUE)
                    return Conflict(input.path, "Source is missing or still being saved. Retry after saving.");
                pins.emplace_back(file,[](void* value) { CloseHandle(value); });
                BY_HANDLE_FILE_INFORMATION info{};
                if (!GetFileInformationByHandle(file,&info) ||
                    (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
                    Project::DerivedTexture::SourceDigest(input.path, SIZE_MAX, stop) != input.digest)
                    return Conflict(input.path, "Source changed during processing. The previous version is still active.");
            }
            return {};
        }
    };
}
