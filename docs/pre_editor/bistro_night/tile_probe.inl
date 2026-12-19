// Local experiment only. Same 1920x1080 MSAA target, seven fully charged
// RGBA32F sample stores, and the same immutable scene/visibility buffers.
// The validation version times isolation controls and always overwrites
// their results before normal resolve. The rate version submits none.
struct MaterialReplay {
    GLuint images[7]{},programs[2]{};
    GpuMemoryCharge memory;
    bool diagnostics{},ready{};
    ~MaterialReplay(){
        for(auto p:programs)if(p)glDeleteProgram(p);
        if(images[0])glDeleteTextures(7,images);
    }
    bool makeProgram(int index,const char* path){
        std::ifstream in(path,std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
        if(text.empty())return false;
        GLuint shader=glCreateShader(GL_COMPUTE_SHADER);
        const char* p=text.c_str();
        glShaderSource(shader,1,&p,nullptr);
        glCompileShader(shader);
        GLint ok{};
        glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
        char message[4096]{};
        if(!ok){
            glGetShaderInfoLog(shader,sizeof(message),nullptr,message);
            std::ofstream("failure.txt")<<path<<"\n"<<message;
            glDeleteShader(shader);
            return false;
        }
        auto name=programs[index]=glCreateProgram();
        glAttachShader(name,shader);
        glLinkProgram(name);
        glDeleteShader(shader);
        glGetProgramiv(name,GL_LINK_STATUS,&ok);
        if(!ok){
            glGetProgramInfoLog(name,sizeof(message),nullptr,message);
            std::ofstream("failure.txt")<<path<<"\n"<<message;
        }
        return ok!=0;
    }
    bool initialize(){
        if(images[0])return ready;
        const std::uint64_t full=1920ull*1080*4*16*7;
        GLint available{};
        glGetIntegerv(GL_MAX_DRAW_BUFFERS,&available);if(available<7)return false;
        glGetIntegerv(GL_MAX_COMPUTE_IMAGE_UNIFORMS,&available);if(available<8)return false;
        const auto headroom=GpuMemoryCharge::Forecast();
        if(!headroom.sampled || headroom.reserve<(1ull<<30) ||
           headroom.available<full+(128ull<<20) || !memory.Resize(GpuMemoryKind::Submission,full))return false;
        diagnostics=!std::filesystem::exists("windows.json");
        std::ofstream("replay.txt")<<full<<' '<<headroom.available<<' '<<headroom.reserve<<' '<<diagnostics<<'\n';
        glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE,7,images);
        for(GLuint tex:images){
            glTextureStorage2DMultisample(tex,4,GL_RGBA32F,1920,1080,GL_TRUE);
            if(!tex || glGetError()!=GL_NO_ERROR)return false;
        }
        ready=makeProgram(0,R"PATH($DIR/reflections.comp)PATH") &&
               makeProgram(1,R"PATH($DIR/emitters.comp)PATH");
        return ready;
    }
    bool begin(GLuint fbo,bool clear){
        if(!initialize())return false;
        GLenum dst[7]{GL_COLOR_ATTACHMENT0};
        for(unsigned i=0;i<6;++i){
            dst[1+i]=GL_COLOR_ATTACHMENT1+i;
            glNamedFramebufferTexture(fbo,dst[1+i],images[i],0);
        }
        glNamedFramebufferDrawBuffers(fbo,7,dst);
        if(clear){
            const GLfloat zero[4]{};
            glClearNamedFramebufferfv(fbo,GL_COLOR,1,zero);
        }
        return glCheckNamedFramebufferStatus(fbo,GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE &&
               glGetError()==GL_NO_ERROR;
    }
    bool end(GLuint fbo,GLuint color,bool shade){
        glNamedFramebufferDrawBuffer(fbo,GL_COLOR_ATTACHMENT0);
        for(unsigned i=0;i<6;++i)glNamedFramebufferTexture(fbo,GL_COLOR_ATTACHMENT1+i,0,0);
        if(!shade)return glGetError()==GL_NO_ERROR;
        GLint previous{},format{};
        glGetIntegerv(GL_CURRENT_PROGRAM,&previous);
        glGetTextureLevelParameteriv(color,0,GL_TEXTURE_INTERNAL_FORMAT,&format);
        if(format!=GL_RGBA16F)return false;
        struct Binding{GLint name,level,layered,layer,access,type;} saved[8]{};
        for(unsigned i=0;i<8;++i){
            auto& slot=saved[i];
            glGetIntegeri_v(GL_IMAGE_BINDING_NAME,i,&slot.name);
            glGetIntegeri_v(GL_IMAGE_BINDING_LEVEL,i,&slot.level);
            glGetIntegeri_v(GL_IMAGE_BINDING_LAYERED,i,&slot.layered);
            glGetIntegeri_v(GL_IMAGE_BINDING_LAYER,i,&slot.layer);
            glGetIntegeri_v(GL_IMAGE_BINDING_ACCESS,i,&slot.access);
            glGetIntegeri_v(GL_IMAGE_BINDING_FORMAT,i,&slot.type);
            glBindImageTexture(i,i?images[i-1]:color,0,GL_FALSE,0,
                i==0?GL_WRITE_ONLY:i==7?GL_READ_WRITE:GL_READ_ONLY,i?GL_RGBA32F:GL_RGBA16F);
        }
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT);
        const auto tick=diagnostics?SDL_GetPerformanceCounter():0;
        GLuint stamps[10]{};
        unsigned n=0;
        if(diagnostics){
            glGenQueries(10,stamps);
            glQueryCounter(stamps[n++],GL_TIMESTAMP);
        }
        const auto run=[&](int which,int mode){
            glUseProgram(programs[which]);
            glUniform1i(0,mode);
            glDispatchCompute(240,135,4);
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT);
            if(diagnostics)glQueryCounter(stamps[n++],GL_TIMESTAMP);
        };
        if(diagnostics){
            run(0,1); // input loads, no rays
            run(0,2); // mirror only
            run(0,3); // spherical-cap integration, constant scene lookup
            run(0,4); // trace complete tree, skip secondary footprint reconstruction
        }
        run(0,0); // complete reflections
        if(diagnostics){
            run(1,1); // input and output only
            run(1,2); // surface reconstruction and indirect field
            run(1,3); // full source lists without boundary integral
        }
        run(1,0); // complete finite-source and indirect shading
        glUseProgram(previous);
        for(unsigned i=0;i<8;++i){
            const auto& old=saved[i];
            glBindImageTexture(i,old.name,old.level,GLboolean(old.layered),old.layer,
                old.name?old.access:GL_READ_ONLY,old.name?old.type:GL_RGBA32F);
        }
        if(diagnostics){
            std::ofstream file("probe-gpu.csv",std::ios::app);
            file<<tick;
            GLuint64 last{};
            for(unsigned i=0;i<n;++i){
                GLuint64 at{};
                glGetQueryObjectui64v(stamps[i],GL_QUERY_RESULT,&at);
                if(i)file<<','<<(at-last);
                last=at;
            }
            file<<'\n';
            glDeleteQueries(10,stamps);
        }
        return glGetError()==GL_NO_ERROR;
    }
} replay;
