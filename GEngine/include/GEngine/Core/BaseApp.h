#pragma once

#include "GEngine.h"
#include "Timestep.h"
#include "FrameClock.h"

#include "Managers/EventManager.h"


#include "Core/RenderTarget.h"
#include "Renderer/ShadowQuality.h"
#include <thread>
#include <functional>
#include <expected>
#include <string>




namespace GEngine
{
    enum class ApplicationRuntimeErrorCode { SubsystemFailure };
    struct ApplicationRuntimeError
    {
        ApplicationRuntimeErrorCode code;
        std::string subsystem;
        std::string subsystemCode;
        std::string operation;
        std::string context;
        std::string message;
    };
    using ApplicationRunResult = std::expected<void, ApplicationRuntimeError>;

    void ReportApplicationError(const ApplicationInitializationError&);
    void ReportApplicationError(const ApplicationRuntimeError&);
	//using namespace  Manager;
	class _Scene;
    class Scene;
    class CameraBase;

	class BaseApp
	{
		             
		friend class SceneHierarchyPanel;
	private:
		// First member, destroyed last: all derived/base GPU owners borrow its context.
		EngineContext m_EngineContext;
        const ApplicationStartup m_Startup = ApplicationStartup::LegacyScene;
        [[nodiscard]] ApplicationInitializationResult InitializeViewportResources(const ShadowQualityDesc&, unsigned samples=16);
        void ReleaseViewportResources() noexcept;
        const std::thread::id m_ShadowOwner = std::this_thread::get_id();
        ShadowQualityState m_ShadowQuality;
        std::optional<ShadowQualityDesc> m_PendingShadowQuality;
        std::optional<FramebufferError> m_ShadowQualityError;
        void ApplyPendingShadowQuality();
        std::optional<ApplicationRuntimeError> m_RuntimeFailure;
	public:
		BaseApp();
        explicit BaseApp(ApplicationStartup startup);
        explicit BaseApp(const EngineLaunchConfig& launchConfig);

        NONCOPYMOVABLE(BaseApp);

		virtual ~BaseApp();

	    static GEngine& GetEngine(){ return EngineContext::Current().LegacyEngine(); };
		EngineContext& GetEngineContext() { return m_EngineContext; }

	    static Manager::WindowManager* GetWindowManager() { return EngineContext::TryGet() ? GetEngine().GetWindowManager() : nullptr; };
		static Manager::EventManager* GetEventManager()   { return EngineContext::TryGet() ? GetEngine().GetEventManager() : nullptr; };
		static Manager::InputManager* GetInputManager()   { return EngineContext::TryGet() ? GetEngine().GetInputManager() : nullptr; };
		Window* GetWindow() const { return m_Window; }
        EditorViewportLogicalSize GetEditorViewportLogicalSize() const { return m_EditorLogicalSize; }
        EditorViewportPixelSize GetEditorViewportPixelSize() const { return m_EditorPixelSize; }
        [[nodiscard]] PlatformResult SetEditorViewport(EditorViewportLogicalSize size, FramebufferScale scale);
        [[nodiscard]] FramebufferResult ResizeViewportTargets();
        // Queue on the application thread. The next Run boundary applies the pair
        // before Update/extraction; failure keeps both previous targets and state.
        [[nodiscard]] FramebufferResult RequestShadowQuality(const ShadowQualityDesc&);
        const ShadowQualityState& GetShadowQuality() const noexcept { return m_ShadowQuality; }
        const std::optional<FramebufferError>& GetShadowQualityError() const noexcept { return m_ShadowQualityError; }
        bool ShadowQualityPending() const noexcept { return m_PendingShadowQuality.has_value(); }

		//CameraBase* GetCamera(){ return m_EditorCamera; }

	    [[nodiscard]] virtual ApplicationInitializationResult Initialize(const std::initializer_list<WindowProperties>& WindowsPropertyList);
		[[nodiscard]] virtual ApplicationInitializationResult Initialize(const WindowProperties& WindowsPropertyList);
		//void OnResize(int new_width, int new_height) const;
		//void OnScroll(float new_zoom) const;

