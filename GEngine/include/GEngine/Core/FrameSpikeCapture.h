#pragma once
// Evidence-only build hook. No declarations or work in ordinary/qualification builds.
#ifdef GENGINE_FRAME_SPIKE_AUDIT
#include <cstdint>
namespace GEngine { class BaseApp; class Window; class PassTiming; }
namespace GEngine::FrameSpike
{
    enum Stage { Context, Pacing, Events, Input, Boundary, Update, SceneUpdate,
        Physics, Render, Resources, Extraction, Submission, EditorUI, Present, StageCount };
    extern thread_local bool recording;
    std::uint64_t Now() noexcept;
    void Add(Stage, std::uint64_t) noexcept;
    enum ProbePoint { BeforeBeginRender, AfterBeginRender, BeforeSwapQuery, AfterSwapQuery,
        BeforePacing, AfterPacing, BeforeFrameClock, BeforeSwapWindow, AfterSwapWindow,
        BeforeContextGuard, AfterContextGuard, BeforeSDLQuery, AfterSDLQuery, ProbePointCount };
    void Probe(ProbePoint) noexcept;
    struct Scope {
        Stage stage; std::uint64_t begin;
        explicit Scope(Stage s) noexcept : stage(s), begin(recording ? Now() : 0) {}
        ~Scope() { if(begin) Add(stage,Now()-begin); }
    };
    struct Session {
        Session(BaseApp&,Window&);
        ~Session();
        Session(const Session&)=delete;
        Session& operator=(const Session&)=delete;
        void Begin() noexcept;
        void Tick(double raw,int interval,unsigned cap) noexcept;
        void End() noexcept;
        bool Done() const noexcept;
    private: void* storage{};
    };
    void Label(const char*,int editorMode,int simulationState) noexcept;
    void Scene(unsigned backend,bool paused,std::uint64_t total,unsigned steps,
               unsigned width,unsigned height) noexcept;
    void Camera(float x,float y,float z,const float* view) noexcept;
    void Timings(const PassTiming&) noexcept;
}
#endif
