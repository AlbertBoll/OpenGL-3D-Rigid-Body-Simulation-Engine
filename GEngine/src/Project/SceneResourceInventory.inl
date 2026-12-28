// Included by ProjectAsset.cpp to share its model schema and budgeted image reader.
namespace
{
    struct ModelForecast
    {
        std::vector<std::pair<ModelSlotKey, SceneAssetRef>> slots;
        std::string geometry;
        size_t indices{}, sourceBytes{};
    };

    Result<ModelForecast> InventoryModel(const Descriptor& project, const SceneAssetRef& ref)
    {
        auto path = ResolveAssetUri(project, ref.uri);
        if (!path) return std::unexpected(path.error());
        auto file = Wire::Read(*path);
        if (!file) return std::unexpected(file.error());
        auto header = Wire::Header(**file, "GEngineModel", *path);
        if (!header) return std::unexpected(header.error());
        auto* root = *header;
        auto settings = DecodeSettings(project, ref.uri, root);
        if (!settings) return std::unexpected(settings.error());
        auto invalid = [&] { return Fail(ErrorCode::InvalidDocument, *path, "Invalid model resource inventory."); };
        if (settings->asset.id != ref.id) return invalid();

        ModelForecast out;
        out.geometry = std::move(settings->geometryKey);
        ModelRecord model;
        model.uri = ref.uri;
        auto* materials = yyjson_obj_get(root, "materials");
        for (size_t i = 0; i < yyjson_arr_size(materials); ++i) {
            auto id = ParseId(Wire::String(yyjson_obj_get(yyjson_arr_get(materials, i), "id")), *path);
            if (!id) return std::unexpected(id.error());
            model.materialIds.push_back(*id);
        }
        auto* sources = yyjson_obj_get(root, "sources");
        for (size_t i = 0; i < yyjson_arr_size(sources); ++i) {
            auto* source = yyjson_arr_get(sources, i);
            const auto name = Wire::String(yyjson_obj_get(source, "path"));
            if (i && !name.ends_with(".bin")) continue; // Image sidecars have their own stores.
            const auto bytes = yyjson_get_uint(yyjson_obj_get(source, "bytes"));
            if (bytes > DefaultModelRequestBytes - out.sourceBytes) return invalid();
            out.sourceBytes += bytes;
        }
        auto* meshes = yyjson_obj_get(root, "meshes");
        for (size_t i = 0; i < yyjson_arr_size(meshes); ++i) {
            auto* parts = yyjson_obj_get(yyjson_arr_get(meshes, i), "primitives");
            for (size_t p = 0; p < yyjson_arr_size(parts); ++p) {
                std::uint32_t count{};
                if (!Wire::Fields::number(yyjson_obj_get(yyjson_arr_get(parts, p), "indexCount"), count)) return invalid();
                out.indices += count;
            }
        }
        auto* nodes = yyjson_obj_get(root, "nodes");
        for (std::uint32_t n = 0; n < yyjson_arr_size(nodes); ++n) {
            auto* list = yyjson_obj_get(yyjson_arr_get(nodes, n), "meshes");
            for (size_t i = 0; i < yyjson_arr_size(list); ++i) {
                std::uint32_t m{};
                if (!Wire::Fields::number(yyjson_arr_get(list, i), m) || m >= yyjson_arr_size(meshes)) return invalid();
                auto* parts = yyjson_obj_get(yyjson_arr_get(meshes, m), "primitives");
                for (std::uint32_t p = 0; p < yyjson_arr_size(parts); ++p) {
                    std::uint32_t slot{};
                    if (!Wire::Fields::number(yyjson_obj_get(yyjson_arr_get(parts, p), "slot"), slot) ||
                        slot >= model.materialIds.size()) return invalid();
                    ModelSlotKey key{n, m, p};
                    auto it = settings->defaults.find(key);
                    auto asset = it == settings->defaults.end() ? ImportedMaterial(model, slot) : it->second;
                    if (it != settings->defaults.end() && project.installedView)
                        asset.uri = Descriptor::CollectionUri(asset.uri);
                    out.slots.emplace_back(key, std::move(asset));
                }
            }
        }
        return out;
    }

