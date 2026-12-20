#include "gepch.h"
#include "Core/Utf8Path.h"
#include "ProjectJson.h"
#include "Core/UUID.h"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <format>
#include <unordered_set>

namespace GEngine::Project
{
    namespace fs = std::filesystem;
    namespace
    {
        std::unexpected<Error> Fail(ErrorCode code, const fs::path& file, std::string detail)
        {
            return std::unexpected(Error{code, file, std::move(detail)});
        }

        bool ValidTree(yyjson_val* node, unsigned depth)
        {
            if (depth > 64) return false;
            size_t index, count;
            yyjson_val* value;
            if (yyjson_is_obj(node)) {
                std::unordered_set<std::string_view> keys;
                yyjson_val* key;
                yyjson_obj_foreach(node, index, count, key, value) {
                    if (!keys.insert(Wire::String(key)).second || !ValidTree(value, depth + 1)) return false;
                }
            } else if (yyjson_is_arr(node)) {
                yyjson_arr_foreach(node, index, count, value) {
                    if (!ValidTree(value, depth + 1)) return false;
                }
            }
            return true;
        }

        struct StagingDirectory
        {
            fs::path path;
            ~StagingDirectory()
            {
                if (!path.empty()) {
                    std::error_code ec;
                    fs::remove_all(path, ec);
                }
            }
        };
    }

    std::uint64_t NewId()
    {
        std::uint64_t id = 0;
        while (!id) id = UUID{};
        return id;
    }

    std::string FormatId(std::uint64_t id) { return std::format("{:016x}", id); }

    Result<std::uint64_t> ParseId(std::string_view text, const fs::path& file)
    {
        std::uint64_t result{};
        if (text.size() == 16) {
            const auto [end, err] = std::from_chars(text.data(), text.data() + text.size(), result, 16);
            if (err == std::errc{} && end == text.data() + text.size() && result) return result;
        }
        return Fail(ErrorCode::InvalidDocument, file, "Expected a nonzero 16-digit hexadecimal ID.");
    }

