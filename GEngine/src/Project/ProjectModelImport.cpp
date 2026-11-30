#include "gepch.h"
#include "Core/Utf8Path.h"
#include "ProjectJson.h"
#include "Project/ProjectAsset.h"
#include <assimp/cfileio.h>
#include <assimp/cimport.h>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <format>

namespace GEngine::Project
{
    namespace
    {
        using ImportDetail::Context;
        namespace fs=std::filesystem;
        auto Bad(std::string detail, const fs::path& path={}) { return std::unexpected(Error{ErrorCode::InvalidDocument,path,std::move(detail)}); }
        auto Limit(const fs::path& p) { return std::unexpected(Error{ErrorCode::Limit,p,"Static model exceeds its request budget."}); }
        std::string Utf8(const fs::path& p) {const auto u=p.generic_u8string();return {reinterpret_cast<const char*>(u.data()),u.size()};}
        std::string_view Trim(std::string_view s)
        {
            auto a=s.find_first_not_of(" \t\r\n"),b=s.find_last_not_of(" \t\r\n");
            return a==s.npos ? std::string_view{} : s.substr(a,b-a+1);
        }
        template<class F> Result<void> Lines(std::span<const std::byte> data,F visit)
        {
            std::string_view text(reinterpret_cast<const char*>(data.data()),data.size());
            if (text.find('\0')!=text.npos) return Bad("Unexpected NUL in text model source.");
            for (std::size_t n=1;!text.empty();++n) {
                auto newline=text.find('\n');
                auto line=Trim(text.substr(0,newline));
                auto comment=line.find('#');
                line=Trim(line.substr(0,comment));
                auto split=line.find_first_of(" \t");
                if (!line.empty()) {
                    auto status=visit(line.substr(0,split),split==line.npos ? std::string_view{} : Trim(line.substr(split+1)),n);
                    if (!status) return status;
                }
                if (newline==text.npos) break;
                text.remove_prefix(newline+1);
            }
            return {};
        }

        struct ObjDependencies
        {
            std::unordered_map<std::string,fs::path> materialDirectories;
        };
        Result<ObjDependencies> CaptureObj(Context& c)
        {
            ObjDependencies found;
            // Same static directive vocabulary as the guarded async OBJ reader.
            constexpr std::string_view supported[]{"v","vt","vn","vp","f","o","g","s","mtllib","usemtl","l","p"};
            auto scan=Lines(c.model.sources[0].bytes,[&](auto word,auto rest,std::size_t line)->Result<void>{
                if (std::ranges::find(supported,word)==std::end(supported))
                    return Bad("Unknown OBJ directive at line "+std::to_string(line)+": "+std::string(word));
                if (word=="l" || word=="p") return Bad("Static model requires triangle geometry at OBJ line "+std::to_string(line));
                if (word!="mtllib") return {};
                auto captured=c.Capture(rest);
                if (!captured) return std::unexpected(captured.error());
                const auto& src=c.model.sources[*captured];
                const auto dir=PathFromUtf8(src.relativePath).parent_path();
                return Lines(src.bytes,[&](auto token,auto args,std::size_t n)->Result<void>{
                    if (token=="newmtl") {
                        if (args.empty() || !found.materialDirectories.emplace(std::string(args),dir).second)
                            return Bad("Duplicate or nameless OBJ material at line "+std::to_string(n));
                    }
                    if (token.starts_with("map_") && token!="map_Kd" && token!="map_Ke")
                        return Bad("Unsupported MTL texture directive "+std::string(token));
                    if (token=="bump" || token=="disp" || token=="refl" || token=="decal")
                        return Bad("Unsupported MTL surface conversion "+std::string(token));
                    if ((token=="map_Kd" || token=="map_Ke") && args.starts_with("-"))
                        return Bad("MTL map options cannot be represented at line "+std::to_string(n));
                    return {};
                });
            });
            if (!scan) return std::unexpected(scan.error());
            return found;
        }

