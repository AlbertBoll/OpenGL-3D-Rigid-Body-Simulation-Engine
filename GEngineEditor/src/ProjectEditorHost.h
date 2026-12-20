#pragma once

#include "Core/BaseApp.h"
#include "Core/BackgroundTask.h"
#include "Project/ProjectDescriptor.h"
#include "Renderer/SceneShaderReload.h"
#include "GEngineEditorCore/EditorLoading.h"
#include "GEngineEditorCore/EditorViewport.h"
#include <sdl2/SDL_events.h>
#include <array>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

struct ImVec2;
namespace GEngine { struct EditorTransformValue; struct RenderContext; class SceneViewBatch; }
namespace GEngine::Project { class SceneDocument; struct SceneAssetRef; struct StarterCollection; }
namespace GEngine::Asset {class AsyncUploadQueue;}
namespace GEngine::Editor
{
    enum class PickerKind { Folder, Project, Texture, Model, Assets, Scene };
    std::optional<std::filesystem::path> BrowsePath(PickerKind, std::string& diagnostic);
    std::string BrowseScene(const std::filesystem::path& root, std::string& diagnostic);

    std::vector<std::filesystem::path> BrowseAssetFiles(PickerKind, const std::filesystem::path& initialFolder,std::string& diagnostic);

    using AssetPlacement = std::function<bool(EditorTransformValue&,std::span<const EditorCore::PlacementBox>,std::string&)>;
    class ThumbnailService;
    class ProjectContent
    {
    public:
        using LibraryResult=Project::Result<std::unique_ptr<Project::StarterCollection>>;
        static std::vector<std::filesystem::path> InstalledLibraryRoots();
        static LibraryResult ReadInstalledLibrary(const std::vector<std::filesystem::path>&);
        ProjectContent(Project::SceneDocument&,ThumbnailService&&,LibraryResult);
        ~ProjectContent();
        bool Dirty() const;
        void PollImports(bool editing);
        bool PollAssetChanges(bool editing);
        bool OpeningAssetsChanged();
        void CancelAssetChanges();
        void DrawAssetDiagnostics();
        std::vector<BackgroundTask> AssetTasks();
        Project::Result<bool> PrepareOpeningSkies(const ProjectContent* active, bool& receiversReady);
        bool RetireScenePreview();
        bool CancelOpeningJobs();
        Asset::AsyncUploadQueue* PendingUploads() const;
        void ExternalDrop(const char* utf8,int x,int y);
        bool HasUnsavedAssets() const;
        bool AssetWorkspaceActive() const;
        bool HasModelDocument() const;
        void ResumeModelWorkspace();
        void OpenInstanceMaterials(std::span<const std::uint64_t>);
        void OpenInstanceCollision(std::uint64_t,bool fit=false);
        bool HasMaterialDocument() const;
        void ResumeMaterialWorkspace();
        void ResumeImportWorkspace();
        bool ImportOwnsNavigation() const;
        void DrawAssetWorkspace(bool editing);
        bool TakeBrowserFocus();
        bool ScheduleAuthoring(std::function<void()> job,size_t bytes);
        enum class DropResult { None, Deferred, Accepted };
        bool AwaitingViewportDrop() const;
        std::uint64_t CompletePlacement(bool editing,bool keepDropOwnership,bool cancelDrop,std::string& message);
        void ReadThumbnailStats(size_t& resident,size_t& generated,size_t& adopted) const;
        bool SaveChanges(std::string& message,bool includeMaterialDraft=false);
        void ClearSelection();
        bool SceneDragActive() const;
        std::string AcceptSceneDrop(std::string& message) const;
        void SceneSaved(bool newFile = false);
        ThumbnailService& Thumbnails();
        std::string DrawTabs(bool editing, std::uint64_t& selected, std::string& message, bool releasedOnView,
                             bool frozen=false, bool sceneDoubleClick=false);
        bool DrawProperties(bool editing, std::string& message, std::string& openScene);
        void ModelProperties(std::uint64_t entityId,bool editing,std::string& message);
        void MaterialAssignment(std::uint64_t entityId, bool editing, std::string& message);
        std::optional<Project::SceneAssetRef> PickMaterial(const char* label,const Project::SceneAssetRef& current);
        void EnvironmentSettings(bool editing,std::string& message);
        glm::vec3 SkySampling() const;
        bool EnvironmentNumberActive() const;
        bool SceneEnvironmentPickerOpen() const;
        bool SceneEnvironmentPickerIdle() const;
        void RefreshAfterHistory(const std::string& changedTextureUri);
        DropResult Drop(std::optional<glm::vec3> placement, EntityRenderId hit, std::uint64_t& selected, std::string& message,const AssetPlacement& fit={});
        Asset::AsyncUploadQueue* PreparePreview(MousePickFrameBuffer&, PointShadowFrameBuffer&, CascadeShadowFrameBuffer&,
                                                bool deferThumbnails = false);
    private:
        struct State;
        std::unique_ptr<State> state;
    };
    struct OpenRequest
    {
        std::filesystem::path location;
        std::string newProjectName;
        std::string sceneUri;
        // Only a one-shot reopen of a retired document carries an outcome.
        std::string recoveryNotice;
        bool sandbox{};
    };

    class ProjectBrowser
    {
    public:
        explicit ProjectBrowser(std::filesystem::path preferences);
        std::optional<OpenRequest> Draw(bool& openAppearance);
        void Remember(const std::filesystem::path& descriptor);
        std::string diagnostic;
    private:
        void WriteRecents();
        std::filesystem::path recentFile,checkedDestination;
        bool destinationInUse{};
        std::vector<std::filesystem::path> recent;
        std::array<char, 192> name{};
        std::array<char, 2048> location{};
        bool creating{true};
    };

