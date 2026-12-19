// Independent local trial. A multiple of the workgroup span keeps the
// original pixel grid and derivative quad alignment. Copy the exact depth
// and stencil samples in both directions. The full color target is never
// rescaled. Overlay, subsequent passes and resolve still see its contents.
struct MaterialReplay {
    static constexpr int width=$WIDTH;
    GLuint images[7]{},programs[2]{},surface{},depth{};
    GpuMemoryCharge memory;
    bool ready{};
    ~MaterialReplay(){
        if(surface)glDeleteFramebuffers(1,&surface);
        if(depth)glDeleteTextures(1,&depth);
        for(auto p:programs)if(p)glDeleteProgram(p);
        if(images[0])glDeleteTextures(7,images);
    }
$PROGRAM
    bool initialize(){
        if(images[0])return ready;
        const std::uint64_t full=std::uint64_t(width)*1080*4*(16*7+4);
        GLint available{};
        glGetIntegerv(GL_MAX_DRAW_BUFFERS,&available);if(available<7)return false;
        glGetIntegerv(GL_MAX_COMPUTE_IMAGE_UNIFORMS,&available);if(available<8)return false;
        const auto headroom=GpuMemoryCharge::Forecast();
        if(!headroom.sampled || headroom.reserve<(1ull<<30) ||
           headroom.available<full+(128ull<<20) || !memory.Resize(GpuMemoryKind::Submission,full))return false;
        std::ofstream("replay.txt")<<full<<' '<<headroom.available<<' '<<headroom.reserve<<' '<<width<<'\n';
        glCreateFramebuffers(1,&surface);
        glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE,7,images);
        glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE,1,&depth);
        glTextureStorage2DMultisample(depth,4,GL_DEPTH24_STENCIL8,width,1080,GL_TRUE);
        if(!depth || !surface || glGetError()!=GL_NO_ERROR)return false;
        glNamedFramebufferTexture(surface,GL_DEPTH_STENCIL_ATTACHMENT,depth,0);
        GLenum dst[7]{GL_NONE};
        for(unsigned i=0;i<7;++i){
            glTextureStorage2DMultisample(images[i],4,GL_RGBA32F,width,1080,GL_TRUE);
            if(!images[i] || glGetError()!=GL_NO_ERROR)return false;
            if(i<6){
                dst[i+1]=GL_COLOR_ATTACHMENT0+i;
                glNamedFramebufferTexture(surface,dst[i+1],images[i],0);
            }
        }
        glNamedFramebufferDrawBuffers(surface,7,dst);
        if(glCheckNamedFramebufferStatus(surface,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE ||
           glGetError()!=GL_NO_ERROR)return false;
        ready=makeProgram(0,R"PATH($DIR/reflections.comp)PATH") &&
               makeProgram(1,R"PATH($DIR/emitters.comp)PATH");
        return ready;
    }
    bool begin(GLuint fbo,int x){
        if(!initialize())return false;
        glBlitNamedFramebuffer(fbo,surface,x,0,x+width,1080,0,0,width,1080,
                               GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT,GL_NEAREST);
        const GLfloat zero[4]{};
        glClearNamedFramebufferfv(surface,GL_COLOR,1,zero);
        return glGetError()==GL_NO_ERROR;
    }
    bool end(GLuint fbo,GLuint color,int x){
        glBlitNamedFramebuffer(surface,fbo,0,0,width,1080,x,0,x+width,1080,
                               GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT,GL_NEAREST);
$BIND
        glUseProgram(programs[0]);
        glDispatchCompute(width/8,135,4);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        glUseProgram(programs[1]);
        glUniform1i(0,x);
        glDispatchCompute(width/8,135,4);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT);
$RESTORE
        return glGetError()==GL_NO_ERROR;
    }
} replay;
