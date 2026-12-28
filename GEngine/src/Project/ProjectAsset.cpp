#include "gepch.h"
#include "Core/Utf8Path.h"
#include "ProjectJson.h"
#include "SceneResourceInventory.h"
#include "../Renderer/StaticLightingPolicy.h"
#include "DerivedTextureCache.h"
#include "Project/ProjectAsset.h"
#include "Project/AssetIntake.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <format>
#include <limits>
#include <utility>
#include <set>
#include <iomanip>
#include <Windows.h>

namespace GEngine::Project::ImportDetail
{
    bool Context::Reserve(std::size_t bytes)
    {
        if (bytes > limit-used) return false;
        used+=bytes; peak=(std::max)(peak,used); return true;
    }
    void Context::Release(std::size_t bytes) { used-=bytes; }
    void* Context::Allocate(std::size_t bytes)
    {
        constexpr auto header=sizeof(std::max_align_t);
        if (bytes>SIZE_MAX-header || !Reserve(bytes+header)) return nullptr;
        auto* ptr=static_cast<std::byte*>(std::malloc(bytes+header));
        if (!ptr) { Release(bytes+header); return nullptr; }
        *reinterpret_cast<std::size_t*>(ptr)=bytes+header;
        return ptr+header;
    }
    void Context::Free(void* data)
    {
        if (!data) return;
        auto* ptr=static_cast<std::byte*>(data)-sizeof(std::max_align_t);
        Release(*reinterpret_cast<const std::size_t*>(ptr)); std::free(ptr);
    }
    namespace
    {
        thread_local Context* imageContext{};
        struct ImageBudgetScope {
            Context* previous;
            explicit ImageBudgetScope(Context& request):previous(std::exchange(imageContext,&request)){}
            ~ImageBudgetScope(){imageContext=previous;}
        };
        void* ResizeImage(void* old, std::size_t previous, std::size_t next)
        {
            void* fresh=imageContext->Allocate(next);
            if (fresh && old) { std::memcpy(fresh,old,(std::min)(previous,next)); imageContext->Free(old); }
            return fresh;
        }
    }
}

// Use the repository's decoder, with per-request allocation accounting for compressed input.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_MALLOC(n) GEngine::Project::ImportDetail::imageContext->Allocate(n)
#define STBI_REALLOC_SIZED(p,o,n) GEngine::Project::ImportDetail::ResizeImage(p,o,n)
#define STBI_FREE(p) GEngine::Project::ImportDetail::imageContext->Free(p)
#include "stb_image/stb_image.h"

namespace GEngine::Project
{
    namespace fs=std::filesystem;
    namespace
    {
        auto Fail(ErrorCode code, const fs::path& file, std::string detail)
        {return std::unexpected(Error{code,file,std::move(detail)});}
        std::string Portable(const fs::path& path)
        {
            const auto bytes=path.generic_u8string();
            return {reinterpret_cast<const char*>(bytes.data()),bytes.size()};
        }
        // A content revision for stale-file detection; package paths are separately confined.
        std::string Revision(const ModelSource& src)
        {
            std::uint64_t h=14695981039346656037ull;
            for (auto byte:src.bytes) { h^=std::to_integer<unsigned>(byte); h*=1099511628211ull; }
            return std::format("{:016x}",h);
        }
        struct Staging
        {
            fs::path path;
            ~Staging() { if (!path.empty()) { std::error_code ec; fs::remove_all(path,ec); } }
        };
        bool AddString(yyjson_mut_doc* doc, yyjson_mut_val* obj, const char* key, const std::string& value)
        { return yyjson_mut_obj_add_strncpy(doc,obj,key,value.data(),value.size()); }
        bool AddId(yyjson_mut_doc* doc, yyjson_mut_val* obj, const char* key, std::uint64_t value)
        { return AddString(doc,obj,key,FormatId(value)); }

        Result<ModelSettings> DecodeSettings(const Descriptor&,std::string_view,yyjson_val*);

        Result<void> WriteDependencies(const Descriptor& project,ModelRecord& record,const std::string& staging,const std::string& final)
        {
            struct TextureAsset {TextureRecord texture; SceneAssetRef ref;};
            // A source may serve two transfer functions. Keep the original PNG/JPEG
            // once, with one editable image document per actually used color space.
            std::map<std::pair<size_t,Asset::TextureColorSpace>,TextureAsset> derived;
            std::vector<bool> used(record.model.images.size());
            for (size_t i=0;i<record.model.materials.size();++i) {
                const auto& src=record.model.materials[i];
                MaterialRecord m{record.materialIds[i],src.name,src.factors};
                m.factors.useMeshTangents=true;
                for (size_t slot=0;slot<src.bindings.size();++slot) {
                    if (!src.bindings[slot]) continue;
                    const auto& b=*src.bindings[slot];
                    const auto key=std::pair{b.image,b.colorSpace};
                    auto found=derived.find(key);
                    if (found==derived.end()) {
                        const auto& image=record.model.images.at(b.image);
                        TextureRecord t; t.id=used.at(b.image)?NewId():record.imageIds[b.image]; used[b.image]=true;
                        t.name=image.name.empty()?image.sourceKey:image.name; t.source=final+"/Source/"+image.sourceKey;
                        t.colorSpace=b.colorSpace; t.sampler=b.sampler;
                        t.role=slot==0?TextureRole::BaseColor:slot==1?TextureRole::Normal:slot==5?TextureRole::Emissive:TextureRole::Scalar;
                        if (slot>=2 && slot<=4) {
                            for (const auto& mat:record.model.materials)
                                for (size_t j=2;j<=4;++j)
                                    if (j!=slot && mat.bindings[j] && mat.bindings[j]->image==b.image &&
                                        mat.bindings[j]->channel!=b.channel) t.role=TextureRole::PackedORM;
                        }
                        // Both adapters emit top-left UV0. Assimp's bottom-left
                        // source coordinates are flipped once by its adapter.
                        t.orientation=Asset::ImageOrientation::TopLeft;
                        const auto rel="/Textures/"+FormatId(t.id)+".getexture";
                        if (auto w=WriteTexture(project,staging+rel,t);!w) return w;
                        found=derived.emplace(key,TextureAsset{t,{t.id,final+rel}}).first;
                        record.textureAssets.push_back(found->second.ref);
                    }
                    TextureReference ref{found->second.ref,b.channel};
                    if (found->second.texture.sampler!=b.sampler) ref.sampler=b.sampler;
                    m.bindings[slot]=std::move(ref);
                }
                const auto rel="/Materials/"+FormatId(m.id)+".gematerial";
                if (auto w=WriteMaterial(project,staging+rel,m);!w) return w;
            }
            for (size_t i=0;i<used.size();++i) if (!used[i]) {
                const auto& image=record.model.images[i];
                TextureRecord t; t.id=record.imageIds[i]; t.name=image.name.empty()?image.sourceKey:image.name;
                t.source=final+"/Source/"+image.sourceKey;
                const auto rel="/Textures/"+FormatId(t.id)+".getexture";
                if (auto w=WriteTexture(project,staging+rel,t);!w) return w;
                record.textureAssets.push_back({t.id,final+rel});
            }
            return {};
        }

