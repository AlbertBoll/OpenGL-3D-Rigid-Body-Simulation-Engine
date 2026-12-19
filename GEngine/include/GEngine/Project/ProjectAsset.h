#pragma once

#include "Project/ProjectDescriptor.h"
#include "Project/SceneDocument.h"
#include "Renderer/SceneRenderResources.h"
#include <optional>
#include <map>
#include <vector>

namespace GEngine::Project
{
    struct CollectionAsset
    {
        SceneAssetRef ref;
        std::string title;
        std::vector<std::string> groups;
        std::uint64_t groupId{};
    };
    struct StarterCollection
    {
        Descriptor source;
        std::vector<CollectionAsset> assets;
    };
    Result<StarterCollection> ReadStarterCollection(const std::filesystem::path& directory);
    Result<void> UseCollectionAsset(const StarterCollection&, const CollectionAsset&, const Descriptor& destination);

    enum class ModelTextureUse { BaseColor, Normal, Metallic, Roughness, Occlusion, Emissive };
    enum class ModelTextureChannel { RGB, RGBA, R, G, B, A };
    enum class TextureRole { BaseColor, Emissive, Normal, Scalar, PackedORM };
    inline Asset::SamplerDesc WorldTextureSampler(unsigned anisotropy,unsigned finestMip=0)
    {
        Asset::SamplerDesc result;
        result.mipFilter = Asset::SamplerMipFilter::Linear;
        result.anisotropy = Asset::SamplerAnisotropy::ClampToLimit;
        result.maxAnisotropy = static_cast<float>(anisotropy);
        result.finestMip = finestMip;
        return result;
    }
    struct TextureRecord
    {
        std::uint64_t id = 0;
        std::string name, source;
        Asset::TextureColorSpace colorSpace = Asset::TextureColorSpace::SRGB;
        Asset::ImageOrientation orientation = Asset::ImageOrientation::TopLeft;
        Asset::TextureMipIntent mips = Asset::TextureMipIntent::Generate;
        std::optional<Asset::SamplerDesc> sampler;
        TextureRole role = TextureRole::BaseColor;
        bool UsesWorldSampler() const { return !sampler && mips == Asset::TextureMipIntent::Generate; }
        Asset::SamplerDesc Sampling(unsigned worldAnisotropy = 16) const
        {
            if (sampler) return *sampler;
            return UsesWorldSampler() ? WorldTextureSampler(worldAnisotropy) : Asset::SamplerDesc{};
        }
        bool operator==(const TextureRecord&) const = default;
    };
    struct TextureReference
    {
        SceneAssetRef asset;
        ModelTextureChannel channel = ModelTextureChannel::RGBA;
        std::optional<Asset::SamplerDesc> sampler;
        bool operator==(const TextureReference&) const = default;
    };
    struct MaterialRecord
    {
        std::uint64_t id = 0;
        std::string name;
        MaterialAuthoringDesc factors{.useMeshTangents=true};
        std::array<std::optional<TextureReference>, 6> bindings;
        bool operator==(const MaterialRecord&) const = default;
    };
    namespace DerivedTexture { struct Backing; }