        struct Cursor {aiFile api{};const ModelSource* source{};std::size_t pos{};};
        // Assimp can open only bytes already captured from explicitly admitted files.
        aiFile* OpenCaptured(aiFileIO* io,const char* raw,const char* mode)
        {
            if (!raw || !mode || mode[0]!='r') return nullptr;
            try {
                auto& c=*reinterpret_cast<Context*>(io->UserData);
                auto key=Utf8(PathFromUtf8(raw).lexically_normal());
                auto found=std::ranges::find(c.model.sources,key,&ModelSource::relativePath);
                if (found==c.model.sources.end()) return nullptr;
                auto cursor=new(std::nothrow) Cursor;
                if (!cursor) return nullptr;
                cursor->source=&*found;
                auto& f=cursor->api;
                f.UserData=reinterpret_cast<char*>(cursor);
                f.ReadProc=[](aiFile* file,char* target,size_t size,size_t count) {
                    auto& p=*reinterpret_cast<Cursor*>(file->UserData);
                    if (!size) return size_t{};
                    count=(std::min)(count,(p.source->bytes.size()-p.pos)/size);
                    std::memcpy(target,p.source->bytes.data()+p.pos,count*size);p.pos+=count*size;return count;
                };
                f.TellProc=[](aiFile* file){return reinterpret_cast<Cursor*>(file->UserData)->pos;};
                f.FileSizeProc=[](aiFile* file){return reinterpret_cast<Cursor*>(file->UserData)->source->bytes.size();};
                f.SeekProc=[](aiFile* file,size_t off,aiOrigin origin){
                    auto& p=*reinterpret_cast<Cursor*>(file->UserData);
                    const auto size=p.source->bytes.size();
                    if (origin==aiOrigin_END) { if (off>size) return aiReturn_FAILURE;p.pos=size-off; }
                    else { auto start=origin==aiOrigin_CUR ? p.pos : 0;
                        if (off>size-start) return aiReturn_FAILURE;p.pos=start+off; }
                    return aiReturn_SUCCESS;
                };
                f.FlushProc=[](aiFile*){};
                return &f;
            } catch (...) { return nullptr; }
        }

        Result<double> FbxUnits(const ModelSource& src)
        {
            // The pinned converter does not expose FBX GlobalSettings via aiScene. Admit only
            // the 7.3 ASCII export whose axes and authored unit can be read unambiguously.
            std::string_view text(reinterpret_cast<const char*>(src.bytes.data()),src.bytes.size());
            if (!text.starts_with("; FBX 7.3.0 project file")) return Bad("FBX admission requires static FBX 2013 (7.3 ASCII).");
            auto revision=text.find("FBXVersion:");
            if (revision==text.npos) return Bad("Missing FBX header version.");
            auto line=text.substr(revision+11);
            if (Trim(line.substr(0,line.find('\n')))!="7300") return Bad("Expected FBX header version 7300.");
            // The 3.3 reader may omit unsupported FBX cache deformers entirely.
            // Declared FBX objects, unlike property templates, start these lines.
            for (auto token:{std::string_view("Deformer:"),std::string_view("AnimationCurve:"),std::string_view("LayeredTexture:")}) {
                size_t pos=0;
                while ((pos=text.find(token,pos))!=text.npos) {
                    const auto lineStart=text.rfind('\n',pos);
                    if (lineStart!=text.npos && Trim(text.substr(lineStart+1,pos-lineStart-1)).empty())
                        return Bad("Unsupported static FBX object: "+std::string(token));
                    pos+=token.size();
                }
            }
            auto start=text.find("GlobalSettings:");
            auto end=text.find("\n}",start);
            if (start==text.npos || end==text.npos) return Bad("Missing FBX GlobalSettings.");
            auto settings=text.substr(start,end-start);
            auto number=[&](const char* name)->std::optional<double>{
                auto key=std::string("P: \"")+name+"\"";
                auto pos=settings.find(key);
                if (pos==settings.npos || settings.find(key,pos+key.size())!=settings.npos) return {};
                auto line=settings.substr(pos,settings.find('\n',pos)-pos);
                auto last=line.rfind(',');
                if (last==line.npos) return {};
                auto val=Trim(line.substr(last+1));
                double n{};auto [rest,ec]=std::from_chars(val.data(),val.data()+val.size(),n);
                if (ec!=std::errc{} || rest!=val.data()+val.size() || !std::isfinite(n)) return {};
                return n;
            };
            if (number("UpAxis")!=1 || number("UpAxisSign")!=1 || number("CoordAxis")!=0 || number("CoordAxisSign")!=1 ||
                number("FrontAxis")!=2 || number("FrontAxisSign")!=1) return Bad("FBX requires right +X, up +Y and FBX front +Z.");
            auto cm=number("UnitScaleFactor");
            if (!cm || *cm<=0) return Bad("Invalid FBX centimetres-per-unit scale.");
            return *cm*.01;
        }

