#include "gepch.h"
#ifdef GENGINE_FRAME_SPIKE_AUDIT
#include "Core/FrameSpikeCapture.h"
namespace GEngine::FrameSpike {
    void QueryTiming(std::uint64_t,bool) noexcept;
    bool SkipSwapQuery(unsigned cap) noexcept;
}
#endif
#include "Renderer/FrameScheduler.h"
#include "Core/BaseApp.h"
#include "Core/LaunchConfig.h"
#include "Core/GLDebug.h"
#include "Core/GLContextThread.h"
#include "Core/RenderBaseline.h"
#include "Core/RenderTarget.h"
#include <new>
#include <Camera/PerspectiveCamera.h>
#include <Camera/OrthographicCamera.h>
#include "Core/Window.h"
#include "Core/Renderer.h"
#include "Core/Scene.h"
#include <imgui/imgui.h>
#include <Camera/PlayerCamera.h>
#include "Managers/ShapeManager.h"
#include "Managers/AssetsManager.h"
#include "Managers/ShaderManager.h"
#include <Scene/_Entity.h>
#include <Core/Timer.h>
#include <charconv>
#include <stdexcept>
#include <string_view>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#endif

//#include "Managers/EventManager.h"

namespace GEngine
{
    namespace {
        class FramePacer final {
        public:
            FrameClock::TimePoint Next(unsigned rate, FrameClock::TimePoint lastStart) {
                const auto period=std::max(FrameClock::Clock::duration{1},
                    std::chrono::duration_cast<FrameClock::Clock::duration>(Seconds(1.0/rate)));
                if (rate!=rate_ || lastStart>=deadline_+period) deadline_=lastStart;
                rate_=rate;
                return deadline_+=period;
            }
            void Reset() noexcept { rate_=0; }
            // A configured cap can miss its deadline without ever sleeping.
            // Keep that case distinct from time spent in the timer itself.
            bool Wait(FrameClock::TimePoint deadline) {
                if (FrameClock::Clock::now()>=deadline) return false;
#ifdef _WIN32
                if (!attempted_) {
                    timer_=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                        TIMER_MODIFY_STATE | SYNCHRONIZE);
                    attempted_=true;
                }
                if (timer_) {
                    using TimerTicks=std::chrono::duration<long long,std::ratio<1,10000000>>;
                    LARGE_INTEGER due{};
                    due.QuadPart=-std::chrono::ceil<TimerTicks>(deadline-FrameClock::Clock::now()).count();
                    if (due.QuadPart>=0) return false;
                    if (SetWaitableTimer(timer_,&due,0,nullptr,nullptr,FALSE) &&
                        WaitForSingleObject(timer_,INFINITE)==WAIT_OBJECT_0) return true;
                }
#endif
                std::this_thread::sleep_until(deadline);
                return true;
            }
            ~FramePacer() {
#ifdef _WIN32
                if (timer_) CloseHandle(timer_);
#endif
            }
        private:
            FrameClock::TimePoint deadline_{};
            unsigned rate_{};
#ifdef _WIN32
            HANDLE timer_{};
            bool attempted_{};
#endif
        };
    }
    void ReportApplicationError(const ApplicationInitializationError& error)
    {
        if (const auto* uniform = std::get_if<UniformBufferError>(&error))
            Log::GetCoreLogger()->error("Application uniform buffer operation={} code={} count={} binding={} stride={}: {}",
                uniform->operation, static_cast<unsigned>(uniform->code), uniform->elementCount,
                uniform->bindingPoint, uniform->elementBytes, uniform->message);
        else if (const auto* model = std::get_if<ModelImportError>(&error))
            Log::GetCoreLogger()->error("Application model import operation={} code={} source={}: {}",
                model->operation, static_cast<unsigned>(model->code), model->source, model->message);
        else if (const auto* shape = std::get_if<ShapeRegistrationError>(&error))
            Log::GetCoreLogger()->error("Application shape registration operation={} code={} name={}: {}",
                shape->operation, static_cast<unsigned>(shape->code), shape->name, shape->message);
        else if (const auto* physics = std::get_if<PhysicsShapeError>(&error))
            Log::GetCoreLogger()->error("Application physics shape operation={} code={} entity={} radius={} points={}: {}",
                physics->operation, static_cast<unsigned>(physics->code), physics->entity,
                physics->radius, physics->pointCount, physics->message);
        else if (const auto* scene = std::get_if<SceneError>(&error))
        {
            if (scene->transform)
                Log::GetCoreLogger()->error("Application scene operation={} code={} entity={}: {} transform-code={} transform-entity={} transform-parent={}",
                    scene->operation, static_cast<unsigned>(scene->code), scene->entity, scene->message,
                    static_cast<unsigned>(scene->transform->code), static_cast<std::uint64_t>(scene->transform->entity),
                    static_cast<std::uint64_t>(scene->transform->parent));
            else
                Log::GetCoreLogger()->error("Application scene operation={} code={} entity={}: {}",
                    scene->operation, static_cast<unsigned>(scene->code), scene->entity, scene->message);
        }
        else if (const auto* framebuffer = std::get_if<FramebufferError>(&error)) ReportFramebufferError("application startup", *framebuffer);
        else if (const auto* platform = std::get_if<PlatformError>(&error)) ReportPlatformError(*platform);
        else if (const auto* shader = std::get_if<Asset::ShaderError>(&error)) Asset::ReportShaderError(*shader);
        else if (const auto* texture = std::get_if<Asset::TextureError>(&error))
            Log::GetCoreLogger()->error("Application texture code={} source={} system-category={} system-code={} system-message={} registry={}: {}",
                static_cast<unsigned>(texture->code), texture->source, texture->system.category().name(),
                texture->system.value(), texture->system.message(), static_cast<unsigned>(texture->registry), texture->message);
    }

    void ReportApplicationError(const ApplicationRuntimeError& error)
    {
        // Runtime failures must remain visible in Release through the engine logger.
        Log::GetCoreLogger()->error("Application runtime failure category={} subsystem={} code={} operation={} context={}: {}",
            static_cast<unsigned>(error.code), error.subsystem, error.subsystemCode,
            error.operation, error.context, error.message);
    }

    void BaseApp::FailRuntime(ApplicationRuntimeError error)
    {
        if (!m_RuntimeFailure) m_RuntimeFailure = std::move(error);
        m_Running = false;
    }

    using namespace Manager;

    BaseApp::BaseApp()
    {

    }

    BaseApp::BaseApp(const EngineLaunchConfig& launchConfig) : m_EngineContext(&launchConfig) {}
    BaseApp::BaseApp(ApplicationStartup startup) : m_Startup(startup) {}

    BaseApp::~BaseApp()
    {
        // Derived resources are already gone. The first-declared EngineContext
        // outlives these borrowers and retires shared caches/platform last.
        if (m_Window)
            if (auto current = m_EngineContext.MakeCurrent(); !current) { ReportPlatformError(current.error()); std::terminate(); }
        m_Scene.reset();
        ReleaseViewportResources();
        m_Window = nullptr;
        m_Initialize = false;
    }

    void BaseApp::ReleaseViewportResources() noexcept
    {
        m_UniformBufferObject.reset();
        m_FinalFrameBuffer.reset();
        m_MousePickFrameBuffer.reset();
        m_PointShadowFrameBuffer.reset();
        m_CascadeShadowFrameBuffer.reset();
        m_RenderTarget.reset();
        m_ViewportTargetsReady = false;
    }

    ApplicationInitializationResult BaseApp::Initialize(const WindowProperties& WindowsPropertyList)
    {
        return Initialize(std::initializer_list<WindowProperties>{WindowsPropertyList});
    }

    void BaseApp::PollEvents() const
    {
        GetEventManager()->PollEvents();
    }

    /*void BaseApp::OnResize(int new_width, int new_height) const
    {

    }

    void BaseApp::OnScroll(float new_zoom) const
    {

    }*/

    PlatformResult BaseApp::SetEditorViewport(EditorViewportLogicalSize logical, FramebufferScale scale)
    {
        auto pixels = ToFramebufferPixels(logical, scale);
        if (!pixels) return std::unexpected(pixels.error());
        SetEditorViewportPixels(logical, *pixels);
        return {};
    }

    void BaseApp::SetEditorViewportPixels(EditorViewportLogicalSize logical, EditorViewportPixelSize pixels) noexcept
    {
        m_EditorLogicalSize = logical;
        m_EditorPixelSize = pixels;
        m_ViewportSize = {logical.Width, logical.Height};
        m_UsesEditorViewport = true;
    }

    FramebufferResult BaseApp::RequestShadowQuality(const ShadowQualityDesc& desc)
    {
        if(!m_Initialize || !m_RenderTarget) return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidOperation,
            "Shadow quality changes require an initialized scene view"});
        GLContextThread::RequireOwner(m_ShadowOwner,"shadow quality request");
        if(auto plan=PlanShadowQuality(desc);!plan) return std::unexpected(plan.error());
        m_PendingShadowQuality=desc;
        return {};
    }
    void BaseApp::ApplyPendingShadowQuality()
    {
        if(!m_PendingShadowQuality) return;
        const auto desc=*m_PendingShadowQuality;m_PendingShadowQuality.reset();
        if(auto result=ApplyQualityTargets(desc,{});!result){
            m_ShadowQualityError=result.error();
            ReportFramebufferError("shadow quality (previous targets retained)",result.error());
        }
    }

    FramebufferResult BaseApp::ApplyQualityTargets(const ShadowQualityDesc& desc,
        const std::function<FramebufferResult(const ShadowQualityState&)>& complete)
    {
        GLContextThread::RequireOwner(m_ShadowOwner,"shadow quality transaction");
        if(!m_Initialize || !m_RenderTarget || m_PendingShadowQuality)
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidOperation,"Scene view is not ready for quality changes"});
        const auto plan=PlanShadowQuality(desc);
        if(!plan)return std::unexpected(plan.error());
        if(plan->resolution==m_ShadowQuality.resolution && plan->estimatedBytes<=desc.byteBudget) {
            auto next=m_ShadowQuality;
            next.requested=desc;next.effective=desc.quality;next.fallbackReason.reset();
            if(complete)if(auto result=complete(next);!result)return result;
            m_ShadowQuality=std::move(next);m_ShadowQualityError.reset();return {};
        }
        const bool legacy=m_Startup==ApplicationStartup::LegacyScene;
        auto next=CreateShadowTargets(desc,legacy || bool(*m_CascadeShadowFrameBuffer),legacy || bool(*m_PointShadowFrameBuffer));
        if(!next)return std::unexpected(next.error());
        if(complete)if(auto result=complete(next->state);!result)return result;
        next->state.successfulReplacements=m_ShadowQuality.successfulReplacements+1;
        m_CascadeShadowFrameBuffer=std::move(next->cascade);
        m_PointShadowFrameBuffer=std::move(next->point);
        m_ShadowQuality=next->state;m_ShadowQualityError.reset();
        if(m_ShadowQuality.fallbackReason)
            GENGINE_CORE_WARN("Shadow quality fallback {} -> {}: code={}, {}",ShadowQualityLabel(desc.quality),
                ShadowQualityLabel(m_ShadowQuality.effective),int(m_ShadowQuality.fallbackReason->code),m_ShadowQuality.fallbackReason->message);
        GENGINE_CORE_INFO("Shadows: {} {}x{}, allocated depth={} MiB (driver overhead unknown)",
            ShadowQualityLabel(m_ShadowQuality.effective),m_ShadowQuality.resolution,m_ShadowQuality.resolution,
            m_ShadowQuality.memory.allocatedDepthBytes/(1024*1024));
        return {};
    }

    FramebufferResult BaseApp::EnsureProjectShadows(bool cascade,bool point)
    {
        const bool hasCascade=bool(*m_CascadeShadowFrameBuffer),hasPoint=bool(*m_PointShadowFrameBuffer);
        if((!cascade || hasCascade) && (!point || hasPoint))return {};
        // Preserve existing depth contents at the current tier. If a later image
        // requires fallback, replace both resident images as one transaction.
        const auto& previous=m_ShadowQuality;
        auto desc=previous.requested;
        desc.quality=previous.effective;
        auto next=CreateShadowTargets(desc,cascade && !hasCascade,point && !hasPoint);
        if(!next)return std::unexpected(next.error());
        const bool resized=next->state.resolution!=previous.resolution;
        if(resized && (hasCascade || hasPoint)){
            auto common=desc;common.quality=next->state.effective;
            auto pair=CreateShadowTargets(common,cascade || hasCascade,point || hasPoint);
            if(!pair)return std::unexpected(pair.error());
            pair->state.fallbackReason=next->state.fallbackReason;
            next=std::move(pair);
        }
        auto& memory=next->state.memory;
        if(*next->cascade)*m_CascadeShadowFrameBuffer=std::move(*next->cascade);
        else memory.cascadeBytes=previous.memory.cascadeBytes;
        if(*next->point)*m_PointShadowFrameBuffer=std::move(*next->point);
        else memory.pointBytes=previous.memory.pointBytes;
        memory.allocatedDepthBytes=memory.cascadeBytes+memory.pointBytes;
        next->state.requested=previous.requested;
        if(!resized)next->state.fallbackReason=previous.fallbackReason;
        next->state.successfulReplacements=previous.successfulReplacements+1;
        m_ShadowQuality=std::move(next->state);
        GENGINE_CORE_INFO("Shadow first use: {} pixels, cascade={} point={} depth bytes",
            m_ShadowQuality.resolution,m_ShadowQuality.memory.cascadeBytes,m_ShadowQuality.memory.pointBytes);
        return {};
    }

    FramebufferResult BaseApp::ResizeViewportTargets()
    {
        if (m_Startup == ApplicationStartup::ProjectBrowser && m_Window && !m_RenderTarget) return {};
        if (!m_Window || !m_RenderTarget || !m_MousePickFrameBuffer ||
            (m_Startup == ApplicationStartup::LegacyScene && !m_FinalFrameBuffer))
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidOperation, "Viewport resizing requires initialized window and targets"});
        m_Window->RefreshDimensions();
        const auto native = m_Window->GetFramebufferPixelSize();
        const auto source = m_UsesEditorViewport ? TargetSizeSource::EditorViewport : TargetSizeSource::NativeFramebuffer;
        auto desc = m_RenderTarget->Description();
        desc.SizeSource = source;
        desc.Storage.Width = m_UsesEditorViewport ? m_EditorPixelSize.Width : native.Width;
        desc.Storage.Height = m_UsesEditorViewport ? m_EditorPixelSize.Height : native.Height;
        const unsigned w=desc.Storage.Width,h=desc.Storage.Height;
        if (!w || !h) { m_ViewportTargetsReady=false; return {}; }
        const auto needsSize=[&](const FramebufferTarget& target){
            const auto& d=target.Buffer().Description();
            return d.Width!=w || d.Height!=h;
        };
        std::optional<MousePickFrameBuffer> pick;
        std::optional<FinalFrameBuffer> final;
        if (needsSize(*m_MousePickFrameBuffer)) {
            auto made=MousePickFrameBuffer::Create(w,h); if(!made)return std::unexpected(made.error());
            pick.emplace(std::move(*made));
        }
        if (m_FinalFrameBuffer && needsSize(*m_FinalFrameBuffer)) {
            auto made=FinalFrameBuffer::Create(w,h); if(!made)return std::unexpected(made.error());
            final.emplace(std::move(*made));
        }
        if (auto resized=m_RenderTarget->Reconfigure(desc); !resized) return resized;
        if(pick)*m_MousePickFrameBuffer=std::move(*pick);
        if(final)*m_FinalFrameBuffer=std::move(*final);
        m_MousePickFrameBuffer->SetSizeSource(source);
        if(m_FinalFrameBuffer)m_FinalFrameBuffer->SetSizeSource(source);
        m_ViewportTargetsReady = true;
        if (m_UsesEditorViewport && m_EditorCamera && m_RenderTarget->GetWidth() && m_RenderTarget->GetHeight())
            m_EditorCamera->OnResize(m_RenderTarget->GetWidth(), m_RenderTarget->GetHeight());
        return {};
    }

    ApplicationInitializationResult BaseApp::Initialize(const std::initializer_list<WindowProperties>& WindowsPropertyList)
    {

        using namespace Manager;
        using namespace Camera;

        if (!m_Initialize)
        {
            const auto* launch = m_EngineContext.LaunchConfiguration();
            auto shadowQuality = m_Startup == ApplicationStartup::ProjectBrowser
                ? std::expected<ShadowQualityDesc, FramebufferError>{ShadowQualityDesc{}}
                : (launch ? launch->shadowQuality : ShadowQualityFromEnvironment());
            if(!shadowQuality) return std::unexpected(shadowQuality.error());
            if (auto initialized = m_EngineContext.Initialize(WindowsPropertyList, m_Startup); !initialized)
                return std::visit([](const auto& error) -> ApplicationInitializationResult
                    { return std::unexpected(error); }, initialized.error());
            m_Window = m_EngineContext.MainWindow();
            const GLDebug::Group initialization("Application render resources");

            if (m_Startup == ApplicationStartup::LegacyScene)
            {
                GENGINE_CORE_INFO("Initialize Scene...");
                m_Scene = CreateScopedPtr<Scene>("Scene");
            }


            m_ProjectionType[0] = false;
            m_ProjectionType[1] = true;


            auto AppCloseEvent = new Events<void()>("AppClose");
            auto AppQuitEvent = new Events<void()>("AppQuit");
            auto WindowCloseEvent = new Events<void(WindowCloseParam)>("WindowClose");


            WindowCloseEvent->Subscribe(([this](WindowCloseParam windowParam)
                {

                    auto windows = BaseApp::GetWindowManager();
                    if (auto p = windows->GetWindows().find(windowParam.ID); p != windows->GetWindows().end())
                    {
                        if (p->second.get() == m_Window)
                        {
                            // Keep the main context alive through derived/base destruction.
                            OnCloseRequested();
                        }
                        else
                        {
                            windows->RemoveWindow(windowParam.ID);
                        }

                    }
                }));




            AppCloseEvent->Subscribe([this]()
                {
                    OnCloseRequested();


                });

            AppQuitEvent->Subscribe([this]()
                {
                    auto& KeyboardState = GetInputManager()->GetKeyboardState();
                    if (m_Startup == ApplicationStartup::LegacyScene && KeyboardState.IsKeyPressed(GENGINE_KEY_ESCAPE))
                    {
                        m_Running = false;
                    }

                });


            GetEventManager()->GetEventDispatcher().RegisterEvent(WindowCloseEvent);
            GetEventManager()->GetEventDispatcher().RegisterEvent(AppCloseEvent);
            GetEventManager()->GetEventDispatcher().RegisterEvent(AppQuitEvent);


            const auto state = m_Window->GetState();
            m_Minimized = state.Minimized;
            m_WindowHidden = state.Hidden;
            auto windowState = new Events<void(WindowStateEvent)>("WindowState");
            windowState->Subscribe([this](WindowStateEvent event)
                {
                    if (event.ID != m_Window->GetWindowID()) return;
                    switch (event.Change)
                    {
                    case WindowStateChange::Minimized: m_Minimized = true; break;
                    case WindowStateChange::Restored:
                    case WindowStateChange::Maximized: m_Minimized = false; break;
                    case WindowStateChange::Hidden: m_WindowHidden = true; break;
                    case WindowStateChange::Shown: m_WindowHidden = false; break;
                    case WindowStateChange::Resized:
                        m_WindowZeroSize = event.LogicalSize.Width == 0 || event.LogicalSize.Height == 0;
                        break;
                    default: break;
                    }
                });
            GetEventManager()->GetEventDispatcher().RegisterEvent(windowState);
            GetInputManager()->SetWindow(m_Window);
            const auto nativePixels = m_Window->GetFramebufferPixelSize();
            const auto width = nativePixels.Width, height = nativePixels.Height;
            m_EditorLogicalSize = {float(m_Window->GetScreenWidth()), float(m_Window->GetScreenHeight())};
            m_EditorPixelSize = {width, height};
            m_ViewportSize = {m_EditorLogicalSize.Width, m_EditorLogicalSize.Height};
            if (m_Startup == ApplicationStartup::LegacyScene)
            {
                if (auto view = InitializeViewportResources(*shadowQuality); !view) return view;
            }
            m_Initialize = true;
        }
        return {};
    }

    ApplicationInitializationResult BaseApp::InitializeProjectView(const ShadowQualityDesc& quality,unsigned samples)
    {
        if (m_Startup != ApplicationStartup::ProjectBrowser || !m_Initialize)
            return std::unexpected(PlatformError{PlatformErrorCode::InvalidState, "open project view",
                                                 "An initialized project host is required"});
        if (auto current = m_EngineContext.MakeCurrent(); !current) return std::unexpected(current.error());
        if (m_RenderTarget) return {};
        return InitializeViewportResources(quality,samples);
    }

    PlatformResult BaseApp::ReleaseProjectView()
    {
        if (m_Startup != ApplicationStartup::ProjectBrowser || !m_Initialize)
            return std::unexpected(PlatformError{PlatformErrorCode::InvalidState, "close project view",
                                                 "An initialized project host is required"});
        if (auto current = m_EngineContext.MakeCurrent(); !current) return current;
        if (!m_RenderTarget) {m_EngineContext.ReleaseSceneServices();return {};}
        auto publication = m_EngineContext.AssetPublications();
        if (!publication) return std::unexpected(publication.error());
        if (!(*publication)->CanPublish())
            return std::unexpected(PlatformError{PlatformErrorCode::InvalidState, "close project view",
                                                 "A render frame or publication is still active"});
        ReleaseViewportResources();
        m_PendingShadowQuality.reset();
        m_ShadowQualityError.reset();
        m_ShadowQuality = {};
        m_EngineContext.ReleaseSceneServices();
        return {};
    }

    ApplicationInitializationResult BaseApp::InitializeViewportResources(const ShadowQualityDesc& quality,unsigned samples)
    {
        // No member is published until all allocations and configuration succeed.
        const auto native = m_Window->GetFramebufferPixelSize();
        const auto width = m_UsesEditorViewport ? m_EditorPixelSize.Width : native.Width;
        const auto height = m_UsesEditorViewport ? m_EditorPixelSize.Height : native.Height;
        const auto source = m_UsesEditorViewport ? TargetSizeSource::EditorViewport : TargetSizeSource::NativeFramebuffer;
        auto color = RenderTarget::Create(width, height,samples);
        if (!color) return std::unexpected(color.error());
        const bool eager=m_Startup==ApplicationStartup::LegacyScene;
        auto shadows = CreateShadowTargets(quality,eager,eager);
        if (!shadows) return std::unexpected(shadows.error());
        auto pick = MousePickFrameBuffer::Create(width, height);
        if (!pick) return std::unexpected(pick.error());
        ScopedPtr<RenderTarget> colorOwner(new (std::nothrow) RenderTarget(std::move(*color)));
        ScopedPtr<MousePickFrameBuffer> pickOwner(new (std::nothrow) MousePickFrameBuffer(std::move(*pick)));
        if (!colorOwner || !pickOwner)
            return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation, "Viewport owner allocation failed"});
        auto desc = colorOwner->Description();
        desc.SizeSource = source;
        if (auto configured = colorOwner->Reconfigure(desc); !configured) return std::unexpected(configured.error());
        pickOwner->SetSizeSource(source);

        ScopedPtr<FinalFrameBuffer> finalOwner;
        using ApplicationUniformBuffer = UniformBufferObject<UniformType::MATRIX_4_4>;
        ScopedPtr<ApplicationUniformBuffer> uniformOwner;
        if (m_Startup == ApplicationStartup::LegacyScene)
        {
            auto final = FinalFrameBuffer::Create(width, height);
            if (!final) return std::unexpected(final.error());
            finalOwner.reset(new (std::nothrow) FinalFrameBuffer(std::move(*final)));
            if (!finalOwner)
                return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation, "Final framebuffer owner allocation failed"});
            finalOwner->SetSizeSource(source);
            auto uniform = ApplicationUniformBuffer::Create(16);
            if (!uniform) return std::unexpected(uniform.error());
            uniformOwner.reset(new (std::nothrow) ApplicationUniformBuffer(std::move(*uniform)));
            if (!uniformOwner)
                return std::unexpected(UniformBufferError{UniformBufferErrorCode::Allocation,
                    "application initialization", "Uniform buffer owner allocation failed", 16, 0, sizeof(Math::Mat4)});
        }
        else if (auto services = m_EngineContext.InitializeProjectServices(); !services)
            return std::unexpected(services.error());

        m_RenderTarget = std::move(colorOwner);
        m_CascadeShadowFrameBuffer = std::move(shadows->cascade);
        m_PointShadowFrameBuffer = std::move(shadows->point);
        m_ShadowQuality = std::move(shadows->state);
        m_MousePickFrameBuffer = std::move(pickOwner);
        m_FinalFrameBuffer = std::move(finalOwner);
        m_UniformBufferObject = std::move(uniformOwner);
        m_ViewportTargetsReady = true;
        GENGINE_CORE_INFO("Shadows: {} {}x{}, estimated={} MiB, allocated depth={} MiB (driver overhead unknown)",
            ShadowQualityLabel(m_ShadowQuality.effective), m_ShadowQuality.resolution, m_ShadowQuality.resolution,
            m_ShadowQuality.memory.estimatedBytes/(1024*1024), m_ShadowQuality.memory.allocatedDepthBytes/(1024*1024));
        return {};
    }

    void BaseApp::ProcessInput(Timestep ts)
    {
        auto input = GetInputManager();

        auto& keyboardState = input->GetKeyboardState();
        auto& mouseState = input->GetMouseState();

        //mouseState.SetCursorMode(CursorMode::LOCKED);
        //Vec2f mousePos = { mouseState.m_MousePos.x, mouseState.m_MousePos.y };
        //std::cout << "X: " << mousePos.x << " Y: " << mousePos.y << std::endl;


        /*if (mouseState.m_XRel != m_LastXRel || mouseState.m_YRel != m_LastYRel)
        {
            m_LastXRel = mouseState.m_XRel;
            m_LastYRel = mouseState.m_YRel;
        }

        else
        {
            mouseState.m_XRel = 0;
            mouseState.m_YRel = 0;
        }*/


       /* if (!mouseState.isButtonPressed(GENGINE_BUTTON_LEFT) && mouseState.isButtonHeld(GENGINE_BUTTON_LEFT))
        {
            GENGINE_CORE_INFO("Mouse button press");
        }*/
  /*      if (mouseState.isButtonPressed(GENGINE_BUTTON_LEFT))
        {
            GENGINE_CORE_INFO("Mouse button pressed");
        }*/

      /*  if (mouseState.isButtonHeld(GENGINE_BUTTON_LEFT))
        {
            GENGINE_CORE_INFO("Mouse button held");
        }

        else if (mouseState.isButtonPressed(GENGINE_BUTTON_LEFT))
        {
            GENGINE_CORE_INFO("Mouse button pressed");
        }


  /*      if (m_Window->GetImGuiWindow()->WantCaptureKeyBoard())
        {
            GENGINE_CORE_INFO("ImGui capture keyboard");
        }

        if (m_Window->GetImGuiWindow()->WantCaptureMouse())
        {
            GENGINE_CORE_INFO("ImGui capture mouse");
        }*/


        /*
        if (keyboardState.IsKeyHeld(GENGINE_KEY_LALT))
        {
            //GENGINE_CORE_INFO("left alt held");
            const Vec2f mouse = { mouseState.GetPosition().x, mouseState.GetPosition().y };
            Vec2f delta = (mouse - m_EditorCamera->GetInitialMousePosition()) * 0.003f;
            m_EditorCamera->GetInitialMousePosition() = mouse;
            if (mouseState.isButtonHeld(GENGINE_BUTTON_LEFT))
                m_EditorCamera->MouseRotate(delta);

            else if (mouseState.isButtonHeld(GENGINE_BUTTON_MIDDLE))
                m_EditorCamera->MousePan(delta);

            //m_EditorCamera->OnUpdateView();
        }
        */

        //if (mouseState.isButtonPressed(GENGINE_BUTTON_RIGHT))
        //{
            //std::cout << "right button is pressed" << std::endl;
            //input->SetRelativeMouseMode(true);
            //mouseState.SetCursorMode(CursorMode::)
        //}

        //if (mouseState.isButtonPressed(GENGINE_BUTTON_RIGHT) && !m_Window->GetImGuiWindow()->WantCaptureMouse())  //&& !static_cast<SDLWindow*>(GetWindowManager()->GetInternalWindow(1))->GetImGuiWindow()->WantCaptureMouse())//to do)
       // {
          // std::cout << "right button is pressed" << std::endl;
            //input->SetRelativeMouseMode(true);

            //GENGINE_CORE_INFO("relative - PosX: {}, PosY: {}", x, y);

            //if (mouseState.isFirstMouse())
            //{
               // x = 0, y = 0;
                //mouseState.m_LastMouseX = mouseState.m_MousePos.x;
                //mouseState.m_LastMouseY = mouseState.m_MousePos.y;

                //GENGINE_CORE_INFO("relative - LastPosX: {}, LastPosY: {}", mouseState.m_LastMouseX, mouseState.m_LastMouseY);
                //mouseState.SetFirstMouse(false);
        //}

        //if ((!m_ViewportForcused && m_ViewportHovered) && !mouseState.IsRelative())
        //{
        //    if (keyboardState.IsKeyPressed(GENGINE_KEY_Q))
        //    {
        //        m_GizmoType = -1;
        //    }

        //    if (keyboardState.IsKeyPressed(GENGINE_KEY_W))
        //    {
        //        m_GizmoType = 0;
        //    }

        //    if (keyboardState.IsKeyPressed(GENGINE_KEY_E))
        //    {
        //        m_GizmoType = 1;
        //    }

        //    if (keyboardState.IsKeyPressed(GENGINE_KEY_R))
        //    {
        //        m_GizmoType = 2;
        //    }


        //    else if (auto& keyboardstate = input->GetKeyboardState(); keyboardstate.IsKeyPressed(GENGINE_KEY_SPACE) && !m_Window->GetImGuiWindow()->WantCaptureKeyBoard())
        //    {
        //        input->SetRelativeMouseMode(false);
        //        //mouseState.SetFirstMouse(true);
        //        //GENGINE_CORE_INFO("non relative - xPos: {}, yPos: {}", static_cast<float>(x), static_cast<float>(y));
        //       /* mouseState.m_CurrentButtons =
        //            SDL_GetMouseState(&x, &y);*/
        //    }
        //}

        // Run owns event pumping and state sampling before virtual application controls.

    }

    ApplicationRunResult BaseApp::Run()
    {
#ifdef GENGINE_RENDER_BASELINE
        const auto failBaseline = [this](const RenderBaseline::Error& error) {
            FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure, "RenderBaseline",
                std::to_string(static_cast<unsigned>(error.code)), error.operation,
                RenderBaseline::DescribeContext(error), error.message});
        };
        // Reentry after failure must not reopen or truncate the diagnostic files.
        if (m_RuntimeFailure) return std::unexpected(*m_RuntimeFailure);
        auto pendingBaseline = RenderBaseline::Session::Create();
        if (!pendingBaseline) {
            failBaseline(pendingBaseline.error());
            return std::unexpected(*m_RuntimeFailure);
        }
        auto baseline = std::move(*pendingBaseline);
