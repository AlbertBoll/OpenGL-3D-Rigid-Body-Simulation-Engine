// Preserve the original viewport, sample positions, depth ties, cutouts
// and stencil writes. The first draw writes only the winning primitive.
// Later draws at equal depth have neither depth nor color side effects.
struct MaterialReplay {
    static constexpr int width=$WIDTH;
    GLuint images[7]{},programs[2]{},clearFbo{},owners{};
    GpuMemoryCharge memory;
    bool ready{};
    ~MaterialReplay(){
        if(clearFbo)glDeleteFramebuffers(1,&clearFbo);
        if(owners)glDeleteTextures(1,&owners);
        for(auto p:programs)if(p)glDeleteProgram(p);
        if(images[0])glDeleteTextures(7,images);
    }
$PROGRAM
    bool initialize(){
        if(images[0])return ready;
        const std::uint64_t full=(std::uint64_t(width)*16*7+1920*4)*1080*4;
        GLint limit{};
        glGetIntegerv(GL_MAX_FRAGMENT_IMAGE_UNIFORMS,&limit);if(limit<7)return false;
        glGetIntegerv(GL_MAX_COMPUTE_IMAGE_UNIFORMS,&limit);if(limit<8)return false;
        const auto headroom=GpuMemoryCharge::Forecast();
        if(!headroom.sampled || headroom.reserve<(1ull<<30) ||
           headroom.available<full+(128ull<<20) || !memory.Resize(GpuMemoryKind::Submission,full))return false;
        std::ofstream("replay.txt")<<full<<' '<<headroom.available<<' '<<headroom.reserve<<' '<<width<<'\n';
        glCreateFramebuffers(1,&clearFbo);
        glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE,7,images);
        glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE,1,&owners);
        glTextureStorage2DMultisample(owners,4,GL_R32UI,1920,1080,GL_TRUE);
        if(!owners || !clearFbo || glGetError()!=GL_NO_ERROR)return false;
        for(unsigned i=0;i<7;++i){
            glTextureStorage2DMultisample(images[i],4,GL_RGBA32F,width,1080,GL_TRUE);
            if(!images[i] || glGetError()!=GL_NO_ERROR)return false;
        }
        glNamedFramebufferTexture(clearFbo,GL_COLOR_ATTACHMENT0,images[0],0);
        if(glCheckNamedFramebufferStatus(clearFbo,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE ||
           glGetError()!=GL_NO_ERROR)return false;
        ready=makeProgram(0,R"PATH($DIR/reflections.comp)PATH") &&
               makeProgram(1,R"PATH($DIR/emitters.comp)PATH");
        return ready;
    }
    bool begin(GLuint fbo){
        if(!initialize())return false;
        glNamedFramebufferTexture(fbo,GL_COLOR_ATTACHMENT1,owners,0);
        const GLenum dst[]{GL_NONE,GL_COLOR_ATTACHMENT1};
        glNamedFramebufferDrawBuffers(fbo,2,dst);
        const GLuint zero[4]{};
        glClearNamedFramebufferuiv(fbo,GL_COLOR,1,zero);
        return glCheckNamedFramebufferStatus(fbo,GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE &&
               glGetError()==GL_NO_ERROR;
    }
    void startTile(){
        glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        const GLfloat zero[4]{};
        glClearNamedFramebufferfv(clearFbo,GL_COLOR,0,zero);
        glBindImageTexture(0,owners,0,GL_FALSE,0,GL_READ_ONLY,GL_R32UI);
        for(unsigned i=0;i<6;++i)
            glBindImageTexture(i+1,images[i],0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA32F);
    }
    bool shade(GLuint color,int x){
        GLint previous{};
        glGetIntegerv(GL_CURRENT_PROGRAM,&previous);
        for(unsigned i=0;i<8;++i)
            glBindImageTexture(i,i?images[i-1]:color,0,GL_FALSE,0,
                i==0?GL_WRITE_ONLY:i==7?GL_READ_WRITE:GL_READ_ONLY,i?GL_RGBA32F:GL_RGBA16F);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT);
        glUseProgram(programs[0]);
        glDispatchCompute(width/8,135,4);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        glUseProgram(programs[1]);
        glUniform1i(0,x);
        glDispatchCompute(width/8,135,4);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT);
        glUseProgram(previous);
        for(unsigned i=0;i<8;++i)glBindImageTexture(i,0,0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA32F);
        return glGetError()==GL_NO_ERROR;
    }
} replay;