        struct Video {std::string_view content;size_t ordinal;std::optional<size_t> image;};
        using VideoTable=std::map<std::string,Video>;
        Result<VideoTable> FbxEmbeddedMedia(Context& c)
        {
            // Assimp 3.3 exposes FBX binary Video content but discards ASCII
            // payloads. Match the SDK's Video.RelativeFilename to Assimp's own
            // material texture reference; geometry and connections stay with Assimp.
            const auto& source=c.model.sources.front().bytes;
            std::string_view text(reinterpret_cast<const char*>(source.data()),source.size());
            VideoTable videos;
            size_t ordinal=0;
            constexpr std::string_view start="\n\tVideo:";
            while (true) {
                const auto begin=text.find(start); if (begin==text.npos) break;
                text.remove_prefix(begin+start.size());
                const auto end=text.find("\n\t}"); if (end==text.npos) return Bad("Unterminated FBX Video record.");
                auto block=text.substr(0,end);text.remove_prefix(end+3);
                const auto payload=block.find("\n\t\tContent:");
                if (payload==block.npos) {++ordinal;continue;}
                auto value=Trim(block.substr(payload+11));
                if (value.empty()) {++ordinal;continue;}
                if (value.front()==',') value=Trim(value.substr(1));
                if (value.size()<2 || value.front()!='"' || value.back()!='"') return Bad("Unsupported ASCII FBX Video content layout.");
                auto body=value.substr(1,value.size()-2);
                constexpr std::string_view label="\n\t\tRelativeFilename:";
                const auto named=block.find(label);
                if (named==block.npos) return Bad("Embedded FBX Video requires a relative filename key.");
                auto line=block.substr(named+label.size());line=Trim(line.substr(0,line.find('\n')));
                if (line.size()<3 || line.front()!='"' || line.back()!='"') return Bad("Invalid FBX Video relative filename.");
                line=line.substr(1,line.size()-2);
                if (!c.Reserve(sizeof(Video)+line.size()+sizeof(void*)*6)) return Limit(c.root);
                std::string key(line);std::replace(key.begin(),key.end(),'\\','/');
                if (!videos.emplace(key,Video{body,ordinal,{}}).second) return Bad("Ambiguous embedded FBX filename: "+key);
                ++ordinal;
            }
            return videos;
        }

