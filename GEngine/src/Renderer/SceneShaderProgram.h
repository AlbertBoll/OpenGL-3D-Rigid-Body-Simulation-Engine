#pragma once

#include "Assets/Shaders/Shader.h"
#include <functional>

namespace GEngine::SceneShaders
{
    struct Sources;
    using Variant = Asset::ShaderVariantSource;
    using PackedInterface = std::expected<std::vector<Asset::ShaderReflection>, Asset::ShaderError>;

    struct Recipe
    {
        std::string label;
        std::vector<std::string> roots;
        // Captures only immutable CPU inputs. Never capture a renderer, GL
        // context, pass reference, caller-owned span or material instance.
        std::function<Variant(const Sources&)> pack;
        bool coverage{};
        bool environment{};
        // Only typed triangle receivers have a known, safe first-use draw.
        bool receiver{}, primary{};
        // Opt in only for a known compute kernel with no sampler aliases.
        // Its importer dispatch has zero groups and no scene bindings.
        bool prepareDispatch{};
        // View-dependent replay variants transfer to their actual consumer.
        bool replay{};
        // A custom recipe first validates the authored interface, then applies
        // the same material packing adapter as its initial publication.
        std::function<void(Variant&)> materialPack;
        std::function<PackedInterface(const Asset::Shader&)> inspectPacked;
        std::vector<Asset::ShaderBindingDecl> bindings;
    };

    struct Input
    {
        Asset::ShaderStage stage;
        std::string file;
    };

    // One description supplies first creation, replacement and warm restore.
    // The optional adapter specializes a template before canonical packing.
    Recipe Files(std::string label, std::initializer_list<Input> roots, std::uint32_t key = 0,
                 std::string defines = {}, std::function<void(Asset::ShaderStage, std::string&)> adapter = {});
    Recipe MaskReplay(bool extended,bool reflected=false);
    enum class PlanarPass { None, Capture, Masked, MaskedExtended, Receiver };
    Recipe Planar(PlanarPass);
    Asset::ShaderCreationResult Create(const Recipe&, std::string* geometry = nullptr);
    Asset::ShaderCreationResult CreateFromFiles(std::span<const std::string> paths);
    // Called by resumable loading paths. False means retry next frame.
    // Replay can claim its entire verified batch without packing it again.
    std::expected<bool, Asset::ShaderError> Prepare(std::span<const Recipe>, std::span<Asset::Shader*> claim = {});
    void AppendViewMaterials(std::vector<Recipe>&);
    void AppendPostProcessing(std::vector<Recipe>&);
    std::uint64_t CoverageRevision() noexcept;
}