        Result<void> NormalizeImport(ModelRecord& record)
        {
            if(!std::isfinite(record.importScale) || record.importScale<=0 || record.importScale>10000)
                return Fail(ErrorCode::InvalidDocument,{},"Uniform scale must be greater than zero and at most 10000.");
            if(record.importScale==1 && !record.convertZUp)return {};
            glm::mat3 basis(1);
            if(record.convertZUp){basis[1]={0,0,-1};basis[2]={0,1,0};}
            const auto rotation=glm::quat_cast(basis);
            for(auto& node:record.model.nodes)if(!node.parent){
                auto& t=node.transform;
                t.translation=basis*t.translation*record.importScale;
                t.scale*=record.importScale;
                t.rotation=glm::normalize(rotation*t.rotation);
                for(int c=0;c<4;++c){
                    auto* v=node.localMatrix.data()+c*4;
                    const auto xyz=basis*Vec3f(v[0],v[1],v[2])*record.importScale;
                    for(int axis=0;axis<3;++axis){
                        if(!std::isfinite(xyz[axis]) || !std::isfinite(t.scale[axis]) || t.scale[axis]==0)
                            return Fail(ErrorCode::InvalidDocument,{},"Scale produces unrepresentable model coordinates.");
                        v[axis]=xyz[axis];
                    }
                }
            }
            return {};
        }
        Result<void> WriteModel(const ModelRecord& record, const fs::path& file, std::string_view displayName={})
        {
            Wire::MutableDocument doc(yyjson_mut_doc_new(nullptr),yyjson_mut_doc_free);
            if (!doc) return Fail(ErrorCode::Limit,file,"Model descriptor allocation failed.");
            auto* d=doc.get(); auto* root=yyjson_mut_obj(d); yyjson_mut_doc_set_root(d,root);
            const auto parent=record.uri.substr(0,record.uri.rfind('/'));
            auto* files=yyjson_mut_obj_add_arr(d,root,"sources"),*mats=yyjson_mut_obj_add_arr(d,root,"materials"),
                *images=yyjson_mut_obj_add_arr(d,root,"images"),*nodes=yyjson_mut_obj_add_arr(d,root,"nodes"),
                *meshes=yyjson_mut_obj_add_arr(d,root,"meshes"),*textures=yyjson_mut_obj_add_arr(d,root,"textureAssets");
            bool ok=files&&mats&&images&&nodes&&meshes&&textures&&yyjson_mut_obj_add_str(d,root,"format","GEngineModel") &&
                yyjson_mut_obj_add_uint(d,root,"version",1)&&AddId(d,root,"id",record.id)&&AddString(d,root,"name",record.model.name)&&
                AddString(d,root,"decoder",record.model.decoder)&&AddString(d,root,"primary",record.model.sources[0].relativePath);
            ok=ok&&yyjson_mut_obj_add_str(d,root,"coordinates","metres, right-handed, Y up, top-left UV0")&&
                yyjson_mut_obj_add_str(d,root,"materialMapping",record.model.decoder.starts_with("cgltf")?"glTF 2 metallic-roughness":
                    "Static diffuse, emission, opacity and named normal maps. Legacy specular and shininess have no metallic-roughness conversion.");
            if(record.importScale!=1 || record.convertZUp)
                ok=ok&&yyjson_mut_obj_add_real(d,root,"importScale",record.importScale)&&yyjson_mut_obj_add_bool(d,root,"convertZUp",record.convertZUp);
            for (const auto& src:record.model.sources) {
                auto* row=yyjson_mut_arr_add_obj(d,files);
                ok=ok&&row&&AddString(d,row,"path",src.relativePath)&&AddString(d,row,"revision",Revision(src))&&
                    yyjson_mut_obj_add_uint(d,row,"bytes",src.bytes.size());
            }
            for (std::size_t i=0;i<record.model.materials.size();++i) {
                auto* row=yyjson_mut_arr_add_obj(d,mats);
                ok=ok&&row&&AddId(d,row,"id",record.materialIds[i])&&AddString(d,row,"name",record.model.materials[i].name)&&
                    AddString(d,row,"uri",parent+"/Materials/"+FormatId(record.materialIds[i])+".gematerial");
            }
            for (const auto& t:record.textureAssets) {
                auto* row=yyjson_mut_arr_add_obj(d,textures);
                ok=ok&&row&&AddId(d,row,"id",t.id)&&AddString(d,row,"uri",t.uri);
            }
            for (std::size_t i=0;i<record.model.images.size();++i) {
                auto* row=yyjson_mut_arr_add_obj(d,images);
                ok=ok&&row&&AddId(d,row,"id",record.imageIds[i])&&AddString(d,row,"key",record.model.images[i].sourceKey);
            }
            for (const auto& n:record.model.nodes) {
                auto* row=yyjson_mut_arr_add_obj(d,nodes);
                auto* matrix=yyjson_mut_obj_add_arr(d,row,"localMatrix"), *indices=yyjson_mut_obj_add_arr(d,row,"meshes");
                ok=ok&&row&&matrix&&indices&&AddString(d,row,"name",n.name) &&
                    (n.parent ? yyjson_mut_obj_add_uint(d,row,"parent",*n.parent) : yyjson_mut_obj_add_null(d,row,"parent"));
                for (auto x:n.localMatrix) ok=ok&&yyjson_mut_arr_add_real(d,matrix,x);
                for (auto x:n.meshes) ok=ok&&yyjson_mut_arr_add_uint(d,indices,x);
            }
            for (const auto& m:record.model.meshes) {
                auto* row=yyjson_mut_arr_add_obj(d,meshes); auto* parts=yyjson_mut_obj_add_arr(d,row,"primitives");
                ok=ok&&row&&parts&&AddString(d,row,"name",m.name);
                for (const auto& sub:m.geometry->Submeshes()) {
                    auto* p=yyjson_mut_arr_add_obj(d,parts);
                    ok=ok&&p&&yyjson_mut_obj_add_uint(d,p,"firstIndex",sub.firstElement)&&
                        yyjson_mut_obj_add_uint(d,p,"indexCount",sub.elementCount)&&yyjson_mut_obj_add_uint(d,p,"slot",sub.materialSlot);
                }
            }
            if (!displayName.empty()) ok=ok && AddString(d,root,"displayName",std::string(displayName));
            if (!ok) return Fail(ErrorCode::Limit,file,"Cannot encode full model inventory.");
            return Wire::Write(file,*d);
        }
    }

