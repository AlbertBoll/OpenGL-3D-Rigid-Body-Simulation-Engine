#pragma once

// Backend-private whole-store replacement. GL retains storage needed by already
// queued commands; no unsynchronized mapping or CPU overwrite of in-flight bytes.
#include "SubmissionGpuLayout.h"
#include "Core/GpuMemoryBudget.h"
#include "Renderer/FrameSubmission.h"
#include "../Assets/TextureBackend.h"
#include <glad/glad.h>
#include <bit>
#include <cstring>
#include <format>
#include <limits>
#include <map>
#include <new>
#include <tuple>

namespace GEngine::RenderBackend
{
    inline auto UploadError(const char* operation,SubmissionCode code)
    { return std::unexpected(SubmissionError{operation,code}); }

    struct MaterialBatch
    {
        struct Key {
            Asset::MaterialInstanceHandle handle;
            std::uint64_t publication{},revision{};
            std::uint32_t coverage{},opacity{};
            bool typed{},twoSided{};
            auto operator<=>(const Key&) const = default;
        };
        std::unique_ptr<Key[]> keys;
        std::size_t rows{};
        static bool HasTangentFrame(const FrameResources& resource)
        {
            const auto attributes=resource.Mesh()->Layout().attributes;
            bool tangent=false,bitangent=false;
            for (const auto& attr:attributes) {
                tangent|=attr.semantic==VertexSemantic::Tangent;
                bitangent|=attr.semantic==VertexSemantic::Bitangent;
            }
            return tangent && bitangent;
        }
        std::unique_ptr<std::uint32_t[]> words, offsets;
        std::size_t wordCount{};
        static std::optional<Key> Identify(const FrameResources& resource,std::span<const ScenePipeline> roles)
        {
            const auto& m=resource.Material();
            const auto& decl=*m.Source()->Declaration();
            const auto role=std::ranges::find(roles,decl.Pipeline(),&ScenePipeline::pipeline);
            if(role==roles.end())return {};
            std::uint32_t mask=0;
            constexpr std::string_view names[]{"albedoMap","normalMap","metallicMap","roughnessMap","aoMap","emissiveMap"};
            const ResolvedMaterialTexture* color=nullptr;
            const ResolvedMaterialTexture* normal=nullptr;
            const ResolvedMaterialTexture* metal=nullptr;
            const ResolvedMaterialTexture* rough=nullptr;
            const auto slots=decl.Textures();
            for(std::size_t j=0;j<slots.size();++j)if(m.Textures()[j].texture){
                const auto found=std::ranges::find(names,slots[j].declaration.name);
                if(found!=std::end(names))mask|=1u<<unsigned(found-std::begin(names));
                if(found==std::begin(names))color=&m.Textures()[j];
                if(found==std::begin(names)+1)normal=&m.Textures()[j];
                if(found==std::begin(names)+2)metal=&m.Textures()[j];
                if(found==std::begin(names)+3)rough=&m.Textures()[j];
            }
            // Template slots are sorted by name. Use the semantic normal bit,
            // independent of the presence or position of the AO texture.
            if(role->typedMaterial && (mask&2u) && HasTangentFrame(resource))
                mask|=64u;
            using Backend=Asset::AssetDetail::TextureBackend;
            if(metal && rough && metal->texture.Get()==rough->texture.Get() &&
               metal->sampler.Identity()==rough->sampler.Identity() &&
               metal->sampler.Revision()==rough->sampler.Revision()){
                if(!Backend::Split(*metal->texture))mask|=128u;
                else if(color && normal && role->typedMaterial && role->kind==SceneMaterialKind::Lit &&
                    m.Pipeline().Description().alpha==AlphaMode::Opaque &&
                    color->sampler.Get()==metal->sampler.Get() && normal->sampler.Get()==rough->sampler.Get() &&
                    Backend::MatchesPlanes(Asset::TextureView(metal->texture),Asset::TextureView(color->texture),
                                           Asset::TextureView(normal->texture))){
                    bool uv=false,bg=false;
                    const auto params=decl.Parameters();
                    for(size_t i=0;i<params.size();++i){
                        const auto& name=params[i].declaration.name;
                        const auto value=m.PackedWords()[m.Parameters()[i].wordOffset];
                        if(name=="mappingMode")uv=value==0;
                        if(name=="materialChannels")bg=(value&15u)==6u;
                    }
                    if(uv && bg)mask|=256u;
                }
            }
            return Key{m.Instance(),m.PublicationRevision(),m.Revision(),mask,std::bit_cast<std::uint32_t>(role->opacity),role->typedMaterial,
                       m.Pipeline().Description().cull==CullMode::None};
        }
        bool Matches(const RenderFrame& frame,std::span<const ScenePipeline> roles) const
        {
            const auto resources=frame.Resources();
            if(resources.size()!=rows)return false;
            for(std::size_t i=0;i<rows;++i)if(Identify(resources[i],roles)!=keys[i])return false;
            return true;
        }
        static std::expected<MaterialBatch,SubmissionError> Pack(const RenderFrame& frame,
            std::span<const ScenePipeline> roles,std::size_t limit)
        {
            if(limit<MaterialHeaderWords*sizeof(std::uint32_t)) return UploadError("material batch minimum storage",SubmissionCode::InvalidDraw);
            MaterialBatch result;
            const auto resources=frame.Resources();
            result.rows=resources.size();
            result.keys.reset(new(std::nothrow) Key[result.rows]);
            result.offsets.reset(new(std::nothrow) std::uint32_t[resources.size()]);
            if(!resources.empty() && (!result.offsets || !result.keys)) return UploadError("material offsets",SubmissionCode::Allocation);
            std::map<Key,std::uint32_t> unique;
            // Count with full-width arithmetic before any allocation or narrowing.
            try {
            for(std::size_t i=0;i<resources.size();++i) {
                const auto& material=resources[i].Material();
                const auto key=Identify(resources[i],roles);
                if(!key)return UploadError("material batch pipeline",SubmissionCode::UnsupportedPipeline);
                result.keys[i]=*key;
                if(const auto shared=unique.find(*key);shared!=unique.end()){result.offsets[i]=shared->second;continue;}
                const auto words=material.PackedWords().size();
                const auto maximum=(std::min)(limit/sizeof(std::uint32_t),std::size_t((std::numeric_limits<std::uint32_t>::max)()));
                if(words%4 || words>maximum || maximum-words<MaterialHeaderWords || result.wordCount>maximum-words-MaterialHeaderWords)
                    return UploadError("material batch byte limit",SubmissionCode::InvalidDraw);
                result.offsets[i]=static_cast<std::uint32_t>(result.wordCount/4);
                unique.emplace(*key,result.offsets[i]);
                result.wordCount+=MaterialHeaderWords+words;
            }
            }catch(const std::bad_alloc&){return UploadError("material index",SubmissionCode::Allocation);}
            // A nonempty backing store is required even for an empty frame.
            if(!result.wordCount) result.wordCount=MaterialHeaderWords;
            result.words.reset(new(std::nothrow) std::uint32_t[result.wordCount]{});
            if(!result.words) return UploadError("material batch allocation",SubmissionCode::Allocation);
            std::size_t filledWords{};
            for(std::size_t i=0;i<resources.size();++i) {
                if(std::size_t(result.offsets[i])*4<filledWords)continue;
                const auto& material=resources[i].Material();
                filledWords+=MaterialHeaderWords+material.PackedWords().size();
                const ScenePipeline* role=nullptr;
                for(const auto& entry:roles) if(entry.pipeline==material.Source()->Declaration()->Pipeline()) {role=&entry;break;}
                if(!role) return UploadError("material batch pipeline",SubmissionCode::UnsupportedPipeline);
                auto* destination=result.words.get()+std::size_t(result.offsets[i])*4;
                const auto& pipeline=material.Pipeline().Description();
                destination[0]=static_cast<std::uint32_t>(pipeline.alpha);
                destination[1]=std::bit_cast<std::uint32_t>(pipeline.alphaCutoff);
                destination[2]=std::bit_cast<std::uint32_t>(role->opacity);
                destination[3]=pipeline.transparentBlend==TransparentBlend::PremultipliedAlpha;
                destination[4]=destination[5]=std::bit_cast<std::uint32_t>(1.f);
                // Bit zero remains the typed flag. Expose the real culling
                // contract independently of opacity and texture layout.
                destination[6]=role->typedMaterial?(result.keys[i].twoSided?3u:1u):0u;
                // Keep mesh capability in the key for shared materials. Only
                // publish it when this material also requests mesh tangents.
                destination[7]=result.keys[i].coverage & ~64u;
                destination[8]=0;
                destination[9]=std::bit_cast<std::uint32_t>(1.f);
                destination[10]=std::bit_cast<std::uint32_t>(4.f);
                destination[11]=std::bit_cast<std::uint32_t>(1.f);
                const auto parameters=material.Source()->Declaration()->Parameters();
                for(std::size_t j=0;j<parameters.size();++j) {
                    const auto& name=parameters[j].declaration.name;
                    if(name=="materialChannels" && (result.keys[i].coverage&64u) &&
                       material.Parameters()[j].type==MaterialParameterType::UnsignedInteger)
                        destination[7]|=material.PackedWords()[material.Parameters()[j].wordOffset]&64u;
                    if(name!="u_tiling") continue;
                    if(material.Parameters()[j].type!=MaterialParameterType::Float2)
                        return UploadError("material tiling layout",SubmissionCode::UnsupportedPipeline);
                    const auto at=material.Parameters()[j].wordOffset;
                    destination[4]=material.PackedWords()[at];destination[5]=material.PackedWords()[at+1];
                }
                if(role->typedMaterial) {
                    const auto copy=[&](std::string_view name,MaterialParameterType type,unsigned to,unsigned component=0) {
                        for(std::size_t j=0;j<parameters.size();++j) if(parameters[j].declaration.name==name) {
                            if(material.Parameters()[j].type!=type) return false;
                            destination[to]=material.PackedWords()[material.Parameters()[j].wordOffset+component];return true;
                        }
                        return false;
                    };
                    if(!copy("materialCutoff",MaterialParameterType::Float,1) ||
                       !copy("materialOpacity",MaterialParameterType::Float,2) ||
                       !copy("mappingMode",MaterialParameterType::Integer,8) ||
                       !copy("projectionScale",MaterialParameterType::Float,9) ||
                       !copy("projectionSharpness",MaterialParameterType::Float,10) ||
                       !copy("baseColor",MaterialParameterType::Float4,11,3))
                        return UploadError("typed material coverage layout",SubmissionCode::UnsupportedPipeline);
                }
                std::copy(material.PackedWords().begin(),material.PackedWords().end(),destination+MaterialHeaderWords);
                // Even the independent fetch path (e.g. an older hot-reloaded
                // shader) selects alpha from the same two physical stores.
                if(result.keys[i].coverage&256u)for(size_t j=0;j<parameters.size();++j)
                    if(parameters[j].declaration.name=="materialChannels")
                        destination[MaterialHeaderWords+material.Parameters()[j].wordOffset]|=15u;
            }
            return result;
        }
        std::span<const std::byte> Bytes() const
        { return std::as_bytes(std::span(words.get(),wordCount)); }
    };