        Result<ModelMaterial> AssimpMaterial(Context& c,const aiScene& scene,const aiMaterial& source,const ObjDependencies& obj,VideoTable& videos)
        {
            aiString title; aiGetMaterialString(&source,AI_MATKEY_NAME,&title);
            ModelMaterial mat{};mat.name=title.length ? title.C_Str() : "Material";
            auto& f=mat.factors;
            aiColor4D color{};
            if (aiGetMaterialColor(&source,AI_MATKEY_COLOR_DIFFUSE,&color)==aiReturn_SUCCESS)
                f.baseColor={color.r,color.g,color.b,1};
            if (aiGetMaterialColor(&source,AI_MATKEY_COLOR_EMISSIVE,&color)==aiReturn_SUCCESS) f.emissive={color.r,color.g,color.b};
            float opacity=1; unsigned count=1;
            if (aiGetMaterialFloatArray(&source,AI_MATKEY_OPACITY,&opacity,&count)==aiReturn_SUCCESS) f.opacity=opacity;
            if (!std::isfinite(f.opacity) || f.opacity<0 || f.opacity>1 || !std::ranges::all_of(f.baseColor,[](float v){return std::isfinite(v)&&v>=0&&v<=1;}) ||
                !std::ranges::all_of(f.emissive,[](float v){return std::isfinite(v)&&v>=0&&v<=64;})) return Bad("Invalid values in "+mat.name);
            if (f.opacity<1) f.kind=MaterialKind::Transparent;
            const auto dir=obj.materialDirectories.find(mat.name);
            for (int k=aiTextureType_DIFFUSE;k<=aiTextureType_UNKNOWN;++k) {
                const auto type=static_cast<aiTextureType>(k);
                const auto n=aiGetMaterialTextureCount(&source,type);
                if (!n) continue;
                if (n!=1 || (type!=aiTextureType_DIFFUSE && type!=aiTextureType_EMISSIVE && type!=aiTextureType_NORMALS))
                    return Bad("Unsupported material texture layer "+mat.name+" type "+std::to_string(k));
                aiString uri; aiTextureMapping mapping{}; unsigned uvset{};aiTextureMapMode wrap[3]{};
                if (aiGetMaterialTexture(&source,type,0,&uri,&mapping,&uvset,nullptr,nullptr,wrap)!=aiReturn_SUCCESS ||
                    mapping!=aiTextureMapping_UV || uvset) return Bad("Unsupported material UV mapping "+mat.name);
                aiUVTransform transform;
                if (aiGetMaterialUVTransform(&source,AI_MATKEY_UVTRANSFORM(type,0),&transform)==aiReturn_SUCCESS &&
                    (transform.mRotation!=0 || transform.mScaling.x!=1 || transform.mScaling.y!=1 ||
                     transform.mTranslation.x!=0 || transform.mTranslation.y!=0)) return Bad("Unsupported texture transform in "+mat.name);
                std::string key(uri.C_Str(),uri.length);
                Result<std::size_t> idx=Bad("Missing embedded image.");
                auto videoKey=key;std::replace(videoKey.begin(),videoKey.end(),'\\','/');
                if (auto it=videos.find(videoKey);it!=videos.end()) {
                    auto& v=it->second;
                    if (!v.image) {
                        auto decoded=ImportDetail::DecodeEmbeddedBase64(c,"#image/fbx-"+std::to_string(v.ordinal),key,v.content);
                        if (!decoded) return std::unexpected(decoded.error());
                        v.image=*decoded;
                    }
                    idx=*v.image;
                } else if (key.starts_with("*")) {
                    unsigned i{};auto [end,err]=std::from_chars(key.data()+1,key.data()+key.size(),i);
                    if (err!=std::errc{} || end!=key.data()+key.size() || i>=scene.mNumTextures || !scene.mTextures[i] || scene.mTextures[i]->mHeight)
                        return Bad("Unsupported FBX embedded image "+key);
                    const auto* image=scene.mTextures[i];
                    idx=c.Image("#image/"+std::to_string(i),key,image->pcData,image->mWidth);
                } else {
                    auto path=(dir==obj.materialDirectories.end()?fs::path{}:dir->second)/PathFromUtf8(key);
                    auto captured=c.Capture(Utf8(path));
                    if (!captured) return std::unexpected(captured.error());
                    const auto& sourceFile=c.model.sources[*captured];
                    idx=c.Image(sourceFile.relativePath,key,sourceFile.bytes.data(),sourceFile.bytes.size());
                }
                if (!idx) return std::unexpected(idx.error());
                auto use=type==aiTextureType_DIFFUSE ? ModelTextureUse::BaseColor : type==aiTextureType_EMISSIVE ? ModelTextureUse::Emissive : ModelTextureUse::Normal;
                auto mode=[](aiTextureMapMode m) {return m==aiTextureMapMode_Mirror ? Asset::SamplerWrap::MirroredRepeat :
                    m==aiTextureMapMode_Clamp?Asset::SamplerWrap::ClampToEdge:Asset::SamplerWrap::Repeat;};
                if (wrap[0]==aiTextureMapMode_Decal || wrap[1]==aiTextureMapMode_Decal) return Bad("Unsupported decal wrapping at "+mat.name);
                Asset::SamplerDesc sampler;sampler.mipFilter=Asset::SamplerMipFilter::Linear;sampler.wrapU=mode(wrap[0]);sampler.wrapV=mode(wrap[1]);
                mat.bindings[static_cast<size_t>(use)]={*idx,use==ModelTextureUse::BaseColor?ModelTextureChannel::RGBA:ModelTextureChannel::RGB,
                    use==ModelTextureUse::Normal?Asset::TextureColorSpace::Linear:Asset::TextureColorSpace::SRGB,sampler};
            }
            return mat;
        }