    class SceneOpeningResidency;
    class SceneTransferBoundary;
    struct SceneOpening;
    class ProjectEditorHost final : public BaseApp
    {
    public:
        ProjectEditorHost(std::filesystem::path preferences, std::optional<std::filesystem::path> directProject);
        ~ProjectEditorHost() override;
        ApplicationInitializationResult Initialize(const std::initializer_list<WindowProperties>& properties) override;
        void Update(Timestep) override;
        void Render() override;
        void ProcessInput(Timestep) override;
        void ImGuiRender() override;
        void OnCloseRequested() override;
    private:
        struct Session;
        void Request(OpenRequest request);
        void BeginOpening();
        void DrawProject(bool popupInputOwned, bool sceneDoubleClick=false);
        void RenderSceneViewport(unsigned,RenderContext&,bool,SceneViewBatch* = nullptr);
        void RenderSceneViews(bool layoutPrepared=false);
        void PrepareViewResolution(unsigned slot);
        void TraceViewportDraws();
        void DrawResolutionCombo(unsigned slot);
        FramebufferResult CheckViewAllocation(std::uint64_t additionalBytes,std::uint64_t* driverShortfall=nullptr);
        FramebufferResult SetPrimaryViewSamples(unsigned samples);
        void UpdateSceneOutline();
        void ApplyViewLayout(int);
        void CloseViewport(unsigned);
        void SaveViewWorkspace();
        void LoadViewWorkspace();
        void ViewportMenu();
        void CameraToolbar(unsigned slot);
        RenderTarget* ViewColor(unsigned);
        MousePickFrameBuffer* ViewPicking(unsigned);
        void DrawSettingsWorkspace();
        void DrawAppearance();
        bool SettingsActive() const;
        void SaveDisplay();
        void DrawDisplay();
        void DrawPlacementSettings();
        EditorCore::PlacementPreferences placement;
        bool WantsDetailedMetrics() const;
        void SetTimingActive(bool);
        void ReadSlowMetrics();
        bool DrawGizmo(unsigned slot,ImVec2 origin, ImVec2 size, float toolbarHeight);
        std::uint64_t DrawSceneGuides(unsigned slot,ImVec2 origin, ImVec2 size);
        void DrawProperties();
        void DrawGroupProperties();
        void DrawSimulationImpulse();
        bool DrawAssetProperties();
        void BeginPilot();
        void FinishPilot(bool commit);
        void DrawMaterialAssignment(std::uint64_t id);
        void ApplyQueuedImpulse();
        void PresentLoadingActivity(const char* detail, std::uint64_t completed, std::uint64_t total);
        void TraceOpening(const char* stage) const;
        std::string openingTraceScene;
        bool traceFeedback{},traceFirstFrame{};
        bool Save(bool asNewFile, bool leaving = false);
        void ChooseScene();
        void CloseProject();
        static int SDLCALL ObserveNativeEvent(void*,SDL_Event*);
        bool pendingSceneDoubleClick{};
        Uint32 resizeWindowId{};
        std::thread::id resizeThread{};
        bool renderingViewportFrame{};
        std::array<Asset::AttachmentView,4> submittedViewportImages;
        struct PopupInput;
        std::unique_ptr<PopupInput> popupInput;
        std::unique_ptr<SceneShaderReload> shaderReload;
        std::unique_ptr<Session> session;
        std::unique_ptr<Session> pendingSession;
        std::unique_ptr<Session> outgoingSession;
        std::unique_ptr<SceneTransferBoundary> transferBoundary;
        std::unique_ptr<SceneOpening> preparing;
        std::unique_ptr<SceneOpeningResidency> switchResidency;
        bool restoreViews{}, unwinding{}, closeAfterRecovery{};
        std::uint64_t openingGeneration{};
        std::chrono::steady_clock::time_point previousOpeningTick;
        double maxOpeningGap{};
        size_t openingTicks{}, openingGaps{};
        std::string restoreDiagnostic,restoreError;
        bool cancelOpening{};
        Subscription viewInput, fileDrops;
        ProjectBrowser browser;
        std::filesystem::path preferences;
        std::string iniFilename;
        std::optional<OpenRequest> opening;
        std::optional<Project::Descriptor> pendingDescriptor;
        struct OpeningViewport;
        std::unique_ptr<OpeningViewport> progress;
        std::optional<BackgroundTask> openingFailure;
        void RenderOpeningViewport();
        void PrepareProjectPanels(bool editing);
        void PrepareHierarchy(Project::SceneDocument&);
        void DrawWorldSettings(bool editing);
        void DrawOpeningSettings(const Project::SceneDocument*);
        void DrawOpeningImage(unsigned slot);
        void DrawOpeningStatus();
        void UpdateOpeningTasks();
        void DrawOpeningOverlay();
        void TraceOpeningPresentation();
        std::chrono::steady_clock::time_point operationStart, lastLoadingFrame;
        std::string operationLabel;
        unsigned loadingStep{};
        bool layoutPrepared{}, resetLayout{}, confirmClose{}, closeRequested{}, quitAfterClose{}, showingBrowser{};
        int layoutVersion{};
        int uiScalePercent{};
        struct DisplaySettings {
            int overlay=1;
            bool vsync=true,profilerOpen=true,numpadCameraShortcuts=false;
            unsigned limit=60;
            bool lightIcons=true,cameraIcons=true,selectedBounds=true,allBounds=false,transform=true;
            int iconSize=32, colliderMode=0, pivotMode=0;
            bool hierarchy=true, properties=true, world=true, content=true, diagnostics=true, legacyTheme=false, bottomCollapsed=false;
            std::array<unsigned,3> bottomTabSelection{};
        } display;
        bool ownsTimings{},timingUnavailable{};
        bool openAppearance{};
        std::string appearanceError;
    };
}