    class UploadBuffer final
    {
        GLuint name{},spare{};
        GpuMemoryCharge primaryCharge, spareCharge;
        std::unique_ptr<std::byte[]> previous;
        std::size_t size{};
    public:
        UploadBuffer()=default;
        UploadBuffer(const UploadBuffer&)=delete;
        UploadBuffer& operator=(const UploadBuffer&)=delete;
        ~UploadBuffer() { if(name) glDeleteBuffers(1,&name);if(spare)glDeleteBuffers(1,&spare); }
        void ReleaseStores() noexcept
        {
            if(name)glDeleteBuffers(1,&name);
            if(spare)glDeleteBuffers(1,&spare);
            name=spare=0;previous.reset();size=0;
            primaryCharge={};spareCharge={};
        }
        GLuint Name() const { return name; }
        std::expected<void,SubmissionError> Update(std::span<const std::byte> bytes,GLenum usage,
            std::size_t* transferred=nullptr,std::size_t stride=0)
        {
            if(transferred)*transferred=0;
            if(previous && size==bytes.size() && std::memcmp(previous.get(),bytes.data(),size)==0) return {};
            if(bytes.empty() || bytes.size()>std::size_t((std::numeric_limits<GLsizeiptr>::max)()))
                return UploadError("upload byte count",SubmissionCode::InvalidDraw);
            std::unique_ptr<std::byte[]> candidate;
            if(!previous || size!=bytes.size()){
                candidate.reset(new(std::nothrow) std::byte[bytes.size()]);
                if(!candidate)return UploadError("upload comparison snapshot",SubmissionCode::Allocation);
            }
            if(!name) glCreateBuffers(1,&name);
            if(!name) return UploadError("upload buffer allocation",SubmissionCode::Allocation);
            std::size_t first=0,end=bytes.size();
            if(stride && previous && size==bytes.size() && size%stride==0){
                const auto group=(std::max)(stride,256/stride*stride);
                while(end-first>=group && !std::memcmp(previous.get()+first,bytes.data()+first,group))first+=group;
                while(end-first>=group && !std::memcmp(previous.get()+end-group,bytes.data()+end-group,group))end-=group;
                while(first<end && !std::memcmp(previous.get()+first,bytes.data()+first,stride))first+=stride;
                while(first<end && !std::memcmp(previous.get()+end-stride,bytes.data()+end-stride,stride))end-=stride;
            }
            // Large patches paid both a full GPU copy and a host transfer on the
            // measured dense view. Reserve the two-store path for narrow edits.
            const bool partial=end-first<=16u*1024 && end-first<bytes.size()/4;
            auto& charge=partial?spareCharge:primaryCharge;
            std::optional<GpuMemoryCharge> pending;
            if(charge.Bytes()!=bytes.size() && !pending.emplace().Resize(GpuMemoryKind::Submission,bytes.size()))
                return UploadError("GPU memory budget exceeded allocating submission buffer",SubmissionCode::Allocation);
            if(partial){
                // Patch a fresh store. Earlier queued draws keep their original source.
                if(!spare)glCreateBuffers(1,&spare);
                if(!spare)return UploadError("light upload back buffer",SubmissionCode::Allocation);
                glNamedBufferData(spare,static_cast<GLsizeiptr>(size),nullptr,usage);
                glCopyNamedBufferSubData(name,spare,0,0,static_cast<GLsizeiptr>(size));
                glNamedBufferSubData(spare,static_cast<GLintptr>(first),static_cast<GLsizeiptr>(end-first),bytes.data()+first);
            }else glNamedBufferData(name,static_cast<GLsizeiptr>(bytes.size()),bytes.data(),usage);
            // A failed replacement never makes its CPU comparison snapshot valid.
            if(const auto error=glGetError();error!=GL_NO_ERROR) {
                if(pending && pending->Bytes()>charge.Bytes())charge=std::move(*pending);
                previous.reset();size=0;
                return std::unexpected(SubmissionError{std::format("packed upload: driver diagnostic 0x{:x}",error),SubmissionCode::Driver});
            }
            if(pending)charge=std::move(*pending);
            if(partial){std::swap(name,spare);std::swap(primaryCharge,spareCharge);}
            if(transferred)*transferred=partial?end-first:bytes.size();
            if(candidate)previous=std::move(candidate);
            size=bytes.size();std::memcpy(previous.get(),bytes.data(),size);return {};
        }
    };
    // Preserve exact indexed ranges as well as generic binding state. This scope
    // ends on every Submit return, before UI/legacy/context-switch boundaries.
    struct UploadBindings
    {
        struct Binding { GLint name{};GLint64 start{},size{}; } frame,material;
        GLint uniform{},storage{};
        static Binding Capture(GLenum binding,GLenum start,GLenum size,GLuint index)
        {
            Binding result;glGetIntegeri_v(binding,index,&result.name);
            glGetInteger64i_v(start,index,&result.start);glGetInteger64i_v(size,index,&result.size);return result;
        }
        UploadBindings()
        {
            glGetIntegerv(GL_UNIFORM_BUFFER_BINDING,&uniform);glGetIntegerv(GL_SHADER_STORAGE_BUFFER_BINDING,&storage);
            frame=Capture(GL_UNIFORM_BUFFER_BINDING,GL_UNIFORM_BUFFER_START,GL_UNIFORM_BUFFER_SIZE,1);
            material=Capture(GL_SHADER_STORAGE_BUFFER_BINDING,GL_SHADER_STORAGE_BUFFER_START,GL_SHADER_STORAGE_BUFFER_SIZE,0);
        }
        static void Restore(GLenum target,GLuint index,const Binding& value)
        {
            if(value.name && value.size) glBindBufferRange(target,index,value.name,value.start,value.size);
            else glBindBufferBase(target,index,value.name);
        }
        ~UploadBindings()
        {
            Restore(GL_UNIFORM_BUFFER,1,frame);Restore(GL_SHADER_STORAGE_BUFFER,0,material);
            glBindBuffer(GL_UNIFORM_BUFFER,uniform);glBindBuffer(GL_SHADER_STORAGE_BUFFER,storage);
        }
    };
}