#endif
#if GENGINE_RENDER_COUNTERS
        const auto* launch = m_EngineContext.LaunchConfiguration();
        const char* counterLog = launch ? nullptr : SDL_getenv("GENGINE_RENDER_COUNTERS_LOG");
        const bool reportCounters = launch ? launch->reportRenderCounters
                                           : counterLog && std::string_view(counterLog) == "1";
#endif
        auto input = GetInputManager();

#ifdef GENGINE_FRAME_SPIKE_AUDIT
        FrameSpike::Session spike(*this,*m_Window);
#endif
        FrameClock clock;
        FramePacer pacer;
        //input->SetRelativeMouseMode(true);
        //GENGINE_CORE_INFO("{}", m_Running);
        while (m_Running)
        {
#ifdef GENGINE_FRAME_SPIKE_AUDIT
            if(spike.Done()){ShutDown();break;}
            spike.Begin();
            struct AuditFrameEnd { FrameSpike::Session& session; ~AuditFrameEnd(){session.End();} } auditFrameEnd{spike};
#endif
#ifdef GENGINE_RENDER_BASELINE
            baseline.Begin();
#endif
            if (IsRenderingSuspended())
            {
                // Keep restore/close events live without running application controls
                // or simulation/render work. Retire transient input while suspended.
                input->PrepareForUpdate();
                PollEvents();
                input->Update();
                clock.Reset();
                pacer.Reset();
                m_FrameTime = {};
                if (m_Running && IsRenderingSuspended()) std::this_thread::sleep_for(std::chrono::milliseconds(16));
                continue;
            }

            if (!IsRenderingSuspended())
            {
#ifdef GENGINE_PHASE24_OUTLINE_QUALIFICATION
                Phase24Qualification::WorkBegin();
                struct QualificationEnd {
                    bool success = false;
                    ~QualificationEnd() { Phase24Qualification::WorkEnd(success); }
                } qualificationEnd;
#endif

                // Query the main context on its owning thread. VSYNC (including
                // adaptive -1) owns pacing when active; otherwise use the manual cap.
                // Carry a steady deadline across ordinary timer overshoot.
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                const auto auditContext=FrameSpike::recording?FrameSpike::Now():0;
                FrameSpike::Probe(FrameSpike::BeforeBeginRender);
#endif
                if (auto current = m_Window->BeginRender(); !current) {
                    FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure, "Platform",
                        std::to_string(static_cast<unsigned>(current.error().code)), current.error().operation,
                        {}, current.error().message});
                    break;
                }
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                FrameSpike::Probe(FrameSpike::AfterBeginRender);
                if(auditContext)FrameSpike::Add(FrameSpike::Context,FrameSpike::Now()-auditContext);
