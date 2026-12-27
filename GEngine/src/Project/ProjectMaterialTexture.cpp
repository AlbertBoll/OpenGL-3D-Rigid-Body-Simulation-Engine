#include "gepch.h"
#include "Project/ProjectAsset.h"
#include "Core/Log.h"
#include "ProjectJson.h"
#include "Core/Utf8Path.h"
#include "DerivedTextureCache.h"
#include "../Assets/LocalDerivedData.h"
#include <bit>
#include <sdl2/SDL.h>
#include "Managers/AssetsManager.h"
#include <fstream>
#include <Windows.h>
#include <bcrypt.h>
#include <compressapi.h>
#pragma comment(lib,"bcrypt.lib")
#pragma comment(lib,"cabinet.lib")

namespace GEngine::Project
{
    namespace fs = std::filesystem;
    bool DerivedTexture::SamePixels(const TextureRecord& a,const TextureRecord& b)
    {
        const auto color=[](TextureRole role){return role==TextureRole::BaseColor || role==TextureRole::Emissive;};
        const auto packed=[](const TextureRecord& r){return r.role==TextureRole::PackedORM &&
            r.colorSpace==Asset::TextureColorSpace::Linear && !r.Sampling().UsesBorder2D();};
        return packed(a)==packed(b) && a.colorSpace==b.colorSpace && a.mips==b.mips && a.orientation==b.orientation &&
            (a.role==b.role || (color(a.role) && color(b.role)) || !SDL_getenv("GENGINE_MATERIAL_COOK_CACHE"));
    }
    static Result<MaterialTextureValue> ResolveTextureBinding(const Descriptor&,std::uint64_t,std::string_view,
        SceneRenderResources&,MaterialCache&,ModelRecord*,const std::optional<Asset::SamplerDesc>& = {});
    namespace
    {
        using Wire::Fields;
        auto Failure(const fs::path& p, std::string detail, ErrorCode code = ErrorCode::InvalidDocument)
        { return std::unexpected(Error{code, p, std::move(detail)}); }

        std::string Utf8(const fs::path& p)
        {
            const auto s = p.generic_u8string();
            return {reinterpret_cast<const char*>(s.data()), s.size()};
        }
        Result<fs::path> TypedPath(const Descriptor& p, std::string_view uri, std::string_view ext)
        {
            auto path = ResolveProjectUri(p.Root(), uri);
            if (path && Utf8(path->extension()) != ext) return Failure(*path, "Unexpected asset document extension.", ErrorCode::InvalidPath);
            return path;
        }

        void SamplerFields(Fields& f, Asset::SamplerDesc& s)
        {
            f.choice("minFilter", s.minFilter, {"Nearest","Linear"});
            f.choice("magFilter", s.magFilter, {"Nearest","Linear"});
            f.choice("mipFilter", s.mipFilter, {"None","Nearest","Linear"});
            const std::initializer_list<const char*> wraps{"Repeat","MirroredRepeat","ClampToEdge","ClampToBorder"};
            f.choice("wrapU", s.wrapU, wraps);
            f.choice("wrapV", s.wrapV, wraps);
            f.choice("wrapW", s.wrapW, wraps);
            f.choice("compare", s.compare, {"Disabled"});
            f.choice("anisotropy", s.anisotropy, {"Disabled","ClampToLimit","RequireExact"});
            f.num("maxAnisotropy", s.maxAnisotropy);
            if (s.maxAnisotropy < 1) f.fail("anisotropy must be at least one");
            f.vector("borderColor", s.borderColor, 4);
        }

        void AssetFields(Fields& f, const Descriptor& p, TextureRecord& t)
        {
            f.id("id", t.id); f.str("name", t.name, true); f.str("source", t.source, true);
            if (t.name.empty() || t.name.size() > 512) f.fail("invalid texture name");
            if (auto path = ResolveProjectUri(p.Root(), t.source); !path) f.fail(path.error().detail);
            f.choice("colorSpace", t.colorSpace, {"Linear","SRGB"}, true);
            if (f.src) t.role=t.colorSpace==Asset::TextureColorSpace::SRGB?TextureRole::BaseColor:TextureRole::Scalar;
            f.choice("role",t.role,{"BaseColor","Emissive","Normal","Scalar","PackedORM"});
            if (t.role>=TextureRole::Normal && t.colorSpace!=Asset::TextureColorSpace::Linear) f.fail("normal, scalar and packed ORM roles require linear data");
            f.choice("orientation", t.orientation, {"TopLeft","BottomLeft"});
            f.choice("mips", t.mips, {"None","Generate"});
            f.optional("sampler",t.sampler,SamplerFields);
        }