    Result<void> ValidateName(std::string_view name)
    {
        if (name.empty() || name.size() > 180 || name.back() == '.' || name.back() == ' ' ||
            name.find_first_of("<>:\"/\\|?*") != name.npos ||
            std::ranges::any_of(name, [](unsigned char c) { return c < 32; }))
            return Fail(ErrorCode::InvalidName, {}, "Enter a portable filename without a trailing space or dot.");
        auto stem = std::string(name.substr(0, name.find('.')));
        std::ranges::transform(stem, stem.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" ||
            (stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) && std::isdigit(stem[3])))
            return Fail(ErrorCode::InvalidName, {}, "This name is reserved by Windows.");
        return {};
    }

    Result<fs::path> ResolveProjectUri(const fs::path& root, std::string_view uri)
    {
        if (!uri.starts_with("project://")) return Fail(ErrorCode::InvalidPath, root, "Expected project:// reference.");
        uri.remove_prefix(10);
        fs::path rel;
        for (;;) {
            const auto delimiter = uri.find('/');
            const auto part = uri.substr(0, delimiter);
            if (!ValidateName(part)) return Fail(ErrorCode::InvalidPath, root, "Invalid project URI component.");
            rel /= PathFromUtf8(part);
            if (delimiter == uri.npos) break;
            uri.remove_prefix(delimiter + 1);
        }
        std::error_code ec;
        auto canonicalRoot = fs::canonical(root, ec);
        if (ec) return Fail(ErrorCode::Io, root, ec.message());
        const auto target = fs::weakly_canonical(canonicalRoot / rel, ec);
        if (ec) return Fail(ErrorCode::Io, rel, ec.message());
        const auto within = target.lexically_relative(canonicalRoot);
        if (within.empty() || within == "." || *within.begin() == "..")
            return Fail(ErrorCode::InvalidPath, rel, "Project reference resolves outside the project.");
        return target;
    }

    Result<Wire::Document> Wire::Read(const fs::path& file, std::string* exactBytes)
    {
        constexpr std::uintmax_t maximum = 16 * 1024 * 1024;
        std::error_code ec;
        const auto size = fs::file_size(file, ec);
        if (ec) return Fail(ErrorCode::Io, file, ec.message());
        if (size > maximum) return Fail(ErrorCode::Limit, file, "Descriptor exceeds the 16 MiB document budget.");
        std::string bytes(static_cast<size_t>(size), '\0');
        std::ifstream stream(file, std::ios::binary);
        if (!stream.read(bytes.data(), static_cast<std::streamsize>(size)) || stream.peek() != EOF)
            return Fail(ErrorCode::Io, file, "Document read failed or the file changed during the read.");
        yyjson_read_err err{};
        Document doc(yyjson_read_opts(bytes.data(), bytes.size(), YYJSON_READ_NOFLAG, nullptr, &err), yyjson_doc_free);
        if (!doc) return Fail(ErrorCode::InvalidDocument, file, std::format("Invalid JSON at byte {}: {}", err.pos, err.msg));
        if (!ValidTree(yyjson_doc_get_root(doc.get()), 0))
            return Fail(ErrorCode::InvalidDocument, file, "Duplicate JSON key or nesting exceeds 64 levels.");
        if (exactBytes) *exactBytes = std::move(bytes);
        return doc;
    }

    Result<yyjson_val*> Wire::Header(yyjson_doc& doc, std::string_view format, const fs::path& file)
    {
        auto* root = yyjson_doc_get_root(&doc);
        if (!yyjson_is_obj(root) || String(yyjson_obj_get(root, "format")) != format)
            return Fail(ErrorCode::InvalidDocument, file, std::format("Expected {} document.", format));
        auto* version = yyjson_obj_get(root, "version");
        if (!yyjson_is_uint(version) || yyjson_get_uint(version) != 1)
            return Fail(ErrorCode::UnsupportedVersion, file, "Only document version 1 is supported.");
        return root;
    }

    Result<void> Wire::Write(const fs::path& file, yyjson_mut_doc& document, std::string* emittedBytes,
                             const std::string* expectedBytes, bool createOnly)
    {
        size_t size{};
        std::unique_ptr<char, decltype(&free)> bytes(yyjson_mut_write(&document, YYJSON_WRITE_PRETTY, &size), free);
        if (!bytes || size > 16 * 1024 * 1024) return Fail(ErrorCode::Limit, file, "Document cannot be encoded within budget.");
        std::string saved;
        if (emittedBytes) saved.assign(bytes.get(), size);
        std::error_code ec;
        auto staging = file.parent_path() / (".save-" + FormatId(NewId()));
        if (!fs::create_directory(staging, ec)) return Fail(ErrorCode::Io, staging, "Cannot create a private save directory.");
        StagingDirectory cleanup{staging};
        const auto temp = staging / "document";
        std::ofstream writer(temp, std::ios::binary);
        writer.write(bytes.get(), static_cast<std::streamsize>(size));
        writer.close();
        if (!writer) return Fail(ErrorCode::Io, file, "Cannot write complete document.");
        if (expectedBytes) {
            std::string current;
            if (!Read(file, &current) || current != *expectedBytes)
                return Fail(ErrorCode::Conflict, file, "The asset changed during reimport.");
        }
        // Publish the completed private file without replacing a concurrent save.
        // The staging guard releases the temporary name on either outcome.
        if (createOnly) fs::create_hard_link(temp, file, ec);
        else fs::rename(temp, file, ec);
        if (ec == std::errc::file_exists)
            return Fail(ErrorCode::Conflict, file, "A file with this name already exists. Choose another name.");
        if (ec) return Fail(ErrorCode::Io, file, ec.message());
        if (emittedBytes) *emittedBytes = std::move(saved);
        return {};
    }

    Result<Descriptor> OpenProject(const fs::path& fileOrDirectory)
    {
        std::error_code ec;
        auto file = fs::canonical(fileOrDirectory, ec);
        if (ec) return Fail(ErrorCode::Io, fileOrDirectory, ec.message());
        if (fs::is_directory(file, ec)) {
            fs::path match;
            for (fs::directory_iterator it(file, ec), end; !ec && it != end; it.increment(ec)) {
                if (it->path().extension() != ".geproject" || !it->is_regular_file(ec)) continue;
                if (!match.empty()) return Fail(ErrorCode::Conflict, file, "Select one of the project descriptors in this directory.");
                match = it->path();
            }
            if (ec || match.empty()) return Fail(ErrorCode::InvalidDocument, file, "Project directory requires a .geproject descriptor.");
            file = match;
        }
        if (file.extension() != ".geproject") return Fail(ErrorCode::InvalidDocument, file, "Select a .geproject descriptor.");
        auto doc = Wire::Read(file);
        if (!doc) return std::unexpected(doc.error());
        auto root = Wire::Header(**doc, "GEngineProject", file);
        if (!root) return std::unexpected(root.error());
        auto id = ParseId(Wire::String(yyjson_obj_get(*root, "projectId")), file);
        if (!id) return std::unexpected(id.error());
        const auto name = Wire::String(yyjson_obj_get(*root, "name"));
        if (auto valid = ValidateName(name); !valid) return std::unexpected(valid.error());
        const auto scene = Wire::String(yyjson_obj_get(*root, "startupScene"));
        const auto path = ResolveProjectUri(file.parent_path(), scene);
        if (!path) return std::unexpected(path.error());
        if (path->extension() != ".gescene" || !fs::is_regular_file(*path, ec))
            return Fail(ErrorCode::InvalidDocument, *path, "Missing or invalid startup scene.");
        auto* settings = yyjson_obj_get(*root, "settings");
        if (Wire::String(yyjson_obj_get(settings,"physicsBackend")) != "Jolt" ||
            Wire::String(yyjson_obj_get(settings,"units")) != "metres" || Wire::String(yyjson_obj_get(settings,"upAxis")) != "Y")
            return Fail(ErrorCode::InvalidDocument, file, "Unsupported project backend, units or up axis.");
        Descriptor result{file,*id,std::string(name),std::string(scene)};
        for(bool visibility : {false,true}){
            auto* labels=yyjson_obj_get(settings,visibility ? "visibilityLayers" : "collisionLayers");
            if(!labels)continue;
            if(!yyjson_is_arr(labels)||yyjson_arr_size(labels)!=32)return Fail(ErrorCode::InvalidDocument,file,"Layer definitions require 32 indexed names.");
            auto& names=visibility ? result.visibilityLayers : result.collisionLayers;
            for(unsigned i=0;i<32;++i){
                auto* label=yyjson_arr_get(labels,i);
                if(!yyjson_is_str(label)||yyjson_get_len(label)>96)return Fail(ErrorCode::InvalidDocument,file,"Invalid project layer name.");
                names[i]=Wire::String(label);
            }
        }
        return result;
    }

    Result<void> LoadEditorProfile(Descriptor& project)
    {
        auto file = project.file;
        file += ".editor.json";
        std::error_code ec;
        if (!fs::exists(file, ec)) {
            if (ec) return Fail(ErrorCode::Io, file, ec.message());
            return {};
        }
        auto doc = Wire::Read(file);
        if (!doc) return std::unexpected(doc.error());
        auto root = Wire::Header(**doc, "GEngineEditorProfile", file);
        if (!root) return std::unexpected(root.error());
        auto get = [&](const char* key) { return yyjson_obj_get(*root, key); };
        const auto scene = Wire::String(get("startupScene"));
        const auto folder = Wire::String(get("startupFolder"));
        const bool sandbox = yyjson_is_true(get("startupSandbox"));
        if (get("startupFolder")) {
            const auto path = ResolveProjectUri(project.Root(), folder);
            if (!path || !folder.starts_with("project://Assets/") || !fs::is_directory(*path, ec))
                return Fail(ErrorCode::InvalidDocument, file, "Invalid Content Browser folder.");
        }
        const auto path = ResolveProjectUri(project.Root(), scene);
        if (Wire::String(get("projectId")) != FormatId(project.id) ||
            (get("startupSandbox") && !yyjson_is_bool(get("startupSandbox"))) ||
            (sandbox ? get("startupScene") != nullptr
                     : (!path || path->extension() != ".gescene" || !fs::is_regular_file(*path, ec))) ||
            !yyjson_is_bool(get("preferCompact")) || !yyjson_is_uint(get("width")) || !yyjson_is_uint(get("height")))
            return Fail(ErrorCode::InvalidDocument, file, "Invalid Editor profile or missing project scene.");
        const auto w = yyjson_get_uint(get("width")), h = yyjson_get_uint(get("height"));
        if (!w || !h || w > 8192 || h > 8192)
            return Fail(ErrorCode::InvalidDocument, file, "Invalid Editor viewport dimensions.");
        project.editor = {std::string(scene), unsigned(w), unsigned(h), yyjson_get_bool(get("preferCompact")), std::string(folder), sandbox};
        return {};
    }

    std::string Descriptor::LayerName(unsigned bit,bool visibility) const
    {
        const auto& name=LayerNames(visibility).at(bit);
        return name.empty() ? (bit==0?"Default":std::format("Layer {}",bit+1)) : name;
    }

    Result<void> WriteLayerName(Descriptor& project,unsigned bit,std::string name,bool visibility)
    {
        if(bit>=32||name.size()>96||std::ranges::any_of(name,[](unsigned char c){return c<32;}))
            return Fail(ErrorCode::InvalidName,project.file,"Use at most 96 UTF-8 bytes for a layer name.");
        auto source=Wire::Read(project.file);if(!source)return std::unexpected(source.error());
        auto root=Wire::Header(**source,"GEngineProject",project.file);if(!root)return std::unexpected(root.error());
        const char* key=visibility?"visibilityLayers":"collisionLayers";
        auto& names=visibility?project.visibilityLayers:project.collisionLayers;
        auto* settings=yyjson_obj_get(*root,"settings");auto* labels=yyjson_obj_get(settings,key);
        if(Wire::String(yyjson_obj_get(*root,"projectId"))!=FormatId(project.id)||!yyjson_is_obj(settings)||
           (labels&&(!yyjson_is_arr(labels)||yyjson_arr_size(labels)!=32)))
            return Fail(ErrorCode::Conflict,project.file,"The project descriptor changed on disk.");
        for(unsigned i=0;i<32;++i)
            if(Wire::String(yyjson_arr_get(labels,i))!=names[i])
                return Fail(ErrorCode::Conflict,project.file,"Layer definitions changed on disk. Reopen the project.");
        if(name==names[bit])return {};
        auto proposed=project;
        auto& next=visibility?proposed.visibilityLayers:proposed.collisionLayers;next[bit]=std::move(name);
        for(unsigned i=0;i<32;++i)if(i!=bit&&proposed.LayerName(i,visibility)==proposed.LayerName(bit,visibility))
            return Fail(ErrorCode::InvalidName,project.file,"That layer name is already used.");
        Wire::MutableDocument copy(yyjson_doc_mut_copy(source->get(),nullptr),yyjson_mut_doc_free);
        if(!copy)return Fail(ErrorCode::Limit,project.file,"Cannot allocate project settings.");
        auto* target=yyjson_mut_obj_get(yyjson_mut_doc_get_root(copy.get()),"settings");
        yyjson_mut_obj_remove_key(target,key);
        auto* list=yyjson_mut_obj_add_arr(copy.get(),target,key);
        if(!list)return Fail(ErrorCode::Limit,project.file,"Cannot allocate layer names.");
        for(const auto& value:next)if(!yyjson_mut_arr_add_strcpy(copy.get(),list,value.c_str()))
            return Fail(ErrorCode::Limit,project.file,"Cannot encode layer names.");
        if(auto saved=Wire::Write(project.file,*copy);!saved)return saved;
        names=std::move(next);return {};
    }

    Result<Descriptor> CreateProject(const fs::path& parent, std::string_view name, const fs::path& templateRoot,
                                     InstantiateTemplate& instantiate)
    {
        if (auto valid = ValidateName(name); !valid) return std::unexpected(valid.error());
        std::error_code ec;
        const auto location = fs::canonical(parent, ec);
        if (ec || !fs::is_directory(location, ec)) return Fail(ErrorCode::Io, parent, "Choose an existing project location.");
        const auto folder = PathFromUtf8(name);
        const auto destination = location / folder;
        if (fs::exists(destination, ec)) return Fail(ErrorCode::Conflict, destination, "Destination already exists.");
        const auto staging = location / (".new-project-" + FormatId(NewId()));
        if (!fs::create_directory(staging, ec)) return Fail(ErrorCode::Io, staging, "Cannot create staging directory in project location.");
        StagingDirectory cleanup{staging};
        fs::path filename(folder);
        filename += ".geproject";
        Descriptor project{staging / filename, NewId(), std::string(name), "project://Assets/Scenes/Main.gescene"};
        if (auto result = instantiate(project, templateRoot); !result) return std::unexpected(result.error());
        Wire::MutableDocument doc(yyjson_mut_doc_new(nullptr), yyjson_mut_doc_free);
        if (!doc) return Fail(ErrorCode::Limit, staging, "Cannot allocate project document.");
        auto* root = yyjson_mut_obj(doc.get());
        yyjson_mut_doc_set_root(doc.get(), root);
        const std::string id = FormatId(project.id);
        auto* settings = yyjson_mut_obj_add_obj(doc.get(), root, "settings");
        if (!settings || !yyjson_mut_obj_add_str(doc.get(),root,"format","GEngineProject") ||
            !yyjson_mut_obj_add_uint(doc.get(),root,"version",1) || !yyjson_mut_obj_add_str(doc.get(),root,"projectId",id.c_str()) ||
            !yyjson_mut_obj_add_str(doc.get(),root,"name",project.name.c_str()) || !yyjson_mut_obj_add_str(doc.get(),root,"startupScene",project.startupScene.c_str()) ||
            !yyjson_mut_obj_add_str(doc.get(),settings,"physicsBackend","Jolt") || !yyjson_mut_obj_add_str(doc.get(),settings,"upAxis","Y") ||
            !yyjson_mut_obj_add_str(doc.get(),settings,"units","metres"))
            return Fail(ErrorCode::Limit, staging, "Cannot encode project descriptor.");
        if (auto written = Wire::Write(project.file, *doc); !written) return std::unexpected(written.error());
        if (auto verified = OpenProject(project.file); !verified) return std::unexpected(verified.error());
        // On Windows an existing destination directory cannot be replaced by rename.
        fs::rename(staging, destination, ec);
        if (ec) return Fail(ErrorCode::Conflict, destination, ec.message());
        cleanup.path.clear();
        project.file = destination / filename;
        return project;
    }
}
