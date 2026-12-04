#pragma once
#include "ThumbnailDiskCache.h"
#include "Core/FrameBuffer.h"
#include "Assets/Textures/Texture.h"
#include <glad/glad.h>

namespace GEngine::Editor
{
    // Context-owner transfer. Both the resolved card and the PBO are fenced;
    // a zero-time poll never waits for the scene or reads an unfinished buffer.
    struct ThumbnailTransfer
    {
        GLuint buffer{};
        GpuMemoryCharge charge;
        GLsync fence{};
        bool reading{};
        ThumbnailDisk::Entry entry;
        std::string uri;
        uint64_t revision{};
        ~ThumbnailTransfer(){if(fence)glDeleteSync(fence);if(buffer)glDeleteBuffers(1,&buffer);}
        GLenum PollFence() const {return fence?glClientWaitSync(fence,0,0):GL_ALREADY_SIGNALED;}
        void Clear(){if(fence)glDeleteSync(fence);fence=nullptr;reading=false;uri.clear();entry={};}
        void Arm(ThumbnailDisk::Entry&& stamp,const std::string& key,uint64_t generation)
        {
            entry=std::move(stamp);uri=key;revision=generation;fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
        }
        void Read(const FrameBuffer& framebuffer,bool packedPreview)
        {
            if (!buffer && !charge.Resize(GpuMemoryKind::Thumbnail, ThumbnailDisk::MaxBytes)) { Clear(); return; }
            GLint old{},binding{},alignment{},length{},rows{},pixels{};
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&old);glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&binding);
            glGetIntegerv(GL_PACK_ALIGNMENT,&alignment);glGetIntegerv(GL_PACK_ROW_LENGTH,&length);
            glGetIntegerv(GL_PACK_SKIP_ROWS,&rows);glGetIntegerv(GL_PACK_SKIP_PIXELS,&pixels);
            framebuffer.Bind(FramebufferBinding::Read);
            if(!buffer){glGenBuffers(1,&buffer);glBindBuffer(GL_PIXEL_PACK_BUFFER,buffer);
                if(buffer)glBufferData(GL_PIXEL_PACK_BUFFER,ThumbnailDisk::MaxBytes,nullptr,GL_STREAM_READ);
                GLint64 allocated{};if(buffer)glGetBufferParameteri64v(GL_PIXEL_PACK_BUFFER,GL_BUFFER_SIZE,&allocated);
                if(allocated!=ThumbnailDisk::MaxBytes){
                    if(buffer)glDeleteBuffers(1,&buffer);
                    buffer=0;charge={};Clear();
                    glBindBuffer(GL_PIXEL_PACK_BUFFER,binding);glBindFramebuffer(GL_READ_FRAMEBUFFER,old);return;
                }}
            else glBindBuffer(GL_PIXEL_PACK_BUFFER,buffer);
            glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ROW_LENGTH,0);
            glPixelStorei(GL_PACK_SKIP_ROWS,0);glPixelStorei(GL_PACK_SKIP_PIXELS,0);
            glReadPixels(0,0,entry.w,entry.h,packedPreview?GL_BGRA:GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
            glDeleteSync(fence);fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);reading=true;
            glPixelStorei(GL_PACK_ALIGNMENT,alignment);glPixelStorei(GL_PACK_ROW_LENGTH,length);
            glPixelStorei(GL_PACK_SKIP_ROWS,rows);glPixelStorei(GL_PACK_SKIP_PIXELS,pixels);
            glBindBuffer(GL_PIXEL_PACK_BUFFER,binding);glBindFramebuffer(GL_READ_FRAMEBUFFER,old);
        }
        bool Copy()
        {
            GLint previous{};glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&previous);glBindBuffer(GL_PIXEL_PACK_BUFFER,buffer);
            const size_t bytes=size_t(entry.w)*entry.h*4;auto* data=glMapBufferRange(GL_PIXEL_PACK_BUFFER,0,bytes,GL_MAP_READ_BIT);
            bool ok=false;
            if(data){const auto* first=static_cast<const std::byte*>(data);entry.pixels.assign(first,first+bytes);ok=glUnmapBuffer(GL_PIXEL_PACK_BUFFER)==GL_TRUE;}
            glBindBuffer(GL_PIXEL_PACK_BUFFER,previous);return ok;
        }
    };
    inline bool RestoreThumbnail(const FrameBuffer& framebuffer,const ThumbnailDisk::Entry& entry)
    {
        auto lease=framebuffer.ColorView();if(!lease)return false;
        GLint active{},texture{},pbo{},stride{},rows{},pixels{},alignment{};
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&stride);
        glGetIntegerv(GL_UNPACK_SKIP_ROWS,&rows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&pixels);glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
        Asset::TextureView view(std::move(*lease));bool ok=bool(view.Bind(0));
        if(ok){
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
            glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
            glTexSubImage2D(GL_TEXTURE_2D,0,0,0,entry.w,entry.h,GL_RGBA,GL_UNSIGNED_BYTE,entry.pixels.data());
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER,pbo);glPixelStorei(GL_UNPACK_ROW_LENGTH,stride);
            glPixelStorei(GL_UNPACK_SKIP_ROWS,rows);glPixelStorei(GL_UNPACK_SKIP_PIXELS,pixels);glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
        }
        glBindTexture(GL_TEXTURE_2D,texture);glActiveTexture(active);return ok;
    }
}