        void AssetFields(Fields& f, const Descriptor& p, MaterialRecord& m)
        {
            auto& d = m.factors;
            f.id("id", m.id); f.str("name", m.name, true);
            if (m.name.empty() || m.name.size() > 512) f.fail("invalid material name");
            f.choice("kind", d.kind, {"Standard","Unlit","Masked","Transparent","Debug"}, true);
            f.vector("baseColor", d.baseColor, 4);
            f.num("metallic", d.metallic); f.num("roughness", d.roughness);
            f.num("normalStrength", d.normalStrength); f.num("aoStrength", d.aoStrength);
            f.vector("emissive", d.emissive, 3); f.vector("dielectricReflectance", d.dielectricReflectance, 3);
            f.num("opacity", d.opacity); f.num("alphaCutoff", d.alphaCutoff);
            f.vector("uvTiling", d.uvTiling, 2); f.choice("mapping", d.mapping, {"UV","Triplanar"});
            f.num("projectionScale", d.projectionScale.value); f.num("blendSharpness", d.blendSharpness.value);
            f.choice("normalConvention", d.normalConvention, {"NegativeY","PositiveY"});
            f.choice("normalBasis",d.useMeshTangents,{"UVDerivatives","MeshTangents"});
            f.boolean("doubleSided", d.doubleSided); f.choice("blend", d.blend, {"StraightAlpha","PremultipliedAlpha"});
            f.optional("surfaceResponse",d.response,[](Fields& t, SurfaceResponse& r){
                t.vector("colorGain",r.colorGain,3); t.num("colorCeiling",r.colorCeiling);
                t.num("roughnessBias",r.roughnessBias); t.num("roughnessFloor",r.roughnessFloor);
                t.num("sheen",r.sheen); t.num("sheenRoughness",r.sheenRoughness);
                t.num("diffuseTransmission",r.diffuseTransmission);
            });
            const char* roles[] = {"BaseColor","Normal","Metallic","Roughness","AO","Emissive"};
            f.object("bindings", [&](Fields& bindings){
                for (std::size_t i = 0; i < m.bindings.size(); ++i) {
                    bindings.optional(roles[i],m.bindings[i],[&](Fields& t,TextureReference& r){
                        t.id("id",r.asset.id); t.str("uri",r.asset.uri,true);
                        if (auto path = TypedPath(p,r.asset.uri,".getexture"); !path) t.fail(path.error().detail);
                        t.choice("channel",r.channel,{"RGB","RGBA","R","G","B","A"},true);
                        if (((i >= 2 && i <= 4) != (r.channel >= ModelTextureChannel::R)) ||
                            (i==0 && r.channel!=ModelTextureChannel::RGBA) ||
                            ((i==1 || i==5) && r.channel!=ModelTextureChannel::RGB))
                            t.fail("texture channel does not match its material role");
                        t.optional("sampler",r.sampler,SamplerFields);
                    });
                }
            },false);
            auto factors=d;
            for (std::size_t i=0;i<m.bindings.size();++i) {
                if (m.bindings[i]) factors.textures[i].emplace();
                else factors.textures[i].reset();
            }
            if (auto valid=SceneRenderResources::ValidateMaterialFactors(factors);!valid) f.fail(DescribeSceneResourceError(valid.error()));
        }

        template<class T> Result<T> ReadRecord(const Descriptor& project, std::string_view uri, const char* ext, const char* type)
        {
            auto path = TypedPath(project,uri,ext); if (!path) return std::unexpected(path.error());
            auto doc = Wire::Read(*path); if (!doc) return std::unexpected(doc.error());
            auto root = Wire::Header(**doc,type,*path); if (!root) return std::unexpected(root.error());
            try {
                T record;
                Fields f{*root,nullptr,nullptr,type};
                f.get("format"); f.get("version"); AssetFields(f,project,record); f.finish();
                return record;
            } catch (const std::exception& e) { return Failure(*path,e.what()); }
        }
        template<class T> Result<void> WriteRecord(const Descriptor& project, std::string_view uri, const char* ext, const char* type, T record)
        {
            auto path = TypedPath(project,uri,ext); if (!path) return std::unexpected(path.error());
            try {
                Wire::MutableDocument doc(yyjson_mut_doc_new(nullptr),yyjson_mut_doc_free);
                if (!doc) throw std::bad_alloc();
                auto* root=yyjson_mut_obj(doc.get()); if (!root) throw std::bad_alloc();
                yyjson_mut_doc_set_root(doc.get(),root);
                Fields f{nullptr,doc.get(),root,type}; std::string format(type); unsigned version=1;
                f.str("format",format); f.num("version",version); AssetFields(f,project,record);
                fs::create_directories(path->parent_path());
                return Wire::Write(*path,*doc);
            } catch (const std::exception& e) { return Failure(*path,e.what()); }
        }

        struct Decoded { ModelSource source; ModelImage image; std::string revision; };
        std::string ImageRevision(std::span<const std::byte> bytes)
        {
            std::uint64_t hash=14695981039346656037ull;
            for (auto b:bytes) { hash^=std::to_integer<unsigned>(b); hash*=1099511628211ull; }
            return std::format("{:016x}",hash);
        }
        Result<Decoded> Decode(const fs::path& path)
        {
            PreparedModel model;
            const MeshImportControl control{ImportDetail::Context::StandaloneImageLimit()};
            std::error_code ec;
            auto absolute=fs::absolute(path,ec);if (ec) return Failure(path,ec.message(),ErrorCode::Io);
            ImportDetail::Context context{absolute.parent_path(),model,control,control.maxEngineBytes};
            auto src=context.Capture(Utf8(absolute.filename()));
            if (!src) return std::unexpected(src.error());
            auto& bytes=model.sources[*src].bytes;
            if (auto admitted=context.BudgetStandaloneImage(bytes); !admitted) return std::unexpected(admitted.error());
            auto image=context.Image("source",{},bytes.data(),bytes.size());
            if (!image) return std::unexpected(image.error());
            auto revision=ImageRevision(bytes);
            model.images[*image].name=!bytes.empty() && bytes.front()==std::byte{0x89}?"PNG":"JPEG";
            return Decoded{std::move(model.sources[*src]),std::move(model.images[*image]),std::move(revision)};
        }