#endif
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                const auto auditSwapStart=FrameSpike::recording?FrameSpike::Now():0;
                FrameSpike::Probe(FrameSpike::BeforeSwapQuery);
                const bool auditSkipSwap=FrameSpike::SkipSwapQuery(m_ManualFrameRateLimit);
                const int auditActualSwap=auditSkipSwap?-99:m_Window->GetSwapInterval();
                FrameSpike::Probe(FrameSpike::AfterSwapQuery);
                if(auditSwapStart&&!auditSkipSwap)FrameSpike::QueryTiming(FrameSpike::Now()-auditSwapStart,false);
                m_Pacing.interval=auditActualSwap;
#else
                m_Pacing.interval=m_Window->GetSwapInterval();
#endif
                m_Pacing.limiter=m_Pacing.interval==0 && m_ManualFrameRateLimit!=0;
                m_Pacing.waitMs=0;
                if(m_Pacing.limiter) {
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                    FrameSpike::Scope auditPacing(FrameSpike::Pacing);
#endif
#ifdef GENGINE_PHASE24_OUTLINE_QUALIFICATION
                    Phase24Qualification::Pacing(true);
#endif
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                    FrameSpike::Probe(FrameSpike::BeforePacing);
#endif
                    const auto waitStart=m_Pacing.measureWait?FrameClock::Clock::now():FrameClock::TimePoint{};
                    const auto deadline=pacer.Next(m_ManualFrameRateLimit,clock.LastSample());
                    const bool waited=pacer.Wait(deadline);
                    if(waited && m_Pacing.measureWait)
                        m_Pacing.waitMs=std::chrono::duration<double,std::milli>(FrameClock::Clock::now()-waitStart).count();
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                    FrameSpike::Probe(FrameSpike::AfterPacing);
#endif
#ifdef GENGINE_PHASE24_OUTLINE_QUALIFICATION
                    Phase24Qualification::Pacing(false);
#endif
                } else pacer.Reset();
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                FrameSpike::Probe(FrameSpike::BeforeFrameClock);
#endif
                m_FrameTime = clock.Tick();
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                if(FrameSpike::recording) {
                    spike.Tick(m_FrameTime.rawDelta.count(),auditActualSwap,m_ManualFrameRateLimit);
                }