    Result<SceneResourceInventory::Image> InventoryImage(const Descriptor& project, const SceneAssetRef& ref,
        bool border, std::filesystem::path& source)
    {
        auto t = ReadTexture(project, ref.uri);
        if (!t) return std::unexpected(t.error());
        if (t->id != ref.id) return Fail(ErrorCode::Conflict, project.file, "Texture reference ID mismatch.");
        auto path = ResolveAssetUri(project, t->source);
        if (!path) return std::unexpected(path.error());

        PreparedModel scratch;
        MeshImportControl control{DefaultModelRequestBytes};
        ImportDetail::Context context{path->parent_path(), scratch, control, control.maxEngineBytes};
        ImportDetail::ImageBudgetScope scope(context);
        std::ifstream input(*path, std::ios::binary);
        stbi_io_callbacks io{
            [](void* p, char* dst, int count) {
                auto& stream = *static_cast<std::ifstream*>(p);
                stream.read(dst, count);
                return int(stream.gcount());
            },
            [](void* p, int count) { static_cast<std::ifstream*>(p)->seekg(count, std::ios::cur); },
            [](void* p) { return int(!*static_cast<std::ifstream*>(p)); }
        };
        int width{}, height{}, channels{};
        if (!input || !stbi_info_from_callbacks(&io, &input, &width, &height, &channels) || width < 1 || height < 1 ||
            size_t(width) * height > OpeningImageBudget() / 4)
            return Fail(ErrorCode::InvalidDocument, *path, "Unreadable or oversized project texture header.");
        const size_t texels = size_t(width) * height +
            (t->mips == Asset::TextureMipIntent::Generate ? DerivedTexture::MipBytes(width, height, 1) : 0);
        border |= t->Sampling().UsesBorder2D();
        // Packed ORM is provisional until the decoder proves the omitted channels constant.
        const bool compact = t->role == TextureRole::PackedORM && t->colorSpace == Asset::TextureColorSpace::Linear && !border;
        source = std::move(*path);
        return SceneResourceInventory::Image{std::move(*t), {}, texels * (compact ? 2 : 4), texels * 4, border};
    }
}

Result<SurfacePreview> PreviewSurface(const std::filesystem::path& path,bool panelsOnly)
{
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    const std::streamoff length=file.tellg();
    std::array<unsigned,14> header{};
    unsigned signature[2]{};
    if(!file || length<88 || length>UINT32_MAX || !file.seekg(0) ||
       !file.read(reinterpret_cast<char*>(header.data()),sizeof(header)) ||
       std::memcmp(header.data(),"GEHF0001",8) || header[10]<16 || bool(header[13])!=bool(header[12]) || header[13]>65535 ||
       88ull+60ull*header[13]+4ull*(size_t(header[10])+header[11]+header[12])!=size_t(length) ||
       !file.seekg(56+60*header[13]) || !file.read(reinterpret_cast<char*>(signature),sizeof(signature)) ||
       signature[0]!=0x32564c53u || (signature[1]!=2 && signature[1]!=3 && signature[1]!=4) ||
       (signature[1]==4 && (header[13] || !header[11])))
        return std::unexpected(Error{ErrorCode::InvalidDocument,path,
            "Surface lighting needs a compatible .gehf file beside the lightmap."});
    const size_t words=header[10]+(panelsOnly ? 0ull : size_t(header[11])+header[12]);
    return SurfacePreview{4*words,header[13]!=0,header[11]!=0,signature[1]==3,signature[1]==4,size_t(length)};
}