    Result<std::size_t> ImportDetail::Context::Capture(std::string_view value)
    {
        const auto lexical=PathFromUtf8(value);
        if (lexical.empty() || lexical.is_absolute() || lexical.has_root_name()) return Fail(ErrorCode::InvalidPath,root,"Invalid source dependency.");
        const auto rel=Portable(lexical.lexically_normal());
        if (rel.starts_with(".gengine-embedded/")) return Fail(ErrorCode::InvalidPath,root,"Source dependency uses the reserved embedded-image directory.");
        const auto path=ResolveProjectUri(root,"project://"+rel);
        if (!path) return std::unexpected(path.error());
        for (std::size_t i=0;i<model.sources.size();++i)
            if (model.sources[i].relativePath==rel) return i;
        std::error_code ec;
        const auto n=fs::file_size(*path,ec);
        if (ec) return Fail(ErrorCode::Io,*path,"Missing model dependency: "+rel);
        if (n>limit-used || !Reserve(static_cast<std::size_t>(n)) || !Reserve(sizeof(ModelSource)+rel.size()+1))
            return Fail(ErrorCode::Limit,*path,"Model source and sidecars exceed the request budget.");
        std::vector<std::byte> bytes(static_cast<std::size_t>(n));
        std::ifstream input(*path,std::ios::binary);
        if (!input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(n)) || input.peek()!=EOF)
            return Fail(ErrorCode::Io,*path,"Cannot capture complete model dependency.");
        const auto id=model.sources.size();
        model.sources.push_back({rel,std::move(bytes)});
        return id;
    }

    std::size_t ImportDetail::Context::StandaloneImageLimit()
    {
        MEMORYSTATUSEX memory{sizeof(MEMORYSTATUSEX)};
        if (!GlobalMemoryStatusEx(&memory)) return DefaultModelRequestBytes;
        // Scene opening and its independent preview can overlap. Bound each decode
        // by available host memory, even for very compressed or malformed input.
        return std::size_t(std::min(memory.ullAvailPhys / 8, memory.ullTotalPhys / 32));
    }

    std::size_t OpeningImageBudget(){return ImportDetail::Context::StandaloneImageLimit();}

    void ImagePixelDeleter::operator()(std::byte* pixels) const noexcept
    {
        if(pixels)std::free(pixels-sizeof(std::max_align_t));
    }

    Result<std::byte*> ImportDetail::Context::DecodeOpeningPixels(std::span<const std::byte> bytes,int& width,int& height)
    {
        if(auto bound=BudgetStandaloneImage(bytes);!bound)return std::unexpected(bound.error());
        ImageBudgetScope scope(*this);
        int channels{};
        auto* pixels=stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()),int(bytes.size()),&width,&height,&channels,4);
        if(!pixels)return Fail(ErrorCode::InvalidDocument,root,std::string("PNG/JPEG decode failed: ")+stbi_failure_reason());
        // All decoder temporaries have been released. The returned allocation stays charged
        // to this job's reservation and can be freed without the worker-local Context.
        return reinterpret_cast<std::byte*>(pixels);
    }

    Result<void> ImportDetail::Context::BudgetStandaloneImage(std::span<const std::byte> encoded)
    {
        if (encoded.empty() || encoded.size() > INT_MAX)
            return Fail(ErrorCode::Limit,root,"Invalid project image length.");
        ImageBudgetScope scope(*this);
        const auto* data = reinterpret_cast<const stbi_uc*>(encoded.data());
        const auto length = static_cast<int>(encoded.size());
        int w{}, h{}, channels{};
        if (!stbi_info_from_memory(data,length,&w,&h,&channels) || w<=0 || h<=0 || channels<1 || channels>4)
            return Fail(ErrorCode::InvalidDocument,root,"Invalid project image header.");
        const auto pixels = std::uint64_t(w) * std::uint64_t(h);
        if (pixels > (limit - used) / 4)
            return Fail(ErrorCode::Limit,root,"Decoded RGBA8 pixels exceed the available image memory budget.");
        const unsigned sampleBytes = stbi_is_16_bit_from_memory(data,length) ? 2u : 1u;
        // Charge compressed input and inflater growth, filtered source rows, the
        // source-depth RGBA conversion and the retained RGBA8 publication copy.
        const auto perPixel = (3u * unsigned(channels) + 4u) * sampleBytes + 6u;
        const auto estimate = 3ull * encoded.size() + pixels * perPixel + 65536;
        limit = std::min(limit, std::size_t(std::max<std::uint64_t>(DefaultModelRequestBytes, estimate)));
        return {};
    }

    Result<std::size_t> ImportDetail::Context::Image(std::string key,std::string name,const void* data,std::size_t length)
    {
        const bool embedded=key.starts_with("#image/");
        if (embedded) {
            if (!data || !length) return Fail(ErrorCode::InvalidDocument,root,"Missing embedded image.");
            key=".gengine-embedded/"+key.substr(7)+(static_cast<const unsigned char*>(data)[0]==0x89?".png":".jpg");
        }
        for (std::size_t i=0;i<model.images.size();++i) if (model.images[i].sourceKey==key) return i;
        if (!data || !length || length>INT_MAX) return Fail(ErrorCode::InvalidDocument,root,"Missing or oversized image: "+key);
        ImageBudgetScope imageBudget(*this);
        int w{},h{},channels{};
        std::unique_ptr<stbi_uc,decltype(&stbi_image_free)> px(stbi_load_from_memory(static_cast<const stbi_uc*>(data),
            static_cast<int>(length),&w,&h,&channels,4),stbi_image_free);
        if (!px) return Fail(ErrorCode::InvalidDocument,root,"PNG/JPEG decode failed at "+key+": "+stbi_failure_reason());
        const auto size=static_cast<std::size_t>(w)*static_cast<std::size_t>(h)*4;
        if (!Reserve(size) || !Reserve(sizeof(ModelImage)+key.size()+name.size()+2)) return Fail(ErrorCode::Limit,root,"Decoded image exceeds model request budget.");
        if (embedded) {
            if (!Reserve(length) || !Reserve(sizeof(ModelSource)+key.size()+1)) return Fail(ErrorCode::Limit,root,"Embedded source copy exceeds request budget.");
            auto* begin=static_cast<const std::byte*>(data);
            model.sources.push_back({key,{begin,begin+length}});
        }
        ModelImage image{std::move(name),std::move(key),w,h,{},channels};
        const auto begin=reinterpret_cast<const std::byte*>(px.get());
        image.rgba.assign(begin,begin+size);
        const auto index=model.images.size();
        model.images.push_back(std::move(image));
        return index;
    }

    Result<void> ImportDetail::Context::Normalize(std::string name,const std::vector<Primitive>& parts,bool retainDegenerateWithTangentFrame)
    {
        if (parts.size()>(limit-used)/sizeof(MeshImportPart) || !Reserve(parts.size()*sizeof(MeshImportPart)))
            return Fail(ErrorCode::Limit,root,"Primitive array exceeds model request budget.");
        std::vector<MeshImportPart> ranges; ranges.reserve(parts.size());
        for (const auto& p:parts) {
            if (model.materials.at(p.material).bindings[static_cast<size_t>(ModelTextureUse::Normal)]) {
                for (size_t i=0;i<p.indices.size();i+=3) {
                    if (p.indices.size()-i<3 || p.indices[i]>=p.uvs.size() || p.indices[i+1]>=p.uvs.size() || p.indices[i+2]>=p.uvs.size())
                        return Fail(ErrorCode::InvalidDocument,root,name+": normal map requires UV0 at every triangle corner.");
                    const auto& a=p.uvs[p.indices[i]];const auto& b=p.uvs[p.indices[i+1]];const auto& c=p.uvs[p.indices[i+2]];
                    const double det=(double(b[0])-a[0])*(double(c[1])-a[1])-(double(b[1])-a[1])*(double(c[0])-a[0]);
                    if (!std::isfinite(det) || det==0) return Fail(ErrorCode::InvalidDocument,root,
                        std::format("{}: degenerate normal-map UVs at triangle {}.",name,i/3));
                }
            }
            ranges.push_back({p.positions,p.normals,p.tangents,p.bitangents,p.uvs,p.indices,p.material});
            ranges.back().preserveSplitFrame=p.preserveSplitFrame;
        }
        auto gate=control; gate.maxEngineBytes=limit-used;
        MeshImportOptions options;
        options.retainDegenerateWithTangentFrame=retainDegenerateWithTangentFrame;
        auto mesh=NormalizeImportedMesh(ranges,static_cast<std::uint32_t>(model.materials.size()),options,gate);
        if (!mesh) return Fail(mesh.error().code==MeshImportErrorCode::MemoryBudgetExceeded ? ErrorCode::Limit : ErrorCode::InvalidDocument,
            root,std::format("{} normalization failed at primitive {}, element {} (code {}).",name,mesh.error().part,mesh.error().element,int(mesh.error().code)));
        // NormalizeImportedMesh checked the simultaneously live copies and 3 double-vector
        // frames per vertex against gate.maxEngineBytes before allocating any of them.
        const auto payload=mesh->Vertices().size()+mesh->Indices().size()+mesh->Submeshes().size_bytes();
        peak=(std::max)(peak,used+2*payload+mesh->VertexCount()*9*sizeof(double)+sizeof(MeshAsset));
        if (!Reserve(payload+name.size()+1))
            return Fail(ErrorCode::Limit,root,"Normalized model exceeds request budget.");
        model.meshes.push_back({std::move(name),std::move(*mesh)});
        Release(ranges.size()*sizeof(MeshImportPart));
        return {};
    }

    Result<ModelRecord> ImportModel(const Descriptor& project,const fs::path& source,const MeshImportControl& control)
    {
        auto prepared=PrepareModel(source,control);
        if (!prepared) return std::unexpected(prepared.error());
        ModelRecord record{NewId(),{}, {}, {},std::move(*prepared)};
        for (const auto& mat:record.model.materials) record.materialIds.push_back(NewId());
        for (const auto& image:record.model.images) record.imageIds.push_back(NewId());
        auto models=ResolveProjectUri(project.Root(),"project://Assets/Models");
        if (!models) return std::unexpected(models.error());
        std::error_code ec; fs::create_directories(*models,ec);
        if (ec) return Fail(ErrorCode::Io,*models,ec.message());
        const auto id=FormatId(record.id);
        const auto name=record.model.name;
        const auto uri="project://Assets/Models/"+name+"-"+id;
        auto final=ResolveProjectUri(project.Root(),uri);
        if (!final) return std::unexpected(final.error());
        const auto temp=*models/(".new-model-"+id);
        if (!fs::create_directory(temp,ec)) return Fail(ErrorCode::Conflict,temp,"Cannot reserve new model package.");
        Staging cleanup{temp};
        const auto sources=temp/"Source";
        if (!fs::create_directory(sources,ec)) return Fail(ErrorCode::Io,sources,"Cannot create model source directory.");
        for (const auto& s:record.model.sources) {
            auto path=ResolveProjectUri(sources,"project://"+s.relativePath);
            if (!path) return std::unexpected(path.error());
            fs::create_directories(path->parent_path(),ec);
            if (ec) return Fail(ErrorCode::Io,*path,ec.message());
            std::ofstream stream(*path,std::ios::binary);
            stream.write(reinterpret_cast<const char*>(s.bytes.data()),s.bytes.size()); stream.close();
            if (!stream) return Fail(ErrorCode::Io,*path,"Cannot install exact model source.");
        }
        auto file=name+".gemodel";
        record.uri=uri+"/"+file;
        const auto stagingUri="project://Assets/Models/.new-model-"+id;
        if (auto wrote=WriteDependencies(project,record,stagingUri,uri);!wrote) return std::unexpected(wrote.error());
        auto wrote=WriteModel(record,temp/PathFromUtf8(file));
        if (!wrote) return std::unexpected(wrote.error());
        const auto stagedPath=temp/PathFromUtf8(file);
        auto staged=Wire::Read(stagedPath);if(!staged)return std::unexpected(staged.error());
        auto settings=DecodeSettings(project,record.uri,yyjson_doc_get_root(staged->get()));
        if(!settings)return std::unexpected(settings.error());
        record.geometryKey=std::move(settings->geometryKey);
        fs::rename(temp,*final,ec);
        if (ec) return Fail(ErrorCode::Io,*final,ec.message());
        cleanup.path.clear();
        return record;
    }

    Result<StarterCollection> ReadStarterCollection(const fs::path& directory)
    {
        std::error_code ec;
        const auto file=fs::canonical(directory/"AssetManifest.json",ec);
        if(ec)return Fail(ErrorCode::Io,directory,ec.message());
        auto doc=Wire::Read(file);
        if(!doc)return std::unexpected(doc.error());
        auto header=Wire::Header(**doc,"GEngineStarterCollection",file);
        if(!header)return std::unexpected(header.error());
        auto* rows=yyjson_obj_get(*header,"assets");
        if(!yyjson_is_arr(rows) || yyjson_arr_size(rows)>4096)
            return Fail(ErrorCode::InvalidDocument,file,"Invalid starter collection inventory.");
        StarterCollection result{};
        result.source.file=file;
        std::set<std::uint64_t> ids;
        std::set<std::string> uris;
        for(size_t index=0;index<yyjson_arr_size(rows);++index){
            auto* row=yyjson_arr_get(rows,index);
            auto id=ParseId(Wire::String(yyjson_obj_get(row,"id")),file);
            CollectionAsset asset{{0,std::string(Wire::String(yyjson_obj_get(row,"uri")))},
                std::string(Wire::String(yyjson_obj_get(row,"title"))),{}};
            const auto& uri=asset.ref.uri;
            const bool model=uri.starts_with("project://Assets/Models/") && uri.ends_with(".gemodel");
            const bool material=uri.starts_with("project://Assets/Materials/PBR/") && uri.ends_with(".gematerial");
            const bool texture=uri.starts_with("project://Assets/Textures/") && uri.ends_with(".getexture");
            if(!id || !ids.insert(*id).second || !uris.insert(uri).second || (!model && !material && !texture) ||
               asset.title.empty() || asset.title.size()>180)
                return Fail(ErrorCode::InvalidDocument,file,"Invalid or duplicate starter asset.");
            asset.ref.id=*id;
            auto groupId=ParseId(Wire::String(yyjson_obj_get(row,"groupId")),file);
            if(!groupId)return std::unexpected(groupId.error());
            asset.groupId=*groupId;
            auto* folders=yyjson_obj_get(row,"groups");
            const auto count=yyjson_arr_size(folders);
            if(count<1 || count>2)return Fail(ErrorCode::InvalidDocument,file,"Invalid portable dependency groups.");
            for(size_t i=0;i<count;++i){
                std::string group(Wire::String(yyjson_arr_get(folders,i)));
                if(i+1==count ? group!=uri.substr(0,uri.rfind('/')) :
                    !group.starts_with("project://Assets/Textures/"))
                    return Fail(ErrorCode::InvalidDocument,file,"Unexpected starter dependency location.");
                if(!ResolveProjectUri(result.source.Root(),group))
                    return Fail(ErrorCode::InvalidPath,file,"Invalid starter dependency path.");
                asset.groups.push_back(std::move(group));
            }
            result.assets.push_back(std::move(asset));
        }
        return result;
    }

    Result<void> UseCollectionAsset(const StarterCollection& library,const CollectionAsset& asset,const Descriptor& project)
    {
        std::error_code ec;
        auto dest=ResolveProjectUri(project.Root(),asset.ref.uri);
        if(!dest)return std::unexpected(dest.error());
        auto sameAsset=[&]() -> Result<void> {
            auto found=InspectAsset(project,asset.ref.uri);
            if(found && *found==asset.ref)return {};
            return Fail(ErrorCode::Conflict,*dest,"A different project asset occupies this location.");
        };
        if(fs::exists(*dest,ec))return sameAsset();
        const auto stage=project.Root()/(".collection-"+FormatId(NewId()));
        if(!fs::create_directory(stage,ec))return Fail(ErrorCode::Io,stage,"Cannot stage this project asset.");
        Staging cleanup{stage};
        std::vector<std::pair<fs::path,fs::path>> publish;
        std::uintmax_t bytes{};
        for(size_t i=0;i<asset.groups.size();++i){
            const auto& group=asset.groups[i];
            auto from=ResolveProjectUri(library.source.Root(),group),to=ResolveProjectUri(project.Root(),group);
            if(!from)return std::unexpected(from.error());
            if(!to)return std::unexpected(to.error());
            const auto marker=FormatId(asset.groupId);
            auto matches=[&](const fs::path& folder){
                std::string line;std::ifstream input(folder/".collection-id");
                return std::getline(input,line) && line==marker;
            };
            if(!matches(*from))return Fail(ErrorCode::InvalidDocument,*from,"Collection identity does not match its manifest.");
            if(fs::exists(*to,ec)){
                if(i+1==asset.groups.size())return sameAsset();
                if(!matches(*to))return Fail(ErrorCode::Conflict,*to,"The project already has a different texture folder.");
                continue;
            }
            const auto temp=stage/std::to_string(i);
            if(!fs::create_directory(temp,ec))return Fail(ErrorCode::Io,temp,ec.message());
            for(fs::recursive_directory_iterator it(*from,ec),end; !ec && it!=end;it.increment(ec)){
                const auto relative=it->path().lexically_relative(*from);
                const auto resolved=fs::canonical(it->path(),ec);
                if(ec || resolved!=it->path() || it->is_symlink(ec))
                    return Fail(ErrorCode::InvalidPath,it->path(),"A collection dependency is not a regular local path.");
                if(it->is_directory(ec)){
                    fs::create_directory(temp/relative,ec);
                    if(ec)break;
                    continue;
                }
                if(!it->is_regular_file(ec))return Fail(ErrorCode::InvalidPath,it->path(),"Unsupported collection entry.");
                const auto length=it->file_size(ec);
                constexpr auto budget=256ull*1024*1024;
                if(ec || length>budget-bytes)return Fail(ErrorCode::Limit,*from,"Collection asset exceeds its copy budget.");
                bytes+=length;
                fs::copy_file(it->path(),temp/relative,fs::copy_options::none,ec);
                if(ec)break;
            }
            if(ec)return Fail(ErrorCode::Io,*from,ec.message());
            fs::create_directories(to->parent_path(),ec);
            if(ec)return Fail(ErrorCode::Io,*to,ec.message());
            publish.emplace_back(temp,*to);
        }
        // Publish complete texture dependencies first. Each directory rename is exclusive.
        // A competing publisher can only win with the same authored collection identity.
        for(const auto& [temp,target]:publish){
            fs::rename(temp,target,ec);
            if(ec){
                std::string marker;std::ifstream existing(target/".collection-id");
                if(!std::getline(existing,marker) || marker!=FormatId(asset.groupId))
                    return Fail(ErrorCode::Conflict,target,"Could not publish the complete collection dependency.");
                ec.clear();
            }
        }
        return sameAsset();
    }

    Result<SceneAssetRef> InspectAsset(const Descriptor& project,std::string_view uri,std::string* authoredName)
    {
        auto path=ResolveProjectUri(project.Root(),uri); if (!path) return std::unexpected(path.error());
        const auto ext=path->extension();
        const char* format=ext==".gemodel"?"GEngineModel":ext==".gematerial"?"GEngineMaterial":ext==".getexture"?"GEngineTexture":ext==".geenvironment"?"GEngineEnvironment":nullptr;
        if (!format) return Fail(ErrorCode::InvalidPath,*path,"Unrecognized project asset extension.");
        auto doc=Wire::Read(*path); if (!doc) return std::unexpected(doc.error());
        auto root=Wire::Header(**doc,format,*path); if (!root) return std::unexpected(root.error());
        auto id=ParseId(Wire::String(yyjson_obj_get(*root,"id")),*path); if (!id) return std::unexpected(id.error());
        if(authoredName){
            auto name=Wire::String(yyjson_obj_get(*root,"name"));
            if(ext==".gemodel"){
                const auto title=Wire::String(yyjson_obj_get(*root,"displayName"));
                if(!title.empty() && title.size()<=180)name=title;
            }
            *authoredName=name;
        }
        return SceneAssetRef{*id,std::string(uri)};
    }

    namespace
    {
        Result<ModelSettings> DecodeSettings(const Descriptor& project,std::string_view uri,yyjson_val* root)
        {
            ModelSettings settings;
            auto id=ParseId(Wire::String(yyjson_obj_get(root,"id")),project.file);
            if(!id)return std::unexpected(id.error());
            settings.asset={*id,std::string(uri)};
            // Only descriptors in the same portable source directory can share published geometry.
            std::uint64_t hash=14695981039346656037ull;
            for(const char* key:{"name","decoder","primary","sources","nodes","meshes","materials","images","textureAssets"}){
                auto* field=yyjson_obj_get(root,key);if(!field)continue;
                size_t bytes{};std::unique_ptr<char,decltype(&free)> json(yyjson_val_write(field,0,&bytes),free);
                if(!json)return Fail(ErrorCode::Limit,project.file,"Cannot read model import inventory.");
                for(size_t i=0;i<bytes;++i){hash^=static_cast<unsigned char>(json.get()[i]);hash*=1099511628211ull;}
            }
            settings.geometryKey=std::string(uri.substr(0,uri.rfind('/')+1))+FormatId(hash);
            auto* rows=yyjson_obj_get(root,"defaultBindings");
            if(!rows)return settings;
            auto invalid=[&](){return Fail(ErrorCode::InvalidDocument,project.file,"Invalid or repeated node / mesh / primitive default material.");};
            if(!yyjson_is_arr(rows))return invalid();
            auto* nodes=yyjson_obj_get(root,"nodes");auto* meshes=yyjson_obj_get(root,"meshes");
            for(size_t i=0;i<yyjson_arr_size(rows);++i){
                auto* row=yyjson_arr_get(rows,i);ModelSlotKey k{};
                if(!Wire::Fields::number(yyjson_obj_get(row,"node"),k[0]) ||
                    !Wire::Fields::number(yyjson_obj_get(row,"mesh"),k[1]) ||
                    !Wire::Fields::number(yyjson_obj_get(row,"primitive"),k[2]))return invalid();
                auto* refs=yyjson_obj_get(yyjson_arr_get(nodes,k[0]),"meshes");
                bool member=false;for(size_t j=0;j<yyjson_arr_size(refs);++j)
                    if(yyjson_get_uint(yyjson_arr_get(refs,j))==k[1])member=true;
                auto* parts=yyjson_obj_get(yyjson_arr_get(meshes,k[1]),"primitives");
                auto target=Wire::String(yyjson_obj_get(row,"uri"));const bool builtin=target=="engine://materials/default";
                auto* mid=yyjson_obj_get(row,"id");auto material=ParseId(Wire::String(mid),project.file);
                if(!member || k[2]>=yyjson_arr_size(parts) || (builtin?!yyjson_is_null(mid):
                    (!material || !target.ends_with(".gematerial") || !ResolveProjectUri(project.Root(),target))))return invalid();
                if(!settings.defaults.emplace(k,SceneAssetRef{builtin?0:*material,std::string(target)}).second)return invalid();
            }
            return settings;
        }
    }
    Result<ModelSettings> ReadModelSettings(const Descriptor& project,std::string_view uri)
    {
        if(project.installedView){
            auto source=project;source.installedView=false;
            auto settings=ReadModelSettings(source,Descriptor::NativeUri(uri));
            if(settings){
                settings->asset.uri=Descriptor::CollectionUri(settings->asset.uri);
                for(auto& [key,ref]:settings->defaults)ref.uri=Descriptor::CollectionUri(ref.uri);
            }
            return settings;
        }
        auto path=ResolveProjectUri(project.Root(),uri);if(!path)return std::unexpected(path.error());
        auto doc=Wire::Read(*path);if(!doc)return std::unexpected(doc.error());
        auto root=Wire::Header(**doc,"GEngineModel",*path);if(!root)return std::unexpected(root.error());
        return DecodeSettings(project,uri,*root);
    }
    Result<SceneAssetRef> WriteModelSettings(const Descriptor& project,const SceneAssetRef& asset,const ModelDefaults& expected,
        const ModelDefaults& replacement,std::string_view copyName)
    {
        if(project.installedView)return Fail(ErrorCode::Conflict,project.file,"Installed models are read-only.");
        auto path=ResolveProjectUri(project.Root(),asset.uri);if(!path)return std::unexpected(path.error());
        auto doc=Wire::Read(*path);if(!doc)return std::unexpected(doc.error());
        auto root=Wire::Header(**doc,"GEngineModel",*path);if(!root)return std::unexpected(root.error());
        auto prior=DecodeSettings(project,asset.uri,*root);if(!prior)return std::unexpected(prior.error());
        if(prior->asset!=asset || prior->defaults!=expected)
            return Fail(ErrorCode::Conflict,*path,"Model defaults changed on disk. Revert to reload them.");
        Wire::MutableDocument copy(yyjson_doc_mut_copy(doc->get(),nullptr),yyjson_mut_doc_free);
        if(!copy)return Fail(ErrorCode::Limit,*path,"Cannot prepare model descriptor.");
        auto* d=copy.get();auto* obj=yyjson_mut_doc_get_root(d);
        yyjson_mut_obj_remove_key(obj,"defaultBindings");
        auto* rows=yyjson_mut_obj_add_arr(d,obj,"defaultBindings");bool ok=rows!=nullptr;
        for(const auto& [k,ref]:replacement){
            auto* row=yyjson_mut_arr_add_obj(d,rows);
            ok=ok && row && yyjson_mut_obj_add_uint(d,row,"node",k[0]) && yyjson_mut_obj_add_uint(d,row,"mesh",k[1]) &&
                yyjson_mut_obj_add_uint(d,row,"primitive",k[2]) && AddString(d,row,"uri",ref.uri) &&
                (ref.id?AddId(d,row,"id",ref.id):yyjson_mut_obj_add_null(d,row,"id"));
        }
        auto result=asset;
        if(!copyName.empty()){
            if(auto valid=ValidateName(copyName);!valid)return std::unexpected(valid.error());
            result.id=NewId();result.uri=asset.uri.substr(0,asset.uri.rfind('/')+1)+FormatId(result.id)+".gemodel";
            path=ResolveProjectUri(project.Root(),result.uri);if(!path)return std::unexpected(path.error());
            std::error_code ec;if(fs::exists(*path,ec)||ec)return Fail(ErrorCode::Conflict,*path,"Model copy already exists.");
            yyjson_mut_obj_remove_key(obj,"id");yyjson_mut_obj_remove_key(obj,"displayName");
            ok=ok && AddId(d,obj,"id",result.id) && AddString(d,obj,"displayName",std::string(copyName));
        }
        if(!ok)return Fail(ErrorCode::Limit,*path,"Cannot encode model bindings.");
        Wire::Document verify(yyjson_mut_doc_imut_copy(d,nullptr),yyjson_doc_free);
        if(!verify)return Fail(ErrorCode::Limit,*path,"Cannot validate model bindings.");
        if(auto valid=DecodeSettings(project,result.uri,yyjson_doc_get_root(verify.get()));!valid)return std::unexpected(valid.error());
        for(const auto& [k,ref]:replacement)if(ref.id){
            auto found=InspectAsset(project,ref.uri);
            if(!found || *found!=ref)return Fail(ErrorCode::Conflict,*path,"Assigned material is missing or its identity changed.");
        }
        if(auto saved=Wire::Write(*path,*copy);!saved)return std::unexpected(saved.error());
        return result;
    }

    Result<ModelRecord> OpenModel(const Descriptor& project,std::string_view uri,const MeshImportControl& control, ModelReimport* reimport)
    {
        if (reimport) {
            reimport->save = {};
            reimport->emitted.clear();
            if (project.installedView || !uri.starts_with("project://Assets/"))
                return Fail(ErrorCode::Conflict,project.file,"Only editable project models can be reimported.");
        }
        if(project.installedView){
            auto source=project;source.installedView=false;
            auto record=OpenModel(source,Descriptor::NativeUri(uri),control);
            if(record){
                record->uri=Descriptor::CollectionUri(record->uri);
                for(auto& ref:record->textureAssets)ref.uri=Descriptor::CollectionUri(ref.uri);
                for(auto& [key,ref]:record->defaults)ref.uri=Descriptor::CollectionUri(ref.uri);
            }
            return record;
        }
        auto file=ResolveProjectUri(project.Root(),uri);
        if (!file) return std::unexpected(file.error());
        if (file->extension()!=".gemodel") return Fail(ErrorCode::InvalidPath,*file,"Expected .gemodel.");
        std::string original;
        auto doc=Wire::Read(*file,reimport ? &original : nullptr); if (!doc) return std::unexpected(doc.error());
        auto header=Wire::Header(**doc,"GEngineModel",*file); if (!header) return std::unexpected(header.error());
        auto* root=*header;
        auto id=ParseId(Wire::String(yyjson_obj_get(root,"id")),*file); if (!id) return std::unexpected(id.error());
        const std::string primary(Wire::String(yyjson_obj_get(root,"primary")));
        if (!ValidateName(primary)) return Fail(ErrorCode::InvalidPath,*file,"Invalid contained primary model name.");
        const auto folder=file->parent_path()/"Source";
        auto modelUri=Portable(folder.lexically_relative(project.Root()))+"/"+primary;
        auto path=ResolveProjectUri(project.Root(),"project://"+modelUri); if (!path) return std::unexpected(path.error());
        auto model=PrepareModel(*path,control); if (!model) return std::unexpected(model.error());
        if (model->decoder!=Wire::String(yyjson_obj_get(root,"decoder")) || model->name!=Wire::String(yyjson_obj_get(root,"name")))
            return Fail(ErrorCode::InvalidDocument,*file,"Model decoder or source name changed.");
        auto* sources=yyjson_obj_get(root,"sources");
        if (yyjson_arr_size(sources)!=model->sources.size()) return Fail(ErrorCode::InvalidDocument,*file,"Model dependency membership changed.");
        bool changed = false;
        for (std::size_t i=0;i<model->sources.size();++i) {
            auto* row=yyjson_arr_get(sources,i); const auto& s=model->sources[i];
            if (Wire::String(yyjson_obj_get(row,"path"))!=s.relativePath)
                return Fail(ErrorCode::InvalidDocument,*file,"Model dependency membership changed.");
            if (Wire::String(yyjson_obj_get(row,"revision"))!=Revision(s) ||
                yyjson_get_uint(yyjson_obj_get(row,"bytes"))!=s.bytes.size()) {
                if (!reimport) return Fail(ErrorCode::InvalidDocument,*file,"Model source revision changed: "+s.relativePath+
                    ". Use Reimport source on the project model.");
                changed = true;
            }
        }
        ModelRecord record{*id,std::string(uri),{}, {},std::move(*model)};
        if(auto* scale=yyjson_obj_get(root,"importScale")){
            auto* axis=yyjson_obj_get(root,"convertZUp");
            if(!yyjson_is_num(scale) || !yyjson_is_bool(axis))return Fail(ErrorCode::InvalidDocument,*file,"Invalid model normalization.");
            record.importScale=float(yyjson_get_num(scale));record.convertZUp=yyjson_get_bool(axis);
            if(auto applied=NormalizeImport(record);!applied)return std::unexpected(applied.error());
        }
        auto settings=DecodeSettings(project,uri,root);if(!settings)return std::unexpected(settings.error());
        record.defaults=std::move(settings->defaults);record.geometryKey=std::move(settings->geometryKey);
        std::unordered_set<std::uint64_t> ids{*id};
        auto readIds=[&](const char* key,std::size_t count,std::vector<std::uint64_t>& values)->Result<void>{
            auto* rows=yyjson_obj_get(root,key);
            if (!yyjson_is_arr(rows) || yyjson_arr_size(rows)!=count) return Fail(ErrorCode::InvalidDocument,*file,"Model asset inventory mismatch.");
            for (std::size_t i=0;i<count;++i) {
                auto v=ParseId(Wire::String(yyjson_obj_get(yyjson_arr_get(rows,i),"id")),*file);
                if (!v || !ids.insert(*v).second) return Fail(ErrorCode::InvalidDocument,*file,"Invalid or duplicate model asset ID.");
                values.push_back(*v);
            }
            return {};
        };
        if (auto got=readIds("materials",record.model.materials.size(),record.materialIds);!got) return std::unexpected(got.error());
        if (auto got=readIds("images",record.model.images.size(),record.imageIds);!got) return std::unexpected(got.error());
        auto mismatch=[&](std::string_view part){return Fail(ErrorCode::InvalidDocument,*file,"Model inventory mismatch at "+std::string(part));};
        auto* nodes=yyjson_obj_get(root,"nodes"),*meshes=yyjson_obj_get(root,"meshes");
        if (!yyjson_is_arr(nodes) || yyjson_arr_size(nodes)!=record.model.nodes.size() ||
            !yyjson_is_arr(meshes) || yyjson_arr_size(meshes)!=record.model.meshes.size()) return mismatch("nodes or meshes");
        for (size_t i=0;i<record.model.nodes.size();++i) {
            const auto& n=record.model.nodes[i];auto* row=yyjson_arr_get(nodes,i);
            auto* parent=yyjson_obj_get(row,"parent"),*matrix=yyjson_obj_get(row,"localMatrix"),*refs=yyjson_obj_get(row,"meshes");
            if (Wire::String(yyjson_obj_get(row,"name"))!=n.name || !yyjson_is_arr(matrix) || yyjson_arr_size(matrix)!=16 ||
                !yyjson_is_arr(refs) || yyjson_arr_size(refs)!=n.meshes.size() ||
                (n.parent?(!yyjson_is_uint(parent) || yyjson_get_uint(parent)!=*n.parent):!yyjson_is_null(parent))) return mismatch(n.name);
            for (size_t j=0;j<16;++j) {
                auto* v=yyjson_arr_get(matrix,j);
                if (!yyjson_is_num(v) || static_cast<float>(yyjson_get_num(v))!=n.localMatrix[j]) return mismatch(n.name);
            }
            for (size_t j=0;j<n.meshes.size();++j) {
                auto* v=yyjson_arr_get(refs,j);
                if (!yyjson_is_uint(v) || yyjson_get_uint(v)!=n.meshes[j]) return mismatch(n.name);
            }
        }
        for (size_t i=0;i<record.model.meshes.size();++i) {
            const auto& m=record.model.meshes[i];auto* row=yyjson_arr_get(meshes,i);auto* parts=yyjson_obj_get(row,"primitives");
            const auto ranges=m.geometry->Submeshes();
            if (Wire::String(yyjson_obj_get(row,"name"))!=m.name || !yyjson_is_arr(parts) || yyjson_arr_size(parts)!=ranges.size()) return mismatch(m.name);
            for (size_t j=0;j<ranges.size();++j) {
                const auto sub=ranges[j];auto* prim=yyjson_arr_get(parts,j);
                auto same=[&](const char* key,size_t expected){auto* n=yyjson_obj_get(prim,key);return yyjson_is_uint(n) && yyjson_get_uint(n)==expected;};
                if (!same("firstIndex",sub.firstElement) || !same("indexCount",sub.elementCount) || !same("slot",sub.materialSlot)) return mismatch(m.name);
            }
        }
        auto* assets=yyjson_obj_get(root,"textureAssets");
        if (assets && !yyjson_is_arr(assets)) return mismatch("textureAssets");
        const auto parent=std::string(uri.substr(0,uri.rfind('/')));
        std::unordered_set<std::uint64_t> textureIds;
        for (size_t i=0;i<yyjson_arr_size(assets);++i) {
            auto* row=yyjson_arr_get(assets,i);auto tid=ParseId(Wire::String(yyjson_obj_get(row,"id")),*file);
            std::string target(Wire::String(yyjson_obj_get(row,"uri")));
            if (!tid || !textureIds.insert(*tid).second || target!=parent+"/Textures/"+FormatId(*tid)+".getexture")
                return mismatch("textureAssets");
            record.textureAssets.push_back({*tid,std::move(target)});
        }
        for (size_t i=0;i<record.materialIds.size();++i) {
            auto* row=yyjson_arr_get(yyjson_obj_get(root,"materials"),i);
            const auto target=Wire::String(yyjson_obj_get(row,"uri"));
            if (Wire::String(yyjson_obj_get(row,"name"))!=record.model.materials[i].name ||
                (!target.empty() && target!=parent+"/Materials/"+FormatId(record.materialIds[i])+".gematerial")) return mismatch("material");
        }
        for (size_t i=0;i<record.imageIds.size();++i) {
            auto* row=yyjson_arr_get(yyjson_obj_get(root,"images"),i);
            if (Wire::String(yyjson_obj_get(row,"key"))!=record.model.images[i].sourceKey ||
                (assets && !textureIds.contains(record.imageIds[i]))) return mismatch("image");
        }
        if (changed) {
            // Preserve names, IDs, optional metadata, artist settings and mappings.
            // Never update just one of several descriptors sharing a source directory.
            std::error_code ec;
            for (const auto& item : fs::directory_iterator(file->parent_path(), ec)) {
                if (item.path() != *file && !_wcsicmp(item.path().extension().c_str(), L".gemodel"))
                    return Fail(ErrorCode::Conflict,*file,"Multiple models share this package. Reimport as a new asset.");
            }
            if (ec) return Fail(ErrorCode::Io,*file,"Cannot verify model package ownership.");
            std::shared_ptr<yyjson_mut_doc> copy(yyjson_doc_mut_copy(doc->get(),nullptr),yyjson_mut_doc_free);
            if (!copy) return Fail(ErrorCode::Limit,*file,"Cannot prepare new source revisions.");
            auto* rows = yyjson_mut_obj_get(yyjson_mut_doc_get_root(copy.get()), "sources");
            size_t index = 0;
            for (const auto& source : record.model.sources) {
                auto* row = yyjson_mut_arr_get(rows, index++);
                yyjson_mut_obj_remove_key(row, "bytes");
                yyjson_mut_obj_remove_key(row, "revision");
                if (!AddString(copy.get(),row,"revision",Revision(source)) ||
                    !yyjson_mut_obj_add_uint(copy.get(),row,"bytes",source.bytes.size()))
                    return Fail(ErrorCode::Limit,*file,"Cannot record new source revisions.");
            }
            Wire::Document check(yyjson_mut_doc_imut_copy(copy.get(),nullptr),yyjson_doc_free);
            if (!check) return Fail(ErrorCode::Limit,*file,"Cannot validate model revisions.");
            auto revised = DecodeSettings(project,uri,yyjson_doc_get_root(check.get()));
            if (!revised) return std::unexpected(revised.error());
            record.geometryKey = std::move(revised->geometryKey);
            reimport->save = [path=*file, original=std::move(original), copy=std::move(copy)](std::string& emitted) -> Result<void> {
                return Wire::Write(path,*copy,&emitted,&original);
            };
        }
        return record;
    }

#include "ProjectEnvironment.inl"
#include "SceneResourceInventory.inl"
#include "AssetIntake.inl"
}