#endif
                const Timestep inputTime(m_FrameTime.renderDelta);
                // Preserve all elapsed time for the scene's existing overload accounting.
                const Timestep updateTime(m_FrameTime.rawDelta);
                //std::cout << "--------------------------------------" << "\n";
                {
                    //Timeit(PrepareForUpdate)
                    input->PrepareForUpdate();
                }

                //process input
                RenderCounters::BeginFrame();
#ifdef GENGINE_RENDER_BASELINE
                baseline.Work();
#endif
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                const auto auditEvents=FrameSpike::recording?FrameSpike::Now():0;
#endif
                PollEvents();
                input->Update();
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                if(auditEvents)FrameSpike::Add(FrameSpike::Events,FrameSpike::Now()-auditEvents);
#endif
                if (!m_Running) break;
                if (IsRenderingSuspended()) continue;
                {
                    //Timeit(ProcessInput)
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                    FrameSpike::Scope auditInput(FrameSpike::Input);
#endif
                    ProcessInput(inputTime);
                }

                if (!m_Running) break;
                if (IsRenderingSuspended()) continue;

#ifdef GENGINE_RENDER_BASELINE
                baseline.UpdatedInput();
#endif
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                const auto auditBoundary=FrameSpike::recording?FrameSpike::Now():0;
#endif
                ApplyPendingShadowQuality();
                if (auto resized = ResizeViewportTargets(); !resized) ReportFramebufferError("viewport targets", resized.error());
                //update
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                if(auditBoundary)FrameSpike::Add(FrameSpike::Boundary,FrameSpike::Now()-auditBoundary);
                const auto auditUpdate=FrameSpike::recording?FrameSpike::Now():0;