        struct OpeningSource {
            std::unique_ptr<std::byte[]> bytes;
            size_t size{};
        };
        Result<OpeningSource> ReadOpeningSource(const fs::path& path,ImportDetail::Context& context)
        {
            // The published record never keeps the encoded file. Read directly into the final
            // worker buffer, under the same source + descriptor charge as Context::Capture.
            HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                    FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
            if(file==INVALID_HANDLE_VALUE)return Failure(path,"Cannot open image source.",ErrorCode::Io);
            struct Owner {HANDLE file;~Owner(){CloseHandle(file);}} owner{file};
            LARGE_INTEGER length{};
            if(!GetFileSizeEx(file,&length))return Failure(path,"Cannot read image length.",ErrorCode::Io);
            if(length.QuadPart<=0 || length.QuadPart>INT_MAX)return Failure(path,"Invalid project image length.",ErrorCode::Limit);
            const auto size=static_cast<size_t>(length.QuadPart);
            if(!context.Reserve(size) || !context.Reserve(sizeof(ModelSource)+Utf8(path.filename()).size()+1))
                return Failure(path,"Image source exceeds the opening budget.",ErrorCode::Limit);
            OpeningSource result{std::make_unique_for_overwrite<std::byte[]>(size),size};
            DWORD read{};
            if(!ReadFile(file,result.bytes.get(),static_cast<DWORD>(size),&read,nullptr) || read!=size)
                return Failure(path,"Cannot read complete image source.",ErrorCode::Io);
            return result;
        }
        std::optional<MaterialCache::Digest> CapturedDigest(std::span<const std::byte> bytes)
        {
            MaterialCache::Digest digest{};
            if(bytes.size()>ULONG_MAX || BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
                reinterpret_cast<PUCHAR>(const_cast<std::byte*>(bytes.data())),static_cast<ULONG>(bytes.size()),
                digest.data(),static_cast<ULONG>(digest.size()))<0)return {};
            return digest;
        }
        // Verify a resident image without materializing its entire encoded source again.
        bool ExactBytes(const fs::path& path,std::span<const std::byte> expected)
        {
            std::ifstream input(path,std::ios::binary);
            std::array<char,8192> buffer;
            while (!expected.empty()) {
                const auto n=std::min(buffer.size(),expected.size());
                if (!input.read(buffer.data(),n) || std::memcmp(buffer.data(),expected.data(),n)!=0) return false;
                expected=expected.subspan(n);
            }
            return input.peek()==EOF && !input.bad();
        }
        std::optional<Decoded> TakePrepared(const fs::path& path,std::string_view sourceUri,ModelRecord* prepared)
        {
            if (prepared) {
                const auto directory=std::string_view(prepared->uri).substr(0,prepared->uri.rfind('/')+1);
                if (sourceUri.starts_with(directory) && sourceUri.substr(directory.size()).starts_with("Source/")) {
                    const auto key=sourceUri.substr(directory.size()+7);
                    auto& model=prepared->model;
                    auto image=std::ranges::find(model.images,key,&ModelImage::sourceKey);
                    auto source=std::ranges::find(model.sources,key,&ModelSource::relativePath);
                    // A project may replace an extracted image independently of its GLB.
                    // Verify the actual bound file before taking the importer's storage.
                    if (image!=model.images.end() && !image->rgba.empty() && source!=model.sources.end() &&
                        !source->bytes.empty() && ExactBytes(path,source->bytes)) {
                        auto revision=ImageRevision(source->bytes);
                        return Decoded{{{},std::move(source->bytes)},
                            {{},{},image->width,image->height,std::move(image->rgba)},std::move(revision)};
                    }
                }
            }
            return {};
        }
        Result<MaterialCache::Image> StageImage(const Descriptor& project,const TextureRecord& t,
            SceneRenderResources& resources,MaterialCache& cache,bool reload,ModelRecord* prepared=nullptr)
        {
            auto ready=PrepareOpeningImage(project,t,cache,prepared,reload);
            if(!ready)return std::unexpected(ready.error());
            if(ready->existing){
                if(t.Sampling().UsesBorder2D())
                    if(auto full=resources.PrepareProjectImageBorder(ready->existing);!full)return Failure(project.file,DescribeSceneResourceError(full.error()));
                return MaterialCache::Image{t,std::move(ready->revision),ready->existing,ready->digest};
            }
            auto& im=ready->image;
            Asset::TextureDesc d;
            d.width=im.width; d.height=im.height; d.colorSpace=t.colorSpace; d.mips=t.mips; d.orientation=t.orientation;
            d.format=ready->format;
            auto handle=resources.PublishProjectImage(d,ready->Pixels());
            if(!handle)return Failure(project.file,DescribeSceneResourceError(handle.error()));
            ++cache.uploads;
            return MaterialCache::Image{t,std::move(ready->revision),*handle,ready->digest};
        }
        Result<Asset::SamplerHandle> GetSampler(const TextureRecord& t,const Asset::SamplerDesc& sampler)
        {
            if (sampler.mipFilter!=Asset::SamplerMipFilter::None && t.mips==Asset::TextureMipIntent::None)
                return Failure({}, "A mip filter requires an image with mip levels.");
            auto result=Manager::AssetsManager::GetSampler(sampler);
            if (!result) return Failure({},result.error().message);
            return *result;
        }
        Result<MaterialAuthoringDesc> BindMaterial(const Descriptor& p,const MaterialRecord& record,SceneRenderResources& r,
            MaterialCache& c,ModelRecord* prepared=nullptr)
        {
            auto d=record.factors;
            d.useMeshTangents=d.useMeshTangents && record.bindings[static_cast<size_t>(ModelTextureUse::Normal)].has_value();
            d.textures={}; d.scalarChannels={};
            for (size_t i=0;i<record.bindings.size();++i) {
                if (!record.bindings[i]) continue;
                const auto& ref=*record.bindings[i];
                auto value=ResolveTextureBinding(p,ref.asset.id,ref.asset.uri,r,c,prepared,ref.sampler);
                if (!value) return std::unexpected(value.error());
                if (i>=2 && i<=4) {
                    if (ref.channel<ModelTextureChannel::R || ref.channel>ModelTextureChannel::A) return Failure({}, "Invalid scalar channel.");
                    d.scalarChannels[i-2]=static_cast<std::uint8_t>(int(ref.channel)-int(ModelTextureChannel::R));
                }
                d.textures[i]=*value;
            }
            return d;
        }
        // Release a superseded image only when no other texture document shares it.
        void RetireDifference(const MaterialCache& discarded,const MaterialCache& kept,SceneRenderResources& resources)
        {
            std::vector<Asset::TextureHandle> retired;
            for (const auto& [uri,im]:discarded.textures) {
                if (std::ranges::any_of(kept.textures,[&](const auto& it){return it.second.handle==im.handle;}) ||
                    std::ranges::find(retired,im.handle)!=retired.end()) continue;
                auto result=resources.RetireProjectImage(im.handle);
                if (result) retired.push_back(im.handle);
                else if (auto& logger=Log::GetCoreLogger())
                    logger->error("Could not retire project texture {}: {}",uri,DescribeSceneResourceError(result.error()));
            }
        }
        struct ImageTransaction
        {
            SceneRenderResources& resources;
            MaterialCache& active;
            MaterialCache next{active};
            ~ImageTransaction(){ RetireDifference(next,active,resources); }
            void Commit(){ std::swap(active,next); }
        };
        Result<void> UpdateTexture(const Descriptor& p,std::string_view uri,const TextureRecord& record,SceneRenderResources& r,
            MaterialCache& c,bool reload)
        {
            auto current=ReadTexture(p,uri); if (!current) return std::unexpected(current.error());
            if (current->id!=record.id) return Failure({}, "Texture identity changed.");
            auto sampler=GetSampler(record,record.Sampling()); if (!sampler) return std::unexpected(sampler.error());
            if(!reload && !c.textures.contains(std::string(uri))){
                // A sampler-only edit on a nonresident texture has no live image or bindings to update.
                current->sampler=record.sampler;
                if(*current==record)return WriteTexture(p,uri,record);
            }
            ImageTransaction staging{r,c};
            auto image=StageImage(p,record,r,staging.next,reload); if (!image) return std::unexpected(image.error());
            staging.next.textures.insert_or_assign(std::string(uri),std::move(*image));
            struct Change { MaterialHandle handle; MaterialAuthoringDesc before,after; };
            std::vector<Change> changes;
            for (auto& [name,m]:c.materials) {
                if (!std::ranges::any_of(m.record.bindings,[&](auto& ref){return ref && ref->asset.uri==uri;})) continue;
                auto after=BindMaterial(p,m.record,r,staging.next); if (!after) return std::unexpected(after.error());
                auto before=r.DescribeMaterial(m.handle); if (!before) return Failure({},DescribeSceneResourceError(before.error()));
                changes.push_back({m.handle,*before,*after});
            }
            size_t applied=0;
            auto rollback=[&](Error error)->Result<void>{
                while(applied) {
                    const auto& v=changes[--applied];
                    auto restored=r.EditMaterial(v.handle,v.before);
                    if (!restored) error.detail+="; rollback: "+DescribeSceneResourceError(restored.error());
                }
                return std::unexpected(std::move(error));
            };
            for (const auto& v:changes) {
                auto edited=r.EditMaterial(v.handle,v.after);
                if (!edited) return rollback({ErrorCode::InvalidDocument,{},DescribeSceneResourceError(edited.error())});
                ++applied;
            }
            if (!reload) {
                auto wrote=WriteTexture(p,uri,record);
                if (!wrote) return rollback(std::move(wrote.error()));
            }
            staging.Commit(); return {};
        }

