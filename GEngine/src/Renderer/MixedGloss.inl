// Optional per-view work list, never part of the authenticated surface.
// All producers are ordinary depth-tested opaque draws. The two dispatches
// consume the actual winning samples before any transparent composition.
struct MixedGloss {
    static constexpr unsigned binding=8,capacity=524288;
    static constexpr std::uint64_t bytes=(4ull+36ull*capacity)*sizeof(GLuint);
    Shader evaluate;
    GpuMemoryCharge memory;
    GLuint buffer{};
    ~MixedGloss(){if(buffer)glDeleteBuffers(1,&buffer);}

    static bool Requested(){
        const char* option=SDL_getenv("GENGINE_MIXED_GLOSS");
        return !option || std::string_view(option)!="0";
    }
    std::expected<void,SubmissionError> Link(bool refine=false){
        std::string defines="#define GENGINE_MESH_COMPUTE 1\n#define GENGINE_MIXED_SURFACE 1\n";
        if(refine)defines+="#define GENGINE_MIXED_REFINE 1\n";
        auto program=SceneShaders::Create(SceneShaders::Files("mixed glossy samples",
            {{Asset::COMPUTE,SceneShaders::Surface}},0,
            defines+RenderBackend::FrameBlock));
        if(!program)return std::unexpected(SubmissionError{"mixed glossy samples",program.error()});
        evaluate=std::move(*program);
        return {};
    }
    std::expected<bool,SubmissionError> Prepare(){
        if(!EmissiveReplay::Fits(bytes))return false;
        if(auto linked=Link();!linked)return std::unexpected(linked.error());
        if(!EmissiveReplay::Fits(bytes) || !memory.Resize(GpuMemoryKind::Submission,bytes))return false;
        glCreateBuffers(1,&buffer);
        glNamedBufferStorage(buffer,bytes,nullptr,GL_DYNAMIC_STORAGE_BIT);
        GLint64 actual{};
        glGetNamedBufferParameteri64v(buffer,GL_BUFFER_SIZE,&actual);
        if(glGetError()!=GL_NO_ERROR || !buffer || actual!=bytes)
            return Error("mixed glossy sample storage",Code::Driver);
        if(!EmissiveReplay::Fits(0))return false;
        Log::GetCoreLogger()->info("Mixed glossy work list active, {} samples, {} bytes",capacity,bytes);
        return true;
    }
    void Start() const {
        // A fresh counter for each eye. Stale rows cannot be addressed.
        glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
        const GLuint zero=0;
        glClearNamedBufferSubData(buffer,GL_R32UI,0,sizeof(zero),GL_RED_INTEGER,GL_UNSIGNED_INT,&zero);
    }
    std::expected<void,SubmissionError> Resolve(GLuint color,GLuint refinement=0) const {
        EmissiveReplay::Pass::Image saved{};
        glGetIntegeri_v(GL_IMAGE_BINDING_NAME,1,&saved.name);
        if(saved.name){
            glGetIntegeri_v(GL_IMAGE_BINDING_LEVEL,1,&saved.level);
            glGetIntegeri_v(GL_IMAGE_BINDING_LAYERED,1,&saved.layered);
            glGetIntegeri_v(GL_IMAGE_BINDING_LAYER,1,&saved.layer);
            glGetIntegeri_v(GL_IMAGE_BINDING_ACCESS,1,&saved.access);
            glGetIntegeri_v(GL_IMAGE_BINDING_FORMAT,1,&saved.format);
        }
        glBindImageTexture(1,color,0,GL_FALSE,0,GL_READ_WRITE,GL_RGBA16F);
        BindProgram(evaluate);
        // Never use an unchecked GPU count for an indirect dispatch.
        // Refinement has two fixed tiers and no inline overflow.
        const auto groups=(refinement?refinement:capacity)/64;
        constexpr GLbitfield sync=GL_SHADER_STORAGE_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT;
        glMemoryBarrier(sync|GL_FRAMEBUFFER_BARRIER_BIT);
        if(refinement)glUniform1ui(1,refinement);
        glUniform1i(0,0);
        // Narrow corrections have far fewer records than full replay.
        // Process their independent directions in parallel, 16 lanes per sample.
        glDispatchCompute(refinement?16*groups:groups,1,1);
        glMemoryBarrier(sync);
        glUniform1i(0,1);
        glDispatchCompute(groups,1,1);
        glMemoryBarrier(sync|GL_FRAMEBUFFER_BARRIER_BIT|GL_TEXTURE_FETCH_BARRIER_BIT);
        glBindImageTexture(1,saved.name,saved.level,GLboolean(saved.layered),saved.layer,
            saved.name?saved.access:GL_READ_ONLY,saved.name?saved.format:GL_RGBA32F);
        if(glGetError()!=GL_NO_ERROR)return Error("mixed glossy resolve",Code::Driver);
        return {};
    }
};
std::unique_ptr<MixedGloss> mixedGloss;