        Result<void> DecodeAssimp(Context& c,bool fbx)
        {
            double unit=1;
            ObjDependencies obj;
            VideoTable videos;
            if (fbx) {
                auto scale=FbxUnits(c.model.sources.front());if (!scale) return std::unexpected(scale.error());unit=*scale;
                auto media=FbxEmbeddedMedia(c);if (!media) return std::unexpected(media.error());videos=std::move(*media);
            }
            else {auto deps=CaptureObj(c);if (!deps) return std::unexpected(deps.error());obj=std::move(*deps);}
            aiFileIO io{OpenCaptured,[](aiFileIO*,aiFile* f){delete reinterpret_cast<Cursor*>(f->UserData);},reinterpret_cast<char*>(&c)};
            auto src=c.model.sources.front().relativePath;
            std::unique_ptr<const aiScene,decltype(&aiReleaseImport)> scene(aiImportFileEx(src.c_str(),
                aiProcess_ValidateDataStructure|aiProcess_Triangulate,&io),aiReleaseImport);
            if (!scene) return Bad("Assimp static model read failed: "+std::string(aiGetErrorString()));
            if (!scene->mRootNode || !scene->mNumMeshes || !scene->mNumMaterials)
                return Bad("Assimp returned no drawable static mesh/material hierarchy.");
            if (scene->mNumAnimations || scene->mNumCameras || scene->mNumLights) return Bad("Animated, camera or light FBX node is outside the static model subset.");
            if (!c.Reserve(std::size_t(scene->mNumMaterials)*sizeof(ModelMaterial)+std::size_t(scene->mNumMeshes)*sizeof(ModelMesh))) return Limit(c.root);
            c.model.materials.reserve(scene->mNumMaterials);
            for (unsigned i=0;i<scene->mNumMaterials;++i) {
                auto mat=AssimpMaterial(c,*scene,*scene->mMaterials[i],obj,videos);
                if (!mat) return std::unexpected(mat.error());
                c.model.materials.push_back(std::move(*mat));
            }
            for (unsigned i=0;i<scene->mNumMeshes;++i) {
                const auto& m=*scene->mMeshes[i]; const auto n=m.mNumVertices;
                const std::string name=m.mName.length?m.mName.C_Str():"Mesh";
                if (!n || !m.mNumFaces || m.mNumBones || m.mNumAnimMeshes || m.HasTextureCoords(1) || m.HasVertexColors(0) ||
                    m.mMaterialIndex>=c.model.materials.size() || (m.HasTextureCoords(0)&&m.mNumUVComponents[0]!=2)) return Bad("Unsupported mesh attributes: "+name);
                const auto denom=sizeof(MeshImportVector)*(1+m.HasNormals()+2*m.HasTangentsAndBitangents())+(m.HasTextureCoords(0)?sizeof(MeshImportUV):0);
                auto before=c.used;
                if (n>(c.limit-c.used)/denom || !c.Reserve(n*denom) || m.mNumFaces>(c.limit-c.used)/12 || !c.Reserve(std::size_t(m.mNumFaces)*12))
                    return Limit(c.root);
                std::vector<ImportDetail::Primitive> parts(1);auto& p=parts[0];p.material=m.mMaterialIndex;
                auto vectors=[&](auto& dest,const aiVector3D* vals){
                    if (vals) { dest.reserve(n);for (unsigned j=0;j<n;++j) dest.push_back({vals[j].x,vals[j].y,vals[j].z}); }
                };
                vectors(p.positions,m.mVertices);vectors(p.normals,m.mNormals);
                vectors(p.tangents,m.mTangents);vectors(p.bitangents,m.mBitangents);
                if (m.HasTextureCoords(0)) {
                    p.uvs.reserve(n);
                    for (unsigned j=0;j<n;++j) p.uvs.push_back({m.mTextureCoords[0][j].x,1-m.mTextureCoords[0][j].y});
                    for (auto& b:p.bitangents) for (auto& v:b) v=-v;
                } else if (std::ranges::any_of(c.model.materials[p.material].bindings,[](auto& b){return b.has_value();}))
                    return Bad("Textured mesh missing UV0: "+name);
                p.indices.reserve(std::size_t(m.mNumFaces)*3);
                for (unsigned j=0;j<m.mNumFaces;++j) {
                    const auto& face=m.mFaces[j];if (face.mNumIndices!=3) return Bad("Non-triangle geometry: "+name);
                    p.indices.insert(p.indices.end(),face.mIndices,face.mIndices+3);
                }
                const auto charged=c.used-before;
                if (auto r=c.Normalize(name,parts);!r) return r;
                c.Release(charged);
            }
            auto visit=[&](auto&& self,const aiNode& source,std::optional<std::size_t> parent,unsigned depth)->Result<void>{
                if (depth>256 || !c.Reserve(sizeof(ModelNode)+source.mName.length+1+source.mNumMeshes*sizeof(std::size_t))) return Limit(c.root);
                ModelNode node{};node.parent=parent;node.name=source.mName.C_Str();
                const auto& m=source.mTransformation;
                node.localMatrix={m.a1,m.b1,m.c1,m.d1,m.a2,m.b2,m.c2,m.d2,m.a3,m.b3,m.c3,m.d3,m.a4,m.b4,m.c4,m.d4};
                if (!parent) for (int col=0;col<4;++col) for(int row=0;row<3;++row) node.localMatrix[col*4+row]*=static_cast<float>(unit);
                for (unsigned j=0;j<source.mNumMeshes;++j) node.meshes.push_back(source.mMeshes[j]);
                const auto index=c.model.nodes.size();c.model.nodes.push_back(std::move(node));
                for (unsigned j=0;j<source.mNumChildren;++j) if (auto got=self(self,*source.mChildren[j],index,depth+1);!got) return got;
                return {};
            };
            if (auto res=visit(visit,*scene->mRootNode,{},0);!res) return res;
            c.model.decoder=fbx?"assimp-3.3.0/static-fbx-2013-ascii":"assimp-3.3.0/static-obj-mtl";
            return {};
        }
    }