        // Installation always captures the selected bytes. Project-relative model
        // packages and external files therefore have identical reload behaviour.
        struct InstalledSource { std::string uri; fs::path file; };
        Result<InstalledSource> InstallSource(const Descriptor& p,const fs::path& original)
        {
            auto decoded=Decode(original); if (!decoded) return std::unexpected(decoded.error());
            const auto id=FormatId(NewId());
            const auto uri="project://Assets/Textures/Sources/"+id+"-"+Utf8(original.filename());
            auto file=ResolveProjectUri(p.Root(),uri); if (!file) return std::unexpected(file.error());
            std::error_code ec;
            fs::create_directories(file->parent_path(),ec); if (ec) return Failure(*file,ec.message(),ErrorCode::Io);
            if (fs::exists(*file,ec) || ec) return Failure(*file,"Cannot reserve texture source.",ErrorCode::Conflict);
            std::ofstream stream(*file,std::ios::binary);
            auto& bytes=decoded->source.bytes;
            stream.write(reinterpret_cast<const char*>(bytes.data()),bytes.size()); stream.close();
            if (!stream) {fs::remove(*file,ec); return Failure(*file,"Cannot install captured image.",ErrorCode::Io);}
            return InstalledSource{uri,*file};
        }
    }

#include "DerivedTextureCache.inl"

    std::optional<MaterialCache::Digest> DerivedTexture::DigestBytes(std::span<const std::byte> bytes)
    {
        return CapturedDigest(bytes);
    }

    Result<OpeningImage> DerivedTexture::Prepare(const Descriptor& project,const TextureRecord& t,
        const MaterialCache& cache,ModelRecord* prepared,bool reload,const MaterialCache::Image* previous,size_t budget,
        Request* request)
    {
        for (auto& [uri,image]:cache.textures)
            if (!reload && image.record.source==t.source && SamePixels(image.record,t)) return OpeningImage{{},image.revision,image.handle,image.digest};
        auto path=ResolveAssetUri(project,t.source); if (!path) return std::unexpected(path.error());
        auto imported=TakePrepared(*path,t.source,prepared);
        PreparedModel source;
        const MeshImportControl control{std::min(budget,OpeningImageBudget()),request,
            [](const void* p) noexcept {return p && static_cast<const Request*>(p)->Stopped();}};
        if(!imported && previous && previous->digest && SamePixels(previous->record,t) &&
           SourceDigest(*path, control.maxEngineBytes, [&] { return control.Stopped(); }) == previous->digest) {
            OpeningImage retained{{},previous->revision,previous->handle,previous->digest};
            retained.previousDocument=true;
            return retained;
        }
        ImportDetail::Context context{path->parent_path(),source,control,control.maxEngineBytes};
        OpeningSource standalone;
        std::span<const std::byte> encoded;
        if(imported)encoded=imported->source.bytes;
        else {
            auto captured=ReadOpeningSource(*path,context);
            if(!captured)return std::unexpected(captured.error());
            standalone=std::move(*captured);
            encoded={standalone.bytes.get(),standalone.size};
        }
        OpeningImage result;
        result.digest=CapturedDigest(encoded);
        const auto matches=[&](const MaterialCache::Image& candidate){
            return result.digest && candidate.digest==result.digest && SamePixels(candidate.record,t);
        };
        if(previous && matches(*previous)){
            result.existing=previous->handle;result.revision=previous->revision;result.previousDocument=true;return result;
        }
        for(const auto& [uri,candidate]:cache.textures)if(matches(candidate)){
            result.existing=candidate.handle;result.revision=candidate.revision;return result;
        }
        const bool compact=t.role==TextureRole::PackedORM && t.colorSpace==Asset::TextureColorSpace::Linear && !t.Sampling().UsesBorder2D();
        bool eligible=false;
        if(request && !imported && result.digest){
            try{
                eligible=Identify(*request,project,t,*result.digest,encoded,control.maxEngineBytes);
                if(eligible && ReadNativeBlocks(*request,project,t,*result.digest,control.maxEngineBytes-encoded.size())){
                    result.revision=ImageRevision(encoded);
                    if(request->channels==2)result.format=Asset::TextureFormat::PackedMaterialBG8;
                    return result;
                }
                if(eligible && Read(*request,false,compact,result.image.rgba,control.maxEngineBytes-encoded.size())){
                    request->baseHit=true;
                    result.revision=request->revision;
                    result.image.width=request->width;result.image.height=request->height;
                    if(request->channels==2)result.format=Asset::TextureFormat::PackedMaterialBG8;
                    SetMipKey(*request,t);
                    if(!request->mipKey.empty()){
                        const auto remaining=control.maxEngineBytes-encoded.size()-result.image.rgba.size();
                        request->capture=!Read(*request,true,compact,request->mips,remaining);
                    }
                    return result;
                }
            }catch(const std::exception&){
                if(request->baseHit)return result;
                eligible=false;
            }
        }
        if(control.Stopped())return Failure(*path,"Image preparation cancelled.");
        result.revision=imported?std::move(imported->revision):ImageRevision(encoded);
        if(imported)result.image=std::move(imported->image);
        else {
            auto pixels=context.DecodeOpeningPixels(encoded,result.image.width,result.image.height);
            if(!pixels)return std::unexpected(pixels.error());
            result.allocation.reset(*pixels);
        }
        auto pixels=result.Pixels();
        if(t.role==TextureRole::PackedORM && t.colorSpace==Asset::TextureColorSpace::Linear && !t.Sampling().UsesBorder2D()){
            size_t i=0;
            for(;i<pixels.size();i+=4)if(pixels[i]!=std::byte{0} || pixels[i+3]!=std::byte{255})break;
            if(i==pixels.size()){
                for(size_t from=0,to=0;from<pixels.size();from+=4,to+=2){
                    const auto green=pixels[from+1];
                    pixels[to]=pixels[from+2];pixels[to+1]=green;
                }
                result.format=Asset::TextureFormat::PackedMaterialBG8;
                pixels=result.Pixels();
            }
        }
        if (t.orientation==Asset::ImageOrientation::BottomLeft) {
            const auto stride=result.Stride();
            for(int y=0;y<result.image.height/2;++y){
                auto row=pixels.begin()+stride*y;
                std::swap_ranges(row,row+stride,pixels.begin()+stride*(result.image.height-1-y));
            }
        }
        if(eligible && request->width==result.image.width && request->height==result.image.height){
            try{
                request->channels=result.format==Asset::TextureFormat::PackedMaterialBG8?2:4;
                request->revision=result.revision;
                request->baseStored=Store(*request,false,pixels);
                if(request->baseStored){SetMipKey(*request,t);request->capture=!request->mipKey.empty();}
            }catch(const std::exception&){}
        }
        return result;
    }

    Result<OpeningImage> PrepareOpeningImage(const Descriptor& project,const TextureRecord& t,const MaterialCache& cache,
            ModelRecord* prepared,bool reload,const MaterialCache::Image* previous,size_t budget)
    {
        return DerivedTexture::Prepare(project,t,cache,prepared,reload,previous,budget,nullptr);
    }

    Result<PreparedProjectImage> PrepareProjectImage(const Descriptor& project,const TextureRecord& record)
    {
        auto path=ResolveAssetUri(project,record.source);
        if(!path)return std::unexpected(path.error());
        auto decoded=Decode(*path);
        if(!decoded)return std::unexpected(decoded.error());
        return PreparedProjectImage{std::move(decoded->image),std::move(decoded->revision)};
    }

    Result<MaterialAuthoringDesc> BindPreparedMaterial(const Descriptor& project,const MaterialRecord& material,
        SceneRenderResources& resources,MaterialCache& cache)
    {
        for(const auto& slot:material.bindings)if(slot){
            auto it=cache.textures.find(slot->asset.uri);
            if(it==cache.textures.end() || it->second.record.id!=slot->asset.id)
                return Failure({},"Prepared material is missing a texture binding.");
        }
        return BindMaterial(project,material,resources,cache);
    }

    static Result<MaterialHandle> PublishBound(const std::string& uri,const MaterialRecord& material,
        SceneRenderResources& resources,MaterialCache& cache,const MaterialAuthoringDesc& desc)
    {
        auto handle=resources.CreateMaterial(desc);
        if(!handle)return Failure({},DescribeSceneResourceError(handle.error()));
        cache.materials.emplace(uri,MaterialCache::Material{material,*handle});
        return *handle;
    }

    Result<MaterialHandle> PublishPreparedMaterial(const Descriptor& project,const std::string& uri,
        const MaterialRecord& material,SceneRenderResources& resources,MaterialCache& cache)
    {
        auto desc=BindPreparedMaterial(project,material,resources,cache);
        if(!desc)return std::unexpected(desc.error());
        return PublishBound(uri,material,resources,cache,*desc);
    }

    Result<bool> AdvancePreparedMaterial(const Descriptor& project,const std::string& uri,
        const MaterialRecord& material,SceneRenderResources& resources,MaterialCache& cache,bool primary)
    {
        auto desc=BindPreparedMaterial(project,material,resources,cache);
        if(!desc)return std::unexpected(desc.error());
        auto ready=resources.PrepareMaterialPrograms(*desc,primary);
        if(!ready)return Failure({},DescribeSceneResourceError(ready.error()));
        if(!*ready)return false;
        auto result=PublishBound(uri,material,resources,cache,*desc);
        if(!result)return std::unexpected(result.error());
        return true;
    }

    void Wire::MaterialFields(Fields& f,const Descriptor& p,MaterialRecord& m) {AssetFields(f,p,m);}
    std::optional<MaterialCache::Digest> DerivedTexture::SourceDigest(const fs::path& path, size_t budget,
        const std::function<bool()>& cancelled)
    {
        HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        if(file==INVALID_HANDLE_VALUE)return {};
        struct FileOwner {HANDLE file;~FileOwner(){CloseHandle(file);}} owner{file};
        LARGE_INTEGER length{};
        if(!GetFileSizeEx(file,&length) || length.QuadPart<=0 ||
           static_cast<std::uint64_t>(length.QuadPart)>budget)return {};
        BCRYPT_HASH_HANDLE hash{};
        if(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash,nullptr,0,nullptr,0,0)<0)return {};
        struct HashOwner {BCRYPT_HASH_HANDLE hash;~HashOwner(){BCryptDestroyHash(hash);}} hashOwner{hash};
        std::array<unsigned char,64*1024> block;
        auto remaining=static_cast<std::uint64_t>(length.QuadPart);
        while(remaining){
            if (cancelled && cancelled()) return {};
            const auto count=static_cast<DWORD>(std::min<std::uint64_t>(remaining,block.size()));
            DWORD read{};
            if(!ReadFile(file,block.data(),count,&read,nullptr) || read!=count ||
               BCryptHashData(hash,block.data(),read,0)<0)return {};
            remaining-=read;
        }
        MaterialCache::Digest result{};
        if(BCryptFinishHash(hash,result.data(),static_cast<ULONG>(result.size()),0)<0)return {};
        return result;
    }
    std::optional<MaterialCache::Digest> AssetSourceDigest(const fs::path& path)
    {
        return DerivedTexture::SourceDigest(path, std::numeric_limits<size_t>::max(), {});
    }
    Result<TextureRecord> ReadTexture(const Descriptor& p,std::string_view u){
        if(!p.installedView)return ReadRecord<TextureRecord>(p,u,".getexture","GEngineTexture");
        auto t=ReadRecord<TextureRecord>(p,Descriptor::NativeUri(u),".getexture","GEngineTexture");
        if(t)t->source=Descriptor::CollectionUri(t->source);return t;
    }
    Result<MaterialRecord> ReadMaterial(const Descriptor& p,std::string_view u){
        if(!p.installedView)return ReadRecord<MaterialRecord>(p,u,".gematerial","GEngineMaterial");
        auto m=ReadRecord<MaterialRecord>(p,Descriptor::NativeUri(u),".gematerial","GEngineMaterial");
        if(m)for(auto& binding:m->bindings)if(binding)binding->asset.uri=Descriptor::CollectionUri(binding->asset.uri);
        return m;
    }
    Result<void> WriteTexture(const Descriptor& p,std::string_view u,const TextureRecord& t){if(p.installedView)return Failure(p.file,"Installed textures are read-only.");return WriteRecord(p,u,".getexture","GEngineTexture",t);}
    Result<void> WriteMaterial(const Descriptor& p,std::string_view u,const MaterialRecord& m){if(p.installedView)return Failure(p.file,"Installed materials are read-only.");return WriteRecord(p,u,".gematerial","GEngineMaterial",m);}

    Result<SceneAssetRef> CreateMaterialAsset(const Descriptor& p,std::string_view name,const MaterialRecord* clone)
    {
        auto valid=ValidateName(name); if (!valid) return std::unexpected(valid.error());
        MaterialRecord record=clone?*clone:MaterialRecord{};
        record.id=NewId(); record.name=name;
        const auto uri="project://Assets/Materials/"+record.name+"-"+FormatId(record.id)+".gematerial";
        auto written=WriteMaterial(p,uri,record); if (!written) return std::unexpected(written.error());
        return SceneAssetRef{record.id,uri};
    }
    Result<SceneAssetRef> ImportTexture(const Descriptor& p,const fs::path& source,Asset::TextureColorSpace color)
    {
        TextureRecord t; t.colorSpace=color;
        t.role=color==Asset::TextureColorSpace::SRGB?TextureRole::BaseColor:TextureRole::Scalar;
        return ImportTexture(p,source,std::move(t));
    }
    Result<SceneAssetRef> ImportTexture(const Descriptor& p,const fs::path& source,TextureRecord t)
    {
        auto installed=InstallSource(p,source); if (!installed) return std::unexpected(installed.error());
        t.id=NewId(); t.name=Utf8(source.stem()); t.source=installed->uri;
        const auto uri="project://Assets/Textures/"+t.name+"-"+FormatId(t.id)+".getexture";
        auto written=WriteTexture(p,uri,t);
        if (!written) {std::error_code ec;fs::remove(installed->file,ec);return std::unexpected(written.error());}
        return SceneAssetRef{t.id,uri};
    }
    Result<void> ReplaceTextureSource(const Descriptor& p,std::string_view uri,const fs::path& source,SceneRenderResources& r,MaterialCache& c)
    {
        return ReplaceTextureSource(p,uri,source,r,c,nullptr);
    }
    Result<void> ReplaceTextureSource(const Descriptor& p,std::string_view uri,const fs::path& source,SceneRenderResources& r,MaterialCache& c,TextureRecord* published)
    {
        auto t=ReadTexture(p,uri); if (!t) return std::unexpected(t.error());
        auto selected=InstallSource(p,source); if (!selected) return std::unexpected(selected.error());
        t->source=selected->uri;
        auto applied=ApplyTexture(p,uri,*t,r,c);
        if (!applied) {std::error_code ec;fs::remove(selected->file,ec);}
        else if (published) *published=std::move(*t);
        return applied;
    }
    Result<void> ApplyTexture(const Descriptor& p,std::string_view uri,const TextureRecord& t,SceneRenderResources& r,MaterialCache& c)
    { return UpdateTexture(p,uri,t,r,c,false); }
    Result<void> ReloadTexture(const Descriptor& p,std::string_view uri,SceneRenderResources& r,MaterialCache& c)
    {
        auto t=ReadTexture(p,uri); if (!t) return std::unexpected(t.error());
        return UpdateTexture(p,uri,*t,r,c,true);
    }
    Result<MaterialTextureValue> ResolveTextureAsset(const Descriptor& p,std::uint64_t id,std::string_view uri,SceneRenderResources& r,MaterialCache& c)
    {
        return ResolveTextureBinding(p,id,uri,r,c,nullptr);
    }
    static Result<MaterialTextureValue> ResolveTextureBinding(const Descriptor& p,std::uint64_t id,std::string_view uri,
        SceneRenderResources& r,MaterialCache& c,ModelRecord* prepared,const std::optional<Asset::SamplerDesc>& bindingSampler)
    {
        const std::string key(uri);
        const auto bind=[&](const TextureRecord& record,Asset::TextureHandle image)->Result<MaterialTextureValue>{
            if(record.id!=id)return Failure({},"Texture reference ID mismatch.");
            auto sampler=GetSampler(record,bindingSampler ? *bindingSampler : record.Sampling());
            if(!sampler)return std::unexpected(sampler.error());
            return MaterialTextureValue{image,*sampler,!bindingSampler && record.UsesWorldSampler()};
        };
        if(auto found=c.textures.find(key);found!=c.textures.end()){
            return bind(found->second.record,found->second.handle);
        }
        auto record=ReadTexture(p,uri);if(!record)return std::unexpected(record.error());
        auto value=bind(*record,{});if(!value)return value;
        auto image=StageImage(p,*record,r,c,false,prepared);if(!image)return std::unexpected(image.error());
        value->texture=image->handle;
        c.textures.emplace(key,std::move(*image));
        return value;
    }
    Result<MaterialHandle> ResolveMaterial(const Descriptor& p,std::uint64_t id,std::string_view uri,SceneRenderResources& r,MaterialCache& c)
    {
        return ResolveMaterial(p,id,uri,r,c,nullptr);
    }
    Result<MaterialHandle> ResolveMaterial(const Descriptor& p,std::uint64_t id,std::string_view uri,
        SceneRenderResources& r,MaterialCache& c,ModelRecord* prepared)
    {
        const std::string key(uri);
        if (auto it=c.materials.find(key);it!=c.materials.end()) {
            if (it->second.record.id!=id) return Failure({},"Material reference ID mismatch.");
            return it->second.handle;
        }
        if(!id && uri=="engine://materials/default"){
            auto handle=r.CreateMaterial(MaterialAuthoringDesc{});if(!handle)return Failure({},DescribeSceneResourceError(handle.error()));
            MaterialRecord record;record.name="Default surface";
            c.materials.emplace(key,MaterialCache::Material{std::move(record),*handle});return *handle;
        }
        auto m=ReadMaterial(p,uri); if (!m) return std::unexpected(m.error());
        if (m->id!=id) return Failure({},"Material reference ID mismatch.");
        ImageTransaction stage{r,c};
        auto desc=BindMaterial(p,*m,r,stage.next,prepared); if (!desc) return std::unexpected(desc.error());
        auto handle=r.CreateMaterial(*desc); if (!handle) return Failure({},DescribeSceneResourceError(handle.error()));
        stage.next.materials.emplace(key,MaterialCache::Material{std::move(*m),*handle});
        stage.Commit(); return *handle;
    }
    Result<void> ApplyMaterial(const Descriptor& p,std::string_view uri,const MaterialRecord& m,SceneRenderResources& r,MaterialCache& c)
    {
        auto onDisk=InspectAsset(p,uri);if (!onDisk) return std::unexpected(onDisk.error());
        if (onDisk->id!=m.id) return Failure({},"Material document identity changed.");
        auto current=ResolveMaterial(p,m.id,uri,r,c); if (!current) return std::unexpected(current.error());
        ImageTransaction stage{r,c};
        auto desc=BindMaterial(p,m,r,stage.next); if (!desc) return std::unexpected(desc.error());
        auto before=r.DescribeMaterial(*current); if (!before) return Failure({},DescribeSceneResourceError(before.error()));
        auto edit=r.EditMaterial(*current,*desc); if (!edit) return Failure({},DescribeSceneResourceError(edit.error()));
        auto written=WriteMaterial(p,uri,m);
        if (!written) {
            auto restored=r.EditMaterial(*current,*before);
            if (!restored) written.error().detail+="; rollback: "+DescribeSceneResourceError(restored.error());
            return written;
        }
        stage.next.materials.at(std::string(uri)).record=m;
        stage.Commit(); return {};
    }
}
