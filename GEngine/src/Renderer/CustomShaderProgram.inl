// File provenance is explicit. A memory-only source label is never read as
// a path. Both forms use the same authored and packed interfaces.
namespace SceneShaders
{
    std::array<Asset::ShaderSource, 2> MaterialStages(const Sources& inputs, const std::array<std::string, 2>& names)
    {
        std::array<Asset::ShaderSource, 2> result{};
        for (size_t i = 0; i < names.size(); ++i)
        {
            const auto& stage = inputs.stages.at(names[i]);
            if (!stage.error.empty()) throw std::runtime_error(stage.error);
            result[i] = {i ? Asset::FRAGMENT : Asset::VERTEX, stage.text, names[i]};
        }
        return result;
    }

    Recipe CustomRecipe(const MaterialShaderDescription& description, const Variant& selected)
    {
        Recipe result;
        const auto schema = description.Parameters();
        const auto bindings = description.Program().Bindings();
        result.bindings.assign(bindings.begin(), bindings.end());
        std::vector<std::string> textures;
        for (const auto& texture : description.Textures()) textures.push_back(texture.name);
        result.inspectPacked = [names = std::move(textures)](const Asset::Shader& shader) {
            return InspectPacked(shader, true, names);
        };
        result.label = std::format("Custom material   {}   (variant {})", selected.stages.back().label, selected.key.value);
        if (description.FileBacked())
        {
            const std::array names{selected.stages.front().label, selected.stages.back().label};
            result.roots.assign(names.begin(), names.end());
            const auto keys = description.FileVariants();
            result.pack = [names, bindings = result.bindings, variants = std::vector<Asset::ShaderVariant>(keys.begin(), keys.end()),
                           key = selected.key](const Sources& inputs) {
                auto stages = MaterialStages(inputs, names);
                auto desc = Asset::ShaderDescription::Create({stages, bindings, variants, true});
                if (!desc) throw std::runtime_error(desc.error().log);
                auto refreshed = desc->Select(key);
                if (!refreshed) throw std::runtime_error(refreshed.error().log);
                return **refreshed;
            };
        }
        else result.pack = [selected](const Sources&) { return selected; };
        result.materialPack = [parameters = std::vector<MaterialParameterDecl>(schema.begin(), schema.end())](Variant& variant) {
            for (auto& stage : variant.stages)
            {
                auto packed = RenderBackend::PackedStage(stage.source, false, parameters, stage.type);
                if (!packed) throw std::runtime_error(DescribeSceneResourceError(packed.error()));
                stage.source = std::move(*packed);
            }
        };
        return result;
    }

    bool CurrentDescription(const Recipe& recipe, const Variant& selected)
    {
        if (recipe.roots.empty() || !PublishedShaders()) return true;
        editorShaders->Register(recipe.roots);
        return recipe.pack(*PublishedShaders()).identity == selected.identity;
    }
}

std::expected<MaterialShaderDescription, Asset::ShaderError> MaterialShaderDescription::FromFiles(
    std::string vertex, std::string fragment, std::span<const MaterialShaderParameter> parameters,
    std::span<const MaterialTextureSlotDecl> textures, std::span<const Asset::ShaderVariant> variants) try
{
    const std::array files{std::move(vertex), std::move(fragment)};
    SceneShaders::Sources disk;
    auto stages = SceneShaders::MaterialStages(SceneShaders::Resolve(files, disk), files);
    return Build({stages, parameters, textures, variants}, true);
}
catch (const std::exception& e)
{
    return std::unexpected(Asset::ShaderError{Asset::ShaderErrorCode::FileRead, {}, {}, e.what()});
}

std::expected<bool, SceneResourceError> SceneRenderResources::PrepareMaterialPrograms(
    const MaterialShaderDescription& description, Asset::ShaderVariantKey key) try
{
    auto selected = description.Program().Select(key);
    if (!selected) return std::unexpected(SceneResourceError{"custom variant", selected.error()});
    if (!PublishedShaders()) return true;
    const std::array requests{SceneShaders::CustomRecipe(description, **selected)};
    if (!SceneShaders::CurrentDescription(requests.front(), **selected))
        return std::unexpected(SceneResourceError{"refresh the custom shader description", SceneResourceCode::ReloadStale});
    auto ready = SceneShaders::Prepare(requests);
    if (!ready) return std::unexpected(SceneResourceError{"custom program", ready.error()});
    return *ready;
}
catch (const std::exception& e)
{
    return std::unexpected(SceneResourceError{"custom program",
        Asset::ShaderError{Asset::ShaderErrorCode::InvalidInput, {}, {}, e.what()}});
}
