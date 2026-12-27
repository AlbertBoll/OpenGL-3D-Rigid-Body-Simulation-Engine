// Private implementation included by Texture.cpp inside GEngine::Asset.
// RGB remains in its original format. Otherwise unused linear alpha holds
// the exact B and G planes, including the driver's filtered tail.
namespace AssetDetail
{
    bool TextureBackend::Split(const TextureResource& t)
    {
        return t.m_Storage && t.m_Storage->sources[0];
    }
    bool TextureBackend::HoldsPlane(const TextureView& t)
    {
        return t.m_Image && t.m_Image->m_Storage && t.m_Image->m_Storage->shared.use_count()>1;
    }
    bool TextureBackend::MatchesPlanes(const TextureView& t,const TextureView& b,const TextureView& g)
    {
        if(!t.m_Image || !Split(*t.m_Image) || !b.m_Image || !g.m_Image || !*b.m_Image || !*g.m_Image)return false;
        const auto& sources=t.m_Image->m_Storage->sources;
        return sources[0]==b.m_Image->m_Storage->shared && sources[1]==g.m_Image->m_Storage->shared;
    }
    GLuint TextureBackend::PlaneName(const TextureResource& t,unsigned lane)
    {
        RequireInvariant(t.m_Storage && t.m_Storage->context==SDL_GL_GetCurrentContext());
        return lane==1?t.m_Storage->sources[1]->name:t.m_Storage->name;
    }

    // Join only private images. A split image owns the stores independently
    // of the two handles, so an edit or reload can replace any one of them.
    std::expected<TextureResource,TextureError> TextureBackend::JoinPlanes(
        const StoredImage& layout,const TextureView& blue,const TextureView& green)
    {
        GLContextThread::RequireCurrent("Material plane ownership");
        const auto& d=layout.desc;
        if(layout.blocks || d.format!=TextureFormat::PackedMaterialBG8 ||
           d.mips!=TextureMipIntent::Generate || blue.Identity()==green.Identity() ||
           layout.planes[0]!=blue.Identity() || layout.planes[1]!=green.Identity())
            return std::unexpected(TextureError{TextureErrorCode::InvalidView,{},"Material plane identity changed."});
        const TextureView* views[]{&blue,&green};
        for(auto* v:views){
            const auto l=DescribeStoredImage(*v);
            if(!l || l->blocks || l->desc.format!=TextureFormat::RGBA8 || l->desc.width!=d.width ||
               l->desc.height!=d.height || l->desc.mips!=d.mips || HoldsPlane(*v))
                return std::unexpected(TextureError{TextureErrorCode::InvalidView,{},"Material plane storage changed."});
            RequireInvariant(v->m_Image->m_Storage->context==SDL_GL_GetCurrentContext());
        }
        TextureResource result;
        result.m_Desc=d;
        try {
            result.m_Storage=std::make_unique<TextureResource::Storage>();
            for(int i=0;i<2;++i){
                const auto& s=*views[i]->m_Image->m_Storage;
                result.m_Storage->sources[i]=s.shared?s.shared:std::make_shared<TextureResource::Storage::Store>();
            }
        } catch(const std::bad_alloc&) {
            return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Material plane ownership allocation failed."});
        }
        auto& out=*result.m_Storage;
        out.planes=layout.planes;
        for(int i=0;i<2;++i){
            auto& s=*views[i]->m_Image->m_Storage;
            if(!s.shared){
                out.sources[i]->charge=std::move(s.charge);
                out.sources[i]->name=s.name;
                s.shared=out.sources[i];
            }
        }
        out.name=out.sources[0]->name;
        return result;
    }

