#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace GEngine::Project
{
    enum class ErrorCode { Io, InvalidName, InvalidPath, Conflict, InvalidDocument, UnsupportedVersion, Limit };
    struct Error
    {
        ErrorCode code;
        std::filesystem::path path;
        std::string detail;
    };
    template<class T> using Result = std::expected<T, Error>;

    // Optional Editor preferences travel beside the project. They are never
    // part of an authored scene, a lighting signature or an installed collection.
    struct EditorProfile
    {
        std::string startupScene;
        unsigned width{}, height{};
        bool preferCompact{};
        // Optional shortcut in the Content Browser, independent of the active URI.
        std::string startupFolder;
        bool startupSandbox{};
    };

    struct Descriptor
    {
        std::filesystem::path file;
        std::uint64_t id;
        std::string name;
        std::string startupScene;
        std::array<std::string,32> collisionLayers{};
        std::array<std::string,32> visibilityLayers{};
        // Installed catalogue views have a separate cache namespace; on-disk v1 references stay portable.
        bool installedView{};
        EditorProfile editor;
        static constexpr std::string_view CollectionPrefix="collection://StarterAssetLibrary/";
        static std::string CollectionUri(std::string_view uri){
            return uri.starts_with("project://")?std::string(CollectionPrefix)+std::string(uri.substr(10)):std::string(uri);
        }
        static std::string NativeUri(std::string_view uri){
            return uri.starts_with(CollectionPrefix)?"project://"+std::string(uri.substr(CollectionPrefix.size())):std::string(uri);
        }
        const std::array<std::string,32>& LayerNames(bool visibility) const { return visibility ? visibilityLayers : collisionLayers; }
        std::string LayerName(unsigned bit, bool visibility=false) const;
        std::filesystem::path Root() const { return file.parent_path(); }
    };

    Result<std::filesystem::path> ResolveProjectUri(const std::filesystem::path& root, std::string_view uri);
    inline Result<std::filesystem::path> ResolveAssetUri(const Descriptor& project,std::string_view uri){
        if(project.installedView && uri.starts_with(Descriptor::CollectionPrefix))
            return ResolveProjectUri(project.Root(),Descriptor::NativeUri(uri));
        return ResolveProjectUri(project.Root(),uri);
    }
    Result<void> WriteLayerName(Descriptor&, unsigned bit, std::string name, bool visibility=false);
    Result<Descriptor> OpenProject(const std::filesystem::path& fileOrDirectory);
    Result<void> LoadEditorProfile(Descriptor&);
    // The caller populates and validates the scene and declared assets in the unpublished directory.
    using InstantiateTemplate = Result<void>(const Descriptor&, const std::filesystem::path& templateRoot);
    Result<Descriptor> CreateProject(const std::filesystem::path& parent, std::string_view name,
        const std::filesystem::path& templateRoot, InstantiateTemplate& instantiate);
    Result<void> ValidateName(std::string_view name);
    std::uint64_t NewId();
    std::string FormatId(std::uint64_t id);
    Result<std::uint64_t> ParseId(std::string_view text, const std::filesystem::path& file);
}