Result<SceneResourceInventory> InventoryScene(const Descriptor& project, std::span<const EntityRecord> entities,
    const SceneViewSettings& view, const std::function<bool()>& cancelled,
    const std::function<void(const SceneResourceInventory&)>& headers) try
{
    auto stopped = [&] { return Fail(ErrorCode::Conflict, project.file, "Scene inventory cancelled."); };
    SceneResourceInventory out;
    std::map<std::string, ModelForecast> models;
    std::set<std::string> geometry;
    struct Binding { std::uint64_t id{}; bool border{}; };
    std::map<std::string, Binding> bindings;
    auto addMaterial = [&](const SceneAssetRef& ref) -> Result<void> {
        if (!ref.id) return {};
        const auto& uri = ref.uri;
        const auto id = ref.id;
        if (auto found = out.materials.find(uri); found != out.materials.end()) {
            if (found->second.id != id) return Fail(ErrorCode::Conflict, project.file, "Conflicting material identities.");
            return {};
        }
        if (cancelled()) return stopped();
        auto m = ReadMaterial(project, uri);
        if (!m) return std::unexpected(m.error());
        if (m->id != id) return Fail(ErrorCode::Conflict, project.file, "Material reference ID mismatch.");
        for (const auto& binding : m->bindings) if (binding) {
            auto& entry = bindings[binding->asset.uri];
            if (!entry.id) out.imageOrder.push_back(binding->asset);
            else if (entry.id != binding->asset.id) return Fail(ErrorCode::Conflict, project.file, "Conflicting texture identities.");
            entry.id = binding->asset.id;
            entry.border |= binding->sampler && binding->sampler->UsesBorder2D();
        }
        out.materials.emplace(uri, std::move(*m));
        return {};
    };
    auto sky = [&](const SceneAssetRef& ref) {
        if (out.skies.contains(ref.uri)) return;
        auto record = ReadEnvironment(project, ref.uri);
        // The ordinary loader decides whether a missing optional probe is usable.
        if (record && record->id == ref.id) out.skies.emplace(ref.uri, std::move(*record));
    };
    for (const auto& e : entities) {
        if (cancelled()) return stopped();
        if (e.mesh) {
            if (auto added = addMaterial(e.mesh->material); !added) return std::unexpected(added.error());
            ++out.procedural;
        }
        if (e.environment) sky(*e.environment);
        if (!e.model) continue;
        const auto& instance = *e.model;
        auto [it, first] = models.try_emplace(instance.asset.uri);
        auto& model = it->second;
        if (first) {
            auto forecast = InventoryModel(project, instance.asset);
            if (!forecast) return std::unexpected(forecast.error());
            model = std::move(*forecast);
            if (geometry.emplace(model.geometry).second) {
                // Saved packages do not include decoded vertex strides or arena occupancy.
                out.geometry += std::max(model.indices * 2, model.sourceBytes + model.indices * 3);
            }
        }
        std::map<ModelSlotKey, SceneAssetRef> overrides;
        for (const auto& edit : instance.overrides)
            overrides.emplace(ModelSlotKey{edit.node, edit.mesh, edit.primitive}, edit.material);
        for (const auto& [key, ref] : model.slots) {
            auto change = overrides.find(key);
            if (auto added = addMaterial(change == overrides.end() ? ref : change->second); !added)
                return std::unexpected(added.error());
        }
    }
    if (view.iblEnabled && view.localProbe && view.localProbe->Active()) sky(view.localProbe->environment);

    auto addLighting = [&](const std::string& uri) {
        auto path = ResolveProjectUri(project.Root(), uri);
        std::error_code ec;
        if (!path) return;
        auto bytes = std::filesystem::file_size(*path, ec);
        if (!ec && bytes <= (size_t{1} << 32)) {
            out.lighting += bytes;
            out.combinedLighting += bytes;
            out.largestLighting = std::max(out.largestLighting, size_t(bytes));
        }
    };
    // Mixed surface data has no trial-view cost. The entire pair is
    // forecast again after outgoing retirement, including transfer storage.
    if(!view.MixedSurface() && view.directionalLightmap)addLighting(view.directionalLightmap->uri);
    if(!view.MixedSurface() && view.lightingQuality!=LightingQuality::Standard){
        const auto path=ResolveProjectUri(project.Root(),view.LightingUri());
        if(!path)return std::unexpected(path.error());
        const auto surface=PreviewSurface(*path,view.lightingQuality==LightingQuality::Balanced);
        if(!surface)return std::unexpected(surface.error());
        // The file is an upper bound until authentication and packing. Only
        // one verified transfer page and its transient copy can overlap it.
        out.lighting+=surface->bytes;
        out.surfaceFileBytes=surface->fileBytes;
        out.largestLighting=std::max(out.largestLighting,StaticLighting::SurfaceTransfer(surface->bytes));
    }
    if(const auto& depth=view.reflectionVisibility; !view.MixedSurface() && depth){
        addLighting(depth->uri);
        if(!depth->radianceSha256.empty())addLighting(depth->RadianceUri());
    }
    if (!view.MixedSurface() && view.UsesIrradianceField()) addLighting(view.irradianceField->uri);

    // No image reuse, alias or publication decision until every source has
    // been authenticated. The header callback only extracts numeric bounds.
    std::vector<std::filesystem::path> sources;
    sources.reserve(bindings.size());
    for (const auto& [uri, binding] : bindings) {
        if (cancelled()) return stopped();
        auto image = InventoryImage(project, {binding.id, uri}, binding.border, sources.emplace_back());
        if (!image) return std::unexpected(image.error());
        out.images.emplace(uri, std::move(*image));
    }
    headers(out);
    auto path = sources.begin();
    for (auto& [uri, image] : out.images) {
        if (cancelled()) return stopped();
        auto digest = DerivedTexture::SourceDigest(*path, OpeningImageBudget(), cancelled);
        if (!digest) return Fail(ErrorCode::Conflict, *path, "Cannot verify the project texture within the opening budget.");
        image.source = *digest;
        ++path;
    }
    return out;
}
catch (const std::exception& e) { return Fail(ErrorCode::InvalidDocument, project.file, e.what()); }