    Result<PreparedModel> PrepareModel(const fs::path& source,const MeshImportControl& control)
    {
        try {
            PreparedModel model;
            std::error_code ec;
            const auto absolute=fs::absolute(source,ec);
            if (ec) return std::unexpected(Error{ErrorCode::Io,source,ec.message()});
            model.name=Utf8(absolute.stem());
            if (auto valid=ValidateName(model.name);!valid) return std::unexpected(valid.error());
            Context c{absolute.parent_path(),model,control,(std::min)(control.maxEngineBytes,DefaultModelRequestBytes)};
            auto file=c.Capture(Utf8(absolute.filename())); if (!file) return std::unexpected(file.error());
            if (control.Stopped()) return Bad("Model import cancelled.",source);
            auto ext=Utf8(source.extension());
            std::ranges::transform(ext,ext.begin(),[](unsigned char ch){return static_cast<char>(std::tolower(ch));});
            Result<void> decoded{};
            if (ext==".gltf" || ext==".glb") decoded=ImportDetail::DecodeGltf(c);
            else if (ext==".obj" || ext==".fbx") decoded=DecodeAssimp(c,ext==".fbx");
            else return Bad("Unsupported static model extension: "+ext,source);
            if (!decoded) {
                if (decoded.error().path.empty()) decoded.error().path=source;
                return std::unexpected(decoded.error());
            }
            if (control.Stopped()) return Bad("Model import cancelled.",source);
            for (auto& node:model.nodes) {
                const auto& m=node.localMatrix;
                if (!std::ranges::all_of(m,[](float v){return std::isfinite(v);}) ||
                    m[3]!=0 || m[7]!=0 || m[11]!=0 || m[15]!=1) return Bad("Unsupported non-affine node "+node.name,source);
                glm::mat3 basis;
                auto& transform=node.transform;
                transform.translation={m[12],m[13],m[14]};
                for (int axis=0;axis<3;++axis) {
                    const auto offset=axis*4;
                    glm::vec3 v{m[offset],m[offset+1],m[offset+2]};
                    transform.scale[axis]=glm::length(v);
                    if (!(transform.scale[axis]>0) || !std::isfinite(transform.scale[axis]))
                        return Bad("Degenerate node scale at "+node.name,source);
                    basis[axis]=v/transform.scale[axis];
                }
                if (glm::determinant(basis)<0) { transform.scale.x*=-1; basis[0]*=-1; }
                const auto gram=glm::transpose(basis)*basis-glm::mat3(1);
                for (int col=0;col<3;++col) for (int row=0;row<3;++row)
                    if (std::abs(gram[col][row])>2e-5f) return Bad("Node shear cannot be represented at "+node.name,source);
                transform.rotation=glm::normalize(glm::quat_cast(basis));
            }
            model.peakRequestBytes=c.peak;
            return model;
        } catch (const std::bad_alloc&) { return Limit(source); }
          catch (const fs::filesystem_error& e) {return std::unexpected(Error{ErrorCode::Io,source,e.what()});}
    }
}
