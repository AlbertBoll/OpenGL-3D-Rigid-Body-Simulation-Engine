// A filterable current-frame resolve for glossy surfaces or a plane
// shared across draw calls. No texture layer is valid across submissions.
struct ProjectedLayers {
    GpuMemoryCharge memory;
    GLuint target{},color{},depth{};
    std::array<GLuint,4> chain{},moments{};
    Shader footprint;
    unsigned width{},height{},capacity{},ceiling=4;
    ~ProjectedLayers(){Clear();}
    void Clear(){
        if(target)glDeleteFramebuffers(1,&target);
        if(chain[0])glDeleteTextures(GLsizei(chain.size()),chain.data());
        if(moments[0])glDeleteTextures(GLsizei(moments.size()),moments.data());
        if(depth)glDeleteTextures(1,&depth);
        if(color)glDeleteTextures(1,&color);
        chain={};moments={};
        target=color=depth=width=height=capacity=0;ceiling=4;
        memory={};
    }
    static constexpr GLuint lightUnit=28,depthUnit=29;
    static unsigned Levels(unsigned w,unsigned h){
        return std::min(10u,unsigned(std::bit_width(std::max(w,h))));
    }
    void Attach(unsigned layer){
        glNamedFramebufferTextureLayer(target,GL_COLOR_ATTACHMENT0,color,0,layer);
    }
    // Keep admitted storage while the scene is live. On an unsuccessful
    // growth request, pin the achievable count for this generation rather
    // than asking the driver again on every change of camera direction.
    std::expected<unsigned,SubmissionError> Prepare(unsigned w,unsigned h,unsigned count){
        if(target && (width!=w || height!=h))Clear();
        count=std::min(count,ceiling);
        if(count<=capacity)return capacity;
        GLint units{};
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&units);
        if(units<=int(depthUnit))return ceiling=0;
        ProjectedLayers next;
        for(;count>capacity;--count){
            auto ready=next.Allocate(w,h,count);
            if(!ready)return std::unexpected(ready.error());
            if(!*ready){ceiling=count-1;continue;}
            // The ledger charged both generations until this point.
            std::swap(memory,next.memory);
            std::swap(target,next.target);
            std::swap(depth,next.depth);
            std::swap(color,next.color);
            std::swap(chain,next.chain);
            std::swap(moments,next.moments);
            width=w;height=h;capacity=count;
            break;
        }
        return capacity;
    }
    std::expected<bool,SubmissionError> Allocate(unsigned w,unsigned h,unsigned count){
        const auto levels=Levels(w,h);
        std::uint64_t bytes=0;
        for(unsigned i=0;i<levels;++i)bytes+=10ull*std::max(1u,w>>i)*std::max(1u,h>>i);
        bytes*=count;
        if(!bytes || bytes>(144ull<<20) || !EmissiveReplay::Fits(bytes+(64ull<<20)) ||
           GpuMemoryCharge::AvailableForNewStore()<bytes+(64ull<<20) ||
           !memory.Resize(GpuMemoryKind::Submission,bytes))return false;
        glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&color);
        glTextureStorage3D(color,levels,GL_RGBA16F,w,h,GLsizei(count));
        glTextureParameteri(color,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(color,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTextureParameteri(color,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTextureParameteri(color,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&depth);
        glTextureStorage3D(depth,levels,GL_R16F,w,h,GLsizei(count));
        glTextureParameteri(depth,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(depth,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTextureParameteri(depth,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTextureParameteri(depth,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glGenTextures(GLsizei(count),chain.data());
        glGenTextures(GLsizei(count),moments.data());
        for(unsigned i=0;i<count;++i){
            glTextureView(chain[i],GL_TEXTURE_2D,color,GL_RGBA16F,0,levels,i,1);
            glTextureView(moments[i],GL_TEXTURE_2D,depth,GL_R16F,0,levels,i,1);
            // Read only the preceding level during construction. Views
            // have their own sampler parameters, independent of the array.
            for(auto view:{chain[i],moments[i]}){
                glTextureParameteri(view,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_NEAREST);
                glTextureParameteri(view,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTextureParameteri(view,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
                glTextureParameteri(view,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            }
        }
        glCreateFramebuffers(1,&target);
        Attach(0);
        const auto complete=glCheckNamedFramebufferStatus(target,GL_DRAW_FRAMEBUFFER);
        if(glGetError()!=GL_NO_ERROR || complete!=GL_FRAMEBUFFER_COMPLETE){
            Clear();return Error("projected layer storage",Code::Driver);
        }
        width=w;height=h;
        return true;
    }
    std::expected<void,SubmissionError> Resolve(GLuint source,GLuint hdr,GLuint z,unsigned layer,bool filtered,
        PassViewport aperture,PassViewport destination){
        if(layer>=capacity)return Error("unavailable projected layer",Code::Context);
        Attach(layer);
        if(filtered){
            if(!footprint.IsLinked()){
                auto built=SceneShaders::Create(ProjectedFootprint());
                if(!built)return std::unexpected(SubmissionError{"projected footprint",built.error()});
                footprint=std::move(*built);
            }
            glBlitNamedFramebuffer(source,target,0,0,width,height,0,0,width,height,GL_COLOR_BUFFER_BIT,GL_NEAREST);
            EmissiveReplay::Pass reset(target);
            GLint active{},previous[4]{},samplers[4]{};
            glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
            const GLuint inputs[]={z,hdr,chain[layer],moments[layer]};
            for(unsigned i=0;i<4;++i){
                glActiveTexture(GL_TEXTURE0+i);
                glGetIntegerv(i<2?GL_TEXTURE_BINDING_2D_MULTISAMPLE:GL_TEXTURE_BINDING_2D,&previous[i]);
                glGetIntegeri_v(GL_SAMPLER_BINDING,i,&samplers[i]);
                glBindTexture(i<2?GL_TEXTURE_2D_MULTISAMPLE:GL_TEXTURE_2D,inputs[i]);
                glBindSampler(i,0);
            }
            BindProgram(footprint);
            const auto chainLength=Levels(width,height);
            for(unsigned i=0;i<chainLength;++i){
                glUniform1i(0,i);
                glBindImageTexture(0,depth,i,GL_FALSE,layer,GL_WRITE_ONLY,GL_R16F);
                glBindImageTexture(1,color,i,GL_FALSE,layer,GL_WRITE_ONLY,GL_RGBA16F);
                const auto w=std::max(width>>i,1u),h=std::max(height>>i,1u);
                glDispatchCompute((w+7)/8,(h+7)/8,1);
                glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            }
            glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT|GL_TEXTURE_UPDATE_BARRIER_BIT);
            for(unsigned i=0;i<4;++i){
                glActiveTexture(GL_TEXTURE0+i);
                glBindTexture(i<2?GL_TEXTURE_2D_MULTISAMPLE:GL_TEXTURE_2D,GLuint(previous[i]));
                glBindSampler(i,samplers[i]);
            }
            glActiveTexture(active);
        }else{
            const auto& a=aperture;
            const auto& b=destination;
            glBlitNamedFramebuffer(source,target,a.x,a.y,a.x+a.width,a.y+a.height,
                b.x,b.y,b.x+b.width,b.y+b.height,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        }
        if(glGetError()!=GL_NO_ERROR)return Error("projected layer resolve",Code::Driver);
        return {};
    }
};
