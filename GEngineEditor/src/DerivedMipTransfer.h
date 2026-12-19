#pragma once
#include "../../GEngine/src/Project/DerivedTextureCache.h"
#include <bit>
#include "Managers/AssetsManager.h"
#include "Core/GpuMemoryBudget.h"
#include "../../GEngine/src/Assets/TextureBackend.h"
#include <future>

namespace GEngine::Editor
{
    // One optional lower-level capture per opening. The GL owner queues transfers;
    // the worker reads coherent mapped memory only after a nonblocking fence poll.
    struct DerivedMipTransfer
    {
        using Request=Project::DerivedTexture::Request;
        GpuMemoryCharge staging;
        GLuint buffer{};
        GLsync fence{};
        std::byte* mapped{};
        size_t capacity{},length{};
        Request request;
        std::future<void> writing;
        bool verify{}, pending{}, incomplete{}, greenOnly{};
        void ReleaseBuffer()
        {
            if (buffer) glDeleteBuffers(1, &buffer);
            buffer = 0;
            capacity = 0;
            mapped = nullptr;
            staging = {};
        }
        ~DerivedMipTransfer()
        {
            if (fence) glDeleteSync(fence);
            ReleaseBuffer();
        }
        static std::string Driver()
        {
            if(!glGetTextureSubImage || !glNamedBufferStorage)return {};
            std::string key;
            for(const auto name:{GL_VENDOR,GL_RENDERER,GL_VERSION}){
                auto* s=glGetString(name);if(!s)return {};
                key+=reinterpret_cast<const char*>(s);key+='\n';
            }
            return key;
        }
        bool Start(Request& r,Asset::TextureHandle handle,bool check)
        {
            const auto bytes=Project::DerivedTexture::MipBytes(r.width,r.height,r.channels);
            if(incomplete || pending || writing.valid() || !bytes || bytes>(32u<<20) || r.Stopped() || r.driver.empty())return false;
            auto view=Manager::AssetsManager::ResolveTexture(handle);
            if(!view)return false;
            const auto layout=Asset::AssetDetail::TextureBackend::DescribeStoredImage(*view);
            greenOnly=layout && layout->greenOnly;
            if(greenOnly && r.channels!=2)return false;
            auto name=Asset::AssetDetail::TextureBackend::Name(*view);
            if(!name)return false;
            if(capacity<bytes){
                ReleaseBuffer();
                if (bytes > GpuMemoryCharge::AvailableForNewStore() ||
                    !staging.Resize(GpuMemoryKind::Transfer, bytes)) return false;
                glCreateBuffers(1, &buffer);
                if (!buffer)
                {
                    staging = {};
                    return false;
                }
                constexpr GLbitfield flags=GL_MAP_READ_BIT|GL_MAP_PERSISTENT_BIT|GL_MAP_COHERENT_BIT;
                glNamedBufferStorage(buffer,bytes,nullptr,flags|GL_CLIENT_STORAGE_BIT);
                mapped=static_cast<std::byte*>(glMapNamedBufferRange(buffer,0,bytes,flags));
                if (!mapped)
                {
                    ReleaseBuffer();
                    glGetError();
                    return false;
                }
                capacity=bytes;
            }
            struct PackState {
                std::array<GLenum,8> names{GL_PACK_ALIGNMENT,GL_PACK_ROW_LENGTH,GL_PACK_IMAGE_HEIGHT,GL_PACK_SKIP_PIXELS,
                    GL_PACK_SKIP_ROWS,GL_PACK_SKIP_IMAGES,GL_PACK_SWAP_BYTES,GL_PACK_LSB_FIRST};
                std::array<GLint,8> values{};GLint previous{};
                explicit PackState(GLuint target){
                    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&previous);
                    for(size_t i=0;i<names.size();++i){glGetIntegerv(names[i],&values[i]);glPixelStorei(names[i],i?0:1);}
                    glBindBuffer(GL_PIXEL_PACK_BUFFER,target);
                }
                ~PackState(){glBindBuffer(GL_PIXEL_PACK_BUFFER,previous);for(size_t i=0;i<names.size();++i)glPixelStorei(names[i],values[i]);}
            } pack(buffer);
            int w=r.width,h=r.height;
            size_t offset{};
            for(int level=1;w>1 || h>1;++level){
                w=std::max(1,w/2);h=std::max(1,h/2);
                const size_t size=size_t(w)*h*r.channels;
                glGetTextureSubImage(*name,level,0,0,0,w,h,1,r.channels==2?GL_RG:GL_RGBA,GL_UNSIGNED_BYTE,
                    static_cast<GLsizei>(size),reinterpret_cast<void*>(offset));
                offset+=size;
            }
            fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
            if (glGetError() != GL_NO_ERROR || !fence) {
                // A failed optional capture can still have queued commands. Hold
                // the charge until the transaction's completion boundary.
                incomplete = true;
                return false;
            }
            std::vector<std::byte>().swap(r.mips);
            request=std::move(r);length=bytes;verify=check;pending=true;
            return true;
        }
        template<class Worker> void Pump(Worker& worker)
        {
            if(writing.valid()){
                if(writing.wait_for(std::chrono::seconds(0))==std::future_status::ready)writing={};
                return;
            }
            if(!pending)return;
            if(fence){
                const auto state=glClientWaitSync(fence,0,0);
                if(state==GL_TIMEOUT_EXPIRED)return;
                glDeleteSync(fence);fence=nullptr;
                if (state == GL_WAIT_FAILED) { pending = false; incomplete = true; return; }
            }
            if(!worker.OpeningPrefetchAvailable())return;
            auto job=std::make_shared<std::packaged_task<void()>>([this]{
                auto bytes=std::span<const std::byte>(mapped,length);
                // The original two-channel digest covers (0,G) at every mip.
                // Restore that byte order within the existing worker allowance.
                std::vector<std::byte> logical;
                if(greenOnly){
                    logical.resize(length);
                    for(size_t i=0;i<length;i+=2){
                        logical[i]=mapped[i+1];logical[i+1]=mapped[i];
                    }
                    bytes=logical;
                }
                const bool ok=verify?Project::DerivedTexture::MatchesStoredMips(request,bytes):Project::DerivedTexture::StoreMips(request,bytes);
                Project::DerivedTexture::Trace(verify?(ok?"gpu-verified":"gpu-mismatch"):(ok?"mip-stored":"mip-skipped"),request,length);
            });
            if(worker.ScheduleOpeningPrefetch([job]{(*job)();},length+(4u<<20))){writing=job->get_future();pending=false;}
        }
    };
}