    struct MaterialCache
    {
        using Digest=std::array<unsigned char,32>;
        struct Image
        {
            TextureRecord record;
            std::string revision;
            Asset::TextureHandle handle;
            std::optional<Digest> digest{};
            // A content digest identifies the source. Only this exact registry
            // revision may use its verified stored pixels for reconstruction.
            std::uint64_t residentRevision{};
            std::shared_ptr<const DerivedTexture::Backing> backing;
            bool operator==(const Image&) const = default;
        };
        struct Material {
            MaterialRecord record;
            MaterialHandle handle;
            bool operator==(const Material&) const = default;
        };
        std::map<std::string, Image> textures;
        std::map<std::string, Material> materials;
        size_t uploads = 0;
        bool operator==(const MaterialCache&) const = default;
    };
    std::optional<MaterialCache::Digest> AssetSourceDigest(const std::filesystem::path&);
    Result<TextureRecord> ReadTexture(const Descriptor&, std::string_view uri);
    Result<SceneAssetRef> InspectAsset(const Descriptor&, std::string_view uri, std::string* authoredName = nullptr);
    Result<MaterialRecord> ReadMaterial(const Descriptor&, std::string_view uri);
    Result<void> WriteTexture(const Descriptor&, std::string_view uri, const TextureRecord&);
    Result<void> WriteMaterial(const Descriptor&, std::string_view uri, const MaterialRecord&);
    Result<SceneAssetRef> ImportTexture(const Descriptor&, const std::filesystem::path&, Asset::TextureColorSpace);
    Result<SceneAssetRef> ImportTexture(const Descriptor&, const std::filesystem::path&, TextureRecord settings);
    Result<SceneAssetRef> CreateMaterialAsset(const Descriptor&, std::string_view name, const MaterialRecord* clone = nullptr);
    Result<MaterialHandle> ResolveMaterial(const Descriptor&, std::uint64_t expectedId, std::string_view uri,
        SceneRenderResources&, MaterialCache&);
    Result<void> ApplyMaterial(const Descriptor&, std::string_view uri, const MaterialRecord&, SceneRenderResources&, MaterialCache&);
    Result<void> ApplyTexture(const Descriptor&, std::string_view uri, const TextureRecord&, SceneRenderResources&, MaterialCache&);
    Result<void> ReloadTexture(const Descriptor&, std::string_view uri, SceneRenderResources&, MaterialCache&);
    Result<void> ReplaceTextureSource(const Descriptor&, std::string_view uri, const std::filesystem::path& source,
        SceneRenderResources&, MaterialCache&);
    Result<void> ReplaceTextureSource(const Descriptor&, std::string_view uri, const std::filesystem::path& source,
        SceneRenderResources&, MaterialCache&, TextureRecord* published);
    Result<MaterialTextureValue> ResolveTextureAsset(const Descriptor&, std::uint64_t expectedId, std::string_view uri,
        SceneRenderResources&, MaterialCache&);
    struct ModelTextureBinding
    {
        std::size_t image;
        ModelTextureChannel channel;
        Asset::TextureColorSpace colorSpace;
        Asset::SamplerDesc sampler;
    };
    struct ModelMaterial
    {
        std::string name;
        MaterialAuthoringDesc factors;
        std::array<std::optional<ModelTextureBinding>, 6> bindings;
    };
    struct ModelImage
    {
        std::string name;
        // Relative to the package's Source folder, including deterministic embedded extraction.
        std::string sourceKey;
        int width = 0, height = 0;
        std::vector<std::byte> rgba; // top-left, no transfer function applied
        int sourceChannels{};
    };
    // CPU-only texture preparation. Publication remains on the render context owner.
    struct PreparedProjectImage { ModelImage image; std::string revision; };
    struct ModelRecord;
    struct ImagePixelDeleter { void operator()(std::byte*) const noexcept; };
    struct OpeningImage {
        ModelImage image;
        std::string revision;
        Asset::TextureHandle existing;
        std::optional<MaterialCache::Digest> digest{};
        std::unique_ptr<std::byte,ImagePixelDeleter> allocation;
        Asset::TextureFormat format=Asset::TextureFormat::RGBA8;
        bool previousDocument{};
        size_t Stride() const {return size_t(image.width)*(format==Asset::TextureFormat::PackedMaterialBG8?2u:4u);}
        std::span<std::byte> Pixels() {
            return {allocation?allocation.get():image.rgba.data(),Stride()*size_t(image.height)};
        }
    };
    size_t OpeningImageBudget();
    // CPU preparation may borrow importer pixels after checking the exact bound file.
    Result<OpeningImage> PrepareOpeningImage(const Descriptor&,const TextureRecord&,const MaterialCache&,
        ModelRecord*,bool reload=false,const MaterialCache::Image* previous=nullptr,size_t budget=SIZE_MAX);
    Result<PreparedProjectImage> PrepareProjectImage(const Descriptor&, const TextureRecord&);
    // Binds only already-published images. Draft previews must never decode on the render thread.
    Result<MaterialAuthoringDesc> BindPreparedMaterial(const Descriptor&, const MaterialRecord&, SceneRenderResources&, MaterialCache&);
    Result<MaterialHandle> PublishPreparedMaterial(const Descriptor&, const std::string& uri, const MaterialRecord&,
        SceneRenderResources&, MaterialCache&);
    Result<bool> AdvancePreparedMaterial(const Descriptor&, const std::string& uri, const MaterialRecord&,
        SceneRenderResources&, MaterialCache&, bool primary=true);
    struct ModelNode
    {
        std::string name;
        std::optional<std::size_t> parent;
        std::array<float, 16> localMatrix; // Column-major, metres and Y up.
        std::vector<std::size_t> meshes;
        EditorTransformValue transform; // Validated decomposition used directly by the ECS.
    };
    struct ModelMesh
    {
        std::string name;
        std::optional<MeshAsset> geometry; // Released after publication. Submeshes retain primitive order, index ranges and default material slots.
    };
    struct ModelSource
    {
        std::string relativePath;
        std::vector<std::byte> bytes;
    };
    struct PreparedModel
    {
        std::string name, decoder;
        std::vector<ModelSource> sources; // Primary source first; captured sidecars follow once.
        std::vector<ModelImage> images;
        std::vector<ModelMaterial> materials;
        std::vector<ModelMesh> meshes;
        std::vector<ModelNode> nodes;
        std::size_t peakRequestBytes = 0;
    };
    struct ModelSettings {
        SceneAssetRef asset;
        ModelDefaults defaults;
        std::string geometryKey; // Captured import inventory, independent of display name and remappings.
    };
    Result<ModelSettings> ReadModelSettings(const Descriptor&,std::string_view uri);
    Result<SceneAssetRef> WriteModelSettings(const Descriptor&,const SceneAssetRef&,const ModelDefaults& expected,
        const ModelDefaults& replacement,std::string_view copyName={});
    struct ModelRecord
    {
        std::uint64_t id = 0;
        std::string uri; // project://.../.gemodel
        std::vector<std::uint64_t> materialIds, imageIds;
        PreparedModel model;
        ModelDefaults defaults;
        std::string geometryKey;
        std::vector<SceneAssetRef> textureAssets; // Includes distinct color/data interpretations of shared image bytes.
        float importScale=1.f;
        bool convertZUp{};
    };
    // During first publication, matching project textures can take already validated
    // image payloads from the model before its transient import storage is released.
    Result<MaterialHandle> ResolveMaterial(const Descriptor&, std::uint64_t expectedId, std::string_view uri,
        SceneRenderResources&, MaterialCache&, ModelRecord* preparedModel);