		virtual void Update(Timestep ts){};
		virtual void ProcessInput(Timestep ts);
		virtual ApplicationRunResult Run();
		const FrameTime& GetFrameTime() const { return m_FrameTime; }
		// Used only when the main context's actual swap interval is zero; 0 is uncapped.
		void SetManualFrameRateLimit(uint32_t framesPerSecond) { m_ManualFrameRateLimit = framesPerSecond; }
		uint32_t GetManualFrameRateLimit() const { return m_ManualFrameRateLimit; }
		bool IsRenderingSuspended() const { return m_Minimized || m_WindowHidden || m_WindowZeroSize; }
		bool HasVisibleViewport() const
        {
            return m_ViewportTargetsReady && m_RenderTarget && bool(*m_RenderTarget) && (!m_UsesEditorViewport
                || (m_EditorPixelSize.Width && m_EditorPixelSize.Height));
        }
		virtual void Render();

		void ShutDown();


		void PollEvents() const;
		virtual void ImGuiRender(){};
		virtual void OnUIRender() {};
		
	protected:
        // Stage the shadow pair first. Publish only after all other
        // view resources have accepted the exact effective dimensions.
        [[nodiscard]] FramebufferResult ApplyQualityTargets(const ShadowQualityDesc&,
            const std::function<FramebufferResult(const ShadowQualityState&)>&);
        // Bind the primary Editor view to an already admitted target and its displayed image.
        void SetEditorViewportPixels(EditorViewportLogicalSize logical, EditorViewportPixelSize pixels) noexcept;
        // Activate on the context owner after validating a project. On close,
        // retire all project scene/resource borrowers before releasing the view.
        [[nodiscard]] PlatformResult PrepareProjectServices() { return m_EngineContext.InitializeProjectServices(); }
        [[nodiscard]] ApplicationInitializationResult InitializeProjectView(const ShadowQualityDesc& quality = {}, unsigned samples=16);
        [[nodiscard]] PlatformResult ReleaseProjectView();
        [[nodiscard]] FramebufferResult EnsureProjectShadows(bool cascade,bool point);
        virtual void OnCloseRequested() { ShutDown(); }
        // Application-thread callbacks report and return. Run retains the first cause
        // and stops before subsequent rendering; ordinary ShutDown remains success.
        void FailRuntime(ApplicationRuntimeError error);

		CameraBase* m_EditorCamera{};
		//CameraBase* m_GameOrthoCamera{};
		//CameraBase* m_OrthoCamera{};
		//RefPtr<_Scene> m_ActiveScene;
		//RefPtr<_Scene> m_EditorScene;
		//Camera::_EditorCamera m_EditorCamera_;
		ScopedPtr<Scene> m_Scene;
		ScopedPtr<RenderTarget> m_RenderTarget{};
		ScopedPtr<PointShadowFrameBuffer> m_PointShadowFrameBuffer{};
		ScopedPtr<CascadeShadowFrameBuffer> m_CascadeShadowFrameBuffer{};
		ScopedPtr<MousePickFrameBuffer> m_MousePickFrameBuffer{};
		ScopedPtr<FinalFrameBuffer> m_FinalFrameBuffer{};
		ScopedPtr<UniformBufferObject<UniformType::MATRIX_4_4>> m_UniformBufferObject{};
		Window* m_Window{};
        EditorViewportLogicalSize m_EditorLogicalSize{};
        EditorViewportPixelSize m_EditorPixelSize{};
        bool m_UsesEditorViewport = false;
        bool m_ViewportTargetsReady = true;

		Math::Vec4f m_PlaneColor{ 1.0f, 1.0f, 1.0f, 1.0f };
		Math::Vec2f m_ViewportSize{ 1280, 720 };

		Math::Vec2f m_ViewportBounds[2];

        struct FramePacingReadback {
            int interval{};
            bool limiter{}, measureWait{};
            double waitMs{};
        } m_Pacing;
		FrameTime m_FrameTime{};
		uint32_t m_ManualFrameRateLimit = 60;
		bool m_Running = true;
		bool m_Initialize = false;
		bool m_Minimized = false;
		bool m_WindowHidden = false;
		bool m_WindowZeroSize = false;
		//Signal<void(Manager::WindowResizeParam)> m_WindowResizeSignal;
		
		int m_LastXRel{};
		int m_LastYRel{};
		int m_GizmoType = 0;
		bool m_ProjectionType[2]{ false, true };
		bool m_ViewportForcused = false;
		bool m_ViewportHovered = false;
	};




}
