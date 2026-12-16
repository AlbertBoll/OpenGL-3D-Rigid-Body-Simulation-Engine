#pragma once
#include "Project/ProjectAsset.h"
#include "Project/ProjectEnvironment.h"
#include <atomic>
#include <memory>

namespace GEngine::Project
{
    enum class IntakeType { Model, Material, Texture, Environment };
    struct AssetIntakeRequest {
        IntakeType type{};
        std::filesystem::path file;
        std::string folder, name; // Portable folder under Assets; name is one path component.
        TextureRecord texture;
        MaterialRecord material;
        std::optional<Descriptor> sourceProject;
        SceneAssetRef sourceAsset;
        std::array<std::filesystem::path,6> faces;
        unsigned cubeLimit{}; // Actual context edge limit captured by the Editor.
        float modelScale=1.f;
        bool convertZUp{};
        struct SourceBinding { std::filesystem::path file; ModelTextureChannel channel{}; };
        std::array<std::optional<SourceBinding>,6> sourceBindings{};
        std::vector<std::filesystem::path> textureCandidates;
        std::filesystem::path derivedMeshes; // Editor-local, never serialized into an imported asset.
    };
    struct IntakeEntry {
        SceneAssetRef ref;
        IntakeType type;
        std::string name;
        TextureRole role{};
    };
    struct StagedAssetIntake {
        StagedAssetIntake()=default;
        StagedAssetIntake(const StagedAssetIntake&)=delete;
        ~StagedAssetIntake();
        Descriptor owner,previewProject;
        std::shared_ptr<void> stagingLease;
        std::vector<std::filesystem::path> writtenFiles;
        std::filesystem::path staging;
        std::string folderUri;
        SceneAssetRef asset;
        std::vector<IntakeEntry> entries;
        std::vector<std::pair<SceneAssetRef,TextureRole>> existingTextures;
        std::vector<std::string> dependencies;
        std::vector<std::filesystem::path> sourceFiles;
        std::vector<std::pair<std::filesystem::path,std::filesystem::path>> capturedFiles;
        std::optional<ModelRecord> model;
        MeshDerivedData meshWork;
        std::shared_ptr<PreparedEnvironment> environment;
        size_t vertices{},triangles{},meshes{},materials{};
        int width{},height{};
        struct NodeSummary { std::string name; std::optional<size_t> parent; size_t meshes{}; };
        std::vector<NodeSummary> nodes;
        std::array<Vec3f,2> sourceBounds{},preparedBounds{};
        std::optional<ModelImage> previewImage;
        Asset::TextureColorSpace textureColorSpace{};
        std::optional<MaterialRecord> previewMaterial;
        std::vector<std::pair<std::filesystem::path,ModelImage>> sourceThumbnails;
        std::map<std::string,PreparedProjectImage> decodedSources;
    };
    Result<std::unique_ptr<StagedAssetIntake>> StageAssetIntake(const Descriptor&,const AssetIntakeRequest&,const std::atomic_bool&);
    struct IntakeRecovery { std::filesystem::path path; std::string status; bool removable{}; };
    std::vector<IntakeRecovery> InspectIntakeRecovery(const Descriptor&);
    Result<void> RemoveAbandonedIntake(const Descriptor&,const std::filesystem::path&);
    Result<void> VerifyIntakeSources(const StagedAssetIntake&,const std::atomic_bool&);
    Result<void> PublishAssetIntake(const Descriptor& current,StagedAssetIntake&);
}
