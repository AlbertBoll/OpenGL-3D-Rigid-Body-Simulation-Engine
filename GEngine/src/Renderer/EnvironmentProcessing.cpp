#include "gepch.h"
#include "EnvironmentProcessing.h"
#include "SceneShaderProgram.h"
#include "Core/GpuMemoryBudget.h"
#include "Core/GLContextThread.h"
#include "../Core/FrameBufferBackend.h"
#include "../Assets/TextureBackend.h"
#include "../Assets/ShaderBackend.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <fstream>
#include <format>
#include <future>
#include <bcrypt.h>

namespace GEngine
{
    namespace {
        using Project::EnvironmentRecord;
        auto Failure(std::string message,Project::ErrorCode code=Project::ErrorCode::Limit) {
            return std::unexpected(Project::Error{code,{},std::move(message)});
        }
        constexpr std::size_t TransferSlice=256*1024;
        constexpr std::size_t InteractiveSlice=2*TransferSlice;
        constexpr unsigned PreviewWidth(const EnvironmentRecord& r){return std::min(r.panoramaWidth,r.width);}
        struct Texture {
            GLuint name{};
            GpuMemoryCharge charge;
            ~Texture(){if(name)glDeleteTextures(1,&name);}
            void Swap(Texture& other) noexcept {std::swap(name,other.name);std::swap(charge,other.charge);}
            void Reset(){if(name)glDeleteTextures(1,&name);name=0;charge={};}
            Project::Result<void> Allocate(GLenum target,GLenum format,unsigned w,unsigned h,unsigned levels,GpuMemoryKind kind){
                const unsigned channels=format==GL_RGB16F?3:4,element=format==GL_RGBA8?1:2;
                std::uint64_t bytes{};
                for(unsigned i=0;i<levels;++i)bytes+=std::uint64_t(std::max(1u,w>>i))*std::max(1u,h>>i)*(target==GL_TEXTURE_CUBE_MAP?6:1)*channels*element;
                if(!charge.Resize(kind,bytes)){
                    const auto usage=GpuMemoryCharge::Usage();
                    return Failure(std::format("Environment needs {:.1f} MiB; {:.1f} MiB is available. Close an unused preview or choose a smaller bake size.",bytes/1048576.,usage.lastAvailable/1048576.));
                }
                glCreateTextures(target,1,&name);
                glTextureStorage2D(name,levels,format,w,h);
                glTextureParameteri(name,GL_TEXTURE_MIN_FILTER,levels>1?GL_LINEAR_MIPMAP_LINEAR:GL_LINEAR);
                glTextureParameteri(name,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTextureParameteri(name,GL_TEXTURE_WRAP_S,target==GL_TEXTURE_2D?GL_REPEAT:GL_CLAMP_TO_EDGE);
                glTextureParameteri(name,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
                if(target==GL_TEXTURE_CUBE_MAP)glTextureParameteri(name,GL_TEXTURE_WRAP_R,GL_CLAMP_TO_EDGE);
                if(!name || glGetError()!=GL_NO_ERROR)return Failure("The graphics driver could not allocate the environment image.");
                return {};
            }
        };
        // Keep only the authenticated preview slice, never the entire
        // product cache. The cap spans documents and staged generations.
        // On CPU pressure retain the normal directly uploaded product.
        struct PreviewPixels {
            static constexpr size_t Limit=96u<<20; // two 4096 x 2048 RGB16F previews
            static inline std::atomic_size_t held{};
            std::unique_ptr<std::byte[]> data;
            size_t bytes{};
            ~PreviewPixels(){held.fetch_sub(bytes);}
            static std::shared_ptr<const PreviewPixels> Copy(std::span<const std::byte> pixels) try {
                const auto n=pixels.size();
                if(n<(4u<<20) || n>Limit)return {};
                auto result=std::make_shared<PreviewPixels>();
                auto used=held.load();
                do {
                    if(n>Limit-used)return {};
                } while(!held.compare_exchange_weak(used,used+n));
                result->bytes=n;
                result->data=std::make_unique_for_overwrite<std::byte[]>(n);
                std::memcpy(result->data.get(),pixels.data(),n);
                return result;
            } catch(const std::bad_alloc&){return {};}
        };
        struct IntegrationLut {Texture image;unsigned rows{};};
        struct Kernel {
            Asset::Shader shader;
            GLuint borrowed{}; // Private bake only. The generation remains parked.
        };
        struct Kernels {
            SDL_GLContext context=SDL_GL_GetCurrentContext();
            GLint textureUnits{};
            Kernel convert,filter,integrate;
            GLuint vao{},fbo{},readFbo{};
            std::array<std::weak_ptr<IntegrationLut>,3> luts;
            ~Kernels(){
                if(vao)glDeleteVertexArrays(1,&vao);
                if(fbo)glDeleteFramebuffers(1,&fbo);
                if(readFbo)glDeleteFramebuffers(1,&readFbo);
            }
        };
        Project::Result<std::shared_ptr<Kernels>> GetKernels(bool isolated=false){
            static thread_local std::weak_ptr<Kernels> shared;
            if(auto current=shared.lock();!isolated && current && current->context==SDL_GL_GetCurrentContext())return current;
            auto result=std::make_shared<Kernels>();
            glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS,&result->textureUnits);
            glCreateVertexArrays(1,&result->vao);glCreateFramebuffers(1,&result->fbo);glCreateFramebuffers(1,&result->readFbo);
            if(!result->vao || !result->fbo || !result->readFbo)return Failure("Could not create the environment processing target.");
            if(!isolated)shared=result;
            return result;
        }
        SceneShaders::Recipe EnvironmentKernel(const char* name){
            auto recipe=SceneShaders::Files(name,{{Asset::VERTEX,"environment.vert"},{Asset::FRAGMENT,name}});
            recipe.environment=true;
            return recipe;
        }
        Project::Result<bool> AdvanceKernel(const char* name,Kernel& owner){
            if(owner.shader.IsLinked())return true;
            auto program=SceneShaders::Create(EnvironmentKernel(name));
            if(!program)return Failure(std::string(name)+": "+program.error().log);
            owner.shader=std::move(*program);
            return true;
        }
        // Only used by a requested bake slice or a changed inspector image.
        struct PassState {
            GLint draw{},program{},vao{},unit{},viewport[4]{},scissor[4]{},tex[3]{},samplers[3]{},poly[2]{},origin{},depthMode{};
            GLboolean mask[4]{};
            static constexpr std::array<GLenum,10> Features{GL_DEPTH_TEST,GL_BLEND,GL_STENCIL_TEST,GL_CULL_FACE,GL_SCISSOR_TEST,GL_FRAMEBUFFER_SRGB,GL_RASTERIZER_DISCARD,GL_COLOR_LOGIC_OP,GL_DITHER,GL_TEXTURE_CUBE_MAP_SEAMLESS};
            std::array<GLboolean,Features.size()> enabled{};
            static constexpr std::array<GLenum,3> Targets{GL_TEXTURE_2D,GL_TEXTURE_CUBE_MAP,GL_TEXTURE_2D};
            PassState(){
                glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);glGetIntegerv(GL_CURRENT_PROGRAM,&program);
                glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);
                glGetIntegerv(GL_VIEWPORT,viewport);glGetIntegerv(GL_SCISSOR_BOX,scissor);glGetBooleanv(GL_COLOR_WRITEMASK,mask);
                glGetIntegerv(GL_POLYGON_MODE,poly);glGetIntegerv(GL_CLIP_ORIGIN,&origin);glGetIntegerv(GL_CLIP_DEPTH_MODE,&depthMode);
                for(unsigned i=0;i<3;++i){glActiveTexture(GL_TEXTURE0+i);glGetIntegerv(i==1?GL_TEXTURE_BINDING_CUBE_MAP:GL_TEXTURE_BINDING_2D,&tex[i]);glGetIntegeri_v(GL_SAMPLER_BINDING,i,&samplers[i]);glBindSampler(i,0);}
                for(std::size_t i=0;i<Features.size();++i){enabled[i]=glIsEnabled(Features[i]);glDisable(Features[i]);}
                glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);glEnable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);
                glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);glClipControl(GL_LOWER_LEFT,GL_NEGATIVE_ONE_TO_ONE);
            }
            ~PassState(){
                for(unsigned i=0;i<3;++i){glActiveTexture(GL_TEXTURE0+i);glBindTexture(Targets[i],tex[i]);glBindSampler(i,samplers[i]);}
                glActiveTexture(unit);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);glUseProgram(program);glBindVertexArray(vao);
                glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);glScissor(scissor[0],scissor[1],scissor[2],scissor[3]);
                glColorMask(mask[0],mask[1],mask[2],mask[3]);glPolygonMode(GL_FRONT_AND_BACK,poly[0]);glClipControl(origin,depthMode);
                for(std::size_t i=0;i<Features.size();++i)if(enabled[i])glEnable(Features[i]);else glDisable(Features[i]);
            }
        };
        struct TransferState {
            bool pack;
            GLint previous{},saved[7]{};
            std::array<GLenum,7> fields;
            TransferState(bool reading,GLuint buffer):pack(reading),fields(reading?
                std::array<GLenum,7>{GL_PACK_ALIGNMENT,GL_PACK_ROW_LENGTH,GL_PACK_SKIP_PIXELS,GL_PACK_SKIP_ROWS,GL_PACK_SWAP_BYTES,GL_PACK_IMAGE_HEIGHT,GL_PACK_SKIP_IMAGES}:
                std::array<GLenum,7>{GL_UNPACK_ALIGNMENT,GL_UNPACK_ROW_LENGTH,GL_UNPACK_SKIP_PIXELS,GL_UNPACK_SKIP_ROWS,GL_UNPACK_SWAP_BYTES,GL_UNPACK_IMAGE_HEIGHT,GL_UNPACK_SKIP_IMAGES}){
                glGetIntegerv(pack?GL_PIXEL_PACK_BUFFER_BINDING:GL_PIXEL_UNPACK_BUFFER_BINDING,&previous);
                glBindBuffer(pack?GL_PIXEL_PACK_BUFFER:GL_PIXEL_UNPACK_BUFFER,buffer);
                for(std::size_t i=0;i<fields.size();++i){glGetIntegerv(fields[i],saved+i);glPixelStorei(fields[i],i?0:1);}
            }
            ~TransferState(){
                for(std::size_t i=0;i<fields.size();++i)glPixelStorei(fields[i],saved[i]);
                glBindBuffer(pack?GL_PIXEL_PACK_BUFFER:GL_PIXEL_UNPACK_BUFFER,previous);
            }
        };
        GLuint Native(const Kernel& s){return s.borrowed?s.borrowed:Asset::ShaderBackendAccess::Program(s.shader);}
        void Set(GLuint s,const char* key,int value){glProgramUniform1i(s,glGetUniformLocation(s,key),value);}
        void Set(GLuint s,const char* key,float value){glProgramUniform1f(s,glGetUniformLocation(s,key),value);}
        void Rectangle(const Kernels& kernels,GLuint fbo,GLuint shader,unsigned w,unsigned h,unsigned row,unsigned rows){
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);glViewport(0,0,w,h);glScissor(0,row,w,rows);
            glUseProgram(shader);glBindVertexArray(kernels.vao);
            glProgramUniform2f(shader,glGetUniformLocation(shader,"extent"),float(w),float(h));
            glDrawArrays(GL_TRIANGLES,0,3);
        }
        unsigned TransferRows(unsigned width,unsigned pixelBytes,unsigned remaining,std::size_t capacity=TransferSlice){
            return std::min(remaining,std::max(1u,static_cast<unsigned>(capacity)/(width*pixelBytes)));
        }
        struct UploadRing {
            static constexpr unsigned defaultSlots=2, maxSlots=4;
            unsigned slots=defaultSlots;
            std::size_t capacity=TransferSlice;
            GLuint buffer{};std::byte* mapped{};
            std::array<GLsync,maxSlots> fences{};unsigned next{};
            GpuMemoryCharge charge;
            ~UploadRing(){
                for(auto f:fences)if(f)glDeleteSync(f);
                if(buffer)glDeleteBuffers(1,&buffer);
            }
            Project::Result<bool> Available(unsigned slot){
                auto& fence=fences[slot];
                if(!fence)return true;
                const auto state=glClientWaitSync(fence,0,0);
                if(state==GL_TIMEOUT_EXPIRED)return false;
                if(state==GL_WAIT_FAILED)return Failure("The HDR transfer did not complete.");
                glDeleteSync(fence);fence=nullptr;return true;
            }
            Project::Result<bool> Acquire(){
                if(buffer)return Available(next);
                if(!charge.Resize(GpuMemoryKind::Transfer,capacity*slots)){
                    slots=defaultSlots;capacity=TransferSlice;
                }
                const auto bytes=capacity*slots;
                if(!charge.Resize(GpuMemoryKind::Transfer,bytes))return Failure("Insufficient GPU staging memory for an environment upload.");
                constexpr GLbitfield access=GL_MAP_WRITE_BIT|GL_MAP_PERSISTENT_BIT|GL_MAP_COHERENT_BIT;
                glCreateBuffers(1,&buffer);glNamedBufferStorage(buffer,bytes,nullptr,access);
                mapped=static_cast<std::byte*>(glMapNamedBufferRange(buffer,0,bytes,access));
                if(!mapped || glGetError()!=GL_NO_ERROR)return Failure("Could not map HDR staging storage.");
                return false;
            }
            const void* Put(const void* src,std::size_t size,std::size_t withinSlot=0){
                const auto offset=next*capacity+withinSlot;
                std::memcpy(mapped+offset,src,size);
                return reinterpret_cast<void*>(offset);
            }
            Project::Result<void> Submitted(){
                auto& fence=fences[next];fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
                if(!fence || glGetError()!=GL_NO_ERROR)return Failure("Could not transfer the HDR pixels. Close an unused preview and retry.");
                next=(next+1)%slots;return {};
            }
            Project::Result<bool> Drained(){
                for(unsigned i=0;i<slots;++i){auto ready=Available(i);if(!ready || !*ready)return ready;}
                return true;
            }
        };
        Project::Result<bool> UploadSource(Texture& texture,UploadRing& ring,unsigned& row,const Asset::RadiancePanorama& src,GpuMemoryKind kind){
            if(src.rgbe.size()!=std::size_t(src.width)*src.height*4)return Failure("The HDR source pixels are incomplete.");
            if(!texture.name){
                if(auto ok=texture.Allocate(GL_TEXTURE_2D,GL_RGBA8,src.width,src.height,1,kind);!ok)return std::unexpected(ok.error());
                return false;
            }
            if(row==unsigned(src.height))return ring.Drained();
            auto ready=ring.Acquire();if(!ready || !*ready)return ready;
            const auto count=TransferRows(src.width,4,src.height-row,ring.capacity);
            const auto offset=ring.Put(src.rgbe.data()+std::size_t(row)*src.width*4,std::size_t(count)*src.width*4);
            TransferState transfer(false,ring.buffer);
            glTextureSubImage2D(texture.name,0,0,row,src.width,count,GL_RGBA,GL_UNSIGNED_BYTE,offset);
            if(auto ok=ring.Submitted();!ok)return std::unexpected(ok.error());
            row+=count;return false;
        }
        struct Slice {
            unsigned kind{},face{},mip{},edge{};std::size_t offset{},bytes{};
            unsigned height() const{return kind==3?edge/2:edge;}
        };
        auto Slices(const EnvironmentRecord& r){
            std::vector<Slice> result;
            const unsigned preview=PreviewWidth(r);
            std::size_t offset=std::size_t(preview)*preview/2*6;
            result.push_back({3,0,0,preview,0,offset});
            const std::array edges{r.edge,r.irradianceEdge,r.specularEdge};
            for(unsigned kind=0;kind<edges.size();++kind){
                const unsigned mips=kind==1?1:std::bit_width(edges[kind]);
                for(unsigned m=0;m<mips;++m){
                    const unsigned n=std::max(1u,edges[kind]>>m);const auto bytes=std::size_t(n)*n*6;
                    for(unsigned f=0;f<6;++f){result.push_back({kind,f,m,n,offset,bytes});offset+=bytes;}
                }
            }
            return result;
        }
        std::size_t PayloadSize(const std::vector<Slice>& slices){return slices.back().offset+slices.back().bytes;}
    }
    EnvironmentMemoryEstimate EstimateEnvironmentMemory(const EnvironmentRecord& r){
        const auto chain=[](unsigned n){std::size_t bytes{};for(;n;n>>=1)bytes+=std::size_t(n)*n*36;return bytes;};
        const auto preview=PreviewWidth(r);
        const std::size_t diffuse=std::size_t(r.irradianceEdge)*r.irradianceEdge*36;
        const std::size_t auxiliary=diffuse+chain(r.specularEdge)+std::size_t(preview)*preview*3;
        return {chain(r.edge)+auxiliary,std::size_t(r.brdfEdge)*r.brdfEdge*8,std::size_t(r.width)*r.height*4,
                InteractiveSlice*UploadRing::maxSlots,auxiliary+chain(r.edge)};
    }
    struct EnvironmentOriginalPanorama::Storage {std::array<float,3> gain{1.f,1.f,1.f};Texture texture;std::unique_ptr<UploadRing> ring=std::make_unique<UploadRing>();unsigned row{};bool ready{};};
    EnvironmentOriginalPanorama::EnvironmentOriginalPanorama():storage_(std::make_unique<Storage>()){}
    EnvironmentOriginalPanorama::~EnvironmentOriginalPanorama()=default;
    Project::Result<bool> EnvironmentOriginalPanorama::Advance(const Asset::RadiancePanorama& source){
        GLContextThread::RequireCurrent("Original HDR inspection");
        if(storage_->ready)return true;
        storage_->gain=source.linearGain;
        auto result=UploadSource(storage_->texture,*storage_->ring,storage_->row,source,GpuMemoryKind::Environment);
        if(result && *result){storage_->ready=true;storage_->ring.reset();}
        return result;
    }
    namespace {
        // Track leases, never extend a document's lifetime across an update.
        thread_local std::vector<std::weak_ptr<EnvironmentGeneration>> lighting;
        void ObserveLighting(const std::shared_ptr<EnvironmentGeneration>& product) {
            std::erase_if(lighting,[](const auto& weak){return weak.expired();});
            lighting.emplace_back(product);
        }
    }
    struct EnvironmentGeneration::Storage {
        std::shared_ptr<Kernels> kernels;
        std::shared_ptr<IntegrationLut> lut;
        Project::EnvironmentSizes sizes{};
        std::string sourceRevision;
        std::optional<Project::Descriptor> project;
        EnvironmentRecord record;
        std::uint64_t revision{};
        bool restored{},building{};
        Texture diffuse,specular,sourcePreview;
        std::shared_ptr<const PreviewPixels> preview;
        std::vector<std::byte> parked;
        Asset::TextureHandle sky;
        unsigned skyEdge{},mips{};
        float scale=1.f;
    };
    namespace {
        // Same face / level order and transfer representation as the
        // verified product cache. The registered sky has its own ticket.
        // Leave shared BRDF LUTs and CPU-backed previews untouched.
        bool ExchangeFilters(const EnvironmentGeneration::Storage& s,Texture& diffuse,Texture& specular,
                             Texture& preview,std::span<std::byte> payload,bool restore){
            const auto slices=Slices(s.record);
            size_t largest{};
            for(const auto& part:slices)if(part.kind && (part.kind!=3 || !s.preview))
                largest=std::max(largest,part.bytes);
            std::vector<std::byte> check(largest);
            TransferState pack(true,0),unpack(false,0);
            for(const auto& part:slices){
                if(!part.kind || (part.kind==3 && s.preview))continue;
                if(part.bytes>payload.size())return false;
                const auto id=part.kind==1?diffuse.name:part.kind==2?specular.name:preview.name;
                const auto read=[&](void* dst){
                    glGetTextureSubImage(id,part.mip,0,0,part.face,part.edge,part.height(),1,GL_RGB,GL_HALF_FLOAT,
                                         GLsizei(part.bytes),dst);
                };
                if(!restore)read(payload.data());
                else if(part.kind==3)glTextureSubImage2D(id,0,0,0,part.edge,part.height(),GL_RGB,GL_HALF_FLOAT,payload.data());
                else glTextureSubImage3D(id,part.mip,0,0,part.face,part.edge,part.height(),1,GL_RGB,GL_HALF_FLOAT,payload.data());
                read(check.data());
                if(glGetError()!=GL_NO_ERROR || std::memcmp(check.data(),payload.data(),part.bytes))return false;
                payload=payload.subspan(part.bytes);
            }
            return payload.empty();
        }
    }

    std::size_t EnvironmentGeneration::ParkFilters(std::size_t limit) const try {
        auto& s=*storage;
        if(storage.use_count()!=1 || !s.project || s.building || !s.parked.empty())return 0;
        const auto bytes=s.diffuse.charge.Bytes()+s.specular.charge.Bytes()+s.sourcePreview.charge.Bytes();
        if(bytes>limit || bytes<(4u<<20) || bytes>(16u<<20) || !glGetTextureSubImage)return 0;
        std::vector<std::byte> data(bytes);
        if(!ExchangeFilters(s,s.diffuse,s.specular,s.sourcePreview,data,false))return 0;
        s.parked.swap(data);
        s.diffuse.Reset();s.specular.Reset();s.sourcePreview.Reset();
        return bytes;
    }catch(const std::bad_alloc&){return 0;}

    Project::Result<void> EnvironmentGeneration::RestoreFilters() const try {
        auto& s=*storage;
        if(s.parked.empty())return {};
        const auto& r=s.record;
        Texture diffuse,specular,preview;
        const auto cube=[](Texture& texture,unsigned edge,unsigned mips){
            return texture.Allocate(GL_TEXTURE_CUBE_MAP,GL_RGB16F,edge,edge,mips,GpuMemoryKind::Environment);
        };
        if(auto ok=cube(diffuse,r.irradianceEdge,1);!ok)return ok;
        if(auto ok=cube(specular,r.specularEdge,s.mips);!ok)return ok;
        if(!s.preview){
            const auto size=PreviewWidth(r);
            if(auto ok=preview.Allocate(GL_TEXTURE_2D,GL_RGB16F,size,size/2,1,GpuMemoryKind::Environment);!ok)return ok;
        }
        if(!ExchangeFilters(s,diffuse,specular,preview,s.parked,true))
            return Failure("Could not verify the previous scene's environment products.");
        s.diffuse.Swap(diffuse);s.specular.Swap(specular);s.sourcePreview.Swap(preview);
        std::vector<std::byte>().swap(s.parked);
        return {};
    }catch(const std::bad_alloc&){return Failure("Insufficient memory to restore environment products.");}

    struct EnvironmentGeneration::Panorama {
        std::weak_ptr<const PreviewPixels> source;
        Texture image;
        Project::Result<void> Upload(const std::shared_ptr<const PreviewPixels>& pixels,unsigned width) {
            const size_t stride=size_t(width)*6;
            const unsigned height=width/2;
            if(!width || stride*height!=pixels->bytes)return Failure("Invalid panorama preview extent.");
            // Physical RGB16F storage can use four channels. Leave room
            // for the upload slice as well as the normal device reserve.
            if(size_t(width)*height*8+InteractiveSlice>GpuMemoryCharge::Forecast().available)
                return Failure("Not enough GPU space for the full panorama preview. Close an unused view and retry.");
            auto ready=image.Allocate(GL_TEXTURE_2D,GL_RGB16F,width,height,1,GpuMemoryKind::Environment);
            if(!ready)return ready;
            std::vector<std::byte> check(InteractiveSlice);
            TransferState upload(false,0),read(true,0);
            for(unsigned y=0;y<height;){
                const auto rows=TransferRows(width,6,height-y,check.size());
                const auto* data=pixels->data.get()+y*stride;
                glTextureSubImage2D(image.name,0,0,y,width,rows,GL_RGB,GL_HALF_FLOAT,data);
                glGetTextureSubImage(image.name,0,0,y,0,width,rows,1,GL_RGB,GL_HALF_FLOAT,GLsizei(check.size()),check.data());
                if(glGetError()!=GL_NO_ERROR || std::memcmp(data,check.data(),rows*stride)!=0)
                    return Failure("Could not verify the panorama preview upload.");
                y+=rows;
            }
            source=pixels;
            return {};
        }
    };
    EnvironmentGeneration::EnvironmentGeneration():storage(std::make_shared<Storage>()){}
    EnvironmentGeneration::~EnvironmentGeneration(){if(skyOwner_ && storage->sky)(void)skyOwner_->RetireProjectImage(storage->sky);}
    Project::Result<std::shared_ptr<EnvironmentGeneration>> EnvironmentGeneration::RetainFor(SceneRenderResources& destination) const try{
        if(!storage->parked.empty())return Failure("This sky is suspended during scene opening.");
        auto lease=std::make_shared<EnvironmentGeneration>();
        if(auto r=destination.RetainProjectImage(*skyOwner_,storage->sky);!r)return Failure(DescribeSceneResourceError(r.error()));
        lease->storage=storage;
        lease->skyOwner_=&destination;
        if(storage->project)ObserveLighting(lease);
        return lease;
    }catch(const std::bad_alloc&){return Failure("Insufficient memory to retain the environment generation.");}
    Asset::TextureHandle EnvironmentGeneration::Sky() const{return storage->sky;}
    float EnvironmentGeneration::RadianceScale() const{return storage->scale;}
    std::string_view EnvironmentGeneration::SourceRevision() const{return storage->sourceRevision;}
    unsigned EnvironmentGeneration::MipCount() const{return storage->mips;}
    Project::EnvironmentSizes EnvironmentGeneration::Sizes() const{return storage->sizes;}
    bool EnvironmentGeneration::Restored() const{return storage->restored;}
    std::uint64_t EnvironmentGeneration::LightingRevision() const{return storage->revision;}
    Project::Result<void> EnvironmentGeneration::BindLighting(unsigned irradiance,unsigned specular,unsigned brdf) const{
        GLContextThread::RequireCurrent("Bind published environment maps");
        const auto& maps=*storage;
        if(!maps.parked.empty() || !maps.kernels || maps.kernels->context!=SDL_GL_GetCurrentContext() ||
           irradiance==specular || irradiance==brdf || specular==brdf ||
           std::max({irradiance,specular,brdf})>=static_cast<unsigned>(maps.kernels->textureUnits))
            return Failure("Environment maps require three distinct texture units in their owning graphics context.",Project::ErrorCode::InvalidDocument);
        glBindTextureUnit(irradiance,maps.diffuse.name);
        glBindTextureUnit(specular,maps.specular.name);
        glBindTextureUnit(brdf,maps.lut->image.name);
        return {};
    }
    Project::Result<void> EnvironmentGeneration::BindProbe(unsigned irradiance,unsigned specular) const{
        GLContextThread::RequireCurrent("Bind local lighting maps");
        const auto& maps=*storage;
        if(!maps.parked.empty() || !maps.kernels || maps.kernels->context!=SDL_GL_GetCurrentContext() || irradiance==specular ||
           std::max(irradiance,specular)>=static_cast<unsigned>(maps.kernels->textureUnits))
            return Failure("Local lighting requires two distinct texture units in the capture's graphics context.",Project::ErrorCode::InvalidDocument);
        glBindTextureUnit(irradiance,maps.diffuse.name);
        glBindTextureUnit(specular,maps.specular.name);
        return {};
    }
    std::size_t EnvironmentGeneration::Bytes() const{
        // The generation retention limit includes the preview in either
        // location. Only a live GL store pays the GPU charge.
        std::size_t bytes=storage->diffuse.charge.Bytes()+storage->specular.charge.Bytes()+
            (storage->preview?storage->preview->bytes:storage->sourcePreview.charge.Bytes());
        for(unsigned n=storage->skyEdge;n;n>>=1)bytes+=std::size_t(n)*n*36;
        return bytes;
    }
    Project::Result<void> EnvironmentGeneration::Preview(const FrameBuffer& dest,EnvironmentPreview mode,unsigned mip,float ev,
        std::shared_ptr<Panorama>& inspection,EnvironmentFraming framing,const EnvironmentOriginalPanorama* original) const try {
        auto& s=*storage;auto& k=*s.kernels;
        GLContextThread::RequireCurrent("Environment inspection");
        if(!s.parked.empty())return Failure("This sky is suspended during scene opening.");
        PassState state;
        const auto shader=Native(k.convert);
        const bool lut=mode==EnvironmentPreview::Brdf;
        // The handle survives a residency exchange. Native storage does not.
        auto view = skyOwner_->ProjectImageView(s.sky);
        if (!view) return Failure(DescribeSceneResourceError(view.error()));
        auto sky = Asset::AssetDetail::TextureBackend::Name(*view);
        if (!sky) return Failure(sky.error().message);
        const auto image=mode==EnvironmentPreview::Irradiance?s.diffuse.name:mode==EnvironmentPreview::Prefiltered?s.specular.name:*sky;
        const bool raw=mode==EnvironmentPreview::Panorama && original && original->storage_->ready;
        const bool inspect=mode==EnvironmentPreview::Panorama && !raw && s.preview;
        if(inspect && (!inspection || inspection->source.lock()!=s.preview)){
            auto next=std::make_shared<Panorama>();
            if(auto ready=next->Upload(s.preview,s.sizes.panorama);!ready)return ready;
            inspection=std::move(next);
        }
        if(!inspect)inspection.reset();
        const auto panorama=raw?original->storage_->texture.name:inspect?inspection->image.name:s.sourcePreview.name;
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,panorama);
        glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_CUBE_MAP,image);
        glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,s.lut->image.name);
        Set(shader,"mode",lut?4:raw?8:mode==EnvironmentPreview::Cubemap?2:mode==EnvironmentPreview::Panorama?6:mode==EnvironmentPreview::FaceStrip?7:1);
        if(raw)glProgramUniform3fv(shader,glGetUniformLocation(shader,"sourceGain"),1,original->storage_->gain.data());
        Set(shader,"gain",(raw?1.f:s.scale)*std::exp2(std::clamp(ev,-10.f,10.f)));
        Set(shader,"previewZoom",framing.zoom);glProgramUniform2f(shader,glGetUniformLocation(shader,"previewCenter"),framing.x,framing.y);
        Set(shader,"level",mode==EnvironmentPreview::Prefiltered?int(std::min(mip,s.mips-1)):0);
        const auto d=dest.Description();Rectangle(k,FramebufferDetail::Backend::Name(dest),shader,d.Width,d.Height,0,d.Height);
        if(glGetError()!=GL_NO_ERROR)return Failure("The environment inspector could not draw this product.");
        return {};
    }catch(const std::bad_alloc&){return Failure("Insufficient memory to display the panorama preview.");}
    struct EnvironmentProcessing::Work {
        enum class Step { Sky,Targets,Convert,Filter,Integrate,Lut,Diffuse,Specular,Preview,Source,Upload,Brdf,Bake,Restore,Mips,DrainRestore,Readback,Copy,Done } step=Step::Sky;
        GLuint skyName{}; // Private to the in-flight bake or export.
        unsigned mip=1,face{},transferRows{};
        bool batchedTransfers{},interactive{};
        std::size_t restoreSlice=TransferSlice;
        bool cached() const{return bool(source->cachedProducts);}
        Step processing() const{return cached()?Step::Restore:Step::Bake;}
        std::shared_ptr<Project::PreparedEnvironment> source;
        std::shared_ptr<EnvironmentGeneration> product;
        Asset::TextureResource privateSky;
        Texture panorama;
        std::unique_ptr<UploadRing> upload;
        std::vector<Slice> slices;
        std::size_t slice{};
        unsigned row{};
        GLuint pbo{};GLsync fence{},batchFence{};unsigned batchDraws{};
        GpuMemoryCharge staging;
        std::size_t readCapacity=TransferSlice;
        std::shared_ptr<std::vector<std::byte>> bytes;
        ~Work(){
            if(product)product->storage->building=false;
            if(batchFence)glDeleteSync(batchFence);
            if(fence)glDeleteSync(fence);
            if(pbo)glDeleteBuffers(1,&pbo);
        }
        GLuint image(const Slice& s)const{
            const auto& g=*product->storage;
            return s.kind==0?skyName:s.kind==1?g.diffuse.name:s.kind==2?g.specular.name:g.sourcePreview.name;
        }
        void nextSlice(){row=0;++slice;}
    };
    EnvironmentProcessing::EnvironmentProcessing(std::unique_ptr<Work> w):work_(std::move(w)){}
    EnvironmentProcessing::~EnvironmentProcessing()=default;
    Project::Result<std::unique_ptr<EnvironmentProcessing>> EnvironmentProcessing::Begin(SceneRenderResources& resources,
        std::shared_ptr<Project::PreparedEnvironment> source,const Project::Descriptor* project) try {
        GLContextThread::RequireCurrent("Environment processing");
        if(!source || !source->record.IsHdr() || !source->radiance)return Failure("A verified linear HDR source is required.");
        auto work=std::make_unique<Work>();work->source=std::move(source);work->product=std::make_shared<EnvironmentGeneration>();
        auto& g=*work->product->storage;work->product->skyOwner_=&resources;g.skyEdge=work->source->record.edge;
        const auto& r=work->source->record;
        if(!std::has_single_bit(r.edge) || r.edge<128 || r.edge>2048 || !std::has_single_bit(r.specularEdge) || r.specularEdge<64 || r.specularEdge>512 ||
           !std::has_single_bit(r.irradianceEdge) || r.irradianceEdge<16 || r.irradianceEdge>64 || !std::has_single_bit(r.brdfEdge) || r.brdfEdge<128 || r.brdfEdge>512 ||
           !std::has_single_bit(r.panoramaWidth) || r.panoramaWidth<512 || r.panoramaWidth>4096 || !r.height || r.height>2048 || r.width!=2*r.height)
            return Failure("Unsupported environment product or source size.",Project::ErrorCode::InvalidDocument);
        g.sizes=r.Sizes();g.sizes.panorama=PreviewWidth(r);g.restored=work->cached();
        g.sourceRevision=r.panorama.revision;
        g.mips=std::bit_width(r.specularEdge);
        // A power-of-two scale preserves the half-float mantissa, including suns above 65504.
        const auto high=work->source->radiance->maximum;
        g.scale=high>64000.f?std::exp2(std::ceil(std::log2(high/64000.f))):1.f;
        work->slices=Slices(work->source->record);
        if(project){
            g.project=*project;g.record=r;g.building=true;
            ObserveLighting(work->product);
        }
        return std::unique_ptr<EnvironmentProcessing>(new EnvironmentProcessing(std::move(work)));
    }catch(const std::bad_alloc&){return Failure("Insufficient memory to start the environment bake.");}
    Project::Result<bool> EnvironmentProcessing::Advance() try {
        using Step=Work::Step;
        auto& w=*work_;auto& g=*w.product->storage;const auto& r=w.source->record;
        GLContextThread::RequireCurrent("Environment bake slice");
        if(w.step==Step::Done)return true;
        if(w.batchFence){
            const auto status=glClientWaitSync(w.batchFence,0,0);
            if(status==GL_TIMEOUT_EXPIRED)return false;
            if(status==GL_WAIT_FAILED)return Failure("An environment processing batch did not complete.");
            glDeleteSync(w.batchFence);w.batchFence=nullptr;return false;
        }
        auto finishBatch=[&](bool boundary){
            if(++w.batchDraws>=8 || boundary){w.batchDraws=0;w.batchFence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);}
        };
        if(w.step==Step::Sky){
            Asset::TextureDesc d;d.width=d.height=r.edge;d.kind=Asset::TextureKind::Cube;d.format=Asset::TextureFormat::RGB16Float;d.colorSpace=Asset::TextureColorSpace::Linear;
            if(g.kernels){
                auto sky=Asset::TextureResource::Create(d,{});
                if(!sky)return Failure(sky.error().message);
                w.privateSky=std::move(*sky);
                w.skyName=Asset::AssetDetail::TextureBackend::Name(w.privateSky);
                w.step=Step::Lut;
                return false;
            }
            auto& resources=*w.product->skyOwner_;
            auto sky=resources.PublishProjectImage(d,{});if(!sky)return Failure(DescribeSceneResourceError(sky.error())+". Close an unused view or choose a smaller environment preset.");
            g.sky=*sky;
            auto view=resources.ProjectImageView(g.sky);if(!view)return Failure(DescribeSceneResourceError(view.error()));
            auto name=Asset::AssetDetail::TextureBackend::Name(*view);if(!name)return Failure(name.error().message);
            w.skyName=*name;w.step=Step::Targets;return false;
        }
        if(w.step==Step::Targets){
            auto shared=GetKernels();if(!shared)return std::unexpected(shared.error());
            if(!(*shared)->integrate.shader.IsLinked()){
                const std::array recipes{EnvironmentKernel("environment_cube.frag"),
                    EnvironmentKernel("environment_prefilter.frag"),EnvironmentKernel("environment_brdf.frag")};
                auto ready=SceneShaders::Prepare(recipes);
                if(!ready)return Failure(ready.error().log);
                if(!*ready)return false;
            }
            g.kernels=*shared;w.step=Step::Convert;return false;
        }
        auto& k=*g.kernels;
        if(w.step==Step::Convert || w.step==Step::Filter || w.step==Step::Integrate){
            const bool convert=w.step==Step::Convert, filter=w.step==Step::Filter;
            auto ok=AdvanceKernel(convert?"environment_cube.frag":filter?"environment_prefilter.frag":"environment_brdf.frag",
                                  convert?k.convert:filter?k.filter:k.integrate);
            if(!ok)return std::unexpected(ok.error());
            if(!*ok)return false;
            w.step=convert?Step::Filter:w.step==Step::Integrate?Step::Lut:Step::Integrate;
            return false;
        }
        // A visible selection submits larger contiguous regions to the same shaders. Keep
        // the cooperative CPU budget and at most one bounded GPU batch outstanding.
        const unsigned regionScale=w.interactive?4u:1u;
        if(w.step==Step::Lut){
            auto& slot=k.luts[std::bit_width(r.brdfEdge)-8];
            g.lut=slot.lock();
            if(!g.lut){
                g.lut=std::make_shared<IntegrationLut>();
                if(auto ok=g.lut->image.Allocate(GL_TEXTURE_2D,GL_RGBA16F,r.brdfEdge,r.brdfEdge,1,GpuMemoryKind::Environment);!ok)return std::unexpected(ok.error());
                glTextureParameteri(g.lut->image.name,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
                slot=g.lut;
            }
            w.step=Step::Diffuse;return false;
        }
        if(w.step==Step::Diffuse || w.step==Step::Specular || w.step==Step::Preview){
            const bool diffuse=w.step==Step::Diffuse, preview=w.step==Step::Preview;
            // The verified cache starts with the exact half-float inspector
            // image. No rendering pass samples it. Advance past just this
            // slice and upload every cubemap face and mip as before.
            if(preview && w.cached()){
                const auto& first=w.slices.front();
                if(first.kind!=3 || first.offset || first.bytes>w.source->cachedProducts->size())
                    return Failure("Invalid environment preview cache range.");
                g.preview=PreviewPixels::Copy(std::span(*w.source->cachedProducts).first(first.bytes));
                if(g.preview){w.nextSlice();w.step=Step::Brdf;return false;}
            }
            auto& target=diffuse?g.diffuse:preview?g.sourcePreview:g.specular;
            const auto width=diffuse?r.irradianceEdge:preview?PreviewWidth(r):r.specularEdge;
            if(auto ok=target.Allocate(preview?GL_TEXTURE_2D:GL_TEXTURE_CUBE_MAP,GL_RGB16F,width,preview?width/2:width,
                                       !diffuse && !preview?g.mips:1,GpuMemoryKind::Environment);!ok)return std::unexpected(ok.error());
            w.step=diffuse?Step::Specular:preview?(w.cached()?Step::Brdf:Step::Source):Step::Preview;
            return false;
        }
        if(w.step==Step::Source || w.step==Step::Upload){
            if(!w.upload){
                w.upload=std::make_unique<UploadRing>();
                if(w.interactive){w.upload->capacity=InteractiveSlice;w.upload->slots=UploadRing::maxSlots;}
            }
            auto uploaded=UploadSource(w.panorama,*w.upload,w.row,*w.source->radiance,GpuMemoryKind::Transfer);
            if(!uploaded)return std::unexpected(uploaded.error());
            w.step=Step::Upload;
            if(*uploaded){w.upload.reset();w.row=0;w.step=Step::Brdf;}
            return false;
        }
        if(w.step==Step::Brdf){
            auto& lut=*g.lut;
            if(lut.rows<r.brdfEdge){
                PassState state;const auto rows=std::min(r.brdfEdge-lut.rows,std::max(1u,regionScale*1024u/r.brdfEdge));
                glNamedFramebufferTexture(k.fbo,GL_COLOR_ATTACHMENT0,lut.image.name,0);
                if(glCheckNamedFramebufferStatus(k.fbo,GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return Failure("BRDF integration target is incomplete.");
                Rectangle(k,k.fbo,Native(k.integrate),r.brdfEdge,r.brdfEdge,lut.rows,rows);
                glNamedFramebufferTexture(k.fbo,GL_COLOR_ATTACHMENT0,0,0);
                if(glGetError()!=GL_NO_ERROR)return Failure("BRDF integration failed.");
                lut.rows+=rows;finishBatch(lut.rows==r.brdfEdge);return false;
            }
            w.step=w.processing();return false;
        }
        if(w.step==Step::Mips){
            const auto side=r.edge>>w.mip;
            const auto rows=std::min(side-w.row,std::max(1u,regionScale*32768u/side));
            // Read and draw attachments address disjoint levels of immutable storage.
            const bool scissor=glIsEnabled(GL_SCISSOR_TEST);glDisable(GL_SCISSOR_TEST);
            glNamedFramebufferTextureLayer(k.readFbo,GL_COLOR_ATTACHMENT0,w.skyName,w.mip-1,w.face);
            glNamedFramebufferTextureLayer(k.fbo,GL_COLOR_ATTACHMENT0,w.skyName,w.mip,w.face);
            glBlitNamedFramebuffer(k.readFbo,k.fbo,0,2*w.row,2*side,2*(w.row+rows),0,w.row,side,w.row+rows,GL_COLOR_BUFFER_BIT,GL_LINEAR);
            glNamedFramebufferTexture(k.readFbo,GL_COLOR_ATTACHMENT0,0,0);glNamedFramebufferTexture(k.fbo,GL_COLOR_ATTACHMENT0,0,0);
            if(scissor)glEnable(GL_SCISSOR_TEST);
            if(glGetError()!=GL_NO_ERROR)return Failure("Could not build the HDR sky mip chain.");
            w.row+=rows;
            if(w.row==side){w.row=0;if(++w.face==6){w.face=0;if(++w.mip==std::bit_width(r.edge)){w.slice+=6*(w.mip-1);w.step=Step::Bake;}}}
            finishBatch(w.step!=Step::Mips);return false;
        }
        if(w.step==Step::DrainRestore){
            auto ready=w.upload->Drained();if(!ready || !*ready)return ready;
            w.upload.reset();w.step=Step::Done;return true;
        }
        if(w.step==Step::Bake || w.step==Step::Restore){
            const auto& s=w.slices[w.slice];
            if(w.step==Step::Restore){
                if(!w.upload){
                    w.upload=std::make_unique<UploadRing>();
                    w.upload->capacity=w.restoreSlice;
                    if(w.interactive)w.upload->slots=UploadRing::maxSlots;
                }
                auto available=w.upload->Acquire();if(!available || !*available)return available;
                TransferState transfer(false,w.upload->buffer);
                std::size_t used{};
                const unsigned maxRegions=w.batchedTransfers?12u:1u;
                for(unsigned region=0;region<maxRegions && w.slice<w.slices.size();++region){
                    const auto& part=w.slices[w.slice];
                    const std::size_t stride=part.edge*6;
                    if(w.upload->capacity-used<stride)break;
                    const auto rows=TransferRows(part.edge,6,part.height()-w.row,w.upload->capacity-used);
                    const auto bytes=rows*stride;
                    const auto* data=w.upload->Put(w.source->cachedProducts->data()+part.offset+w.row*stride,bytes,used);
                    if(part.kind==3)glTextureSubImage2D(w.image(part),0,0,w.row,part.edge,rows,GL_RGB,GL_HALF_FLOAT,data);
                    else glTextureSubImage3D(w.image(part),part.mip,0,w.row,part.face,part.edge,rows,1,GL_RGB,GL_HALF_FLOAT,data);
                    used+=bytes;w.row+=rows;
                    if(w.row==part.height())w.nextSlice();
                }
                if(auto ok=w.upload->Submitted();!ok)return std::unexpected(ok.error());
            }else{
                PassState state;
                if(s.kind==3)glNamedFramebufferTexture(k.fbo,GL_COLOR_ATTACHMENT0,w.image(s),0);
                else glNamedFramebufferTextureLayer(k.fbo,GL_COLOR_ATTACHMENT0,w.image(s),s.mip,s.face);
                if(glCheckNamedFramebufferStatus(k.fbo,GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return Failure("Environment cube face is not renderable.");
                const bool convolution=s.kind==1 || s.kind==2;
                const auto shader=Native(convolution?k.filter:k.convert);
                glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,w.panorama.name);
                glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_CUBE_MAP,convolution?w.skyName:0);
                Set(shader,"face",int(s.face));Set(shader,"mode",s.kind==3?5:s.kind==2?1:0);
                if(!convolution)glProgramUniform3fv(shader,glGetUniformLocation(shader,"sourceGain"),1,w.source->radiance->linearGain.data());
                if(convolution)Set(shader,"roughness",float(s.mip)/float(g.mips-1));else Set(shader,"gain",1.f/g.scale);
                const auto rows=std::min(s.height()-w.row,std::max(1u,regionScale*(convolution?2048u:32768u)/s.edge));
                Rectangle(k,k.fbo,shader,s.edge,s.height(),w.row,rows);w.row+=rows;
                glNamedFramebufferTexture(k.fbo,GL_COLOR_ATTACHMENT0,0,0);
                if(w.row==s.height())w.nextSlice();
                finishBatch(w.slice==w.slices.size() || (!w.interactive && w.row==0 && s.face==5));
            }
            if(!w.cached() && s.kind==0 && s.face==5 && w.row==0){w.panorama.Reset();w.step=Step::Mips;}
            if(glGetError()!=GL_NO_ERROR)return Failure("Could not complete the environment product slice.");
            if(w.slice==w.slices.size()){
                if(w.step==Step::Restore){w.step=Step::DrainRestore;return false;}
                w.step=Step::Readback;w.slice=0;
            }
            return false;
        }
        const auto& s=w.slices[w.slice];
        if(w.step==Step::Readback){
            if(!w.pbo){
                if(w.batchedTransfers && w.staging.Resize(GpuMemoryKind::Transfer,2*1024*1024))w.readCapacity=2*1024*1024;
                if(!w.staging.Resize(GpuMemoryKind::Transfer,w.readCapacity)){w.step=Step::Done;return true;}
                glCreateBuffers(1,&w.pbo);glNamedBufferData(w.pbo,w.readCapacity,nullptr,GL_STREAM_READ);
                if(!w.pbo || glGetError()!=GL_NO_ERROR){w.step=Step::Done;return true;}
                w.bytes=std::make_shared<std::vector<std::byte>>();
                w.bytes->reserve(PayloadSize(w.slices));
                return false;
            }
            w.transferRows=TransferRows(s.edge,6,s.height()-w.row,w.readCapacity);
            {TransferState transfer(true,w.pbo);
             glGetTextureSubImage(w.image(s),s.mip,0,w.row,s.face,s.edge,w.transferRows,1,GL_RGB,GL_HALF_FLOAT,static_cast<GLsizei>(w.readCapacity),nullptr);}
            w.fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
            if(!w.fence || glGetError()!=GL_NO_ERROR){w.bytes.reset();w.step=Step::Done;return true;}
            w.step=Step::Copy;return false;
        }
        const auto status=glClientWaitSync(w.fence,0,0);
        if(status==GL_TIMEOUT_EXPIRED)return false;
        if(status==GL_WAIT_FAILED){w.bytes.reset();w.step=Step::Done;return true;}
        glDeleteSync(w.fence);w.fence=nullptr;
        const auto offset=w.bytes->size(),chunk=std::size_t(s.edge)*w.transferRows*6;
        w.bytes->resize(offset+chunk);glGetNamedBufferSubData(w.pbo,0,chunk,w.bytes->data()+offset);
        if(glGetError()!=GL_NO_ERROR){w.bytes.reset();w.step=Step::Done;return true;}
        w.row+=w.transferRows;
        if(w.row==s.height())w.nextSlice();
        w.step=w.slice==w.slices.size()?Step::Done:Step::Readback;return w.step==Step::Done;
    }catch(const std::bad_alloc&){return Failure("Insufficient memory to finish environment preparation.");}
    Project::Result<bool> EnvironmentProcessing::AdvanceBudgeted(bool stopAtRenderable,const std::function<void(const char*)>& observe){
        auto& w=*work_;
        w.batchedTransfers=true;w.interactive=stopAtRenderable;
        // First mapping a large coherent transfer buffer can stall the interactive graphics context.
        // Keep cache restoration batched while bounding the individual live transfer allocation.
        w.restoreSlice=stopAtRenderable?InteractiveSlice:4*1024*1024;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(2);
        const auto cursor=[&]{return std::tuple{w.step,w.slice,w.row,w.face,w.mip,w.batchFence,
            w.product->storage->lut?w.product->storage->lut->rows:0u,w.pbo,w.upload?w.upload->buffer:0u};};
        for(unsigned count=0;count<32;++count){
            if(stopAtRenderable && Renderable())return true;
            if(observe)observe(Stage());
            const auto previous=cursor();
            auto result=Advance();
            if(!result || *result)return result;
            // A pending fence/program yields to input and presentation immediately.
            if(cursor()==previous || std::chrono::steady_clock::now()>=deadline)break;
        }
        return false;
    }
    float EnvironmentProcessing::Progress() const{
        const auto& w=*work_;using Step=Work::Step;
        if(w.step<Step::Upload)return 0;
        if(w.step==Step::Upload)return .15f*w.row/w.source->record.height;
        if(w.step==Step::Brdf)return .15f;
        if(w.step==Step::Bake || w.step==Step::Restore || w.step==Step::Mips){
            const auto partial=w.step==Step::Mips?0.f:float(w.row)/w.slices[w.slice].height();
            return .16f+.64f*(float(w.slice)+partial)/float(w.slices.size());
        }
        return w.step==Step::Done?1.f:.8f+.19f*float(w.slice)/float(w.slices.size());
    }
    const char* EnvironmentProcessing::Stage() const{
        if(work_->batchFence)return "Finishing GPU batch";
        if(work_->step==Work::Step::Restore && (!work_->upload || !work_->upload->buffer))return "Allocating restore ring";
        if(work_->step==Work::Step::Bake){
            constexpr std::array products{"Converting sky","Convolving irradiance","Prefiltering GGX","Rendering panorama preview"};
            return products[work_->slices[work_->slice].kind];
        }
        constexpr std::array names{"Allocating sky","Preparing targets","Preparing conversion program","Preparing filter program","Preparing BRDF program",
            "Allocating BRDF LUT","Allocating irradiance","Allocating GGX","Allocating preview","Allocating source","Uploading panorama",
            "Integrating BRDF","Baking","Restoring cache","Building sky mips","Finishing cache upload","Caching","Caching","Ready"};
        return names[static_cast<unsigned>(work_->step)];
    }
    bool EnvironmentProcessing::Renderable() const{
        const auto& w=*work_;using Step=Work::Step;
        return !w.batchFence && (w.step==Step::Readback || w.step==Step::Copy || w.step==Step::Done);
    }
    std::shared_ptr<EnvironmentGeneration> EnvironmentProcessing::Completed() const{
        return Renderable()?work_->product:nullptr;
    }
    std::shared_ptr<std::vector<std::byte>> EnvironmentProcessing::CachePayload() const{return work_->bytes;}
    #include "EnvironmentShaderRefresh.inl"
    namespace {
        using Hash=std::array<unsigned char,32>;
        bool Checksum(std::span<const std::byte> bytes,Hash& result){
            return bytes.size()<=ULONG_MAX && BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
                reinterpret_cast<PUCHAR>(const_cast<std::byte*>(bytes.data())),static_cast<ULONG>(bytes.size()),result.data(),static_cast<ULONG>(result.size()))>=0;
        }
        bool CacheSignature(const std::filesystem::path& file,const EnvironmentRecord& r,float peak,std::span<const std::byte> payload,Hash& signature){
            Hash digest{};if(!std::isfinite(peak) || peak<0 || !Checksum(payload,digest))return false;
            auto key=std::format("GEIBL5:{}:{}:{}:{}:{}:{}:{}:{}:{}:{}:",file.filename().string(),r.panorama.revision,r.width,r.height,r.edge,r.irradianceEdge,r.specularEdge,r.brdfEdge,PreviewWidth(r),std::bit_cast<unsigned>(peak));
            key.append(reinterpret_cast<const char*>(digest.data()),digest.size());
            return Checksum(std::as_bytes(std::span(key)),signature);
        }
    }
    std::filesystem::path EnvironmentCachePath(const std::filesystem::path& dir,const EnvironmentRecord& r,
        std::string_view kernelRecipe){
        auto key=std::format("v5-rgbe-yup-64-128-{}-{}-{}-{}-{}-{}-{}",kernelRecipe,r.panorama.revision,
            r.edge,r.irradianceEdge,r.specularEdge,r.brdfEdge,PreviewWidth(r));
        Hash digest{};
        if(!Checksum(std::as_bytes(std::span(key)),digest))throw std::runtime_error("IBL cache identity unavailable");
        std::string id="v5-";
        for(auto byte:digest)id+=std::format("{:02x}",byte);
        return dir/"IBL"/(id+".geibl");
    }
    std::shared_ptr<std::vector<std::byte>> ReadEnvironmentCache(const std::filesystem::path& file,const EnvironmentRecord& r,float& peak,const std::atomic_bool* cancel){
        const auto length=PayloadSize(Slices(r));
        std::ifstream in(file,std::ios::binary|std::ios::ate);
        if(!in || in.tellg()!=static_cast<std::streamoff>(length+sizeof(Hash)+sizeof(float)))return {};
        in.seekg(0);Hash expected{},actual{};auto data=std::make_shared<std::vector<std::byte>>(length);
        float storedPeak{};
        if(!in.read(reinterpret_cast<char*>(&storedPeak),sizeof(storedPeak)) || !in.read(reinterpret_cast<char*>(expected.data()),expected.size()))return {};
        for(std::size_t offset=0;offset<length;){
            const auto count=std::min(length-offset,std::size_t(1024*1024));
            if((cancel && cancel->load()) || !in.read(reinterpret_cast<char*>(data->data()+offset),count))return {};
            offset+=count;
        }
        if(!CacheSignature(file,r,storedPeak,*data,actual) || actual!=expected || (cancel && cancel->load()))return {};
        peak=storedPeak;in.close();
        std::error_code ec;std::filesystem::last_write_time(file,std::filesystem::file_time_type::clock::now(),ec);
        return data;
    }
    bool WriteEnvironmentCache(const std::filesystem::path& file,const EnvironmentRecord& r,float peak,std::span<const std::byte> bytes,const Asset::UploadCancellation* cancel){
        constexpr std::uintmax_t cap=512ull*1024*1024;
        if(bytes.size()!=PayloadSize(Slices(r)) || bytes.size()+sizeof(Hash)+sizeof(peak)>cap || (cancel && cancel->StopRequested()))return false;
        Hash digest{};if(!CacheSignature(file,r,peak,bytes,digest))return false;
        static std::mutex writers;const std::lock_guard lock(writers);
        std::error_code ec;std::filesystem::create_directories(file.parent_path(),ec);if(ec)return false;
        struct WriterLock {HANDLE h;~WriterLock(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}};
        WriterLock writer{CreateFileW((file.parent_path()/"geibl-writer.lock").c_str(),GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr)};
        if(writer.h==INVALID_HANDLE_VALUE)return false;
        std::vector<std::filesystem::directory_entry> existing;
        std::uintmax_t total=sizeof(Hash)+sizeof(peak)+bytes.size();
        for(const auto& entry:std::filesystem::directory_iterator(file.parent_path(),ec)){
            const auto name=entry.path().filename().string();
            if((!name.starts_with("v2-rgbe-yup-64-128-") && !name.starts_with("v3-rgbe-yup-64-128-") && !name.starts_with("v4-rgbe-yup-64-128-") &&
                !(name.size()==73 && name.starts_with("v5-") && name.find_first_not_of("0123456789abcdef",3)==67)) ||
               entry.path().extension()!=".geibl" || entry.path()==file || entry.is_symlink(ec) || !entry.is_regular_file(ec))continue;
            total+=entry.file_size(ec);if(ec)return false;existing.push_back(entry);
        }
        std::ranges::sort(existing,{},[&](const auto& e){return e.last_write_time(ec);});if(ec)return false;
        const auto temporary=file.parent_path()/"geibl-writer.pending";
        std::ofstream out(temporary,std::ios::binary|std::ios::trunc);
        out.write(reinterpret_cast<const char*>(&peak),sizeof(peak));out.write(reinterpret_cast<const char*>(digest.data()),digest.size());
        while(out && !bytes.empty() && !(cancel && cancel->StopRequested())){
            const auto chunk=bytes.first(std::min(bytes.size(),std::size_t(1024*1024)));
            out.write(reinterpret_cast<const char*>(chunk.data()),chunk.size());bytes=bytes.subspan(chunk.size());
        }
        out.close();
        if(out && bytes.empty() && !(cancel && cancel->StopRequested())){
            for(const auto& entry:existing){
                if(total<=cap)break;
                const auto n=entry.file_size(ec);if(ec || !std::filesystem::remove(entry.path(),ec))break;
                total-=n;
            }
            if(total<=cap && MoveFileExW(temporary.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
        }
        std::filesystem::remove(temporary,ec);return false;
    }
}