#endif
#ifdef GENGINE_RENDER_BASELINE
                Update(baseline.Enabled() ? Timestep(0.0) : updateTime);
                baseline.Updated();
#else
                Update(updateTime);
#endif


#ifdef GENGINE_FRAME_SPIKE_AUDIT
                if(auditUpdate)FrameSpike::Add(FrameSpike::Update,FrameSpike::Now()-auditUpdate);
#endif
                if (m_RuntimeFailure) break;

                //Render scene
                {
                    //Timeit(Render)
                    const GLDebug::Group submission("Application render");
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                    FrameSpike::Scope auditRender(FrameSpike::Render);
#endif
                    Render();
                }
                if (m_RuntimeFailure) break;
                RenderCounters::EndFrame();
#ifdef GENGINE_PHASE24_OUTLINE_QUALIFICATION
                qualificationEnd.success = !m_RuntimeFailure;
#endif
#ifdef GENGINE_RENDER_BASELINE
                if (auto captured = baseline.CaptureScene(m_RenderTarget.get()); !captured)
                { failBaseline(captured.error()); break; }
                if (auto completed = baseline.End(); !completed) { failBaseline(completed.error()); break; }
                else if (*completed) ShutDown();
#endif
            }

        }
#if GENGINE_RENDER_COUNTERS
        if (reportCounters) RenderCounters::ReportLastFrame();