    // Pixel pack/unpack state is guarded by ReadStoredRows / AppendStoredRows.
    // A rollback can finish with no space for even one more GL allocation.
    // Overlay the saved logical planes in bounded stripes on the private pair.
    std::expected<void,TextureError> TextureBackend::TransferPlanes(const TextureResource& image,
        int level,int row,int width,int count,std::span<std::byte> destination,std::span<const std::byte> source)
    {
        constexpr int limit=2<<20;
        const int stride=4*width,rows=std::min(count,limit/stride);
        if(!rows)return std::unexpected(TextureError{TextureErrorCode::InvalidPixels,{},"Material row too wide."});
        std::unique_ptr<std::byte[]> rgba(new(std::nothrow) std::byte[rows*stride]);
        if(!rgba)return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Material plane scratch unavailable."});
        for(int lane=0;lane<2;++lane){
            const auto name=PlaneName(image,lane);
            for(int first=0;first<count;first+=rows){
                const int n=std::min(rows,count-first);
                const size_t offset=size_t(first)*width*2+lane;
                glGetTextureSubImage(name,level,0,row+first,0,width,n,1,GL_RGBA,GL_UNSIGNED_BYTE,n*stride,rgba.get());
                if(glGetError()!=GL_NO_ERROR)
                    return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Material plane readback failed."});
                if(source.empty()){
                    for(int i=0;i<n*width;++i)destination[offset+2*i]=rgba[4*i+3];
                } else {
                    for(int i=0;i<n*width;++i)rgba[4*i+3]=source[offset+2*i];
                    glTextureSubImage2D(name,level,0,row+first,width,n,GL_RGBA,GL_UNSIGNED_BYTE,rgba.get());
                    if(glGetError()!=GL_NO_ERROR)
                        return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Material plane restore failed."});
                }
            }
        }
        return {};
    }
    bool TextureBackend::BlitSharedPreview(const TextureView& src,int width,int height)
    {
        GLContextThread::RequireCurrent("Shared material preview");
        if(!src.m_Image || width<=0 || height<=0 || width>512 || height>512)return false;
        const auto& d=src.m_Image->Description();
        const auto blit=[&](unsigned lane){
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,PlaneName(*src.m_Image,lane),0);
            if(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return false;
            glReadBuffer(GL_COLOR_ATTACHMENT0);
            glBlitFramebuffer(0,0,d.width,d.height,0,0,width,height,GL_COLOR_BUFFER_BIT,GL_LINEAR);
            return glGetError()==GL_NO_ERROR;
        };
        if(!Split(*src.m_Image)){
            // An FBO blit ignores the sampling swizzle.
            if(!blit(0))return false;
            GLboolean mask[4]{};
            glGetBooleani_v(GL_COLOR_WRITEMASK,0,mask);
            glColorMaski(0,GL_FALSE,GL_FALSE,GL_FALSE,GL_TRUE);
            const GLfloat white[]{1,1,1,1};
            glClearBufferfv(GL_COLOR,0,white);
            glColorMaski(0,mask[0],mask[1],mask[2],mask[3]);
            return glGetError()==GL_NO_ERROR;
        }
        // Reduce before combining. Never materialize or retain a second
        // full-size image just to display a small card.
        GLint dst{};
        glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,
            GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&dst);
        const int bytes=width*height*4;
        std::unique_ptr<GLubyte[]> pixels(new(std::nothrow) GLubyte[2*bytes]);
        if(!pixels || !dst)return false;
        ReadbackState pack;
        UploadState unpack(GL_TEXTURE_2D);
        for(int i=0;i<2;++i){
            if(!blit(i))return false;
            glGetTextureImage(dst,0,GL_RGBA,GL_UNSIGNED_BYTE,bytes,pixels.get()+i*bytes);
            if(glGetError()!=GL_NO_ERROR)return false;
        }
        for(int i=0;i<bytes;i+=4){
            pixels[i]=0;
            pixels[i+1]=pixels[bytes+i+3];
            pixels[i+2]=pixels[i+3];
            pixels[i+3]=255;
        }
        glTextureSubImage2D(dst,0,0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels.get());
        return glGetError()==GL_NO_ERROR;
    }

    std::expected<GLuint,TextureError> TextureBackend::ScalarName(const TextureView& t,unsigned channel)
    {
        if(!t.m_Image || !Split(*t.m_Image))return Name(t);
        auto& s=*t.m_Image->m_Storage;
        GLContextThread::RequireCurrent("Material plane sampling");
        RequireInvariant(s.context==SDL_GL_GetCurrentContext());
        const unsigned i=channel==2?0:1;
        if(!s.sampled[i]){
            GLuint sample{};
            glGenTextures(1,&sample);
            glTextureView(sample,GL_TEXTURE_2D,s.sources[i]->name,GL_RGBA8,0,StoredImage{t.m_Image->Description()}.Levels(),0,1);
            const GLint map[]{GL_ZERO,i?GL_ALPHA:GL_ZERO,i?GL_ZERO:GL_ALPHA,GL_ONE};
            glTextureParameteriv(sample,GL_TEXTURE_SWIZZLE_RGBA,map);
            if(glGetError()!=GL_NO_ERROR){
                glDeleteTextures(1,&sample);
                return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Material channel view failed."});
            }
            s.sampled[i]=sample;
        }
        return s.sampled[i];
    }

    std::expected<TextureResource,TextureError> TextureBackend::LogicalCopy(const TextureResource& src)
    {
        const auto layout=DescribeStoredImage(src);
        if(!layout || (!layout->opaque && !layout->planes[0]))
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription,{},"Expected shared material storage."});
        auto desc=layout->desc;
        desc.format=TextureFormat::RGBA8;
        auto copy=BeginStoredLevels(desc);
        if(!copy)return copy;
        constexpr size_t limit=2u<<20;
        std::unique_ptr<std::byte[]> scratch(new(std::nothrow) std::byte[limit]);
        if(!scratch)return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Material scratch unavailable."});
        for(int level=0;level<layout->Levels();++level){
            const auto w=std::max(1,desc.width>>level),h=std::max(1,desc.height>>level);
            for(int y=0;y<h;){
                const int rows=std::min(h-y,int(limit/(4*w)));
                if(!rows)return std::unexpected(TextureError{TextureErrorCode::InvalidDescription,{},"Material row too wide."});
                auto bytes=std::span(scratch.get(),size_t(w)*rows*4);
                auto read=ReadStoredRows(src,*layout,level,y,rows,bytes.first(layout->RowBytes(level)*rows));
                if(!read)return std::unexpected(read.error());
                if(layout->planes[0])for(size_t i=bytes.size()/4;i--;){
                    const auto b=bytes[2*i],g=bytes[2*i+1];
                    bytes[4*i]=std::byte{};bytes[4*i+1]=g;bytes[4*i+2]=b;bytes[4*i+3]=std::byte{255};
                }
                auto sent=AppendStoredRows(*copy,level,y,rows,bytes);
                if(!sent)return std::unexpected(sent.error());
                y+=rows;
            }
        }
        return copy;
    }

    namespace
    {
        // Check each original alpha before touching either allocation. All
        // reads/writes are integer. No transfer curve, filtering or rounding.
        constexpr const char* PackSource=R"glsl(#version 450 core
layout(local_size_x=16,local_size_y=16) in;
layout(binding=0,rgba8ui) uniform uimage2D blue;
layout(binding=1,rgba8ui) uniform uimage2D green;
layout(binding=2,rg8ui) readonly uniform uimage2D sourceBG;
layout(binding=3,r8ui) readonly uniform uimage2D sourceG;
layout(binding=4,r32ui) uniform uimage2D status;
layout(location=0) uniform int mode;
void main(){
    ivec2 p=ivec2(gl_GlobalInvocationID.xy);
    if(any(greaterThanEqual(p,imageSize(blue))))return;
    uvec4 a=imageLoad(blue,p), b=imageLoad(green,p);
    if(mode==0){
        if(a.a!=255u || b.a!=255u)imageAtomicOr(status,ivec2(0),1u);
        return;
    }
    uvec2 bg=mode==1?imageLoad(sourceBG,p).rg:uvec2(0u,imageLoad(sourceG,p).r);
    imageStore(blue,p,uvec4(a.rgb,bg.x));
    imageStore(green,p,uvec4(b.rgb,bg.y));
}
)glsl";
        struct PlaneState {
            GLint prior{};
            static constexpr GLenum fields[]{GL_IMAGE_BINDING_NAME,GL_IMAGE_BINDING_LEVEL,GL_IMAGE_BINDING_LAYERED,
                GL_IMAGE_BINDING_LAYER,GL_IMAGE_BINDING_ACCESS,GL_IMAGE_BINDING_FORMAT};
            GLint units[5][6]{};
            GLuint aliases[2]{},check{};
            GpuMemoryCharge scratch;
            PlaneState(){
                glGetIntegerv(GL_CURRENT_PROGRAM,&prior);
                for(unsigned i=0;i<5;++i)for(unsigned j=0;j<6;++j)glGetIntegeri_v(fields[j],i,&units[i][j]);
            }
            ~PlaneState(){
                glUseProgram(prior);
                for(unsigned i=0;i<5;++i){
                    const auto& u=units[i];
                    glBindImageTexture(i,u[0],u[1],GLboolean(u[2]),u[3],u[4],u[5]);
                }
                glDeleteTextures(2,aliases);
                if(check)glDeleteTextures(1,&check);
            }
        };
    }
    TextureBackend::PlanePacker::~PlanePacker(){if(program)glDeleteProgram(program);}
    std::expected<bool,TextureError> TextureBackend::PlanePacker::Share(TextureResource& packed,const TextureView& blue,
                                                                     const TextureView& green,bool restoring)
    {
        GLContextThread::RequireCurrent("Material plane packing");
        const auto layout=DescribeStoredImage(packed);
        if(!layout || layout->blocks || layout->planes[0] || layout->desc.format!=TextureFormat::PackedMaterialBG8 ||
           layout->desc.mips!=TextureMipIntent::Generate || !glTextureView || !glDispatchCompute ||
           !glGetTextureSubImage || !glClearTexImage || !blue.m_Image || !green.m_Image ||
           blue.Identity()==green.Identity())return false;
        const auto& d=layout->desc;
        const TextureView* views[]{&blue,&green};
        for(auto* v:views){
            const auto l=DescribeStoredImage(*v);
            if(!l || l->blocks || l->desc.format!=TextureFormat::RGBA8 || l->desc.width!=d.width ||
               l->desc.height!=d.height || l->desc.mips!=d.mips || (l->opaque && !restoring) || HoldsPlane(*v))return false;
            const auto& s=*v->m_Image->m_Storage;
            RequireInvariant(s.context==SDL_GL_GetCurrentContext());
            GLint immutable{};
            glGetTextureParameteriv(s.name,GL_TEXTURE_IMMUTABLE_FORMAT,&immutable);
            if(!immutable)return false;
        }
        if(!program){
            program=glCreateShaderProgramv(GL_COMPUTE_SHADER,1,&PackSource);
            GLint linked{};
            if(program)glGetProgramiv(program,GL_LINK_STATUS,&linked);
            if(!linked){
                if(program)glDeleteProgram(std::exchange(program,0));
                return false;
            }
        }
        PlaneState state;
        const int levels=layout->Levels();
        glGenTextures(2,state.aliases);
        for(int i=0;i<2;++i){
            const auto src=views[i]->m_Image->m_Storage->name;
            glTextureView(state.aliases[i],GL_TEXTURE_2D,src,GL_RGBA8UI,0,levels,0,1);
        }
        glUseProgram(program);
        const auto run=[&](int mode){
            glUniform1i(0,mode);
            for(int l=0;l<levels;++l){
                for(int i=0;i<2;++i)glBindImageTexture(i,state.aliases[i],l,GL_FALSE,0,GL_READ_WRITE,GL_RGBA8UI);
                if(mode)glBindImageTexture(mode+1,packed.m_Storage->name,l,GL_FALSE,0,GL_READ_ONLY,mode==1?GL_RG8UI:GL_R8UI);
                glDispatchCompute((std::max(1,d.width>>l)+15)/16,(std::max(1,d.height>>l)+15)/16,1);
            }
            glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT|GL_TEXTURE_FETCH_BARRIER_BIT|
                            GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT);
        };
        // Rollback reinstates the same verified image identities. A surviving
        // store can still contain the old plane in place of its logical one.
        if(!restoring){
            if(GpuMemoryCharge::AvailableForNewStore()<65536 || !state.scratch.Resize(GpuMemoryKind::Transfer,65536))return false;
            glCreateTextures(GL_TEXTURE_2D,1,&state.check);
            glTextureStorage2D(state.check,1,GL_R32UI,1,1);
            glClearTexImage(state.check,0,GL_RED_INTEGER,GL_UNSIGNED_INT,nullptr);
            glBindImageTexture(4,state.check,0,GL_FALSE,0,GL_READ_WRITE,GL_R32UI);
            if(glGetError()!=GL_NO_ERROR)return false;
            run(0);
            GLuint flags=~0u;
            ReadbackState pack;
            glGetTextureImage(state.check,0,GL_RED_INTEGER,GL_UNSIGNED_INT,sizeof(flags),&flags);
            if(glGetError()!=GL_NO_ERROR || flags)return false;
        }
        if(glGetError()!=GL_NO_ERROR)return false;
        auto target=*layout;
        target.planes={blue.Identity(),green.Identity()};
        auto result=JoinPlanes(target,blue,green);
        if(!result)return false;
        run(layout->greenOnly?2:1);
        if(glGetError()!=GL_NO_ERROR)
            return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Material plane copy failed."});
        result->m_Storage->hints=packed.m_Storage->hints;
        packed=std::move(*result);
        return true;
    }
}