    constexpr std::size_t DefaultModelRequestBytes = 64 * 1024 * 1024;
    Result<PreparedModel> PrepareModel(const std::filesystem::path& source,
        const MeshImportControl& control = {DefaultModelRequestBytes});
    Result<ModelRecord> ImportModel(const Descriptor& project, const std::filesystem::path& source,
        const MeshImportControl& control = {DefaultModelRequestBytes});
    // Only an explicit source reimport can update a captured revision. The
    // worker prepares a metadata edit, the document commits it after admission.
    struct ModelReimport
    {
        std::function<Result<void>(std::string&)> save;
        std::string emitted;
        std::vector<Asset::MeshHandle> replacements;
    };
    Result<ModelRecord> OpenModel(const Descriptor& project, std::string_view modelUri,
        const MeshImportControl& control = {DefaultModelRequestBytes}, ModelReimport* reimport = nullptr);

    struct ModelCache
    {
        struct Published { ModelRecord record; std::vector<Asset::MeshHandle> meshes, mirrored; };
        std::map<std::string, Published> models;
        std::optional<ModelRecord> pendingImport;
    };
    bool ShareModelGeometry(const ModelCache::Published&,const ModelSettings&,ModelCache& destination);
    Result<ModelCache::Published*> FindModelGeometry(const Descriptor&,const SceneAssetRef&,ModelCache&);
    SceneAssetRef ImportedMaterial(const ModelRecord&,std::uint32_t sourceSlot);
    void CacheImportedModel(ModelCache&, ModelRecord&&);
    struct ModelDrawBinding
    {
        std::uint32_t node, mesh, primitive;
        std::uint64_t entity, defaultMaterialId;
        std::string defaultMaterialUri;
    };
    struct ModelInstanceBinding
    {
        std::vector<std::uint64_t> nodes;
        std::vector<EditorTransformValue> defaults;
        std::vector<ModelDrawBinding> draws;
    };
    // Only an unpublished scene or an isolated studio can own this table.
    // Every outstanding draw keeps its original material reference, including
    // instance overrides. No temporary handle is inserted into MaterialCache.
    struct PreviewBindings
    {
        MaterialHandle neutral{};
        struct Draw { std::uint64_t entity, material; };
        std::map<std::string, std::vector<Draw>> pending;
        Result<MaterialHandle> Resolve(const Descriptor&, const SceneAssetRef&, std::uint64_t entity,
            SceneRenderResources&, MaterialCache&);
        Result<void> Install(const Descriptor&, _Scene&, SceneRenderResources&, const MaterialCache&, const std::string& uri);
    };
    Result<ModelInstanceBinding> InstantiateModel(const Descriptor&, _Scene&, _Entity root,
        const ProjectModelInstance&, const Component::VisibilityComponent&, SceneRenderResources&, MaterialCache&, ModelCache&,
        PreviewBindings* preview = nullptr);
}