#endif
        if (m_RuntimeFailure) return std::unexpected(*m_RuntimeFailure);
        return {};
    }

    void BaseApp::Render()
    {
        RenderContext context{*m_Window,*GetWindowManager(),m_RenderTarget.get(),HasVisibleViewport()};
        if (m_Startup == ApplicationStartup::LegacyScene)
            context.legacyScene={this,[](void* user)->ScheduleResult {
            auto& app=*static_cast<BaseApp*>(user);
            Renderer::GetRenderStats().m_ArrayDrawCall=0;
            Renderer::GetRenderStats().m_ElementsDrawCall=0;
            RenderParam param;
            param.ClearColor={.1f,.1f,.1f,1.f}; param.bEnableDepthTest=true;
            param.bClearColorBit=true; param.bClearDepthBit=true; param.bClearStencilBit=false;
            auto result=app.m_EngineContext.RenderScene(app.m_Scene.get(),app.m_EditorCamera,app.m_RenderTarget.get(),param);
            if(!result) return std::unexpected(ScheduleError{FrameStage::Pass,result.error()});
            return {};
        }};
        context.editorUI={this,[](void* user)->ScheduleResult { static_cast<BaseApp*>(user)->ImGuiRender(); return {}; }};
        if(auto result=FrameScheduler::Render(context);!result) {
            FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure, "Rendering",
                std::to_string(static_cast<unsigned>(result.error().stage)), "render frame", {},
                DescribeScheduleError(result.error())});
        }
    }

    void BaseApp::ShutDown()
    {
        m_Running = false;
    }
}

