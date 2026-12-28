#pragma once

#include "Core/Utf8Path.h"
#include "Project/SceneDocument.h"
#include "Project/ProjectAsset.h"
#include <Windows.h>
#include <algorithm>
#include <array>
#include <set>

namespace GEngine::Editor
{
    // One outstanding directory read per open document. No worker, polling
    // scan or import from this callback. Notifications are just a dirty set.
    class ProjectAssetWatch
    {
        HANDLE directory = INVALID_HANDLE_VALUE;
        OVERLAPPED operation{};
        alignas(DWORD) std::array<std::byte, 32768> buffer{};
        bool pending{};

        void Start()
        {
            if (!operation.hEvent || directory == INVALID_HANDLE_VALUE) return;
            ResetEvent(operation.hEvent);
            pending = ReadDirectoryChangesW(directory, buffer.data(), DWORD(buffer.size()), TRUE,
                FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE,
                nullptr, &operation, nullptr) != FALSE;
        }

        struct Less
        {
            bool operator()(const std::wstring& a, const std::wstring& b) const
            {
                return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
            }
        };

    public:
        struct Changes
        {
            std::set<std::wstring, Less> names, moved;
            bool overflow{};
            bool Contains(const std::string& uri) const
            {
                if (!uri.starts_with("project://")) return false;
                if (overflow) return true;
                auto relative = PathFromUtf8(uri.substr(10));
                if (names.contains(relative.generic_wstring())) return true;
                // An atomic save also modifies its parent directory timestamp.
                // Only actual name changes can affect the entire subtree.
                if (moved.empty()) return false;
                for (relative = relative.parent_path(); !relative.empty() && !relative.has_root_path();
                     relative = relative.parent_path())
                    if (moved.contains(relative.generic_wstring())) return true;
                return false;
            }
            bool Empty() const { return names.empty() && !overflow; }

            template<class F>
            void Visit(Project::SceneDocument& doc, F changed) const
            {
                if (Empty()) return;
                for (const auto& [uri, image] : doc.MaterialAssets().textures)
                    if (Contains(uri) || Contains(image.record.source))
                        changed(Project::SceneAssetRef{image.record.id, uri});
                for (const auto& [uri, material] : doc.MaterialAssets().materials)
                    if (Contains(uri)) changed(Project::SceneAssetRef{material.record.id, uri});
                for (const auto& [uri, model] : doc.ModelAssets().models) {
                    if (!uri.starts_with("project://")) continue;
                    const auto folder = uri.substr(0, uri.rfind('/') + 1) + "Source/";
                    if (Contains(uri) || std::ranges::any_of(model.record.model.sources, [&](const auto& source) {
                        return Contains(folder + source.relativePath);
                    })) changed(Project::SceneAssetRef{model.record.id, uri});
                }
            }
        };

        explicit ProjectAssetWatch(const Project::Descriptor& project)
        {
            if (project.installedView) return;
            directory = CreateFileW(project.Root().c_str(), FILE_LIST_DIRECTORY,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
            operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            Start();
        }
        ProjectAssetWatch(const ProjectAssetWatch&) = delete;
        ~ProjectAssetWatch()
        {
            if (pending) {
                CancelIoEx(directory, &operation);
                DWORD bytes{};
                GetOverlappedResult(directory, &operation, &bytes, TRUE);
            }
            if (directory != INVALID_HANDLE_VALUE) CloseHandle(directory);
            if (operation.hEvent) CloseHandle(operation.hEvent);
        }
        bool Available() const { return pending; }
        Changes Poll()
        {
            Changes changes;
            if (!pending || WaitForSingleObject(operation.hEvent, 0) != WAIT_OBJECT_0) return changes;
            DWORD bytes{};
            const bool ok = GetOverlappedResult(directory, &operation, &bytes, FALSE) != FALSE;
            pending = false;
            changes.overflow = !ok || !bytes;
            for (size_t offset = 0; ok && offset < bytes;) {
                const auto* item = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(buffer.data() + offset);
                std::wstring name(item->FileName, item->FileNameLength / sizeof(wchar_t));
                std::ranges::replace(name, L'\\', L'/');
                if (item->Action != FILE_ACTION_MODIFIED) changes.moved.insert(name);
                changes.names.insert(std::move(name));
                if (!item->NextEntryOffset) break;
                offset += item->NextEntryOffset;
            }
            Start();
            return changes;
        }
        bool Changed(Project::SceneDocument& doc)
        {
            // Opening is transactional for the whole scene. Changes to its
            // authored lighting or baked inputs cannot be handled as a single
            // material reload. Active editing still uses the targeted Visit.
            const auto changes = Poll();
            if (changes.Empty()) return false;
            const auto& view = doc.ViewSettings();
            if (changes.Contains(doc.Project().startupScene) ||
                (view.directionalLightmap && changes.Contains(view.directionalLightmap->uri)) ||
                (view.lightingQuality!=Project::LightingQuality::Standard && changes.Contains(view.LightingUri())) ||
                (view.reflectionVisibility && (changes.Contains(view.reflectionVisibility->uri) ||
                 (!view.reflectionVisibility->radianceSha256.empty() &&
                  changes.Contains(view.reflectionVisibility->RadianceUri())))) ||
                (view.UsesIrradianceField() && changes.Contains(view.irradianceField->uri)) ||
                (view.localProbe && changes.Contains(view.localProbe->environment.uri))) return true;
            for (const auto& e : doc.Entities())
                if (e.environment && changes.Contains(e.environment->uri)) return true;
            bool found = false;
            changes.Visit(doc, [&](const auto&) { found = true; });
            return found;
        }
    };
}
