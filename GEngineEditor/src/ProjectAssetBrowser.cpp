#include "ProjectEditorHost.h"
#include "PreparationOverlay.h"
#include "../../GEngine/src/Core/OpeningTrace.h"
#include "Core/Utf8Path.h"
#include "Project/AssetIntake.h"
#include "Core/RuntimeAssets.h"
#include "ThumbnailService.h"
#include "../../GEngine/src/Renderer/EnvironmentProcessing.h"
#include "BrowserMetadataIndex.h"
#include "AssetReload.h"
#include "Core/Log.h"
#include "Core/GpuMemoryBudget.h"
#include "Physics/PhysicsSystem.h"
#include "GEngineEditorCore/EditorDesign.h"
#include <imgui/imgui_internal.h>
#include <imgui/imgui_stdlib.h>
#include <set>
#include <glad/glad.h>
#include <future>
#include "GEngineEditorCore/EditorWidgets.h"
#include "GEngineEditorCore/EditorViewport.h"
#include "Managers/AssetsManager.h"
#include "Renderer/FrameScheduler.h"
#include "Scene/_Entity.h"
#include "UI/FramebufferImage.h"
#include "UI/UICore.h"
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <bit>
#include <cfloat>
#include <variant>
#include <cstdlib>
#include <sdl2/SDL.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace GEngine::Editor
{
    namespace fs = std::filesystem;
    using namespace Project;
    namespace E = EditorCore;
    namespace
    {
        using Kind=AssetKind;
        using Item=AssetItem;
        enum class EnvironmentValue { None, Rotation, Brightness, Ibl, Exposure, Zoom };
        constexpr const char* EnvironmentDragTip="Drag to adjust. Alt-drag for fine control. Ctrl-click to type. Right-click to reset.";
        struct EnvironmentNumber
        {
            EnvironmentValue field{};
            float initial{},current{};
            int seen=-2;
            bool Active() const {return field!=EnvironmentValue::None && seen>=ImGui::GetFrameCount()-1;}
            // A returned value is the start of one completed edit. During a drag
            // the caller can show current without modifying the authored document.
            std::optional<float> Draw(EnvironmentValue which,const char* id,float& value,float speed,float low,float high,float reset,const char* format)
            {
                if(!Active())field=EnvironmentValue::None;
                const float before=value;
                if(field==which)value=current;
                const ImGuiID widget=ImGui::GetID(id);
                const bool changed=E::Numeric::Scalar(id,value,speed,E::Numeric::Closed(low,high),E::Numeric::Accept{},false,format,false);
                const bool active=ImGui::IsItemActive() || E::Numeric::state.editing==widget;
                if((active || changed) && field!=which){field=which;initial=before;}
                if(field==which){
                    seen=ImGui::GetFrameCount();current=value;
                    if(ImGui::IsKeyPressed(ImGuiKey_Escape,false)){
                        value=initial;field=EnvironmentValue::None;
                        if(ImGui::GetActiveID()==widget)ImGui::ClearActiveID();
                    }else if(!active){
                        field=EnvironmentValue::None;
                        if(value!=initial)return initial;
                    }
                }
                if(ImGui::BeginPopupContextItem()){
                    const bool useDefault=ImGui::MenuItem("Reset to default",nullptr,false,value!=reset);
                    ImGui::EndPopup();
                    if(useDefault){const float prior=value;value=reset;return prior;}
                }
                return {};
            }
        };
        namespace D=EditorCore::Design;
        constexpr std::array Labels{"Models","Materials","Textures","Basic Shapes","Environments","Lights","Physics Assets","Scenes"};
        constexpr auto ShapeFolder="Engine Content/Basic Shapes";
        constexpr std::array Types{"Model","Material","Texture","Geometry","Environment","Light","Physics assembly","Scene"};
        constexpr std::array Icons{D::Icon::Models,D::Icon::Materials,D::Icon::Textures,D::Icon::Geometry,D::Icon::Environments,D::Icon::Lights,D::Icon::Physics,D::Icon::Scenes};
        constexpr std::array Categories{Kind::Geometry,Kind::Model,Kind::Material,Kind::Texture,Kind::Environment,Kind::Light,Kind::Physics,Kind::Scene};
        constexpr std::array Extensions{".gemodel", ".gematerial", ".getexture", ".geenvironment"};
        constexpr Kind AssetType(IntakeType type){return type==IntakeType::Environment?Kind::Environment:static_cast<Kind>(type);}
        constexpr std::array Payloads{"GE_MODEL","GE_MATERIAL","GE_TEXTURE","GE_GEOMETRY","GE_ENV","GE_LIGHT","GE_ASSEMBLY","GE_SCENE"};
        constexpr std::array Slots{"Base Color","Normal","Metallic","Roughness","Ambient Occlusion","Emission"};
        constexpr std::array Roles{"Base color","Emission","Normal map","Scalar data","Packed ORM"};
        constexpr std::array Environments{"Day","Night","","","","Courtyard daylight","Courtyard night"};
        constexpr std::array Lights{"Directional","Point","Spot"};
        std::string Utf8(const fs::path& path)
        {
            const auto value=path.generic_u8string();
            return {value.begin(),value.end()};
        }
        template<class T> bool Check(const Result<T>& r,std::string& diagnostic)
        {
            if (!r) diagnostic=r.error().detail+" ("+Utf8(r.error().path)+")";
            return r.has_value();
        }
        template<class Enum, std::size_t N>
        bool Choice(const char* label, Enum& field, const std::array<const char*,N>& labels)
        {
            E::PropertyRow row(label);
            bool changed=false;
            const auto index=static_cast<std::size_t>(field);
            if (ImGui::BeginCombo("##value",index<N ? labels[index] : "Unknown")) {
                for (std::size_t i=0;i<N;++i)
                    if (ImGui::Selectable(labels[i],i==index)) {field=static_cast<Enum>(i); changed=true;}
                ImGui::EndCombo();
            }
            return changed;
        }
        bool EditTextureSampler(TextureRecord& texture,const SceneDocument& doc)
        {
            int source=texture.sampler ? 1 : 0;
            bool changed=Choice("Sampler source",source,std::array{"Inherit","Texture override"}) &&
                (source!=0)!=texture.sampler.has_value();
            if(changed){
                if(source)texture.sampler=texture.Sampling(doc.ViewSettings().anisotropy);
                else texture.sampler.reset();
            }
            if(!texture.sampler){
                E::ReadOnly("Filtering",texture.UsesWorldSampler()?"World texture quality":"Linear (no mipmaps)");
                return changed;
            }
            auto& sampler=*texture.sampler;
            constexpr std::array wraps{"Repeat","Mirror repeat","Clamp to edge","Clamp to border"};
            constexpr std::array filters{"Nearest","Linear"};
            changed|=Choice("Wrap U",sampler.wrapU,wraps);
            changed|=Choice("Wrap V",sampler.wrapV,wraps);
            if(sampler.wrapU==Asset::SamplerWrap::ClampToBorder || sampler.wrapV==Asset::SamplerWrap::ClampToBorder){
                changed|=E::Color3("Border color",sampler.borderColor.data());
                changed|=E::Number("Border alpha",sampler.borderColor[3],.01f,nullptr,E::Numeric::Closed(0.f,1.f));
            }
            changed|=Choice("Min filter",sampler.minFilter,filters);
            changed|=Choice("Mag filter",sampler.magFilter,filters);
            changed|=Choice("Mip filter",sampler.mipFilter,std::array{"None","Nearest","Linear"});
            changed|=Choice("Anisotropy",sampler.anisotropy,std::array{"Disabled","Clamp to device limit","Require exact"});
            if(sampler.anisotropy!=Asset::SamplerAnisotropy::Disabled){
                const auto bounds=sampler.anisotropy==Asset::SamplerAnisotropy::RequireExact ?
                    E::Numeric::Closed(1.f,doc.MaximumAnisotropy()) : E::Numeric::Bounds<float>{1.f};
                changed|=E::Number("Requested anisotropy",sampler.maxAnisotropy,.25f,nullptr,bounds);
            }
            return changed;
        }
    }

    struct ProjectContent::State
    {
        SceneDocument& doc;
        std::vector<Item> items;
        std::optional<Item> selected;
        std::variant<std::monostate,MaterialRecord,TextureRecord> draft;
        std::array<char,192> name{}, createName{};
        std::string diagnostic;
        bool dirty{}, refresh{true};
        int importSpace{}, typeFilter{-1};
        float tileWidth=112.f;
        bool descending{},listView{};
        std::array<char,128> search{};
        std::vector<std::string> history{"Assets"}, directories;
        std::map<std::string,std::vector<size_t>,std::less<>> children;
        std::uint64_t treeGeneration=~std::uint64_t{};
        enum class JobStage { Draft, Queued, Preparing, Review, Completed, Failed, Cancelled, Included, Verifying };
        enum class EditorPage { Scene, Model, Material, Import };
        struct WorkspaceOrigin {
            EditorPage page=EditorPage::Scene;
            SceneAssetRef asset;
            std::uint64_t session{};
            bool materialFromModel{};
        };
        struct FolderEntry {
            fs::path relative;
            std::optional<IntakeType> type;
            std::string note;
            std::uint64_t job{};
            std::vector<std::uint64_t> dependencyOwners;
            bool skipped{};
            JobStage stage=JobStage::Draft;
        };
        struct FolderImport {
            fs::path root;
            std::vector<FolderEntry> entries;
            struct Branch { std::map<std::string,Branch> folders;std::vector<size_t> files; } tree;
            using Task=std::packaged_task<Result<std::vector<FolderEntry>>()>;
            std::future<Result<std::vector<FolderEntry>>> future;
            size_t selected{};
        };
        struct ImportJob {
            WorkspaceOrigin returnTo;
            AssetIntakeRequest request;
            JobStage stage=JobStage::Draft;
            std::string origin,detail;
            unsigned meshRequests{},meshHits{};
            std::shared_ptr<std::atomic_bool> cancel=std::make_shared<std::atomic_bool>(false);
            using Task=std::packaged_task<Result<std::unique_ptr<StagedAssetIntake>>()>;
            std::shared_ptr<Task> pending;
            std::future<Result<void>> verification;
            bool verified{},returnWhenPublished{};
            std::future<Result<std::unique_ptr<StagedAssetIntake>>> future;
            std::shared_ptr<StagedAssetIntake> prepared;
            std::optional<Item> renderItem;
            std::optional<FolderImport> folder;
            std::uint64_t batch{};
            size_t batchIndex{};
            ModelStudioView modelView;
            bool mappingConfirmed{},includeBounds=true,imageFailed{},previewDetails{},cancelPreview{};
            int imageChannel{},viewFrame=-2;
            float imageZoom{};
            ImVec2 imagePan{};
            std::shared_ptr<void> reviewSkyLease; // Keep a validated, unpublished sky resident while another job is inspected.
            SceneAssetRef result;
            std::vector<fs::path> candidates;
            std::array<bool,6> ambiguous{};
            int face{},compactPane{};
            float previewYaw=3.14159265f,previewPitch{};
            bool reviewed{},allowRepeated{},inspectFace{};
            std::uint64_t serial{},includedWith{};
        };
        std::vector<ImportJob> jobs;
        std::vector<std::shared_ptr<StagedAssetIntake>> retiringImports;
        struct ReviewImage {
            GLuint name{};
            int rows{},channel=-1;
            bool complete{},failed{};
            ~ReviewImage(){if(name)glDeleteTextures(1,&name);}
            void Upload(const ModelImage&,int mode);
        };
        std::uint64_t imageOwner{};
        std::array<std::unique_ptr<ReviewImage>,33> reviewImages;
        std::vector<IntakeRecovery> recovery;
        std::future<std::vector<IntakeRecovery>> recoveryRead;
        std::future<Result<void>> recoveryRemoval;
        fs::path removingGroup;
        bool recoveryReadOnce{};
        void ResetReview(ImportJob&);
        void OpenFolder(const fs::path&);
        void PollFolder();
        void DrawFolder(ImportJob&,bool);
        void OpenTextureSet();
        void DrawImportStudio(ImportJob&);
        void DrawTextureInspector(ImportJob&);
        void RenderImport(MousePickFrameBuffer&,PointShadowFrameBuffer&,CascadeShadowFrameBuffer&);
        int currentJob=-1, dropFrame=-1;
        bool haveOwnedAssets{};
        std::uint64_t nextJob{};
        void ReleaseDependencies(ImportJob&);
        bool showIntake{},focusIntake{};
        int intakeNavigationFrame=-1;
        WorkspaceOrigin CurrentImportOrigin() const;
        void RestoreWorkspace(const WorkspaceOrigin&);
        void ShowJob(int index);
        void NavigateFromImport(EditorPage);
        void FinishImport(const ImportJob&);
        void ResumeImports();
        void MarkImportControl();
        void ImportNavigation();
        void DrawAssetImportForm(ImportJob&,bool);
        void DrawFaceSources(ImportJob&,const EnvironmentRecord*,bool);
        void DrawEnvironmentDraft(ImportJob&,const EnvironmentRecord*);
        void DrawEnvironmentSettings(ImportJob&,const EnvironmentRecord*,bool);
        ImVec2 dropMin{},dropMax{};
        ~State(){
            if (reload) FinishReload(TaskState::Canceled,"Project closed.");
            if(inventoryStop)inventoryStop->store(true);
            for(auto& j:jobs)j.cancel->store(true);
        }
        bool Writable() const {return history[historyAt]=="Assets" || history[historyAt].starts_with("Assets/");}
        std::string Destination(IntakeType type) const;
        void QueueFiles(const std::vector<fs::path>&);
        void NewMaterial(const Item* texture=nullptr);
        void CopyToProject(const Item&);
        void AddJob(ImportJob);
        void PollJobs();
        void Publish(ImportJob&);
        void DrawImport(bool editing);
        void DrawSources();
        void StartEnvironment();
        void AssignFaces(ImportJob&,const std::vector<fs::path>&,int slot=-1);
        void DrawEnvironmentJob(ImportJob&,bool);
        void OpenEnvironment(const Item&);
        void DrawEnvironmentWorkspace();
        void LeaveEnvironment();
        void DrawPublishedFace(int,const EnvironmentRecord*,ImVec2,ImVec2);
        void DrawEnvironmentDetails(const Item&,const EnvironmentRecord*);
        void DrawEnvironmentStrip(const EnvironmentRecord*,float);
        void EnvironmentViewer(const Item&,float height,ImportJob* draftJob=nullptr);
        void StudioSettings(StudioEnvironment&);
        const Item* ChooseSky(const SceneAssetRef&,int builtin,bool allowNone,bool& clear);
        const Item* CurrentSky(const SceneAssetRef&,int builtin);
        std::optional<Item> admittedSky;
        std::vector<Item> installedEnvironments;
        std::optional<Item> inspectedSky,pendingSky,requestedView;
        int scenePickerFrame=-1;
        WorkspaceOrigin skyOrigin;
        bool focusEnvironment{},compactSkyDetails{};
        MaterialStudioView skyView;
        EnvironmentPreview environmentMode=EnvironmentPreview::Panorama;
        int environmentMip{};
        float environmentEv{};
        EnvironmentNumber worldNumber,previewNumber;
        uint64_t worldNumberRevision{};
        struct PreviewEdit {EnvironmentValue field;float before,after;};
        std::vector<PreviewEdit> previewHistory;
        size_t previewCursor{};
        float& PreviewValue(EnvironmentValue);
        void PreviewControl(EnvironmentValue,const char*,float,float,float,float,const char*);
        EnvironmentFraming environmentFraming;
        bool originalPanorama{};
        std::optional<EnvironmentRecord> environmentDraft;
        std::string environmentMessage;
        int skyViewFrame=-2,envDropFrame=-2,inspectedFace=-1;
        const EntityRecord* SceneSky() const {
            const auto& entities=doc.Entities();
            const auto current=std::ranges::find_if(entities,[](const auto& entity){return entity.IsSky();});
            return current==entities.end()?nullptr:&*current;
        }
        void CancelSky();
        DropResult AssignSky(const Item&,bool useBackground,std::uint64_t&);
        DropResult PrepareSkyChoice(const Item&,bool useBackground,std::uint64_t&);
        bool pendingSkyBackground{};
        std::uint64_t pendingSkyRevision{},pendingSkyOwner{};
        std::optional<InstalledVisual> previousVisual;
        std::optional<SceneAssetRef> previousAsset;
        std::string skyError;
        std::optional<LocalLightingProbe> probeDraft,probeSource;
        SceneAssetRef requestedProbe;
        std::string probeError;
        Result<bool> PrepareProbe(const ThumbnailService* previous=nullptr);
        void DrawProbe(bool editing,std::string& message);
        ImRect envDropArea;
        std::array<ImRect,6> faceAreas{};
        std::array<fs::path,6> installedFaceFiles{};
        unsigned cubeLimit{};
        GLint imageLimit{};
        bool AddFolder();
        void OpenResult(ImportJob&,bool);
        struct CardPayload {std::uint64_t project,owner,id;};
        std::string selectedFolder;
        std::size_t historyAt{};
        std::shared_ptr<const StarterCollection> collection;
        std::map<std::string,size_t> installed;
        ThumbnailService thumbs;
        ProjectAssetWatch watch{doc.Project()};
        bool autoReload = true, reloadRedraw{};
        std::map<std::string, SceneAssetRef> changedAssets, unresolvedAssets;
        std::chrono::steady_clock::time_point quietUntil{};
        BackgroundTask reloadTask;
        std::vector<SceneAssetRef> retryAssets;
        bool retrySource{};
        std::optional<AssetReload::Source> ownModelSave;
        struct Reload {
            enum class Step { Read, Decode, Upload, Mesh, Bind, Programs, Verify, Commit };
            Step step = Step::Read;
            std::shared_ptr<AssetReload> work = std::make_shared<AssetReload>();
            std::future<Result<void>> result;
            std::optional<Asset::StagedRgbaUpload> upload;
            MaterialCache original, next;
            std::vector<Asset::TextureHandle> created;
            std::vector<std::pair<MaterialHandle,MaterialAuthoringDesc>> bindings;
            std::vector<SceneAssetRef> touched;
            std::set<std::string> detached;
            std::vector<Asset::TextureHandle> retire;
            size_t image{}, mesh{}, shader{}, transferred{}, hits{}, writes{};
            bool previewOnly{}, published{};
            unsigned retirementErrors{};
            uint64_t revision{};
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        };
        std::unique_ptr<Reload> reload;
        void BeginReload(std::vector<SceneAssetRef>, bool manual);
        void ReloadChanges();
        void FinishReload(TaskState,std::string);
        void PollReload(bool editing);
        Result<bool> AdvanceReload();
        Result<bool> UploadImage();
        Result<void> PlanBindings();
        Result<void> BindReload();
        Result<void> CommitReload();
        void CancelImport(ImportJob&);
        Item installedUse;
        static SceneAssetRef PortableRef(const Item& item){return item.collection?SceneAssetRef{item.ref.id,Descriptor::NativeUri(item.ref.uri)}:item.ref;}
        bool Use(const Item& item)
        {
            if(!item.collection)return true;
            const auto native=PortableRef(item);auto index=installed.find(native.uri);
            if(index==installed.end()){
                // Imported dependencies share the containing model's collection install group.
                for(auto it=installed.begin();it!=installed.end();++it){
                    if(it->first.ends_with(".gemodel") && native.uri.starts_with(it->first.substr(0,it->first.rfind('/')+1))){
                        index=it;break;
                    }
                }
                if(index==installed.end()){diagnostic="This collection entry is unavailable.";return false;}
            }
            if(!Check(UseCollectionAsset(*collection,collection->assets[index->second],doc.Project()),diagnostic))return false;
            installedUse=item;installedUse.ref=native;installedUse.collection=nullptr;installedUse.folder=Utf8(PathFromUtf8(native.uri.substr(10)).parent_path());
            refresh=true;
            return true;
        }
        std::optional<Asset::SamplerDesc> appliedSampler;
        std::uint64_t skyRevision=~std::uint64_t{},skyId{};
        std::map<std::string,fs::file_time_type> stamps;
        std::array<int,8> counts{};
        std::uint64_t generation{},listedGeneration{};
        std::map<std::string,size_t,std::less<>> byUri;
        std::uint64_t lookupGeneration=~std::uint64_t{};
        auto FindItem(const SceneAssetRef& ref){
            if(lookupGeneration!=generation){
                byUri.clear();
                for(size_t i=0;i<items.size();++i){
                    auto [entry,fresh]=byUri.try_emplace(items[i].ref.uri,i);
                    if(!fresh && items[entry->second].collection && !items[i].collection)entry->second=i;
                }
                lookupGeneration=generation;
            }
            auto i=byUri.find(ref.uri);
            return i!=byUri.end() && items[i->second].ref==ref?items.begin()+i->second:items.end();
        }
        auto SourceItem(const SceneAssetRef& ref,const Descriptor* source){
            auto i=FindItem(ref);if(i!=items.end() && i->collection==source)return i;
            return std::ranges::find_if(items,[&](const auto& it){return it.ref==ref && it.collection==source;});
        }
        std::string listedPath,listedQuery;
        int listedFilter=-1;bool listedDescending{};
        struct Entry{bool folder;size_t index;};
        std::vector<Entry> listing;
        void List(const std::string&);
        void Navigate(std::string folder) {
            if(folder.empty() || folder=="$")folder="Assets";
            if(history[historyAt]==folder)return;
            if(historyAt>=63){history.erase(history.begin());--historyAt;}
            history.resize(historyAt+1);history.push_back(std::move(folder));++historyAt;
            search.fill(0);selectedFolder.clear();
        }
        void IncludeModelDependencies();
        void Actions(bool editing);
        float CardHeight(float width) const;
        bool Card(const Item*,std::string_view folder,const char* title,const char* subtitle,D::Icon icon,float w,bool editing,bool frozen,
                  bool sceneDoubleClick=false);
        DropResult Place(const Item&,Vec3f,std::uint64_t&,bool dropped=false,const AssetPlacement& fit={});
        enum class ModelPage { Model, Materials, Collision, Dependencies };
        struct ModelRequest {Item item;std::vector<std::uint64_t> targets;bool instances{};ModelPage page=ModelPage::Model;bool quickFit{};};
        struct ColliderCandidate {
            CollisionShapeDesc shape;
            std::optional<ModelColliderFit> fit;
            std::vector<FrameDebugLine> outline;
            double milliseconds{};
            bool fitted{};
        };
        struct CollisionDraft {
            CollisionShapeDesc saved,input;
            std::optional<ModelColliderFit> savedFit,fit;
            ModelColliderFit settings;
            Vec3f scale{1};
            std::uint64_t revision{};
            std::optional<PhysicsBodyHandle> boundBody;
            std::vector<FrameDebugLine> savedOutline;
            std::uint64_t parent{};
            bool fitSourceEligible{};
            std::uintptr_t bodyIdentity{};
            std::uint64_t shapeRevision{};
            std::vector<ModelNodeEdit> poses;
            bool loaded{},dirty{},valid{},conflict{},manual{},generated{},published{};
            double milliseconds{};
            int mode=2;
            std::string status;
            using Task=std::packaged_task<Result<ColliderCandidate>()>;
            std::shared_ptr<Task> queued;
            std::future<Result<ColliderCandidate>> future;
            size_t reservation{};
        };
        struct ModelDocument {
            ModelRequest request;
            ModelDefaults saved,value;
            std::map<ModelSlotKey,std::optional<SceneAssetRef>> pending;
            std::vector<ModelDefaults> history, targetBindings;
            size_t cursor{};
            bool MaterialDirty() const{return request.instances?!pending.empty():saved!=value;}
            CollisionDraft collision;
            bool Dirty() const{return MaterialDirty() || collision.dirty;}
            std::vector<std::vector<unsigned>> children;
            std::vector<unsigned char> hidden,searchMatch;
            std::array<char,128> search{};
            struct Mesh {size_t vertices{},triangles{};LocalBounds bounds;bool uv{};};
            struct Slot {ModelSlotKey key;std::uint32_t sourceSlot;SceneAssetRef imported;std::string title;};
            Vec3f minimum{FLT_MAX},maximum{-FLT_MAX};
            int poseNode=-1;std::uint64_t poseRevision{};EditorTransformValue pose;Vec3f degrees{};
            std::vector<Mesh> meshes;
            std::vector<std::string> nodeLabels;
            std::vector<Slot> slots;
            std::vector<size_t> filtered;
            std::map<std::string,Item> dependencies;
            std::vector<SceneAssetRef> effectiveMaterials;
            std::vector<std::string> importedDependencies;
            size_t vertices{},triangles{},submitted{},slot{};
            struct BindingValue {SceneAssetRef ref;bool mixed{},mixedOwner{},overridden{},mapped{};};
            struct MaterialGroup {SceneAssetRef ref;bool mixed{};std::vector<size_t> draws;};
            std::vector<BindingValue> bindingValues;
            std::vector<MaterialGroup> groups;
            std::vector<size_t> scope;
            bool byNode{},compactDetails{};
            std::string dependency;
            ModelPage page=ModelPage::Model;
            int node=-1,mesh=-1;
            bool built{},isolate{},stale{},bindingConflict{};
            std::uint64_t sceneRevision=~std::uint64_t{};
            ModelStudioView view;
        };
        std::optional<ModelDocument> modelDoc;
        std::optional<ModelRequest> nextModel;
        bool modelWorkspace{},returnToModel{},closeModel{},releaseModel{};
        std::uint64_t modelGeneration{};
        std::string modelMessage;
        std::array<char,192> modelCopyName{};
        void OpenModelDoc(ModelRequest);
        bool LoadModelDoc(ModelRequest);
        bool CommitModel();
        void RevertModel();
        void FinishModelClose();
        void DrawModelWorkspace();
        void DrawModelHierarchy(ModelDocument&,const PreparedModel&);
        void DrawModelDetails(ModelDocument&,const ModelRecord&);
        void DrawModelSlots(ModelDocument&,const ModelRecord&);
        void UpdateModelSelection(ModelDocument&,const PreparedModel&,bool chooseSlot);
        void UpdateModelBindings(ModelDocument&);
        bool InspectModel(ModelDocument&,const ModelCache::Published&);
        const Item& BindingItem(ModelDocument&,const SceneAssetRef&);
        void StageModelSlots(ModelDocument&,std::optional<SceneAssetRef>);
        void IndexModelMaterials(ModelDocument&);
        void DrawModelList(ModelDocument&,const ModelRecord&);
        void DrawDependencyList(ModelDocument&);
        void DrawDependencyDetails(ModelDocument&);
        void DrawStudioViewport(ModelDocument&);
        void DrawCollisionDetails(ModelDocument&);
        void SyncCollision(ModelDocument&,bool reload=false);
        void PrepareCollision(ModelDocument&,bool fit);
        void PollCollision(ModelDocument&);
        bool ApplyCollision(ModelDocument&);
        void DrawModelPages(ModelDocument&,const ModelCache::Published&);
        State(SceneDocument& owner,ThumbnailService&& prepared,LibraryResult library) : doc(owner),thumbs(std::move(prepared))
        {
            for(int i=0;i<int(Environments.size());++i)if(*Environments[i] && InstalledVisualAvailable(static_cast<InstalledVisual>(i)))
                installedEnvironments.push_back({{0,std::string("engine://sky/")+Environments[i]},Kind::Environment,Environments[i],i,"Engine Content/Environments","Engine resource"});
            IncludeEngine(items,directories,installedEnvironments);
            const auto& project=owner.Project();
            if(owner.Untitled())
                history.front()=ShapeFolder;
            else if(!project.editor.startupFolder.empty())
                history.front()=project.editor.startupFolder.substr(10);
            else if(!project.editor.startupScene.empty() && project.startupScene.starts_with("project://Assets/"))
                history.front()=project.startupScene.substr(10,project.startupScene.rfind('/')-10);
            GLint limit{};glGetIntegerv(GL_MAX_CUBE_MAP_TEXTURE_SIZE,&limit);cubeLimit=unsigned(std::max(limit,0));
            glGetIntegerv(GL_MAX_TEXTURE_SIZE,&imageLimit);
            if(Check(library,diagnostic) && *library){
                (**library).source.installedView=true;
                collection=std::make_shared<const StarterCollection>(std::move(**library));
                for(size_t i=0;i<collection->assets.size();++i)
                    installed.emplace(collection->assets[i].ref.uri,i);
            }
        }
        struct AssetListing {
            std::vector<Item> items;
            std::vector<std::string> directories;
            std::map<std::string,fs::file_time_type> stamps;
            std::string diagnostic;
        };
        bool initialInventory=true;
        std::shared_ptr<std::atomic_bool> inventoryStop;
        struct InventoryWork;
        std::shared_ptr<InventoryWork> inventory;
        std::shared_ptr<std::packaged_task<bool()>> inventoryTask;
        std::future<bool> inventoryStep;
        struct FolderSnapshot {
            std::vector<std::string> directories;
            std::vector<Item> scenes;
        };
        std::future<FolderSnapshot> rootFolders,allFolders;
        struct DescriptorEntry {fs::path path;Kind kind;fs::file_time_type stamp;};
        static void Collect(const Descriptor& project,const fs::path& folder,AssetListing& listing,
                            std::vector<DescriptorEntry>* records,const std::atomic_bool* stop=nullptr,const fs::path* visited=nullptr)
        {
            auto& [next,directories,stamps,diagnostic]=listing;
            const auto root=project.Root();
            std::error_code e;
            if(!fs::is_directory(folder,e))return;
            const auto reparse=[](const fs::path& path){return (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)!=0;};
            if(reparse(folder)){listing.diagnostic="Linked asset folders are outside project discovery.";return;}
            for (fs::recursive_directory_iterator it(folder,e),end; it!=end && !e; it.increment(e)) {
                if(stop && stop->load(std::memory_order_relaxed))break;
                const auto& path=it->path();
                if (it->is_symlink(e)) {it.disable_recursion_pending();continue;}
                if (it->is_directory(e)) {
                    if(!records || (visited && path==*visited))it.disable_recursion_pending();
                    if(reparse(path)){it.disable_recursion_pending();continue;}
                    const auto name=path.filename();
                    // Generated Editor stores and internal study inputs have no browser cards.
                    if(Utf8(name).starts_with(".") || (path.parent_path()==root/"Assets" &&
                        (name=="Thumbnails-v1" || name=="DerivedTextures-v1" || name=="AssetIndex-v1" ||
                         name=="Research Artifacts"))){
                        it.disable_recursion_pending();continue;
                    }
                    std::error_code probe;
                    bool sourceFiles=false;
                    if(name=="Source" || name=="Sources" || name=="Images"){
                        // Imported packages often use an ID for the directory and a display
                        // name for the descriptor. Their raw inputs are private to the package.
                        for(fs::directory_iterator sibling(path.parent_path(),probe),last;
                            sibling!=last && !probe;sibling.increment(probe)){
                            const auto& descriptor=sibling->path();
                            const auto ext=descriptor.extension();
                            const bool namedPackage=descriptor.stem()==path.parent_path().filename();
                            if(((ext==".gemodel" && (name=="Source" || namedPackage)) ||
                                ((ext==".getexture" || ext==".geenvironment") && namedPackage)) &&
                                sibling->is_regular_file(probe)){
                                sourceFiles=true;break;
                            }
                        }
                    }
                    if (sourceFiles) it.disable_recursion_pending();
                    else if(!fs::is_regular_file(path/fs::path(name).concat(L".geenvironment"),probe))directories.push_back(Utf8(path.lexically_relative(root)));
                    continue;
                }
                if(path.extension()==".gescene"){
                    const auto uri="project://"+Utf8(path.lexically_relative(root));
                    stamps[uri]=it->last_write_time(e);
                    next.push_back({{0,uri},Kind::Scene,Utf8(path.stem()),0,
                        Utf8(path.parent_path().lexically_relative(root)),"Project scene"});
                    continue;
                }
                if(!records)continue;
                const auto kind=std::ranges::find(Extensions,Utf8(path.extension()));
                if(kind!=Extensions.end())records->push_back({path,AssetType(static_cast<IntakeType>(kind-Extensions.begin())),it->last_write_time(e)});
            }
            if(e)diagnostic=e.message();
        }
        static void ReadEntries(const Descriptor& project,AssetListing& listing,std::span<const DescriptorEntry> records,
                                BrowserMetadata::Index* index,const std::atomic_bool* stop=nullptr)
        {
            const auto root=project.Root();
            for(const auto& [path,kind,stamp]:records){
                if(stop && stop->load(std::memory_order_relaxed))break;
                const auto uri="project://"+Utf8(path.lexically_relative(root));
                Item item{{0,uri},kind,{}};
                std::optional<BrowserMetadata::StableDescriptor> locked;
                std::optional<BrowserMetadata::Digest> digest;
                if(index){locked.emplace(path);digest=locked->Fingerprint();}
                const auto* row=index?index->Find(uri,digest):nullptr;
                if(row && ((kind==Kind::Texture)!=(row->textureRole>=0)))row=nullptr;
                if(row && kind==Kind::Texture && !ResolveProjectUri(root,row->textureSource))row=nullptr;
                BrowserMetadata::Row decoded;
                if(row){
                    item.ref.id=row->id;item.label=row->label;
                    if(kind==Kind::Texture)item.semantic=Roles.at(row->textureRole);
                }else if(item.kind==Kind::Texture){
                    auto texture=ReadTexture(project,uri);if(!Check(texture,listing.diagnostic))continue;
                    item.ref.id=texture->id;item.label=texture->name;item.semantic=Roles.at(int(texture->role));
                    decoded.textureRole=int(texture->role);decoded.textureSource=texture->source;
                }else{
                    auto ref=InspectAsset(project,uri,&item.label);if(!Check(ref,listing.diagnostic))continue;item.ref=*ref;
                }
                if(item.label.empty())item.label=Utf8(path.stem());
                if(index && digest){
                    if(row)index->Keep(uri,*row,true);
                    else{decoded.digest=*digest;decoded.label=item.label;decoded.id=item.ref.id;index->Keep(uri,decoded,false);}
                }
                item.folder=Utf8(path.parent_path().lexically_relative(root));
                if(item.kind==Kind::Environment){item.semantic="LDR cubemap";if(path.parent_path().filename()==path.stem())item.folder=Utf8(path.parent_path().parent_path().lexically_relative(root));}
                listing.stamps[uri]=stamp;listing.items.push_back(std::move(item));
            }
        }
        static void Discover(const Descriptor& project,const fs::path& folder,AssetListing& listing)
        {
            std::vector<DescriptorEntry> records;
            Collect(project,folder,listing,&records);
            ReadEntries(project,listing,records,nullptr);
        }
        struct ModelPlacement {
            Item item;
            Vec3f position;
            AssetPlacement fit;
            std::uint64_t revision;
            std::future<AssetListing> install;
            std::shared_ptr<std::packaged_task<AssetListing()>> installation;
            bool cancelled{},cancelledByUser{},viewportDrop{},selectOnPublish=true;
        };
        std::optional<ModelPlacement> placing;
        struct InventoryWork {
            Descriptor project;
            std::shared_ptr<std::atomic_bool> stop;
            std::promise<FolderSnapshot> roots,tree;
            AssetListing listing;
            std::vector<DescriptorEntry> records;
            std::optional<BrowserMetadata::Index> index;
            size_t cursor{};
            bool foldersComplete{},untitled{};
            std::shared_ptr<const StarterCollection> collection;
            std::vector<Item> environments;
            std::chrono::steady_clock::time_point started;

            void DiscoverFolders()
            {
                started=std::chrono::steady_clock::now();
                const auto assets=project.Root()/"Assets";
                const auto legacy=project.Root()/"Scenes";
                std::error_code ec;
                AssetListing quick;
                Collect(project,assets,quick,nullptr,stop.get());
                if(std::ranges::contains(quick.directories,"Assets/Scenes"))Collect(project,assets/"Scenes",quick,nullptr,stop.get());
                const bool hasLegacy=fs::is_directory(legacy,ec);
                if(hasLegacy){
                    quick.directories.emplace_back("Scenes");Collect(project,legacy,quick,nullptr,stop.get());
                }
                // Project environments are actionable as soon as their descriptors validate.
                // Traverse their standard directory once, before the rest of the project.
                Collect(project,assets/"Environments",listing,&records,stop.get());
                index.emplace(project);
                const auto first=std::partition(records.begin(),records.end(),[](const auto& e){return e.kind==Kind::Environment;});
                cursor=std::min<size_t>(first-records.begin(),batchSize);
                ReadEntries(project,listing,std::span<const DescriptorEntry>(records).first(cursor),&*index,stop.get());
                quick.items.insert(quick.items.end(),listing.items.begin(),listing.items.end());
                roots.set_value({std::move(quick.directories),std::move(quick.items)});
            }

            static constexpr size_t batchSize=64;
            void DiscoverRemainingFolders()
            {
                const auto assets=project.Root()/"Assets",legacy=project.Root()/"Scenes";
                const auto visited=assets/"Environments";
                std::error_code ec;
                Collect(project,assets,listing,&records,stop.get(),&visited);
                const bool hasLegacy=fs::is_directory(legacy,ec);
                if(hasLegacy){
                    listing.directories.emplace_back("Scenes");Collect(project,legacy,listing,&records,stop.get());
                }
                std::string catalogUri;
                if(auto recipes=AssemblyRecipeCatalog(project,&catalogUri);Check(recipes,listing.diagnostic)){
                    int order=0;
                    const auto folder=catalogUri.substr(10,catalogUri.rfind('/')-10);
                    for(auto& recipe:*recipes)
                        listing.items.push_back({{recipe.id,catalogUri+"#"+FormatId(recipe.id)},Kind::Physics,
                            std::move(recipe.name),order++,folder,"Assembly recipe"});
                }
                tree.set_value({listing.directories,listing.items});
            }

            // Sort the complete immutable catalogue and release the parsing
            // scratch on the inventory worker. No live Editor state or GL
            // objects participate. The owner retains the collection whose
            // descriptor is referenced by the installed entries.
            void FinishListing()
            {
                index.reset();
                records.clear();
                auto& directories=listing.directories;
                auto& next=listing.items;
                directories.emplace_back("Assets");
                if(collection){
                    std::set<std::string> folders;
                    for(const auto& asset:collection->assets){
                        const auto physical=PathFromUtf8(asset.ref.uri.substr(10));
                        auto kind=physical.extension()==".gemodel"?Kind::Model:physical.extension()==".getexture"?Kind::Texture:Kind::Material;
                        auto relative=physical.parent_path();
                        if(kind!=Kind::Texture)relative=relative.parent_path();
                        fs::path path=fs::path("Installed Collections")/"StarterAssetLibrary"/relative;
                        const auto folder=Utf8(path);
                        for(;!path.empty();path=path.parent_path())folders.insert(Utf8(path));
                        next.push_back({{asset.ref.id,Descriptor::CollectionUri(asset.ref.uri)},kind,asset.title,0,folder,"Installed collection",&collection->source});
                    }
                    directories.insert(directories.end(),folders.begin(),folders.end());
                }
                if(!untitled && std::ranges::none_of(next,[&](const auto& asset){return asset.ref.uri==project.startupScene;})){
                    const auto scenePath=PathFromUtf8(project.startupScene.substr(10));
                    next.push_back({{0,project.startupScene},Kind::Scene,Utf8(scenePath.stem()),0,Utf8(scenePath.parent_path()),"Project scene"});
                }
                IncludeEngine(next,directories,environments);
            }

            bool Advance()
            {
                if(!index){
                    DiscoverFolders();
                    return stop->load(std::memory_order_relaxed);
                }
                if(!foldersComplete){
                    DiscoverRemainingFolders();foldersComplete=true;
                    if(stop->load(std::memory_order_relaxed))return true;
                }
                // Release the shared worker between batches so a visible card or explicit
                // asset open never queues behind the entire project's descriptor inventory.
                const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(2);
                do {
                    auto batch=std::span<const DescriptorEntry>(records).subspan(cursor);
                    batch=batch.first(std::min(batchSize,batch.size()));
                    ReadEntries(project,listing,batch,&*index,stop.get());
                    if(stop->load(std::memory_order_relaxed))return true;
                    cursor+=batch.size();
                } while(cursor<records.size() && std::chrono::steady_clock::now()<deadline);
                if(cursor<records.size())return false;
                index->Complete();
                if(const auto* path=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")){
                    std::ofstream log(PathFromUtf8(path),std::ios::app);
                    log<<"index,"<<index->hits<<','<<index->parsed<<','<<records.size()<<','
                       <<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<'\n';
                }
                if(!stop->load(std::memory_order_relaxed))FinishListing();
                return true;
            }
        };
        // Engine providers are available before the project inventory worker
        // finishes. Use the same cards in the partial and final listings.
        static void IncludeEngine(std::vector<Item>& next,std::vector<std::string>& directories,
                                  const std::vector<Item>& environments)
        {
            for(auto folder:{"Engine Content",ShapeFolder,"Engine Content/Materials","Engine Content/Environments","Engine Content/Lights","Installed Collections"})
                directories.emplace_back(folder);
            for(int i=0;i<int(GeometryNames.size());++i){
                const auto* name=GeometryNames[i];
                next.push_back({{0,std::string("engine://geometry/")+name},Kind::Geometry,i==0?"Cube":name,i,ShapeFolder,"Engine resource"});
            }
            for(int i=0;i<int(Lights.size());++i)
                next.push_back({{0,std::string("engine://light/")+Lights[i]},Kind::Light,Lights[i],i,"Engine Content/Lights","Engine resource"});
            next.push_back({{0,"engine://materials/default"},Kind::Material,"Default surface",0,"Engine Content/Materials","Engine resource"});
            next.insert(next.end(),environments.begin(),environments.end());
            std::ranges::sort(next,{},&Item::label);
            std::ranges::sort(directories);
            directories.erase(std::unique(directories.begin(),directories.end()),directories.end());
        }
        void ShowFolders(std::future<FolderSnapshot>& pending)
        {
            if(!pending.valid() || pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            auto partial=pending.get();
            if(!initialInventory || refresh)return;
            directories=std::move(partial.directories);directories.emplace_back("Assets");
            items=std::move(partial.scenes);
            IncludeEngine(items,directories,installedEnvironments);
            ++generation;
        }
        void Refresh()
        {
            if(!refresh && !inventory)return;
            if(!inventory){
                inventoryStop=std::make_shared<std::atomic_bool>(false);
                inventory=std::make_shared<InventoryWork>();
                inventory->project=doc.Project();inventory->stop=inventoryStop;
                inventory->untitled=doc.Untitled();
                inventory->environments=installedEnvironments;
                inventory->collection=collection;
                rootFolders=inventory->roots.get_future();allFolders=inventory->tree.get_future();
                refresh=false;
            }
            if(refresh)inventoryStop->store(true,std::memory_order_relaxed);
            if(!inventoryStep.valid()){
                inventoryTask=std::make_shared<std::packaged_task<bool()>>([work=inventory]{return work->Advance();});
                inventoryStep=inventoryTask->get_future();
            }
            if(inventoryTask && thumbs.ScheduleAuthoring([task=inventoryTask]{(*task)();},DefaultModelRequestBytes,true))
                inventoryTask.reset();
            ShowFolders(rootFolders);ShowFolders(allFolders);
            if(inventoryStep.wait_for(std::chrono::seconds(0))!=std::future_status::ready || !inventoryStep.get())return;
            // A Save As can change which scene needs an explicit entry.
            if(inventory->untitled!=doc.Untitled() || inventory->project.startupScene!=doc.Project().startupScene)refresh=true;
            auto listing=std::move(inventory->listing);
            inventory.reset();inventoryStop.reset();
            // An asset changed during discovery. Keep the old catalogue until its replacement is ready.
            if(refresh)return;
            initialInventory=false;
            auto& next=listing.items;
            if(!listing.diagnostic.empty())diagnostic=listing.diagnostic;
            if(!stamps.empty())for(const auto& item:next){
                const auto before=stamps.find(item.ref.uri);
                if(before==stamps.end())continue;
                const auto now=listing.stamps.find(item.ref.uri);
                if(now!=listing.stamps.end() && before->second!=now->second){thumbs.Invalidate(item.ref,false);textureInfo.erase(item.ref.uri);}
            }
            stamps=std::move(listing.stamps);directories=std::move(listing.directories);
            items.swap(next);counts.fill(0);
            for(const auto& item:items)
                if(item.semantic!="Project copy")++counts[int(item.kind)];
            haveOwnedAssets=std::ranges::any_of(items,[](const auto& i){return !i.collection && i.ref.id && (i.kind<=Kind::Texture || i.kind==Kind::Environment);});
            ++generation;
            IncludeModelDependencies();
            if(selected && !dirty){
                auto i=std::ranges::find_if(items,[&](const auto& a){return a.ref==selected->ref && a.collection==selected->collection;});
                if(i==items.end())selected.reset();else if(i->label!=selected->label)Select(*i);
            }
        }
        void Select(const Item& item)
        {
            if (dirty) {diagnostic="Save or revert the current asset edit first.";return;}
            std::variant<std::monostate,MaterialRecord,TextureRecord> next;
            std::string title=item.label;
            const auto& source=item.collection?*item.collection:doc.Project();
            if (item.kind==Kind::Material && item.ref.id) {
                auto m=ReadMaterial(source,item.ref.uri);
                if (!Check(m,diagnostic)) return;
                title=m->name; next=std::move(*m);
            } else if (item.kind==Kind::Texture) {
                auto t=ReadTexture(source,item.ref.uri);
                if (!Check(t,diagnostic)) return;
                title=t->name; next=std::move(*t);
            }
            selected=item; draft=std::move(next); name.fill(0);
            std::copy_n(title.data(),std::min(title.size(),name.size()-1),name.begin());
            diagnostic.clear(); appliedSampler.reset();
        }
        void TextureChanged(const SceneAssetRef& ref,const TextureRecord& texture)
        {
            auto item=FindItem(ref);
            if(item==items.end() || item->label!=texture.name || item->semantic!=Roles.at(int(texture.role)))
                refresh=true;
            if(auto file=ResolveProjectUri(doc.Project().Root(),ref.uri)){
                std::error_code error;
                auto stamp=fs::last_write_time(*file,error);
                if(!error)stamps[ref.uri]=stamp;
            }
            textureInfo.erase(ref.uri);
            thumbs.Invalidate(ref);
        }
        bool Save()
        {
            if(!selected || selected->collection || !selected->ref.id){diagnostic="This asset is read-only.";return false;}
            auto* texture=std::get_if<TextureRecord>(&draft);
            if(!texture){diagnostic="No texture draft is selected.";return false;}
            thumbs.Adopt(selected->ref);texture->name=name.data();
            if(!Check(doc.ApplyTexture(selected->ref.uri,*texture),diagnostic))return false;
            TextureChanged(selected->ref,*texture);
            dirty=false;selected->label=texture->name;diagnostic="Asset saved.";
            return true;
        }
        const Item* Payload(Kind kind,bool install=true)
        {
            const auto* payload=ImGui::AcceptDragDropPayload(Payloads[int(kind)]);
            if(!payload || payload->DataSize!=sizeof(CardPayload))return nullptr;
            const auto data=*static_cast<const CardPayload*>(payload->Data);
            if(data.project!=doc.Project().id)return nullptr;
            const auto i=std::ranges::find_if(items,[&](const auto& a){return a.kind==kind && a.ref.id==data.id && (a.collection?a.collection->id:doc.Project().id)==data.owner;});
            if(i==items.end())return nullptr;
            if(install && i->collection && kind!=Kind::Model){if(!Use(*i))return nullptr;return &installedUse;}
            return &*i;
        }
        std::uint64_t AddModel(const Item& model,Vec3f position,const AssetPlacement& fit)
        {
            thumbs.Adopt(model.ref);
            EntityRecord record; record.name=model.label;
            record.transform.translation=position;
            record.model.emplace().asset=model.ref;
            if(fit){
                auto& cache=doc.ModelAssets();auto published=cache.models.find(model.ref.uri);
                if(published==cache.models.end()){diagnostic="Model resources are unavailable.";return 0;}
                const auto& source=published->second.record.model;
                std::vector<Mat4> nodes;nodes.reserve(source.nodes.size());
                std::vector<E::PlacementBox> boxes;
                for(const auto& node:source.nodes){
                    const auto& t=node.transform;
                    const Mat4 world=(node.parent?nodes.at(*node.parent):Mat4(1))*glm::translate(Mat4(1),t.translation)*glm::mat4_cast(t.rotation)*glm::scale(Mat4(1),t.scale);
                    nodes.push_back(world);
                    for(auto i:node.meshes){
                        auto geo=doc.Resources().GeometrySource(published->second.meshes.at(i));
                        if(!geo){diagnostic=DescribeSceneResourceError(geo.error());return 0;}
                        const auto& b=geo->geometry.bounds;
                        if(!b.empty)boxes.push_back(E::PlacementBox::From(b).Transformed(world));
                    }
                }
                if(boxes.empty()){diagnostic="The model has no placement bounds.";return 0;}
                if(!fit(record.transform,boxes,diagnostic))return 0;
            }
            auto created=doc.Create(std::move(record));
            return Check(created,diagnostic)?*created:0;
        }
        struct MaterialDocument {
            Item item;
            MaterialRecord saved, value;
            std::vector<MaterialRecord> history;
            size_t cursor{};
            bool dirty{},gesture{};
            void FinishEdit(){
                if(!std::exchange(gesture,false) || value==history[cursor])return;
                history.resize(cursor+1);
                if(history.size()==64)history.erase(history.begin());
                history.push_back(value);cursor=history.size()-1;
            }
        };
        std::optional<MaterialDocument> material;
        MaterialStudioView studioView;
        StudioEnvironment modelEnvironment;
        std::optional<Item> nextMaterial;
        bool workspace{},closeMaterial{},releaseStudio{},focusBrowser{},referencesOpen=true;
        std::uint64_t draftRevision=1;
        std::array<char,192> copyName{};
        std::string materialMessage;
        void OpenMaterial(const Item&);
        bool LoadMaterial(const Item&);
        void LeaveMaterial();
        bool SaveMaterial();
        void RevertMaterial();
        void Browse(const Item&);
        void DrawWorkspace();
        void ReferencedTextures();
        struct RelatedView {
            SceneAssetRef origin;
            bool reverse{};
            std::string label;
            std::vector<SceneAssetRef> members;
            std::optional<std::uint64_t> indexed;
            const Descriptor* owner{};
        };
        std::map<std::string,RelatedView> related;
        struct Links { fs::file_time_type stamp{}; std::vector<SceneAssetRef> textures; std::string error; };
        using LinkIndex=std::map<std::string,Links>;
        LinkIndex links;
        std::future<LinkIndex> linkRead;
        std::shared_ptr<std::packaged_task<LinkIndex()>> queuedLinks;
        std::uint64_t linkGeneration{}, requestedGeneration{};
        std::string linkError;
        std::map<std::string,TextureRecord> textureInfo;
        std::array<char,96> textureSearch{};
        std::string shelfQuery;
        std::uint64_t shelfGeneration=~std::uint64_t{};
        std::vector<size_t> shelfItems;
        bool textureShelf{};
        void ShowRelationships(const Item&,bool reverse);
        void UpdateUsedBy(RelatedView&);
        const TextureRecord* TextureMetadata(const Item&);
        void TextureFacts(const Item&);
        void MaterialEditor(MaterialRecord&,bool& dirty);
        void TextureEditor(TextureRecord&);
        void RegisterMaterial(const SceneAssetRef& ref,const std::string& title){
            Item item{ref,Kind::Material,title,0,"Assets/Materials"};
            if(FindItem(ref)==items.end()){
                items.push_back(std::move(item));++counts[int(Kind::Material)];++generation;
            }
            refresh=true;
        }
        void EditBinding(const SceneAssetRef&);
        std::optional<SceneAssetRef> MaterialPicker(const char* label,const SceneAssetRef&);
        std::optional<SceneAssetRef> CloneForSlot(const SceneAssetRef&,std::string& message);
    };

#include "StudioSettings.inl"
#include "MaterialWorkspace.inl"
#include "ColliderFields.inl"
#include "ModelWorkspace.inl"

    std::vector<fs::path> ProjectContent::InstalledLibraryRoots()
    {
        std::vector<fs::path> roots;
        if(const auto* dir=SDL_getenv("GENGINE_STARTER_LIBRARY");dir && *dir)roots.emplace_back(PathFromUtf8(dir));
        if(char* exe=SDL_GetBasePath()){
            roots.emplace_back(PathFromUtf8(exe).parent_path().parent_path()/"Collections"/"StarterAssetLibrary");
            SDL_free(exe);
        }
        roots.emplace_back("C:/dev/GEngineAssetLibrary/StarterAssetLibrary");
        return roots;
    }
    ProjectContent::LibraryResult ProjectContent::ReadInstalledLibrary(const std::vector<fs::path>& roots)
    {
        for(const auto& root:roots){
            std::error_code ec;
            if(!fs::is_regular_file(root/"AssetManifest.json",ec))continue;
            auto read=ReadStarterCollection(root);
            if(!read)return std::unexpected(read.error());
            return std::make_unique<StarterCollection>(std::move(*read));
        }
        return nullptr;
    }
    ProjectContent::ProjectContent(SceneDocument& doc,ThumbnailService&& prepared,LibraryResult library)
        : state(std::make_unique<State>(doc,std::move(prepared),std::move(library))) {}
    ProjectContent::~ProjectContent()=default;
    bool ProjectContent::Dirty() const { return state->dirty; }
    void ProjectContent::ReadThumbnailStats(size_t& resident,size_t& generated,size_t& adopted) const
    {
        resident=state->thumbs.Entries();generated=state->thumbs.RenderCount();adopted=state->thumbs.Adoptions();
    }
    bool ProjectContent::ScheduleAuthoring(std::function<void()> work,size_t reservation)
    {
        return state->thumbs.ScheduleAuthoring(std::move(work),reservation);
    }
    bool ProjectContent::AwaitingViewportDrop() const
    {
        const auto& request=state->placing;
        return request && request->viewportDrop && request->selectOnPublish && !request->cancelled;
    }
    std::uint64_t ProjectContent::CompletePlacement(bool editing,bool keepDropOwnership,bool cancelDrop,std::string& message)
    {
        auto& s=*state;if(!s.placing)return 0;
        auto& request=*s.placing;
        if(request.viewportDrop) {
            request.selectOnPublish&=keepDropOwnership;
            request.cancelledByUser|=cancelDrop;
        }
        request.cancelled|=request.cancelledByUser || !editing || s.dirty || request.revision!=s.doc.Revision();
        const auto finishCancellation=[&]{
            s.diagnostic.clear();
            message=request.cancelledByUser?"Model placement cancelled.":"Model placement cancelled because the editing context changed.";
            s.placing.reset();
        };
        if(request.item.collection){
            if(!request.install.valid()){
                if(request.cancelled){finishCancellation();return 0;}
                if(!request.installation){
                const auto entry=s.collection->assets.at(s.installed.at(State::PortableRef(request.item).uri));
                request.installation=std::make_shared<std::packaged_task<State::AssetListing()>>(
                    [library=StarterCollection{*request.item.collection,{}},entry,project=s.doc.Project()] {
                        State::AssetListing list;
                        if(!Check(UseCollectionAsset(library,entry,project),list.diagnostic))return list;
                        for(const auto& group:entry.groups){
                            auto folder=ResolveProjectUri(project.Root(),group);
                            if(!Check(folder,list.diagnostic))break;
                            State::Discover(project,*folder,list);
                            for(auto p=folder->lexically_relative(project.Root());!p.empty();p=p.parent_path())
                                list.directories.push_back(Utf8(p));
                        }
                        return list;
                    });
                }
                if(s.thumbs.ScheduleAuthoring([task=request.installation]{(*task)();},1024*1024)){
                    request.install=request.installation->get_future();request.installation.reset();
                }
                return 0;
            }
            if(request.install.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return 0;
            try {
                auto added=request.install.get();
                if(!added.diagnostic.empty()){message=std::move(added.diagnostic);s.placing.reset();return 0;}
                for(auto& item:added.items){
                    auto present=s.stamps.contains(item.ref.uri);
                    if(!present){++s.counts[int(item.kind)];s.items.push_back(std::move(item));}
                }
                s.haveOwnedAssets=true;s.stamps.merge(added.stamps);
                for(auto& dir:added.directories)if(std::ranges::find(s.directories,dir)==s.directories.end())s.directories.push_back(std::move(dir));
                std::ranges::sort(s.directories);std::ranges::sort(s.items,{},&Item::label);++s.generation;
                request.item.ref=State::PortableRef(request.item);request.item.collection=nullptr;
            } catch(const std::exception& e){message=e.what();s.placing.reset();return 0;}
        }
        if(request.cancelled){finishCancellation();return 0;}
        if(!s.thumbs.Model(request.item.ref)){
            if(const char* error=s.thumbs.Error(request.item);*error){message=error;s.placing.reset();return 0;}
            s.thumbs.RequestModel(request.item);return 0;
        }
        s.diagnostic.clear();const auto id=s.AddModel(request.item,request.position,request.fit);
        message=s.diagnostic.empty()?"Placed "+request.item.label:std::exchange(s.diagnostic,{});
        const bool select=request.selectOnPublish;
        s.placing.reset();
        return select?id:0;
    }
    void ProjectContent::RefreshAfterHistory(const std::string& changedTextureUri)
    {
        auto& s=*state;
        if(!changedTextureUri.empty()){
            auto restored=ReadTexture(s.doc.Project(),changedTextureUri);
            if(Check(restored,s.diagnostic))s.TextureChanged({restored->id,changedTextureUri},*restored);
            else s.refresh=true;
        }else s.refresh=true;
        if (s.dirty) {s.diagnostic="The asset changed. Revert this draft before editing the stored revision.";return;}
        if (s.selected) {auto item=*s.selected; s.Select(item);}
        if(s.material && !s.material->dirty && !s.material->item.collection && s.material->item.ref.id){
            const bool visible=s.workspace;auto item=s.material->item;
            auto restored=ReadMaterial(s.doc.Project(),item.ref.uri);
            if(restored && *restored!=s.material->saved)s.LoadMaterial(item);
            s.workspace=visible;
        }
    }
    bool ProjectContent::SaveChanges(std::string& message,bool includeMaterialDraft)
    {
        if(Dirty() && !state->Save()){message=state->diagnostic;return false;}
        if(includeMaterialDraft && state->modelDoc && state->modelDoc->Dirty() && !state->CommitModel()){message=state->modelMessage;return false;}
        if(includeMaterialDraft && state->material && state->material->dirty && !state->SaveMaterial()){message=state->materialMessage;return false;}
        return true;
    }
    bool ProjectContent::SceneDragActive() const
    {
        const auto* payload=ImGui::GetDragDropPayload();
        return payload && payload->IsDataType(Payloads[int(Kind::Scene)]);
    }
    std::string ProjectContent::AcceptSceneDrop(std::string& message) const
    {
        // This target is exclusive to scene cards. A fast release may be the
        // first frame over it, before ImGui has a previous target ID.
        const auto* payload=ImGui::AcceptDragDropPayload(Payloads[int(Kind::Scene)],ImGuiDragDropFlags_AcceptBeforeDelivery);
        if(!payload || !ImGui::IsMouseReleased(ImGuiMouseButton_Left))return {};
        if(payload->DataSize<=0){message="Invalid scene card. Refresh Project Assets.";return {};}
        const auto owner=FormatId(state->doc.Project().id)+"/";
        std::string_view data(static_cast<const char*>(payload->Data),size_t(payload->DataSize));
        if(!data.starts_with(owner)){message="Open the project that owns this scene first.";return {};}
        data.remove_prefix(owner.size());
        const auto card=std::ranges::find_if(state->items,[&](const auto& item){return item.kind==Kind::Scene && item.ref.uri==data;});
        if(card==state->items.end()){message="Scene no longer listed. Refresh Project Assets.";return {};}
        if(card->ref.uri==state->doc.Project().startupScene){message="This scene is already open.";return {};}
        return card->ref.uri;
    }
    ThumbnailService& ProjectContent::Thumbnails(){return state->thumbs;}
    void ProjectContent::SceneSaved(bool newFile)
    {
        auto& s=*state;
        if(newFile){
            s.refresh=true;
            s.Navigate("Assets/Scenes");
            s.typeFilter=-1;
            s.search.fill(0);
            s.thumbs.RecheckScenes();
        }
        s.thumbs.Invalidate({0,s.doc.Project().startupScene});
    }
    void ProjectContent::ClearSelection()
    {
        if (!state->dirty) state->selected.reset();
    }
#include "AssetImport.inl"
#include "AssetReload.inl"
#include "EnvironmentImport.inl"

    ProjectContent::DropResult ProjectContent::State::Place(const Item& item,Vec3f pos,std::uint64_t& active,bool dropped,const AssetPlacement& fit)
    {
        if(item.kind==Kind::Model){
            if(item.collection){auto local=FindItem(PortableRef(item));if(local!=items.end() && !local->collection)return Place(*local,pos,active,dropped,fit);}
            if(placing){diagnostic="Finishing the previous model placement.";return DropResult::None;}
            if(!item.collection && thumbs.Model(item.ref)){
                if(auto id=AddModel(item,pos,fit)){active=id;selected.reset();return DropResult::Accepted;}
                return DropResult::None;
            }
            placing.emplace(ModelPlacement{item,pos,fit,doc.Revision()});
            placing->viewportDrop=dropped;
            diagnostic="Preparing "+item.label+" for placement...";
            return DropResult::Deferred;
        }
        if(item.kind==Kind::Physics){
            auto result=doc.PlaceAssembly(item.label,pos);
            if(Check(result,diagnostic)){active=*result;selected.reset();return DropResult::Accepted;}
            return DropResult::None;
        }
        EntityRecord record;record.name=item.label;record.transform.translation=pos;
        if(item.kind==Kind::Geometry){
            const auto& geometry=GeometryProvider(item.provider);record.mesh.emplace().geometry=geometry;
            if(dropped){
                auto mesh=doc.Resources().PublishGeometry(geometry);
                if(!mesh){diagnostic=DescribeSceneResourceError(mesh.error());return DropResult::None;}
                auto source=doc.Resources().GeometrySource(*mesh);
                if(!source){diagnostic=DescribeSceneResourceError(source.error());return DropResult::None;}
                if(!source->geometry.bounds.empty){
                    const std::array bounds{E::PlacementBox::From(source->geometry.bounds)};
                    if(fit){if(!fit(record.transform,bounds,diagnostic))return DropResult::None;}
                    else record.transform.translation.y-=float(source->geometry.bounds.minimum[1]);
                }
            }
        }else if(item.kind==Kind::Light){
            record.light.emplace().kind=static_cast<Component::RenderLightKind>(item.provider);
        }else if(item.kind==Kind::Environment){
            return PrepareSkyChoice(item,true,active);
        }else return DropResult::None;
        if(auto r=doc.Create(std::move(record));Check(r,diagnostic)){
            active=*r;selected.reset();return DropResult::Accepted;
        }
        return DropResult::None;
    }
    void ProjectContent::State::CancelSky()
    {
        if(pendingSky)thumbs.SupersedeSceneSky(pendingSky->ref);
        pendingSky.reset();
    }
    ProjectContent::DropResult ProjectContent::State::AssignSky(const Item& item,bool useBackground,std::uint64_t& active)
    {
        EntityRecord record;record.name=item.label;
        if(item.ref.id)record.environment=item.ref;
        else record.visual=static_cast<InstalledVisual>(item.provider);
        SceneAssetRef previous;
        if(const auto* sky=SceneSky()){
            record.id=sky->id;
            if(sky->environment)previous=*sky->environment;
        }
        auto placed=doc.PlaceEnvironment(std::move(record),useBackground);
        if(!Check(placed,skyError)){diagnostic=skyError;return DropResult::None;}
        TraceEnvironmentSelection("bound",item.ref);
        if(previous.id && previous!=item.ref)thumbs.ReleaseSky(previous,false);
        active=*placed;
        if(useBackground)selected.reset();
        return DropResult::Accepted;
    }
    ProjectContent::DropResult ProjectContent::State::PrepareSkyChoice(const Item& item,bool useBackground,std::uint64_t& active)
    {
        TraceEnvironmentSelection("selected",item.ref);
        if(pendingSky && pendingSky->ref!=item.ref)CancelSky();
        skyError.clear();
        thumbs.PrioritizeEnvironment(item.ref);
        auto ready=item.ref.id?thumbs.PrepareSky(item.ref):thumbs.PrepareSceneSky(static_cast<InstalledVisual>(item.provider));
        if(!Check(ready,skyError)){diagnostic=skyError;pendingSky.reset();return DropResult::None;}
        if(*ready){pendingSky.reset();return AssignSky(item,useBackground,active);}
        const auto* sky=SceneSky();
        pendingSkyOwner=sky?sky->id:0;
        previousVisual=sky?sky->visual:std::nullopt;
        previousAsset=sky?sky->environment:std::nullopt;
        pendingSky=item;pendingSkyBackground=useBackground;pendingSkyRevision=doc.Revision();
        return DropResult::Deferred;
    }
    float ProjectContent::State::CardHeight(float width) const
    {
        if(listView)return E::Px(D::HeaderHeight);
        const float captions=D::LineHeight(D::Font(D::Type::Medium))+D::LineHeight(D::Font(D::Type::Caption))+E::Px(7);
        const float room=std::max(E::Px(26),ImGui::GetWindowHeight()-captions-2*ImGui::GetStyle().ItemSpacing.y);
        return std::min(width*.55f,room)+captions;
    }
    bool ProjectContent::State::Card(const Item* item,std::string_view folder,const char* title,const char* subtitle,
        D::Icon icon,float width,bool editing,bool frozen,bool sceneDoubleClick)
    {
        const ImVec2 a=ImGui::GetCursorScreenPos();
        const float titleHeight=D::LineHeight(D::Font(D::Type::Medium));
        const float height=CardHeight(width);
        const float picture=listView?height:height-titleHeight-D::LineHeight(D::Font(D::Type::Caption))-E::Px(7);
        const ImVec2 b{a.x+width,a.y+height};
        ImGui::PushID(item?item->ref.uri.c_str():folder.data());
        const bool clicked=ImGui::InvisibleButton("##card",{width,height});
        const bool hover=ImGui::IsItemHovered();
        const bool sameScene=sceneDoubleClick && item && item->kind==Kind::Scene && selected &&
                             selected->ref==item->ref && selected->collection==item->collection;
        const bool activate=hover && (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) ||
                                      (sameScene && ImGui::IsItemClicked(ImGuiMouseButton_Left)));
        bool openFromMenu=false;
        if(!frozen && ImGui::IsItemClicked() && !item)selectedFolder=folder;
        if(!frozen && item && clicked && !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left))
            Select(*item);
        if(ImGui::IsItemVisible()){
            const bool stale=!frozen && item && item->kind==Kind::Scene && thumbs.SceneStale(item->ref.uri);
            if(item && item->kind==Kind::Scene && item->ref.uri==doc.Project().startupScene)subtitle="Active scene";
            else if(stale)subtitle="Stale preview";
            const bool chosen=item?(selected && selected->ref==item->ref && selected->collection==item->collection):(folder==selectedFolder);
            auto& draw=*ImGui::GetWindowDrawList();
            draw.AddRectFilled(a,b,hover?D::palette.hover:D::Control,E::Px(2));
            const float imageWidth=listView?picture:width;
            ImVec2 lo{a.x+E::Px(2),a.y+E::Px(2)},hi{a.x+imageWidth-E::Px(2),a.y+picture-E::Px(2)};
            if(!item)D::FolderArt(draw,lo,hi,icon);
            else if(!frozen && (item->kind<=Kind::Geometry || item->kind==Kind::Environment || item->kind==Kind::Scene))
                thumbs.Draw(*item,lo,hi,chosen || (item->kind==Kind::Scene && hover && ImGui::GetCurrentContext()->HoveredIdTimer>.25f));
            else D::Glyph(draw,icon,{(lo.x+hi.x)*.5f,a.y+picture*.5f},picture*.54f,D::Muted);
            if(listView){
                const float typeWidth=std::min(width*.30f,E::Px(128));
                D::TextClipped(draw,{hi.x+E::Px(6),a.y+(height-titleHeight)*.5f},{b.x-typeWidth,b.y},
                               title,D::Font(D::Type::Medium),D::Ink);
                D::TextClipped(draw,{b.x-typeWidth+E::Px(4),a.y+(height-D::LineHeight(D::Font(D::Type::Caption)))*.5f},
                               b,subtitle,D::Font(D::Type::Caption),stale?D::Gold:D::Muted);
            }else{
                D::TextClipped(draw,{a.x+E::Px(6),a.y+picture+E::Px(2)},{b.x-E::Px(4),b.y},title,D::Font(D::Type::Medium),D::Ink);
                D::TextClipped(draw,{a.x+E::Px(6),a.y+picture+titleHeight+E::Px(3)},{b.x-E::Px(4),b.y},subtitle,D::Font(D::Type::Caption),stale?D::Gold:D::Muted);
            }
            if(chosen)draw.AddRect(a,b,D::Gold,E::Px(2),0,E::Px(1.5f));
        }
        if(frozen){ImGui::PopID();return false;}
        if(hover && ImGui::GetCurrentContext()->HoveredIdTimer>.5f){
            if(item && (item->kind==Kind::Scene || *thumbs.Error(*item))){
                const char* error=thumbs.Error(*item);
                if(item->kind==Kind::Scene && thumbs.SceneStale(item->ref.uri))
                    ImGui::SetTooltip("%s\nStale preview. %s\nDouble-click or drag into the viewport to open.",title,
                        *error?error:"Refresh from a saved Edit view.");
                else if(item->kind==Kind::Scene && *error)ImGui::SetTooltip("%s\n%s\nDouble-click or drag into the viewport to open.",title,error);
                else ImGui::SetTooltip("%s\n%s",title,*error?error:"Double-click or drag into the viewport to open.");
            }else ImGui::SetTooltip("%s\n%s",title,item?(item->folder.empty()?item->semantic.c_str():item->folder.c_str()):"Double-click to open");
        }
        if(item && editing && (!dirty || item->kind==Kind::Scene || (item->kind==Kind::Texture && std::holds_alternative<MaterialRecord>(draft))) && ImGui::BeginDragDropSource()){
            if(item->kind==Kind::Scene){
                const auto payload=FormatId(doc.Project().id)+"/"+item->ref.uri;
                const auto* previous=ImGui::GetDragDropPayload();
                if(!previous || previous->DataFrameCount==-1)OpeningTrace::Mark("scene-payload",unsigned(payload.size()));
                ImGui::SetDragDropPayload(Payloads[int(Kind::Scene)],payload.data(),payload.size(),ImGuiCond_Once);
            }else if(item->kind<=Kind::Texture || (item->kind==Kind::Environment && item->ref.id)){
                CardPayload drag{doc.Project().id,item->collection?item->collection->id:doc.Project().id,item->ref.id};
                ImGui::SetDragDropPayload(Payloads[int(item->kind)],&drag,sizeof(drag));
            }
            else ImGui::SetDragDropPayload(Payloads[int(item->kind)],&item->provider,sizeof(item->provider));
            D::Label(title);ImGui::EndDragDropSource();
        }
        if(D::BeginMenuPopup()){
            if(!item){if(D::MenuItem("Open folder",nullptr,false,true,D::Icon::Open))openFromMenu=true;}
            else{
                if(item->kind==Kind::Scene){
                    const bool current=item->ref.uri==doc.Project().startupScene;
                    if(D::MenuItem(current?"Active scene":"Open scene",nullptr,false,editing && !current,D::Icon::Open))
                        openFromMenu=true;
                    const bool ready=editing && !dirty && !doc.Dirty() && !doc.WorkingPosesDiffer();
                    if(D::MenuItem(current?"Refresh thumbnail":"Refresh on next open",nullptr,false,!current || ready,D::Icon::Reset))
                        thumbs.RefreshScene(item->ref.uri);
                    E::Tooltip(!current?"Keep this image until the scene opens.":!ready?"Save changes and reset working poses first.":
                        thumbs.PreviewCamera()?"Return to the saved preview camera and capture.":"Capture the active viewport without Editor guides.");
                    if(current && D::MenuItem("Save preview camera",nullptr,false,ready,D::Icon::Camera))
                        thumbs.RefreshScene(item->ref.uri,true);
                    if(current)E::Tooltip("Remember this view with the thumbnail for future refreshes.");
                }
                if (!item->collection && item->ref.id && item->ref.uri.starts_with("project://Assets/") &&
                    (item->kind==Kind::Model || item->kind==Kind::Material || item->kind==Kind::Texture) &&
                    D::MenuItem(item->kind==Kind::Model ? "Reimport source" : "Reload asset",nullptr,false,
                        editing && !dirty && !reload,D::Icon::Reset))
                    BeginReload({item->ref},true);
                if(item->kind==Kind::Model && D::MenuItem("Open Model Editor",nullptr,false,editing&&!dirty,D::Icon::Models))OpenModelDoc({*item});
                if(item->kind==Kind::Material && D::MenuItem("Edit Material",nullptr,false,editing&&!dirty,D::Icon::Materials))OpenMaterial(*item);
                if(item->kind==Kind::Environment && *thumbs.Error(*item) && D::MenuItem("Retry preview",nullptr,false,true,D::Icon::Reset))
                    thumbs.RetryFailedCard(*item);
                if(D::MenuItem("Inspect asset",nullptr,false,true,D::Icon::Search)){Select(*item);if(item->kind==Kind::Environment)OpenEnvironment(*item);}
                if(item->kind==Kind::Texture && !item->collection && D::MenuItem("Create Material from Texture...",nullptr,false,editing&&!dirty,D::Icon::Materials))NewMaterial(item);
                if(item->kind==Kind::Texture && D::MenuItem("Used by materials"))ShowRelationships(*item,true);
                if(item->kind==Kind::Material && D::MenuItem("Show referenced textures"))ShowRelationships(*item,false);
                if((item->collection || (!item->ref.id && item->kind==Kind::Material)) && D::MenuItem("Copy to Project...",nullptr,false,editing&&!dirty))CopyToProject(*item);
                if(!item->folder.empty() && D::MenuItem("Show in folder",nullptr,false,true,D::Icon::Folder))Navigate(item->folder);
                if(D::MenuItem("Copy reference"))ImGui::SetClipboardText(item->ref.uri.c_str());
                if(item->kind==Kind::Material && !item->collection && item->ref.id && D::MenuItem("Clone material",nullptr,false,editing&&!dirty)){
                    if(auto c=CloneForSlot(item->ref,diagnostic))Select(*FindItem(*c));
                }
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();return activate || openFromMenu;
    }
    void ProjectContent::State::List(const std::string& path)
    {
        auto subset=related.find(path);
        if(subset!=related.end() && subset->second.reverse)UpdateUsedBy(subset->second);
        if(listedGeneration==generation && listedPath==path && listedQuery==search.data() && listedFilter==typeFilter && listedDescending==descending)return;
        listing.clear();listedPath=path;listedQuery=search.data();listedFilter=typeFilter;listedDescending=descending;listedGeneration=generation;
        const bool project=path=="Assets";
        const auto within=[&](std::string_view folder){
            return folder==path || (folder.starts_with(path) && folder.size()>path.size() && folder[path.size()]=='/') ||
                (project && (folder=="Scenes" || folder.starts_with("Scenes/")));
        };
        if(!search[0] && typeFilter<0 && subset==related.end()){
            if(const auto group=children.find(path);group!=children.end()){
                for(auto index:group->second)listing.push_back({true,index});
                if(descending)std::ranges::reverse(listing);
            }
        }
        for(size_t n=0;n<items.size();++n){
            const size_t i=descending?items.size()-1-n:n;const auto& item=items[i];
            if(subset!=related.end()){
                if(item.collection!=subset->second.owner || !std::ranges::contains(subset->second.members,item.ref))continue;
            }else if(path.starts_with("@")){
                if(item.collection || item.ref.uri.starts_with("engine://") || path.substr(1)!=Labels[int(item.kind)])continue;
            }else if(search[0] || typeFilter>=0){if(!within(item.folder))continue;}
            else if(item.folder!=path)continue;
            if(typeFilter>=0 && typeFilter!=int(item.kind))continue;
            if(search[0] && !ImStristr(item.label.c_str(),nullptr,search.data(),nullptr))continue;
            listing.push_back({false,i});
        }
    }
    std::string ProjectContent::DrawTabs(bool editing,std::uint64_t& active,std::string& message,bool releasedOnView,bool frozen,
                                         bool sceneDoubleClick)
    {
        std::string openScene;
        auto& s=*state;
        // Reuse the current listing without touching retired previews, scheduling
        // thumbnail work or changing the document selection during a switch.
        if(!frozen)s.Refresh();
        s.dropFrame=ImGui::GetFrameCount();s.dropMin=ImGui::GetWindowPos();const auto browserSize=ImGui::GetWindowSize();s.dropMax={s.dropMin.x+browserSize.x,s.dropMin.y+browserSize.y};
        s.Actions(editing);
        if(!s.jobs.empty()){
            ImGui::SameLine();
            if(D::Button(std::format("Jobs ({})",s.jobs.size()).c_str(),D::ButtonKind::Compact))s.ShowJob(s.currentJob);
            s.MarkImportControl();
        }
        ImGui::SameLine();
        const auto arrow=[&](const char* label,D::Icon icon,bool available){
            ImGui::BeginDisabled(!available);const bool hit=D::Action(label,icon,D::ButtonKind::Toolbar,true);ImGui::EndDisabled();ImGui::SameLine();return hit;
        };
        if(arrow("Back",D::Icon::Back,s.historyAt>0)){--s.historyAt;s.search.fill(0);}
        if(arrow("Forward",D::Icon::Forward,s.historyAt+1<s.history.size())){++s.historyAt;s.search.fill(0);}
        const auto& shortcut=s.doc.Project().editor.startupFolder;
        const bool compact=ImGui::GetContentRegionAvail().x<E::Px(545);
        const auto pin=[&](const char* title,D::Icon icon,const std::string& folder){
            if(D::Action(title,icon,D::ButtonKind::Toggle,compact,s.history[s.historyAt]==folder)){
                s.typeFilter=-1;
                s.search.fill(0);
                s.Navigate(folder);
            }
            E::Tooltip(folder.c_str());
            ImGui::SameLine();
        };
        pin("Basic Shapes",D::Icon::Geometry,ShapeFolder);
        pin("Lights",D::Icon::Lights,"Engine Content/Lights");
        if(!shortcut.empty())pin(Utf8(PathFromUtf8(shortcut).filename()).c_str(),D::Icon::Scenes,shortcut.substr(10));
        const auto path=s.history[s.historyAt];
        const bool installed=path.starts_with("Installed Collections"), engine=path.starts_with("Engine Content");
        const char* scope=installed?"Installed Collections":engine?"Engine Content":"Project Assets";
        if(arrow("Parent folder",D::Icon::Up,path!="Assets" && path!="Engine Content" && path!="Installed Collections")){
            auto parent=Utf8(PathFromUtf8(path).parent_path());s.Navigate(parent.empty() || path.starts_with("@")?"Assets":parent);
        }
        const auto breadcrumb=[&]{
            if(auto rel=s.related.find(path);rel!=s.related.end())ImGui::TextDisabled("%s",rel->second.label.c_str());
            else {
                const bool sceneRoot=path=="Scenes" || path.starts_with("Scenes/");
                const bool virtualRoot=path.starts_with("@") || sceneRoot;
                const auto rootEnd=path.find('/');
                ImGui::TextUnformatted(scope);
                if(ImGui::IsItemClicked())s.Navigate(installed?"Installed Collections":engine?"Engine Content":"Assets");
                auto segment=virtualRoot?size_t(0):rootEnd==std::string::npos?path.size():rootEnd+1;
                while(segment<path.size()){
                    const auto end=std::min(path.find('/',segment),path.size());
                    ImGui::SameLine();ImGui::TextDisabled("/");ImGui::SameLine();
                    ImGui::TextUnformatted(path.data()+segment,path.data()+end);
                    if(ImGui::IsItemClicked() && end<path.size())s.Navigate(path.substr(0,end));
                    segment=end+1;
                }
                if(engine || installed){ImGui::SameLine();ImGui::TextDisabled("Read-only");}
            }
        };
        const float remaining=ImGui::GetContentRegionAvail().x;
        const float trailWidth=ImGui::CalcTextSize(path.c_str()).x+ImGui::CalcTextSize(scope).x+E::Px(45);
        const bool inlinePath=remaining>trailWidth+E::Px(295) && !s.related.contains(path);
        if(inlinePath){ImGui::AlignTextToFramePadding();breadcrumb();ImGui::SameLine();}
        if(remaining<E::Px(165))ImGui::NewLine();
        else if(remaining>E::Px(290))ImGui::SetCursorPosX(ImGui::GetCursorPosX()+ImGui::GetContentRegionAvail().x-E::Px(290));
        ImGui::SetNextItemWidth(std::max(E::Px(65),ImGui::GetContentRegionAvail().x-2*(D::ButtonHeight(D::ButtonKind::Toolbar)+ImGui::GetStyle().ItemSpacing.x)));
        ImGui::InputTextWithHint("##search","Search assets...",s.search.data(),s.search.size());
        E::Tooltip("Search by asset name in the current scope, including subfolders.");
        ImGui::SameLine();
        if(D::Action("Filter",D::Icon::Filter,D::ButtonKind::Toggle,true,s.typeFilter>=0))ImGui::OpenPopup("Filters");
        if(D::BeginMenuPopup("Filters")){
            if(D::MenuItem("All types",nullptr,s.typeFilter<0))s.typeFilter=-1;
            for(auto k:Categories)if(D::MenuItem(Labels[int(k)],nullptr,s.typeFilter==int(k)))s.typeFilter=int(k);
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        if(D::Action("View options",D::Icon::Sort,D::ButtonKind::Toolbar,true))ImGui::OpenPopup("View options");
        if(D::BeginMenuPopup("View options")){
            if(D::MenuItem("Grid",nullptr,!s.listView,true,D::Icon::Grid))s.listView=false;
            if(D::MenuItem("List",nullptr,s.listView,true,D::Icon::Sort))s.listView=true;
            D::MenuSeparator();
            E::Check("Descending order",s.descending);
            ImGui::BeginDisabled(s.listView);
            {E::PropertyRow row("Thumbnail size");ImGui::SliderFloat("##size",&s.tileWidth,70.f,170.f,"%.0f");}
            ImGui::EndDisabled();
            if(D::MenuItem("Refresh library",nullptr,false,true,D::Icon::Reset)){s.refresh=true;s.thumbs.RecheckScenes();}
            ImGui::EndPopup();
        }
        ImGui::Separator();
        const float avail=ImGui::GetContentRegionAvail().x;
        if(ImGui::BeginTable("Content sources and assets",2,ImGuiTableFlags_Resizable|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_SizingStretchProp)){
        ImGui::TableSetupColumn("Sources",ImGuiTableColumnFlags_WidthFixed,std::min(avail*.32f,ImGui::CalcTextSize("Installed Collections").x+ImGui::GetTreeNodeToLabelSpacing()+E::Px(8)));
        ImGui::TableSetupColumn("Assets",ImGuiTableColumnFlags_WidthStretch);ImGui::TableNextColumn();
        ImGui::BeginChild("Sources",{0,0});s.DrawSources();ImGui::EndChild();ImGui::TableNextColumn();
        if(!inlinePath)breadcrumb();
        ImGui::BeginChild("Asset cards",{0,0},false);
        const float gap=E::Px(6),space=std::max(1.f,ImGui::GetContentRegionAvail().x);
        const float w=s.listView?space:std::min(space,E::Px(s.tileWidth));
        const int cols=std::max(1,int((space+gap+.25f)/(w+gap)));
        int count=0;
        {
            if(path=="Assets" && !s.search[0] && s.typeFilter<0 &&
                !s.initialInventory && !s.haveOwnedAssets){
                D::Label("Your project assets",D::Type::Semibold);
                ImGui::TextDisabled("Drop files here or choose Import.");
                ImGui::BeginDisabled(!editing);
                if(D::Button("Import assets...",D::ButtonKind::Compact))s.QueueFiles(BrowseAssetFiles(PickerKind::Assets,s.doc.Project().Root(),s.diagnostic));
                ImGui::EndDisabled();
            }
            if(!frozen)s.List(path);
            count=int(s.listing.size());
            ImGuiListClipper clip;clip.Begin((count+cols-1)/cols,s.CardHeight(w)+ImGui::GetStyle().ItemSpacing.y);
            while(clip.Step())for(int row=clip.DisplayStart;row<clip.DisplayEnd;++row)for(int col=0;col<cols;++col){
                const int n=row*cols+col;if(n>=count)break;if(col)ImGui::SameLine(0,gap);
                const auto entry=s.listing[n];
                if (frozen && entry.index >= (entry.folder ? s.directories.size() : s.items.size())) {
                    ImGui::Dummy({w,s.CardHeight(w)});
                    continue;
                }
                if(entry.folder){
                    const auto& d=s.directories[entry.index];auto name=Utf8(PathFromUtf8(d).filename());
                    if(s.Card(nullptr,d,name.c_str(),installed?"Collection folder":engine?"Engine folder":"Folder",D::Icon::Folder,w,editing,frozen))s.Navigate(d);
                }else{
                    const auto& i=s.items[entry.index];
                    const char* sub=i.kind==Kind::Texture && !i.semantic.empty()?i.semantic.c_str():Types[int(i.kind)];
                    const auto icon=i.kind==Kind::Light && i.provider==0?D::Icon::Sun:i.kind==Kind::Light && i.provider==2?D::Icon::Spotlight:Icons[int(i.kind)];
                    const bool activate=s.Card(&i,{},i.label.c_str(),sub,icon,w,editing,frozen,sceneDoubleClick);
                    // SDL may queue the entire motion and release together. If
                    // no drag payload was ever built, only the pressed card can
                    // complete the gesture, over the unobstructed viewport.
                    const bool quickDrop=i.kind==Kind::Scene && releasedOnView && ImGui::IsItemDeactivated();
                    if((activate || quickDrop) && editing){
                        if(i.kind==Kind::Scene){
                            if(quickDrop)OpeningTrace::Mark("scene-quick-drop");
                            if(i.ref.uri!=s.doc.Project().startupScene)openScene=i.ref.uri;
                            else message="This scene is already open.";
                        }
                        else if(i.kind==Kind::Material && !s.dirty)s.OpenMaterial(i);
                        else if(i.kind==Kind::Model && !s.dirty)s.OpenModelDoc({i});
                        else if(i.kind==Kind::Environment)s.OpenEnvironment(i);
                        else if(!s.dirty)s.Place(i,{},active);
                    }
                }
            }
        }
        if(!count && s.initialInventory)ImGui::TextDisabled("Loading assets...");
        else if(!count && path=="Assets/Environments" && !s.search[0]){
            D::EmptyState("Project environments","Import six images to create a skybox.",D::Icon::Environments);
            ImGui::BeginDisabled(!editing);if(D::Button("Import Environment...",D::ButtonKind::Primary))s.StartEnvironment();s.MarkImportControl();ImGui::EndDisabled();
        }else if(!count) D::EmptyState("No matching assets","Try another search or folder.",D::Icon::Search);
        ImGui::EndChild();ImGui::EndTable();
        }
        if(frozen)return {};
        if(s.selected)active=0;
        if(!s.diagnostic.empty()){message=std::exchange(s.diagnostic,{});}
        return openScene;
    }

    ProjectContent::DropResult ProjectContent::Drop(std::optional<Vec3f> placement,EntityRenderId hit,std::uint64_t& active,std::string& message,const AssetPlacement& fit)
    {
        auto& s=*state;
        if (s.dirty) return DropResult::None;
        if(placement){
            if(const auto* model=s.Payload(Kind::Model))return s.Place(*model,*placement,active,true,fit);
            if(const auto* env=s.Payload(Kind::Environment,false))return s.Place(*env,*placement,active,true,fit);
            for(Kind k:{Kind::Geometry,Kind::Environment,Kind::Light,Kind::Physics}){
                if(auto p=ImGui::AcceptDragDropPayload(Payloads[int(k)]);p && p->DataSize==sizeof(int)){
                    auto i=std::ranges::find_if(s.items,[&](const Item& a){return a.kind==k && (k!=Kind::Environment || !a.ref.id) && a.provider==*static_cast<const int*>(p->Data);});
                    if(i!=s.items.end())return s.Place(*i,*placement,active,true,fit);
                }
            }
        }
        if(!placement && ImGui::IsMouseReleased(ImGuiMouseButton_Left))message="Aim at the construction plane to place this asset.";
        if(!hit && ImGui::AcceptDragDropPayload("GE_MATERIAL"))message="Drop the material onto a mesh or a material slot.";
        if (const auto* mat=s.Payload(Kind::Material); mat && hit) {
            s.thumbs.Adopt(mat->ref);
            if (auto child=s.doc.IdentifyModelChild(hit); child && child->mesh && child->primitive)
                return Check(s.doc.SetModelOverride(child->root,child->node,*child->mesh,*child->primitive,mat->ref),message)?DropResult::Accepted:DropResult::None;
            else if (const auto live=s.doc.Scene().RenderData().Resolve(hit)) {
                _Entity e{*live,&s.doc.Scene()};
                if(Check(s.doc.SetMaterial(e.GetUUID(),mat->ref),message))return DropResult::Accepted;
            }
        }
        return DropResult::None;
    }

    std::optional<SceneAssetRef> ProjectContent::PickMaterial(const char* label,const SceneAssetRef& current)
    {
        state->Refresh();
        return state->MaterialPicker(label,current);
    }


    const Item* ProjectContent::State::CurrentSky(const SceneAssetRef& ref,int builtin)
    {
        if(!ref.id && builtin<0)return nullptr;
        auto i=ref.id?FindItem(ref):std::ranges::find_if(items,[&](const Item& item){return item.kind==Kind::Environment && !item.ref.id && item.provider==builtin;});
        if(i!=items.end() && i->kind==Kind::Environment)return &*i;
        // A saved scene may refer to an environment outside the standard asset folder.
        // Its admitted descriptor is authoritative while the catalogue is still arriving.
        if(ref.id)if(const auto* record=thumbs.SkyDetails(ref)){
            if(!admittedSky || admittedSky->ref!=ref || admittedSky->label!=record->name)
                admittedSky=Item{ref,Kind::Environment,record->name};
            return &*admittedSky;
        }
        return nullptr;
    }
    const Item* ProjectContent::State::ChooseSky(const SceneAssetRef& project,int builtin,bool allowNone,bool& clear)
    {
        const auto match=[&](const Item& item){return project.id?item.ref==project:!item.ref.id && item.provider==builtin;};
        const auto* current=CurrentSky(project,builtin);
        const char* label=current?current->label.c_str():"Choose environment...";const Item* picked=nullptr;
        ImGui::SetNextItemWidth(-1);
        if(ImGui::BeginCombo("##environment asset",nullptr,ImGuiComboFlags_CustomPreview)){
            if(allowNone)scenePickerFrame=ImGui::GetFrameCount();
            if(allowNone && ImGui::Selectable("None",current==nullptr))clear=true;
            for(bool local:{true,false}){
                ImGui::Separator();D::Label(local?"Project Assets":"Engine Content  /  Read-only",D::Type::Caption,D::Muted);
                for(const auto& item:items)if(item.kind==Kind::Environment && bool(item.ref.id)==local){
                    ImGui::PushID(item.ref.uri.c_str());auto a=ImGui::GetCursorScreenPos();const float side=ImGui::GetFrameHeight();
                    if(ImGui::Selectable("##choose",match(item),0,{0,side}))picked=&item;
                    thumbs.Draw(item,a,{a.x+side,a.y+side},false,true);
                    if(ImGui::IsItemHovered() && *thumbs.Error(item))ImGui::SetTooltip("%s",thumbs.Error(item));
                    ImGui::GetWindowDrawList()->AddText({a.x+side+E::Px(7),a.y+(side-ImGui::GetFontSize())*.5f},ImGui::GetColorU32(ImGuiCol_Text),item.label.c_str());
                    ImGui::PopID();
                }
            }
            ImGui::EndCombo();
        }
        // The ordinary selectable owns activation. Draw its result in the same
        // frame, including when a cold choice keeps the previous sky on screen.
        if(ImGui::BeginComboPreview()){
            auto& lastItem=ImGui::GetCurrentContext()->LastItemData;
            const auto comboItem=lastItem; // Preserve the whole selector as the asset drop target.
            ImGui::TextUnformatted(picked?picked->label.c_str():clear?"Choose environment...":label);
            ImGui::EndComboPreview();
            lastItem=comboItem;
        }
        if(allowNone && (picked || clear))scenePickerFrame=-1;
        return picked;
    }
    void ProjectContent::EnvironmentSettings(bool editing,std::string& message)
    {
        auto& s=*state;s.Refresh();
        if(s.skyRevision!=s.doc.Revision()){
            s.skyId=0;for(const auto& entity:s.doc.Entities())if(entity.IsSky()){s.skyId=entity.id;break;}
            s.skyRevision=s.doc.Revision();
        }
        const auto* sky=s.skyId?s.doc.Find(s.skyId):nullptr;SceneAssetRef ref;
        if(sky && sky->environment)ref=*sky->environment;
        int builtin=sky && sky->visual?int(*sky->visual):-1;
        const auto& shownRef=s.pendingSky?s.pendingSky->ref:ref;
        const int shownBuiltin=s.pendingSky?s.pendingSky->provider:builtin;
        const auto* match=s.pendingSky?&*s.pendingSky:s.CurrentSky(ref,builtin);
        ImGui::BeginDisabled(!editing);
        if(!editing || s.worldNumberRevision!=s.doc.Revision())s.worldNumber.field=EnvironmentValue::None;
        s.worldNumberRevision=s.doc.Revision();
        auto settings=s.doc.ViewSettings();
        auto number=[&](EnvironmentValue key,const char* label,float& authored,float speed,float low,float high,float reset,const char* format){
            E::PropertyRow row(label,EnvironmentDragTip);
            float draft=authored;
            if(s.worldNumber.Draw(key,"##value",draft,speed,low,high,reset,format)){
                authored=draft;return true;
            }
            return false;
        };
        bool changed=E::Check("Skybox visibility",settings.skyVisible);
        changed|=number(EnvironmentValue::Brightness,"Background intensity",settings.skyIntensity,.02f,0,8,1,"%.2f");
        if(changed)Check(s.doc.SetViewSettings(settings),message);

        D::WorldSubheading("Environment Asset");
        const float side=ImGui::GetFrameHeight()*1.9f;
        const auto corner=ImGui::GetCursorScreenPos();
        ImGui::Dummy({side,side});
        auto& draw=*ImGui::GetWindowDrawList();
        const ImVec2 end{corner.x+side,corner.y+side};
        if(!match || !s.thumbs.DrawCached(*match,corner,end)){
            const auto* resident=match && shownRef.id?s.thumbs.SkyDetails(shownRef):nullptr;
            if(resident && resident->IsHdr()){
                // The HDR card is the published Preview BMP, independent of the source panorama.
                s.thumbs.Draw(*match,corner,end,false,true);
            }else if(resident){
                // Scene admission already uploaded the LDR face strip.
                s.thumbs.DrawSkyFace(shownRef,4,corner,end);
            }else{
                draw.AddRectFilled(corner,end,D::Control,E::Px(2));
                D::Glyph(draw,D::Icon::Environments,{corner.x+side*.5f,corner.y+side*.5f},side*.5f,D::Muted);
            }
        }
        ImGui::SameLine();ImGui::BeginGroup();
        bool clear=false;
        const Item* choice=s.ChooseSky(shownRef,shownBuiltin,true,clear);
        if(ImGui::BeginDragDropTarget()){
            if(const auto* asset=s.Payload(Kind::Environment,false))choice=asset;
            ImGui::EndDragDropTarget();
        }
        ImGui::BeginDisabled(!match);
        const bool compactLink=ImGui::GetContentRegionAvail().x<D::ActionSize("Open Environment Editor",D::ButtonKind::Compact).x;
        const char* link=compactLink?"Open editor":"Open Environment Editor";
        if(D::Action(link,D::Icon::Open,D::ButtonKind::Compact,ImGui::GetContentRegionAvail().x<D::ActionSize(link,D::ButtonKind::Compact).x) && match)s.OpenEnvironment(*match);
        E::Tooltip("Open the selected environment in the Environment Editor.");
        ImGui::EndDisabled();ImGui::EndGroup();
        if(choice){std::uint64_t id{};s.PrepareSkyChoice(*choice,false,id);}
        if(clear){s.CancelSky();s.skyError.clear();if(sky)Check(s.doc.Delete(s.skyId),message);}
        if(s.pendingSky)ImGui::TextDisabled("Preparing %s...",s.pendingSky->label.c_str());
        if(!s.skyError.empty())ImGui::TextWrapped("%s",s.skyError.c_str());
        settings=s.doc.ViewSettings();
        D::WorldSubheading("Image-Based Lighting");
        changed=E::Check("Enable IBL",settings.iblEnabled,"Light surfaces and reflections with the environment.");
        ImGui::BeginDisabled(!settings.iblEnabled);
        changed|=number(EnvironmentValue::Ibl,"IBL intensity",settings.iblIntensity,.02f,0,8,1,"%.2f");
        ImGui::EndDisabled();
        D::WorldSubheading("Indirect Lighting");
        const bool hasTransport=!settings.AllowsLocalDiffuseBounce();
        ImGui::BeginDisabled(hasTransport);
        changed|=E::Check("Bounce local light",settings.localDiffuseBounce,hasTransport ?
            "This view already has a lighting provider." :
            "Estimate up to two diffuse bounces from directional, point and spot lights in a static layout. Light edits reuse compatible visibility. Geometry changes rebuild the field. Unsupported scenes retain direct lighting.");
        ImGui::EndDisabled();
        D::WorldSubheading("Shared Environment Transform");
        changed|=number(EnvironmentValue::Rotation,"Environment rotation",settings.skyDegrees,.35f,-180,180,0,"%.1f deg");
        if(changed)Check(s.doc.SetViewSettings(settings),message);
        if(settings.irradianceField){
            D::WorldSubheading("Baked Irradiance Field");
            auto& field=*settings.irradianceField;
            bool edited=E::Check("Enable field",field.enabled,"Use the baked diffuse lighting at each surface.");
            ImGui::BeginDisabled(!field.enabled);
            edited|=E::Check("Show unsupported receivers",field.showUnsupported,
                             "Mark surfaces without a visible fine or coarse probe in magenta.");
            ImGui::EndDisabled();
            if(edited)Check(s.doc.SetViewSettings(settings),message);
        }
        s.DrawProbe(editing,message);
        ImGui::EndDisabled();
    }
    void ProjectContent::State::DrawProbe(bool editing,std::string& message)
    {
        D::WorldSubheading("Local Lighting Probe");
        const auto& saved=doc.ViewSettings().localProbe;
        if(probeSource!=saved || !editing){probeSource=saved;probeDraft=saved;}
        if(!probeDraft){
            if(D::Button("Add local probe"))probeDraft.emplace();
            return;
        }
        auto& probe=*probeDraft;
        E::Check("Enable probe",probe.enabled);
        {
            E::PropertyRow row("Room capture","Choose a project HDR panorama captured at the probe origin.");
            const auto* current=CurrentSky(probe.environment,-1);
            const char* label=current?current->label.c_str():"Choose HDR environment";
            if(ImGui::BeginCombo("##probe capture",label)){
                for(const auto& item:items){
                    if(item.kind!=Kind::Environment || !item.ref.id || item.collection)continue;
                    ImGui::PushID(item.ref.uri.c_str());
                    if(ImGui::Selectable(item.label.c_str(),item.ref==probe.environment)){
                        auto record=ReadEnvironment(doc.Project(),item.ref.uri);
                        if(record && record->id==item.ref.id && record->IsHdr()){
                            if(probe.environment!=item.ref || probe.captureRevision!=record->panorama.revision){
                                probe.secondaryDiffuse.reset();
                                probe.roomDiffuse.reset();
                            }
                            probe.environment=item.ref;
                            probe.captureRevision=record->panorama.revision;
                        }
                        else message="Choose a project Radiance HDR environment for this probe.";
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
        }
        E::XYZ("Capture origin",&probe.origin.x,0);
        E::XYZ("Box minimum",&probe.minimum.x,0);
        E::XYZ("Box maximum",&probe.maximum.x,0);
        E::Number("Edge blend distance",probe.blendDistance,.02f,"World-space distance over which the capture blends with global lighting.");
        E::Number("Capture gain",probe.captureGain,.01f,"Linear radiance multiplier for this capture. Use 1 for unscaled scene radiance. Global IBL intensity controls the sky.");
        E::Check("Local specular reflections",probe.specular);
        E::Check("Local diffuse irradiance",probe.diffuse);
        E::Check("Box-projected reflections",probe.boxProjection);
        const auto drawSample=[](const char* title,std::optional<SecondaryDiffuseCapture>& capture){
            if(!capture || !ImGui::TreeNode(title))return;
            auto& sample=capture->lighting;
            E::Check("Use baked irradiance",capture->enabled);
            E::XYZ("Sample minimum",&sample.minimum.x,0);
            E::XYZ("Sample maximum",&sample.maximum.x,0);
            E::Number("Sample edge blend",sample.blendDistance,.02f,"Distance in metres for the baked sample to fade into the surrounding lighting.");
            ImGui::TextWrapped("World-space SH9 captured at (%.2f, %.2f, %.2f) m.",sample.origin.x,sample.origin.y,sample.origin.z);
            ImGui::TreePop();
        };
        drawSample("Secondary diffuse sample",probe.secondaryDiffuse);
        drawSample("Room diffuse sample",probe.roomDiffuse);
        const bool valid=probe.Valid();
        if(!valid)ImGui::TextWrapped("%s",!probe.environment.id?"Choose an HDR room capture.":
            "Place the capture inside the box. Use a gain from 0 to 8 and a positive blend within the shortest half-extent.");
        ImGui::BeginDisabled(!valid || saved==probeDraft);
        if(D::Button("Apply probe")){
            auto next=doc.ViewSettings();next.localProbe=probe;
            if(Check(doc.SetViewSettings(next),message))probeSource=next.localProbe;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if(D::Button("Revert"))probeDraft=saved;
        if(saved && D::Button("Remove probe")){
            auto next=doc.ViewSettings();next.localProbe.reset();
            if(Check(doc.SetViewSettings(next),message)){probeSource.reset();probeDraft.reset();}
        }
        if(saved && saved->Active() && doc.ViewSettings().iblEnabled && !probeError.empty()){
            ImGui::TextWrapped("Using global lighting. %s",probeError.c_str());
            if(D::Button("Retry capture")){thumbs.SupersedeSceneSky(saved->environment);probeError.clear();}
        }else if(saved && saved->Active()){
            const bool stale=doc.EnvironmentProducts(saved->environment) && !doc.LocalProbeProducts(*saved);
            const bool ready=doc.LocalProbeProducts(*saved) && !doc.Resources().LocalProbeReceivers(doc.ActiveIndirectReceiver()).empty();
            ImGui::TextDisabled("%s",!doc.ViewSettings().iblEnabled?"Enable IBL to use this capture.":
                stale?"Using global lighting. Reselect the new capture and apply.":
                !ready?"Preparing capture and surface shaders":"Capture ready");
        }
    }
    glm::vec3 ProjectContent::SkySampling() const
    {
        const auto& s=*state;const auto& view=s.doc.ViewSettings();
        glm::vec3 sampling{view.skyDegrees,view.skyIntensity,view.iblIntensity};
        if(s.worldNumber.Active() && s.worldNumberRevision==s.doc.Revision()){
            if(s.worldNumber.field==EnvironmentValue::Rotation)sampling.x=s.worldNumber.current;
            if(s.worldNumber.field==EnvironmentValue::Brightness)sampling.y=s.worldNumber.current;
            if(s.worldNumber.field==EnvironmentValue::Ibl)sampling.z=s.worldNumber.current;
        }
        return sampling;
    }
    bool ProjectContent::SceneEnvironmentPickerOpen() const {return state->scenePickerFrame==ImGui::GetFrameCount();}
    bool ProjectContent::SceneEnvironmentPickerIdle() const {
        return SceneEnvironmentPickerOpen() && !state->pendingSky && !state->inventory &&
            state->jobs.empty() && !state->thumbs.CardsPending();
    }
    bool ProjectContent::EnvironmentNumberActive() const {return state->worldNumber.Active();}
    void ProjectContent::MaterialAssignment(std::uint64_t id,bool editing,std::string& message)
    {
        auto& s=*state;
        const auto* record=s.doc.Find(id);
        if (!record) return;
        ImGui::BeginDisabled(!editing);
        if (record->mesh) {
            const auto current=record->mesh->material;
            auto choice=s.MaterialPicker("Material",current);
            if(D::Action("Edit Material",D::Icon::Materials,D::ButtonKind::Compact))s.EditBinding(current);
            if(D::Action("Make unique",D::Icon::Plus,D::ButtonKind::Compact))choice=s.CloneForSlot(current,message);
            if(ImGui::IsItemHovered())ImGui::SetTooltip("Clone the material and assign the copy to this entity.");
            if (choice) Check(s.doc.SetMaterial(id,*choice),message);
        } else if (record->model) {
            const auto* binding=s.doc.ModelBinding(id);
            ImGui::TextDisabled("%zu assignments   ·   %zu overrides",binding?binding->draws.size():0,record->model->overrides.size());
            if(D::Action("Edit instance materials",D::Icon::Materials,D::ButtonKind::Compact))OpenInstanceMaterials({&id,1});
        }
        ImGui::EndDisabled();
    }

    std::optional<SceneAssetRef> ProjectContent::State::MaterialPicker(const char* label,const SceneAssetRef& current)
    {
        std::optional<SceneAssetRef> chosen;
        auto active=FindItem(current);
        const char* name=active!=items.end()?active->label.c_str():current.uri.c_str();
        const float icons=ImGui::GetFrameHeight()*(active!=items.end()?2.f:1.f);
        E::PropertyRow row(label,name,std::min(E::Px(190),ImGui::CalcTextSize(name).x)+icons+3*ImGui::GetStyle().FramePadding.x);
        if(active!=items.end()){
            const float side=ImGui::GetFrameHeight();const auto a=ImGui::GetCursorScreenPos();ImGui::Dummy({side,side});
            thumbs.Draw(*active,a,{a.x+side,a.y+side},true);ImGui::SameLine(0,E::Px(4));
            ImGui::SetNextItemWidth(-FLT_MIN);
        }
        if (ImGui::BeginCombo("##value",name)) {
            for (const auto& a:items) if (a.kind==Kind::Material && a.semantic!="Project copy") {
                ImGui::PushID(a.ref.uri.c_str());
                if (ImGui::Selectable(a.label.c_str(),a.ref==current) && Use(a)) chosen=PortableRef(a);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",a.ref.uri.c_str());
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const auto* a=Payload(Kind::Material)) chosen=a->ref;
            ImGui::EndDragDropTarget();
        }
        if(chosen)thumbs.Adopt(*chosen);
        return chosen;
    }
    std::optional<SceneAssetRef> ProjectContent::State::CloneForSlot(const SceneAssetRef& ref,std::string& message)
    {
        MaterialRecord original;
        if (ref.id) {
            auto source=ReadMaterial(doc.Project(),ref.uri);
            if (!Check(source,message)) return {};
            original=std::move(*source);
        } else original.name="Default";
        auto title=original.name+" Copy";
        if (!ValidateName(title)) title="Material Copy";
        auto clone=CreateMaterialAsset(doc.Project(),title,&original);
        if (!Check(clone,message)) return {};
        RegisterMaterial(*clone,title);
        return *clone;
    }

    void ProjectContent::State::EditBinding(const SceneAssetRef& ref)
    {
        auto it=FindItem(ref);
        if(it!=items.end()){OpenMaterial(*it);return;}
        auto stored=ReadMaterial(doc.Project(),ref.uri);
        if(Check(stored,diagnostic) && stored->id==ref.id)OpenMaterial({ref,Kind::Material,stored->name});
    }

    void ProjectContent::ModelProperties(std::uint64_t entity,bool editing,std::string& message)
    {
        auto& s=*state;const auto* e=s.doc.Find(entity);
        if(!e || !e->model)return;
        auto actual=s.FindItem(e->model->asset);
        if(actual!=s.items.end()){
            auto a=ImGui::GetCursorScreenPos();float side=E::Px(48);ImGui::Dummy({side,side});
            s.thumbs.Draw(*actual,a,{a.x+side,a.y+side});ImGui::SameLine();
            ImGui::BeginGroup();D::Label(actual->label.c_str());if(D::Action("Browse model",D::Icon::Folder,D::ButtonKind::Compact))s.Browse(*actual);ImGui::EndGroup();
        }
        auto model=s.doc.ModelAssets().models.find(e->model->asset.uri);
        if(model==s.doc.ModelAssets().models.end()){ImGui::TextWrapped("Model resources unavailable.");return;}
        const auto& data=model->second.record.model;
        ImGui::TextDisabled("%zu nodes   ·   %zu meshes   ·   %zu materials",data.nodes.size(),data.meshes.size(),data.materials.size());
        ImGui::BeginDisabled(!editing);
        if(actual!=s.items.end() && D::Action("Open Model Editor",D::Icon::Open,D::ButtonKind::Compact))s.OpenModelDoc({*actual,{entity},false});
        ImGui::EndDisabled();
    }

    void ProjectContent::State::MaterialEditor(MaterialRecord& m,bool& dirty)
    {
        auto& f=m.factors;
        bool lit=f.kind!=MaterialKind::Debug && f.kind!=MaterialKind::Unlit;
        if(D::Section("Surface",D::Icon::Materials,true)){
            if(Choice("Material kind",f.kind,std::array{"Standard","Unlit","Masked","Transparent","Debug"})){
                dirty=true;
                if(f.kind!=MaterialKind::Transparent)f.blend=TransparentBlend::StraightAlpha;
                if(f.kind!=MaterialKind::Standard && f.kind!=MaterialKind::Transparent)f.response.reset();
                if(f.kind==MaterialKind::Transparent && f.response)f.response->diffuseTransmission=0;
                lit=f.kind!=MaterialKind::Debug && f.kind!=MaterialKind::Unlit;
                if(!lit){
                    MaterialAuthoringDesc defaults;
                    f.metallic=defaults.metallic;f.roughness=defaults.roughness;f.normalStrength=defaults.normalStrength;f.aoStrength=defaults.aoStrength;
                    f.emissive=defaults.emissive;f.dielectricReflectance=defaults.dielectricReflectance;f.normalConvention=defaults.normalConvention;
                    for(size_t i=f.kind==MaterialKind::Debug?0:1;i<m.bindings.size();++i)m.bindings[i].reset();
                    if(f.kind==MaterialKind::Debug){f.mapping=defaults.mapping;f.uvTiling=defaults.uvTiling;}
                }
            }
            dirty|=E::Color3("Base color",f.baseColor.data());
            if(lit){
                dirty|=E::Number("Metallic",f.metallic,.01f,nullptr,E::Numeric::Closed(0.f,1.f));
                dirty|=E::Number("Roughness",f.roughness,.01f,nullptr,E::Numeric::Closed(0.f,1.f));
                dirty|=E::Number("Normal strength",f.normalStrength,.01f,nullptr,E::Numeric::Closed(0.f,2.f));
                dirty|=E::Number("Occlusion strength",f.aoStrength,.01f,nullptr,E::Numeric::Closed(0.f,1.f));
            }
        }
        if(D::Section("Alpha and emission",D::Icon::Lights,false)){
            dirty|=E::Number("Base alpha",f.baseColor[3],.01f,nullptr,E::Numeric::Closed(0.f,1.f));
            if(lit)dirty|=E::XYZ("Emission",f.emissive.data(),0.f,.01f,"Scene-linear RGB",E::Numeric::Closed(0.f,64.f));
            if(f.kind==MaterialKind::Masked)dirty|=E::Number("Alpha cutoff",f.alphaCutoff,.01f,nullptr,E::Numeric::Closed(0.f,1.f));
            if(f.kind==MaterialKind::Transparent){
                dirty|=E::Number("Opacity",f.opacity,.01f,nullptr,E::Numeric::Closed(0.f,1.f));
                dirty|=Choice("Blend",f.blend,std::array{"Straight alpha","Premultiplied alpha"});
            }
        }
        if(D::Section("Advanced",D::Icon::Settings,false)){
            if(ImGui::Checkbox("Double sided",&f.doubleSided)){
                dirty=true;
                if(!f.doubleSided && f.response)f.response->diffuseTransmission=0;
            }
            if(lit){
                dirty|=Choice("Normal map convention",f.normalConvention,std::array{"Negative Y","Positive Y"});
                if(m.bindings[static_cast<size_t>(ModelTextureUse::Normal)] && f.mapping==TextureMappingMode::UV)
                    dirty|=Choice("Normal basis",f.useMeshTangents,std::array{"UV derivatives","Mesh tangents"});
                dirty|=E::XYZ("Dielectric reflectance",f.dielectricReflectance.data(),.04f,.005f,"Normal-incidence linear RGB reflectance",E::Numeric::Closed(0.f,1.f));
            }
        }
        if((f.kind==MaterialKind::Standard || f.kind==MaterialKind::Transparent) && f.mapping==TextureMappingMode::UV &&
           D::Section("Surface response",D::Icon::Materials,false)){
            bool enabled=f.response.has_value();
            if(ImGui::Checkbox("Filtered UV response",&enabled)){
                if(enabled)f.response.emplace();else f.response.reset();
                dirty=true;
            }
            if(f.response){
                auto& r=*f.response;
                const auto unit=E::Numeric::Closed(0.f,1.f);
                dirty|=E::XYZ("Linear RGB gain",r.colorGain.data(),1.f,.01f,"After filtering",E::Numeric::Closed(0.f,64.f));
                dirty|=E::Number("Color ceiling",r.colorCeiling,.01f,nullptr,unit);
                dirty|=E::Number("Roughness bias",r.roughnessBias,.01f,"After roughness scale",E::Numeric::Closed(-1.f,1.f));
                dirty|=E::Number("Roughness floor",r.roughnessFloor,.01f,nullptr,unit);
                dirty|=E::Number("Fabric sheen",r.sheen,.01f,nullptr,unit);
                dirty|=E::Number("Sheen roughness",r.sheenRoughness,.01f,nullptr,unit);
                if(f.doubleSided && f.kind==MaterialKind::Standard)
                    dirty|=E::Number("Diffuse transmission",r.diffuseTransmission,.01f,"Two-sided sheet mix",unit);
            }
        }
        if(f.kind==MaterialKind::Debug)return;
        if(D::Section("UV and mapping",D::Icon::Grid,false)){
            if(Choice("Mapping",f.mapping,std::array{"UV","Triplanar"})){
                if(f.mapping!=TextureMappingMode::UV)f.response.reset();
                dirty=true;
            }
            dirty|=E::Number("Tile U",f.uvTiling[0],.01f);dirty|=E::Number("Tile V",f.uvTiling[1],.01f);
            if(f.mapping==TextureMappingMode::Triplanar){
                dirty|=E::Number("Projection scale",f.projectionScale.value,.01f);
                dirty|=E::Number("Blend sharpness",f.blendSharpness.value,.01f);
            }
        }
        if (!D::Section("Texture slots",D::Icon::Textures,false)) return;
        for (std::size_t i=0;i<(lit ? Slots.size() : 1);++i) {
            ImGui::PushID(int(i));
            auto& slot=m.bindings[i];
            auto set=[&](const Item& candidate) {
                const auto& ref=candidate.ref;
                const auto* texture=TextureMetadata(candidate);
                if(!texture){diagnostic="Texture descriptor is missing or has changed.";return;}
                const bool compatible=i==1?texture->role==TextureRole::Normal:(i>=2 && i<=4)?
                    (texture->role==TextureRole::PackedORM || texture->role==TextureRole::Scalar):
                    (texture->role==TextureRole::BaseColor || texture->role==TextureRole::Emissive);
                if(!compatible){diagnostic=std::string("Choose a compatible texture for ")+Slots[i]+".";return;}
                auto ch=i==0 ? ModelTextureChannel::RGBA : i==1 || i==5 ? ModelTextureChannel::RGB : ModelTextureChannel::R;
                if(texture->role==TextureRole::PackedORM)ch=i==2?ModelTextureChannel::B:i==3?ModelTextureChannel::G:ModelTextureChannel::R;
                if(!Use(candidate))return;
                slot=TextureReference{PortableRef(candidate),ch,{}}; dirty=true;
            };
            {
                auto active=slot ? FindItem(slot->asset) : items.end();
                E::PropertyRow row(Slots[i]);
                if(active!=items.end()){
                    auto a=ImGui::GetCursorScreenPos();float side=ImGui::GetFrameHeight();ImGui::Dummy({side,side});
                    thumbs.Draw(*active,a,{a.x+side,a.y+side},true);ImGui::SameLine(0,E::Px(4));ImGui::SetNextItemWidth(-FLT_MIN);
                }
                const char* title=active!=items.end()?active->label.c_str():slot?slot->asset.uri.c_str():"None";
                if (ImGui::BeginCombo("##value",title)) {
                    if (ImGui::Selectable("None",!slot)) {slot.reset();dirty=true;}
                    for (const auto& a:items) if (a.kind==Kind::Texture) {
                        ImGui::PushID(a.ref.uri.c_str());
                        if (ImGui::Selectable(a.label.c_str(),slot && a.ref==slot->asset))set(a);
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",a.ref.uri.c_str());
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }
                if (ImGui::BeginDragDropTarget()) {
                    if (const auto* a=Payload(Kind::Texture,false))set(*a);
                    ImGui::EndDragDropTarget();
                }
            }
            if(slot){
                auto bound=FindItem(slot->asset);
                if(bound!=items.end()){
                    TextureFacts(*bound);
                    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))if(const auto* t=TextureMetadata(*bound)){
                        const auto sampler=slot->sampler?*slot->sampler:t->Sampling(doc.ViewSettings().anisotropy);
                        constexpr std::array wrapping{"Repeat","Mirror","Clamp edge","Clamp border"};
                        constexpr std::array filtering{"Nearest","Linear"};
                        constexpr std::array mip{"None","Nearest","Linear"};
                        constexpr std::array channel{"RGB","RGBA","R","G","B","A"};
                        ImGui::SetTooltip("%s sampler  ·  U %s / V %s\nMin %s / Mag %s / Mip %s\n%s reads %s",
                            slot->sampler?"Binding override":t->UsesWorldSampler()?"World":"Texture",wrapping.at(int(sampler.wrapU)),wrapping.at(int(sampler.wrapV)),
                            filtering.at(int(sampler.minFilter)),filtering.at(int(sampler.magFilter)),mip.at(int(sampler.mipFilter)),Slots[i],channel.at(int(slot->channel)));
                    }
                    if(D::Action("Browse texture",D::Icon::Folder,D::ButtonKind::Compact))Browse(*bound);
                }else ImGui::TextWrapped("Missing texture: %s",slot->asset.uri.c_str());
            }
            if (slot && i>=2 && i<=4) {
                int channel=int(slot->channel)-int(ModelTextureChannel::R);
                if (Choice("Channel",channel,std::array{"Red","Green","Blue","Alpha"})) {
                    slot->channel=static_cast<ModelTextureChannel>(int(ModelTextureChannel::R)+channel); dirty=true;
                }
            }
            ImGui::PopID();
        }
    }

    void ProjectContent::State::TextureEditor(TextureRecord& t)
    {
        if(D::Section("Image",D::Icon::Textures,true)){
        E::ReadOnly("Source",t.source.c_str());
        if (Choice("Use",t.role,std::array{"Base color","Emission","Normal","Scalar","Packed ORM"})) {
            dirty=true;
            if (t.role>=TextureRole::Normal) t.colorSpace=Asset::TextureColorSpace::Linear;
        }
        ImGui::BeginDisabled(t.role>=TextureRole::Normal);
        dirty|=Choice("Color space",t.colorSpace,std::array{"Linear data","sRGB color"});
        ImGui::EndDisabled();
        dirty|=Choice("Image origin",t.orientation,std::array{"Top left","Bottom left"});
        dirty|=Choice("Mipmaps",t.mips,std::array{"None","Generate"});
        }
        if(D::Section("Sampler",D::Icon::Settings,false)){
        constexpr std::array filters{"Nearest","Linear"};
        constexpr std::array wraps{"Repeat","Mirror repeat","Clamp to edge","Clamp to border"};
        dirty|=EditTextureSampler(t,doc);
        appliedSampler=thumbs.Sampler(selected->ref);
        if (appliedSampler) {
            const auto& actual=*appliedSampler;
            constexpr std::array mipNames{"None","Nearest","Linear"};
            E::ReadOnly("Applied wrap",std::format("U {} / V {}",wraps.at(int(actual.wrapU)),wraps.at(int(actual.wrapV))).c_str());
            E::ReadOnly("Applied filters",std::format("Min {} / Mag {} / Mip {}",filters.at(int(actual.minFilter)),
                filters.at(int(actual.magFilter)),mipNames.at(int(actual.mipFilter))).c_str());
            E::ReadOnly("Applied anisotropy",std::format("{:g}x",actual.maxAnisotropy).c_str());
        }
        }
        ImGui::BeginDisabled(dirty);
        if (D::Button("Reload")) BeginReload({selected->ref},true);
        ImGui::SameLine();
        if (D::Button("Replace source")) if (auto file=BrowsePath(PickerKind::Texture,diagnostic)) {
            thumbs.Adopt(selected->ref);
            auto replaced=doc.ReplaceTextureSource(selected->ref.uri,*file);
            if (Check(replaced,diagnostic)){thumbs.Invalidate(selected->ref);Select(*selected);}
        }
        ImGui::EndDisabled();
    }

    bool ProjectContent::DrawProperties(bool editing,std::string& message,std::string& openScene)
    {
        auto& s=*state;
        if (!s.selected) return false;
        ImGui::PushID(s.selected->ref.uri.c_str());
        const auto& item=*s.selected;
        const bool scene=item.kind==Kind::Scene;
        const bool current=scene && item.ref.uri==s.doc.Project().startupScene;
        D::Header(item.label.c_str(),scene ? (current ? "Active scene" : "Scene asset") : Types[int(item.kind)],Icons[int(item.kind)]);
        if(scene && !current){
            const auto active=s.doc.Untitled()?"Untitled Sandbox":Utf8(PathFromUtf8(s.doc.Project().startupScene).stem());
            E::ReadOnly("Active scene",active.c_str());
            E::Tooltip(s.doc.Project().startupScene.c_str());
            ImGui::BeginDisabled(!editing);
            if(D::Action("Open scene",D::Icon::Open,D::ButtonKind::Primary))openScene=item.ref.uri;
            ImGui::EndDisabled();
            if(!editing)E::Tooltip("Return to Edit mode and leave the camera pilot to open a scene.");
        }
        if(item.kind<=Kind::Geometry || item.kind==Kind::Environment){
            const float side=std::min(E::Px(90),ImGui::GetContentRegionAvail().x);
            auto a=ImGui::GetCursorScreenPos();ImGui::Dummy({side,side});s.thumbs.Draw(item,a,{a.x+side,a.y+side},true);
            if(*s.thumbs.Error(item))ImGui::TextWrapped("%s",s.thumbs.Error(item));
        }
        const bool shared=item.collection || item.ref.uri.starts_with("engine://");
        if(shared){
            ImGui::TextDisabled("%s  ·  Read-only",item.collection?"Installed Collections":"Engine Content");
            if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",item.collection?Utf8(item.collection->Root()).c_str():item.ref.uri.c_str());
            if(item.kind<=Kind::Texture){ImGui::BeginDisabled(!editing);if(D::Button("Copy to Project..."))s.CopyToProject(item);ImGui::EndDisabled();}
        }
        if(item.kind==Kind::Material){
            if(!shared)ImGui::TextDisabled("Project material");
            if(auto* m=std::get_if<MaterialRecord>(&s.draft)){
                E::ReadOnly("Texture bindings",std::to_string(std::ranges::count_if(m->bindings,[](const auto& t){return bool(t);})).c_str());
            }
            ImGui::BeginDisabled(!editing);
            if(D::Action("Edit Material",D::Icon::Materials,D::ButtonKind::Primary))s.OpenMaterial(item);
            ImGui::EndDisabled();
            if(D::Action("Referenced textures",D::Icon::Textures))s.ShowRelationships(item,false);
            ImGui::PopID();return true;
        }
        if(item.kind==Kind::Model){
            D::Label(item.collection?"Installed model":"Project model",D::Type::Caption,D::Muted);
            ImGui::BeginDisabled(!editing);
            if(D::Action("Open Model Editor",D::Icon::Models,D::ButtonKind::Primary))s.OpenModelDoc({item});
            ImGui::EndDisabled();ImGui::PopID();return true;
        }
        if(item.kind==Kind::Environment){
            D::Label(item.ref.id?"Project environment":"Installed environment",D::Type::Caption,D::Muted);
            if(D::Action("Open Environment Editor",D::Icon::Environments))s.OpenEnvironment(item);
            ImGui::PopID();return true;
        }
        if(item.kind==Kind::Texture && D::Action("Used by materials",D::Icon::Materials))s.ShowRelationships(item,true);
        ImGui::BeginDisabled(!editing || item.collection!=nullptr);
        if (item.kind==Kind::Texture) {
            {E::PropertyRow row("Name");s.dirty|=ImGui::InputText("##name",s.name.data(),s.name.size());}
            ImGui::BeginDisabled(!s.dirty);
            if (D::Action("Save asset",D::Icon::Save,D::ButtonKind::Primary)) s.Save();
            ImGui::SameLine();
            if (D::Action("Revert",D::Icon::Reset)) { s.dirty=false; s.Select(*s.selected); }
            ImGui::EndDisabled();
            if (auto* t=std::get_if<TextureRecord>(&s.draft)) s.TextureEditor(*t);
        }else{
            E::ReadOnly("Source",item.folder.empty()?item.semantic.c_str():item.folder.c_str());
            if(item.kind==Kind::Scene)E::Tooltip(item.ref.uri.c_str());
            else if(item.kind==Kind::Material)E::Tooltip("Drag onto a mesh or material slot. Copy to Project to edit.");
            else E::Tooltip("Drag into the viewport to place an instance.");
        }
        ImGui::EndDisabled(); ImGui::PopID();
        if (!s.diagnostic.empty()) {message=s.diagnostic;s.diagnostic.clear();}
        return true;
    }

    Asset::AsyncUploadQueue* ProjectContent::PreparePreview(MousePickFrameBuffer& picking,PointShadowFrameBuffer& point,
        CascadeShadowFrameBuffer& sun,bool deferThumbnails)
    {
        auto& s=*state;
        s.thumbs.FlushReleasedSkies();
        if(std::exchange(s.releaseStudio,false))s.thumbs.CloseDraft();
        if(std::exchange(s.releaseModel,false))s.thumbs.CloseModel();
        if(s.modelWorkspace && s.modelDoc && s.modelDoc->built)
            s.thumbs.RenderModel(s.modelDoc->request.item,s.modelDoc->view,picking,point,sun);
        if(s.workspace && s.material)s.thumbs.RenderDraft(s.material->item,s.material->value,s.draftRevision,s.studioView,picking,point,sun);
        if(s.showIntake)s.RenderImport(picking,point,sun);
        const bool skyVisible=s.showIntake || (s.inspectedSky && s.inspectedFace<0);
        if(skyVisible && s.requestedView && s.skyViewFrame>=ImGui::GetFrameCount()-1)
            s.thumbs.RenderSky(*s.requestedView,s.skyView,picking,point,sun);
        const bool preparing=s.pendingSky.has_value() || (s.inspectedSky && s.thumbs.EnvironmentPending(s.inspectedSky->ref));
        s.thumbs.Generate(picking,point,sun,deferThumbnails,preparing);
        return state->thumbs.Queue();
    }
}