#ifdef GENGINE_FRAME_SPIKE_AUDIT
#include "Core/FrameSpikeCapture.h"
#include <Windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
namespace GEngine::FrameSpike {
    constexpr unsigned Capacity=32768, Passes=22;
    struct Row {
        std::uint64_t index{},begin{},tick{},end{},threadBegin{},threadCpu{},timingFrame{},totalSteps{},cameraHash{};
        std::uint64_t stages[StageCount]{},gpu[Passes]{},swapQuery{},observerQuery{};
        std::uint64_t probeBegin[ProbePointCount]{},probeEnd[ProbePointCount]{},probeCpu[ProbePointCount]{},probeCycles[ProbePointCount]{};
        std::uint64_t beginObserved{},beginCycles{};
        std::uint32_t gpuMask{}; unsigned steps{},width{},height{},cap{},backend{};
        int interval{},paused{},editor{-1},simulation{-1};
        double raw{},rolling{},imguiDelta{}; float camera[3]{}; char scene[48]{};
    };
    static_assert(sizeof(Row)*Capacity <= 32u*1024u*1024u);
    struct Storage {
        std::unique_ptr<Row[]> rows; Row* row{}; std::uint64_t count{},frequency{},anchor{},utcNs{};
        double seconds{120}; unsigned originalCap{}; int originalSwap{},requestSwap{-99},requestResult{};
        BaseApp* app{}; Window* window{}; std::string output; bool autoClose{};
        unsigned threadId{},cycleFailures{}; int displayIndex{-1},displayHz{},displayW{},displayH{},windowX{},windowY{};
        char displayName[128]{};
        bool queryExperiment{},skipQuery{};
        int startActualSwap{-99}; std::uint64_t startSwapBegin{},startSwapEnd{};
    };
    thread_local bool recording=false;
    static thread_local Storage* current{};
    std::uint64_t Now() noexcept { return SDL_GetPerformanceCounter(); }
    static std::uint64_t ThreadCpu() noexcept {
        FILETIME creation{},exit{},kernel{},user{};
        if(!GetThreadTimes(GetCurrentThread(),&creation,&exit,&kernel,&user))return 0;
        return (((std::uint64_t(kernel.dwHighDateTime)<<32)|kernel.dwLowDateTime)+
                ((std::uint64_t(user.dwHighDateTime)<<32)|user.dwLowDateTime))*100;
    }
    static std::uint64_t ThreadCycles(Storage& s) noexcept {
        ULONG64 cycles{};if(!QueryThreadCycleTime(GetCurrentThread(),&cycles))++s.cycleFailures;return cycles;
    }
    void Probe(ProbePoint point) noexcept {
        if(!recording||!current||!current->row)return;
        auto& r=*current->row;r.probeBegin[point]=Now();
        r.probeCpu[point]=ThreadCpu();r.probeCycles[point]=ThreadCycles(*current);
        r.probeEnd[point]=Now();
    }
    void Add(Stage stage,std::uint64_t ticks) noexcept {if(recording&&current&&current->row)current->row->stages[stage]+=ticks;}
    void QueryTiming(std::uint64_t ticks,bool observer) noexcept {
        if(!recording)return;if(observer)current->row->observerQuery+=ticks;else current->row->swapQuery+=ticks;
    }
    bool SkipSwapQuery(unsigned cap) noexcept {
        return recording&&current&&current->queryExperiment&&current->skipQuery&&cap==0;
    }
    Session::Session(BaseApp& app,Window& window) {
        const char* path=SDL_getenv("GENGINE_FRAME_SPIKE_OUTPUT");if(!path||!*path)return;
        // No output is opened/truncated until exit. Runner supplies a fresh directory.
        if(!std::filesystem::is_directory(path)||std::filesystem::exists(std::filesystem::path(path)/"frames.csv"))
            throw std::runtime_error("Frame spike output must be a fresh existing directory");
        auto s=std::make_unique<Storage>();s->rows.reset(new Row[Capacity]{});s->output=path;
        s->app=&app;s->window=&window;s->originalCap=app.GetManualFrameRateLimit();
        if(const char* arm=SDL_getenv("GENGINE_FRAME_SPIKE_QUERY_ARM")) {
            // SDL_getenv may reuse its buffer; consume each value before the next call.
            if(std::strcmp(arm,"A")&&std::strcmp(arm,"B"))
                throw std::runtime_error("Swap query A/B requires arm A or B");
            s->queryExperiment=true;s->skipQuery=std::strcmp(arm,"B")==0;
            const char* vsync=SDL_getenv("GENGINE_FRAME_SPIKE_VSYNC");
            if(!vsync||std::strcmp(vsync,"1"))
                throw std::runtime_error("Swap query A/B requires explicit vsync 1");
            const char* cap=SDL_getenv("GENGINE_FRAME_SPIKE_CAP");
            if(!cap||std::strcmp(cap,"0"))
                throw std::runtime_error("Swap query A/B requires explicit cap 0");
        }
        s->threadId=GetCurrentThreadId();
        if(auto* native=SDL_GetWindowFromID(window.GetWindowID())) {
            s->displayIndex=SDL_GetWindowDisplayIndex(native);SDL_GetWindowPosition(native,&s->windowX,&s->windowY);
            SDL_DisplayMode mode{};if(SDL_GetCurrentDisplayMode(s->displayIndex,&mode)==0) {
                s->displayHz=mode.refresh_rate;s->displayW=mode.w;s->displayH=mode.h;
            }
            if(const char* name=SDL_GetDisplayName(s->displayIndex))strncpy_s(s->displayName,name,_TRUNCATE);
        }
        if(!window.BeginRender())throw std::runtime_error("Frame spike context unavailable");
        if(!window.Timings().Enabled()) {
            if(!window.Timings().Initialize(true))throw std::runtime_error("Frame spike timing initialization failed");
        }
        s->originalSwap=window.GetSwapInterval();
        if(const char* v=SDL_getenv("GENGINE_FRAME_SPIKE_VSYNC")) {
            if(std::strcmp(v,"0")&&std::strcmp(v,"1"))throw std::runtime_error("Frame spike vsync must be 0 or 1");
            s->requestSwap=std::atoi(v);s->requestResult=SDL_GL_SetSwapInterval(s->requestSwap);
        }
        if(const char* v=SDL_getenv("GENGINE_FRAME_SPIKE_CAP")) {
            char* end{};const auto cap=std::strtoul(v,&end,10);
            if(!*v||*end||cap>240)throw std::runtime_error("Frame spike cap must be 0..240");
            app.SetManualFrameRateLimit(unsigned(cap));
        }
        if(const char* v=SDL_getenv("GENGINE_FRAME_SPIKE_SECONDS")) {
            char* end{};s->seconds=std::strtod(v,&end);
            if(*end||!std::isfinite(s->seconds)||s->seconds<1||s->seconds>600)throw std::runtime_error("Frame spike seconds must be 1..600");
        }
        s->autoClose=SDL_getenv("GENGINE_FRAME_SPIKE_AUTOCLOSE")!=nullptr;
        if(s->queryExperiment) {
            s->startSwapBegin=Now();s->startActualSwap=window.GetSwapInterval();s->startSwapEnd=Now();
            if(s->requestResult!=0||s->startActualSwap!=1||app.GetManualFrameRateLimit()!=0) {
                app.SetManualFrameRateLimit(s->originalCap);SDL_GL_SetSwapInterval(s->originalSwap);
                throw std::runtime_error("Swap query A/B requires successful actual interval 1 and cap 0");
            }
        }
        s->frequency=SDL_GetPerformanceFrequency();s->anchor=Now();
        s->utcNs=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        storage=s.release();current=static_cast<Storage*>(storage);
    }
    void Session::Begin() noexcept {
        auto* s=static_cast<Storage*>(storage);if(!s)return;
        // Recording can freeze without closing. No per-frame allocations, output or waits.
        if(double(Now()-s->anchor)/s->frequency>=s->seconds){recording=false;s->row=nullptr;return;}
        auto& r=s->rows[s->count%Capacity];r=Row{};r.index=++s->count;
        r.begin=Now();r.threadBegin=ThreadCpu();r.beginCycles=ThreadCycles(*s);r.beginObserved=Now();s->row=&r;recording=true;
    }
    void Session::Tick(double raw,int interval,unsigned cap) noexcept {
        if(!recording)return;auto& r=*current->row;r.tick=Now();r.raw=raw;r.interval=interval;r.cap=cap;
    }
    void Session::End() noexcept {
        if(!recording)return;auto& r=*current->row;r.end=Now();r.threadCpu=ThreadCpu()-r.threadBegin;
        if(ImGui::GetCurrentContext()){r.rolling=ImGui::GetIO().Framerate;r.imguiDelta=ImGui::GetIO().DeltaTime;}
        current->row=nullptr;recording=false;
    }
    bool Session::Done() const noexcept {
        const auto* s=static_cast<const Storage*>(storage);return s&&s->autoClose&&double(Now()-s->anchor)/s->frequency>=s->seconds;
    }
    void Label(const char* name,int editor,int simulation) noexcept {
        if(!recording)return;auto& r=*current->row;r.editor=editor;r.simulation=simulation;
        strncpy_s(r.scene,sizeof(r.scene),name,_TRUNCATE);
    }
    void Scene(unsigned backend,bool paused,std::uint64_t total,unsigned steps,unsigned width,unsigned height) noexcept {
        if(!recording)return;auto& r=*current->row;r.backend=backend;r.paused=paused;r.totalSteps=total;r.steps=steps;r.width=width;r.height=height;
    }
    void Camera(float x,float y,float z,const float* view) noexcept {
        if(!recording)return;auto& r=*current->row;r.camera[0]=x;r.camera[1]=y;r.camera[2]=z;
        r.cameraHash=1469598103934665603ull;const auto* bytes=reinterpret_cast<const unsigned char*>(view);
        for(unsigned i=0;i<16*sizeof(float);++i){r.cameraHash^=bytes[i];r.cameraHash*=1099511628211ull;}
    }
    void Timings(const PassTiming& timing) noexcept {
        if(!recording||!current->row)return;auto& row=*current->row;
        for(const auto& sample:timing.Current()) {
            row.timingFrame=sample.frame;
            if(sample.pass==RenderPass::EditorUI)row.stages[EditorUI]+=sample.cpuNanoseconds*current->frequency/1000000000ull;
            if(sample.pass==RenderPass::Present)row.stages[Present]+=sample.cpuNanoseconds*current->frequency/1000000000ull;
        }
        for(const auto& sample:timing.Collected()) {
            if(!sample.gpuNanoseconds||unsigned(sample.pass)>=Passes)continue;
            // Queries are bounded to 64 slots. Preserve original-frame identity; never treat pending as zero.
            for(std::uint64_t n=0;n<(std::min)(current->count,std::uint64_t(128));++n) {
                auto& r=current->rows[(current->count-1-n)%Capacity];
                if(r.timingFrame==sample.frame){const auto pass=unsigned(sample.pass);r.gpu[pass]+=*sample.gpuNanoseconds;r.gpuMask|=1u<<pass;break;}
            }
        }
    }
    Session::~Session() {
        auto* s=static_cast<Storage*>(storage);if(!s)return;recording=false;current=nullptr;
        int endActualSwap=-99;bool endContext=false;std::uint64_t endSwapBegin=0,endSwapEnd=0;
        if(s->queryExperiment) {
            if(auto context=s->window->BeginRender();context) {
                endContext=true;endSwapBegin=Now();endActualSwap=s->window->GetSwapInterval();endSwapEnd=Now();
            }
        }
        const auto metadata=std::filesystem::path(s->output)/"capture-meta.txt";
        FILE* meta{};if(fopen_s(&meta,metadata.string().c_str(),"w")==0) {
            std::fprintf(meta,"qpc_frequency=%llu\nqpc_anchor=%llu\nutc_anchor_ns=%llu\ncapacity=%u\ntotal_frames=%llu\nseconds=%.3f\noriginal_swap=%d\noriginal_cap=%u\nrequested_swap=%d\nswap_request_result=%d\npass_timing_enabled=%d\n",
                s->frequency,s->anchor,s->utcNs,Capacity,s->count,s->seconds,s->originalSwap,s->originalCap,s->requestSwap,s->requestResult,s->window->Timings().Enabled());
            std::fprintf(meta,"gl_vendor=%s\ngl_renderer=%s\ngl_version=%s\n",glGetString(GL_VENDOR),glGetString(GL_RENDERER),glGetString(GL_VERSION));
            int endDisplay=-1,endX=0,endY=0,endHz=0,endW=0,endH=0;
            if(auto* native=SDL_GetWindowFromID(s->window->GetWindowID())) {
                endDisplay=SDL_GetWindowDisplayIndex(native);SDL_GetWindowPosition(native,&endX,&endY);
                SDL_DisplayMode mode{};if(SDL_GetCurrentDisplayMode(endDisplay,&mode)==0){endHz=mode.refresh_rate;endW=mode.w;endH=mode.h;}
            }
            std::fprintf(meta,"observer_version=4\nprocess_id=%lu\nmain_thread_id=%u\nrow_bytes=%zu\nbuffer_bytes=%zu\ncycle_query_failures=%u\ndisplay_index=%d\ndisplay_name=%s\ndisplay_hz=%d\ndisplay_w=%d\ndisplay_h=%d\nwindow_x=%d\nwindow_y=%d\nend_display_index=%d\nend_display_hz=%d\nend_display_w=%d\nend_display_h=%d\nend_window_x=%d\nend_window_y=%d\n",
                GetCurrentProcessId(),s->threadId,sizeof(Row),sizeof(Row)*Capacity,s->cycleFailures,s->displayIndex,s->displayName,s->displayHz,s->displayW,s->displayH,s->windowX,s->windowY,endDisplay,endHz,endW,endH,endX,endY);
            if(s->queryExperiment)std::fprintf(meta,"query_arm=%s\nstart_actual_swap=%d\nstart_swap_begin_qpc=%llu\nstart_swap_end_qpc=%llu\nend_context_current=%d\nend_actual_swap=%d\nend_swap_begin_qpc=%llu\nend_swap_end_qpc=%llu\nquery_observation=UNOBSERVED means skipped; absent call timings are unavailable; outer swap_query probes include the branch even when no API executes\n",
                s->skipQuery?"B":"A",s->startActualSwap,s->startSwapBegin,s->startSwapEnd,endContext,endActualSwap,endSwapBegin,endSwapEnd);
            std::fclose(meta);
        }
        const auto output=std::filesystem::path(s->output)/"frames.csv";FILE* file{};
        if(fopen_s(&file,output.string().c_str(),"w")==0) {
            const char* probes[]={"begin_render_enter","begin_render_exit","swap_query_enter","swap_query_exit","pacing_enter","pacing_exit","before_clock","swap_buffer_enter","swap_buffer_exit","context_guard_enter","context_guard_exit","sdl_query_enter","sdl_query_exit"};
            std::fprintf(file,"frame,qpc_begin,qpc_tick,qpc_end,raw_ms,instant_fps,rolling_fps,imgui_delta_ms,loop_wall_ms,thread_cpu_ms,scene,editor_mode,simulation_state,backend,paused,completed_steps,steps_this_frame,viewport_w,viewport_h,swap_interval,manual_cap,camera_x,camera_y,camera_z,camera_hash");
            const char* labels[]={"context","pacing","events","input","boundary","update","scene_update","physics","render","resources","extraction","submission","editor_ui","present"};
            for(auto label:labels)std::fprintf(file,",%s_ms",label);
            std::fprintf(file,",swap_query_ms,observer_query_ms");
            for(unsigned i=0;i<Passes;++i)std::fprintf(file,",gpu_%s_ms",PassLabel(RenderPass(i)).data());
            std::fprintf(file,",begin_observed_qpc,begin_cpu_ns,begin_cycles");
            for(const auto* label:probes)std::fprintf(file,",%s_qpc,%s_observed_qpc,%s_cpu_ns,%s_cycles",label,label,label,label);
            std::fprintf(file,",swap_query_executed");
            std::fputc('\n',file);
            const auto first=s->count>Capacity?s->count-Capacity:0;
            for(auto n=first;n<s->count;++n) {
                const auto& r=s->rows[n%Capacity];
                std::fprintf(file,"%llu,%llu,%llu,%llu,%.6f,%.3f,%.3f,%.6f,%.6f,%.6f,%s,%d,%d,%u,%d,%llu,%u,%u,%u,",
                    r.index,r.begin,r.tick,r.end,r.raw*1000,r.raw>0?1/r.raw:0,r.rolling,r.imguiDelta*1000,double(r.end-r.begin)*1000/s->frequency,double(r.threadCpu)/1e6,r.scene,r.editor,r.simulation,r.backend,r.paused,r.totalSteps,r.steps,r.width,r.height);
                if(r.interval==-99)std::fprintf(file,"UNOBSERVED");else std::fprintf(file,"%d",r.interval);
                std::fprintf(file,",%u,%.6f,%.6f,%.6f,%llu",r.cap,r.camera[0],r.camera[1],r.camera[2],r.cameraHash);
                for(auto t:r.stages)std::fprintf(file,",%.6f",double(t)*1000/s->frequency);
                if(r.interval==-99)std::fprintf(file,",,%.6f",double(r.observerQuery)*1000/s->frequency);
                else std::fprintf(file,",%.6f,%.6f",double(r.swapQuery)*1000/s->frequency,double(r.observerQuery)*1000/s->frequency);
                for(unsigned i=0;i<Passes;++i){std::fputc(',',file);if(r.gpuMask&(1u<<i))std::fprintf(file,"%.6f",double(r.gpu[i])/1e6);}
                std::fprintf(file,",%llu,%llu,%llu",r.beginObserved,r.threadBegin,r.beginCycles);
                for(unsigned i=0;i<ProbePointCount;++i)std::fprintf(file,",%llu,%llu,%llu,%llu",r.probeBegin[i],r.probeEnd[i],r.probeCpu[i],r.probeCycles[i]);
                std::fprintf(file,",%d",r.interval!=-99);
                std::fputc('\n',file);
            }
            if(std::fclose(file)!=0)std::fprintf(stderr,"Frame spike output failed\n");
        } else std::fprintf(stderr,"Frame spike output open failed\n");
        s->app->SetManualFrameRateLimit(s->originalCap);
        if(s->requestSwap!=-99){(void)s->window->BeginRender();SDL_GL_SetSwapInterval(s->originalSwap);}
        delete s;
    }
}
#endif
