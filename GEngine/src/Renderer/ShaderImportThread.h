#pragma once

#include "ProgramBinaryCache.h"
#include <sdl2/SDL_syswm.h>
#include <future>
#include <semaphore>

#pragma comment(lib, "opengl32.lib")

namespace GEngine::SceneShaders
{
    // SDL owns both drawables on the UI thread. Never call SDL_GL_MakeCurrent
    // on a second thread (SDL 2.0.20 writes shared video state there). The
    // import thread is the sole thread to bind the new context. The WGL
    // extension must be called with the parent current on this driver.
    class ShaderImportThread
    {
        using Create = HGLRC (WINAPI*)(HDC, HGLRC, const int*);
        struct Current
        {
            HGLRC context{};
            ~Current()
            {
                if (!context) return;
                if (wglGetCurrentContext() == context) wglMakeCurrent(nullptr, nullptr);
                GLContextThread::Detail::compilerContext = 0;
                GLContextThread::Detail::currentContextIdentity = nullptr;
                wglDeleteContext(context);
            }
        };

        std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{nullptr, SDL_DestroyWindow};
        std::counting_semaphore<2> wake{0};
        std::function<void()> pending;
        std::jthread thread;

    public:
        SDL_GLContext context{};
        std::string unavailable;
        ShaderImportThread(const Driver& driver)
        {
            GLContextThread::RequireCurrent("open shader importer");
            const auto parent = wglGetCurrentContext();
            const auto dc = wglGetCurrentDC();
            const auto create = reinterpret_cast<Create>(wglGetProcAddress("wglCreateContextAttribsARB"));
            const auto address = reinterpret_cast<std::uintptr_t>(create);
            if (!parent || !dc || address <= 3 || address == UINTPTR_MAX || parent != SDL_GL_GetCurrentContext())
            {
                unavailable = "A native WGL context is required for asynchronous shader import.";
                return;
            }
            window.reset(SDL_CreateWindow("GEngine shader import", 0, 0, 1, 1, SDL_WINDOW_HIDDEN | SDL_WINDOW_OPENGL));
            SDL_SysWMinfo info{};
            SDL_VERSION(&info.version);
            if (!window || !SDL_GetWindowWMInfo(window.get(), &info) || info.subsystem != SDL_SYSWM_WINDOWS ||
                !info.info.win.hdc || info.info.win.hdc == dc || GetPixelFormat(info.info.win.hdc) != GetPixelFormat(dc) ||
                wglGetCurrentContext() != parent)
            {
                unavailable = "Could not obtain a matching hidden OpenGL drawable.";
                return;
            }
            // Verify sharing with a real name before accepting any work. GLAD
            // is installed once by the primary context, never reloaded here.
            std::promise<SDL_GLContext> opened;
            auto ready = opened.get_future();
            constexpr int attributes[]{0x2091, 4, 0x2092, 6, 0x9126, WGLCoreProfile, 0};
            const auto handle = create(info.info.win.hdc, parent, attributes);
            if (!handle)
            {
                unavailable = std::format("Could not create shader import context (WGL {}).", GetLastError());
                return;
            }
            const auto probe = glCreateProgram();
            glFinish();
            try
            {
                thread = std::jthread([this, handle, probe, target = info.info.win.hdc,
                                       identity = driver.identity, opened = std::move(opened)](std::stop_token stop) mutable {
                    Current current{handle};
                    try
                    {
                        if (!wglMakeCurrent(target, current.context))
                            throw std::runtime_error(std::format("Could not bind shader import context (WGL {}).", GetLastError()));
                        GLContextThread::Detail::currentContextIdentity = [] {
                            return reinterpret_cast<std::uintptr_t>(wglGetCurrentContext());
                        };
                        GLContextThread::Detail::compilerContext = reinterpret_cast<std::uintptr_t>(current.context);
                        if (Driver::Current().identity != identity || !probe || !glIsProgram(probe))
                            throw std::runtime_error("Shader context sharing or driver mismatch");
                        opened.set_value(current.context);
                    }
                    catch (...) { opened.set_exception(std::current_exception()); return; }

                    for (;;)
                    {
                        wake.acquire();
                        if (stop.stop_requested()) return;
                        auto work = std::move(pending);
                        work();
                    }
                });
                context = ready.get();
            }
            catch (const std::exception& e)
            {
                if (!thread.joinable()) wglDeleteContext(handle);
                unavailable = e.what();
            }
            if (probe) glDeleteProgram(probe);
        }

        ~ShaderImportThread()
        {
            if (!thread.joinable()) return;
            thread.request_stop();
            wake.release();
            thread.join(); // All names retired and WGL detached before SDL destroys the drawable.
        }

        // Single producer. Submit again only after observing completion of
        // the previous job, including retirement on this context.
        void Submit(std::function<void()> work)
        {
            pending = std::move(work);
            wake.release();
        }

    private:
        static constexpr int WGLCoreProfile = 1;
    };
}
