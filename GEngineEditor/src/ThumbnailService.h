#pragma once
#include "Project/ProjectAsset.h"
#include "Core/BackgroundTask.h"
#include "Project/ProjectEnvironment.h"
#include "Renderer/RenderFrame.h"
#include "Camera/CameraSnapshot.h"
#include <imgui/imgui.h>
#include <memory>
#include <functional>

namespace GEngine::Project { struct StagedAssetIntake; }
namespace GEngine::Asset {class AsyncUploadQueue;}
namespace GEngine {enum class EnvironmentPreview;struct EnvironmentFraming;class RenderTarget;}
namespace GEngine::Editor
{
    enum class AssetKind { Model, Material, Texture, Geometry, Environment, Light, Physics, Scene };
    inline constexpr std::array GeometryNames{"Box","Plane","Quad","Grid","Sphere","Cylinder","Cone","Capsule","Torus","Diamond"};
    const GeometryTemplates::Request& GeometryProvider(size_t index);

    struct AssetItem
    {
        Project::SceneAssetRef ref;
        AssetKind kind;
        std::string label;
        int provider{};
        std::string folder;
        std::string semantic;
        const Project::Descriptor* collection{}; // Installed catalogue or transient staged project.
        std::shared_ptr<Project::StagedAssetIntake> stageLease; // Pins the staged files while queued CPU/GPU work refers to them.
    };
    enum class StudioProfile { Neutral, Daylight, Dark, Geometry, Custom };
    enum class StudioBackground { Solid, Gradient, Skybox };
    struct StudioEnvironment {
        StudioProfile profile=StudioProfile::Neutral;
        StudioBackground background=StudioBackground::Gradient;
        Vec3f bottom{.215f,.235f,.26f},top{.44f,.465f,.50f},keyColor{1.f};
        float intensity=3.1f,yaw=28.f,elevation=38.f;
        Project::InstalledVisual sky=Project::InstalledVisual::CourtyardDay;
        bool floor=true,grid=false;
        Project::SceneAssetRef projectSky;
        float skyDegrees{},skyIntensity=1.f;
        bool operator==(const StudioEnvironment&) const = default;
    };
    StudioEnvironment StudioPreset(StudioProfile);
    struct MaterialStudioView {
        int geometry=4, pixels=512;
        float azimuth=.26f, elevation=.15f, distance=1.f;
        int width{}; // Zero retains the square material target.
        StudioEnvironment environment;
        bool operator==(const MaterialStudioView&) const = default;
    };
    struct ModelStudioView {
        MaterialStudioView camera{0,512,.45f,.19f,1.f};
        std::vector<unsigned char> visible, selected, framed; // Per imported node.
        int selectedMesh=-1, framedMesh=-1, isolatedMesh=-1;
        bool bounds{}, pivot{};
        bool collisionPage{};int collisionMode=2;
        Vec3f rootScale{1};std::vector<FrameDebugLine> colliderLines;
        Project::ModelDefaults materials; // Effective per-draw changes relative to the published model.
        std::vector<Project::ModelNodeEdit> poses;
        std::uint64_t session{},revision=1,bindingRevision=1;
    };
    void TraceEnvironmentSelection(const char* stage,const Project::SceneAssetRef&);
    class ThumbnailService
    {
    public:
        ThumbnailService(Project::SceneDocument&,const std::filesystem::path& cacheDirectory,size_t openingImageBytes=0);
        ThumbnailService(ThumbnailService&&) noexcept;
        Asset::AsyncUploadQueue* Queue() const;
        std::filesystem::path DerivedDirectory(const char* product) const;
        ~ThumbnailService();
        void Draw(const AssetItem&, ImVec2 minimum, ImVec2 maximum, bool priority=false,bool compact=false);
        bool DrawCached(const AssetItem&, ImVec2 minimum, ImVec2 maximum);
        Project::Result<bool> PrepareSky(const Project::SceneAssetRef&,std::shared_ptr<Project::PreparedEnvironment> prepared={});
        Project::Result<bool> PrepareOpeningSky(const Project::SceneAssetRef&,const ThumbnailService* active);
        void FlushReleasedSkies();
        void ReleaseSky(const Project::SceneAssetRef&,bool unpublished);
        const Project::EnvironmentRecord* SkyDetails(const Project::SceneAssetRef&) const;
        void RequestEnvironmentBake(const Project::SceneAssetRef&,Project::EnvironmentRecord,bool reimport,bool save=false);
        Project::Result<bool> PrepareSceneSky(Project::InstalledVisual);
        void PrioritizeEnvironment(const Project::SceneAssetRef&);
        void SupersedeSceneSky(const Project::SceneAssetRef&);
        void CancelEnvironmentBake(const Project::SceneAssetRef&,bool closing=false);
        bool EnvironmentPending(const Project::SceneAssetRef&) const;
        float EnvironmentProgress(const Project::SceneAssetRef&,std::string& status) const;
        Project::Result<void> DrawEnvironmentProduct(const Project::SceneAssetRef&,EnvironmentPreview,unsigned mip,float ev,ImVec2,ImVec2,
            const EnvironmentFraming* framing=nullptr,bool original=false);
        const char* OriginalPanoramaStatus() const;
        const char* EnvironmentCacheStatus(const Project::SceneAssetRef&) const;
        void DrawSkyFace(const Project::SceneAssetRef&,int face,ImVec2,ImVec2) const;
        void RenderSky(const AssetItem&,const MaterialStudioView&,MousePickFrameBuffer&,PointShadowFrameBuffer&,CascadeShadowFrameBuffer&);
        void DrawSky(const Project::SceneAssetRef&,ImVec2,ImVec2) const;
        std::string_view SkyStatus(const Project::SceneAssetRef&) const;
        size_t SkyFrames() const;
        void RenderDraft(const AssetItem&, const Project::MaterialRecord&, std::uint64_t draftRevision,
            const MaterialStudioView&, MousePickFrameBuffer&, PointShadowFrameBuffer&, CascadeShadowFrameBuffer&);
        void DrawDraft(ImVec2 minimum, ImVec2 maximum,const Project::SceneAssetRef* expected=nullptr) const;
        void CloseDraft();
        const std::string& DraftStatus() const;
        size_t DraftFrames() const;
        double DraftSubmitMs() const;
        const Project::MaterialRecord* PreparedMaterial(const Project::SceneAssetRef&) const;
        const Project::TextureRecord* PreparedTexture(const Project::SceneAssetRef&) const;
        std::optional<glm::ivec2> TextureExtent(const Project::SceneAssetRef&) const;
        void RequestModel(const AssetItem&);
        bool ReuseModel(const Project::ModelSettings&);
        void RenderModel(const AssetItem&,const ModelStudioView&,MousePickFrameBuffer&,PointShadowFrameBuffer&,CascadeShadowFrameBuffer&);
        void DrawModel(ImVec2 minimum,ImVec2 maximum,const Project::SceneAssetRef* expected=nullptr) const;
        void CloseModel();
        const std::string& ModelStatus() const;
        std::vector<BackgroundTask> ImportPreviewTasks(const AssetItem&) const;
        bool ImportPreviewActive(const Project::StagedAssetIntake&) const;
        size_t ModelFrames() const;
        double ModelSubmitMs() const;
        bool ScheduleAuthoring(std::function<void()> work,size_t reservation,bool inventory=false);
        bool ScheduleOpeningPrefetch(std::function<void()> work,size_t reservation);
        bool OpeningPrefetchAvailable();
        bool PromoteOpeningPrefetch();
        bool RetireScenePreview();
        void RecheckScenes();
        bool NeedsCapture() const;
        void CaptureScene(const RenderTarget&,const CameraSnapshotDesc&);
        void RefreshScene(const std::string& uri,bool saveCamera=false);
        const CameraSnapshotDesc* PreviewCamera() const;
        bool RecallRequested();
        bool SceneStale(const std::string& uri) const;
        bool DrainOpeningJobs(bool cancel);
        void FinishOpeningJobs();
        void Generate(MousePickFrameBuffer&,PointShadowFrameBuffer&,CascadeShadowFrameBuffer&,bool defer,bool environmentPreparing);
        void Invalidate(const Project::SceneAssetRef&,bool published=true);
        const Project::ModelCache::Published* Model(const Project::SceneAssetRef&) const;
        void Adopt(const Project::SceneAssetRef&);
        size_t Adoptions() const;
        void RetryFailedCard(const AssetItem&);
        const char* Error(const AssetItem&) const;
        std::optional<Asset::SamplerDesc> Sampler(const Project::SceneAssetRef&) const;
        bool CardsPending() const;
        size_t Entries() const;
        size_t RenderCount() const;
    private:
        void QueueRequest(const AssetItem&,bool priority,bool needResource=false);
        struct State;
        std::unique_ptr<State> state;
    };
}
