#include "ThumbnailService.h"
#include "ProjectEditorHost.h"
#include <deque>
#include "../../GEngine/src/Assets/TextureBackend.h"
#include "../../GEngine/src/Renderer/EnvironmentProcessing.h"
#include "../../GEngine/src/Renderer/StaticLightingDevice.h"
#include "DerivedMipTransfer.h"
#include "SceneOpeningResidency.h"
#include <fstream>
#include "Core/Utf8Path.h"
#include "ThumbnailPreparation.h"
#include "ThumbnailTransfers.h"
#include "Core/GEngine.h"
#include "Managers/AssetsManager.h"
#include "Core/RenderTarget.h"
#include "GEngineEditorCore/EditorDesign.h"
#include "GEngineEditorCore/EditorViewport.h"
#include "Renderer/FrameScheduler.h"
#include "Scene/_Entity.h"
#include "UI/UICore.h"
#include "Core/RuntimeAssets.h"
#include <glad/glad.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <sdl2/SDL.h>
#pragma comment(lib,"windowscodecs.lib")
#include <cfloat>
#include <future>
#include <map>
#include <set>

namespace GEngine::Editor
{
    using namespace Project;
    namespace D=EditorCore::Design;
#include "SceneOpening.inl"
    namespace
    {
        const char* LoadingTrace()
        {
            static const std::string path=[]{
                const auto* value=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE");
                return std::string(value?value:"");
            }();
            return path.empty()?nullptr:path.c_str();
        }
        void LoadingEvent(const char* category,const char* event,const std::string& uri)
        {
            if(const char* path=LoadingTrace()){
                const auto tick=SDL_GetPerformanceCounter();
                static std::mutex lock;
                std::scoped_lock guard(lock);
                std::ofstream(PathFromUtf8(path),std::ios::app)<<category<<','<<event<<','<<tick<<','<<SDL_GetPerformanceFrequency()<<','<<uri<<'\n';
            }
        }
        constexpr int Pixels=192;
        constexpr size_t MaxCards=96,MaxPending=24;
        struct Card {
            std::optional<FrameBuffer> pixels;
            std::optional<Asset::Texture> image;
            GLuint packedPreview{}; // Raw attachment has blue/red exchanged by the source blit.
            glm::ivec2 size{Pixels,Pixels};
            bool topLeft{};
            std::set<std::uint64_t> dependencies;
            std::string error;
            std::optional<Asset::SamplerDesc> sampler;
            bool inheritsWorldSampler{};
            int lastFrame{};
            std::uint64_t revision{};
        };
        void DrawCardImage(Card& card, ImVec2 minimum, ImVec2 maximum)
        {
            const float scale=std::min((maximum.x-minimum.x)/card.size.x,(maximum.y-minimum.y)/card.size.y);
            const ImVec2 center{(minimum.x+maximum.x)*.5f,(minimum.y+maximum.y)*.5f};
            const ImVec2 half{card.size.x*scale*.5f,card.size.y*scale*.5f};
            UI::DrawImage(&*card.image,{center.x-half.x,center.y-half.y},{center.x+half.x,center.y+half.y},
                {0,card.topLeft?0.f:1.f},{1,card.topLeft?1.f:0.f},{1,1,1,1});
        }
        struct Job { AssetItem item; int frame; bool priority; bool needResource{}; };
        FrameBufferSpecification Storage(int w,int h) {
            FrameBufferSpecification spec;spec.Width=w;spec.Height=h;spec.Colors[0]=FramebufferFormat::RGBA8;spec.ColorCount=1;
            spec.memoryKind=GpuMemoryKind::Thumbnail;
            return spec;
        }
        auto PreviewTarget(int width,int height,BloomSettings bloom={})
        {
            auto storage=Storage(width,height);
            storage.Colors[0]=FramebufferFormat::RGBA16F;
            storage.Samples=4;
            storage.Depth=FramebufferFormat::Depth24Stencil8;
            storage.DepthRenderbuffer=true;
            // The card/studio already owns its display image. Only the linear pair belongs here.
            return RenderTarget::Create(RenderTargetDesc{storage,RenderTargetUsage::Attachment|RenderTargetUsage::Sampled,
                TargetSizeSource::Fixed,bloom});
        }
        // This local GL boundary copies a live source image to bounded display storage.
        // Restore all affected state before returning to scene submission.
        bool ReduceImage(const Asset::TextureView& src,glm::ivec2 extent,const FrameBuffer& dest,GLuint& fbo,GLuint* packedPreview)
        {
            GLint read{},draw{},unit{},bound{};
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
            glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
            const bool scissor=glIsEnabled(GL_SCISSOR_TEST),gamma=glIsEnabled(GL_FRAMEBUFFER_SRGB);
            if(!fbo)glGenFramebuffers(1,&fbo);
            glBindFramebuffer(GL_READ_FRAMEBUFFER,fbo);
            bool ok=bool(src.Bind(0));
            if(ok) {
                GLint id{};glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);
                glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,id,0);
                ok=glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
                if(ok) {
                    glReadBuffer(GL_COLOR_ATTACHMENT0);dest.Bind(FramebufferBinding::Draw);
                    glDisable(GL_SCISSOR_TEST);glDisable(GL_FRAMEBUFFER_SRGB);
                    const auto& s=dest.Description();
                    glBlitFramebuffer(0,0,extent.x,extent.y,0,0,s.Width,s.Height,GL_COLOR_BUFFER_BIT,GL_LINEAR);
                    if(packedPreview){
                        GLint image{};
                        glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&image);
                        const GLint logical[]{GL_BLUE,GL_GREEN,GL_RED,GL_ALPHA};
                        glTextureParameteriv(image,GL_TEXTURE_SWIZZLE_RGBA,logical);
                        *packedPreview=static_cast<GLuint>(image);
                    }
                }
            }
            if(scissor)glEnable(GL_SCISSOR_TEST);if(gamma)glEnable(GL_FRAMEBUFFER_SRGB);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,0,0);
            glBindFramebuffer(GL_READ_FRAMEBUFFER,read);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);
            glBindTexture(GL_TEXTURE_2D,bound);glActiveTexture(unit);
            return ok;
        }
        // The installed cubemaps have six PNG faces. WIC scales one representative
        // face on demand; the sky resource itself is never loaded to draw a card.
        bool SkyFace(int provider,std::vector<std::byte>& data,std::filesystem::path path={})
        {
            const HRESULT apartment=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            if(FAILED(apartment)&&apartment!=RPC_E_CHANGED_MODE)return false;
            struct Apartment { HRESULT status; ~Apartment(){if(SUCCEEDED(status))CoUninitialize();} } release{apartment};
            constexpr std::array folders{"Day","Night","","","","CourtyardDay","CourtyardNight"};
            if(path.empty()){
                if(provider<0 || provider>=int(folders.size()) || !*folders[provider])return false;
                auto file=RuntimeAssets::TryFile(std::string("Images/SkyBox/")+folders[provider]+"/posz.png");
                if(!file)return false;path=PathFromUtf8(*file);
            }
            using Microsoft::WRL::ComPtr;
            ComPtr<IWICImagingFactory> factory;ComPtr<IWICBitmapDecoder> decoder;ComPtr<IWICBitmapFrameDecode> face;
            ComPtr<IWICBitmapScaler> scaler;ComPtr<IWICFormatConverter> rgba;
            if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))
                || FAILED(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder))
                || FAILED(decoder->GetFrame(0,&face)) || FAILED(factory->CreateBitmapScaler(&scaler))
                || FAILED(scaler->Initialize(face.Get(),Pixels,Pixels,WICBitmapInterpolationModeFant))
                || FAILED(factory->CreateFormatConverter(&rgba))
                || FAILED(rgba->Initialize(scaler.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
            data.resize(Pixels*Pixels*4);
            return SUCCEEDED(rgba->CopyPixels(nullptr,Pixels*4,static_cast<UINT>(data.size()),reinterpret_cast<BYTE*>(data.data())));
        }
    }
    void TraceEnvironmentSelection(const char* stage,const SceneAssetRef& ref)
    {
        LoadingEvent("scene-environment",stage,ref.uri);
    }

    const GeometryTemplates::Request& GeometryProvider(size_t index)
    {
        using namespace GeometryTemplates;
        static const std::array<Request,10> all{Cube{},Plane{},Quad{},Grid{},Sphere{},Cylinder{},Cone{},Capsule{},Torus{},Diamond{}};
        return all.at(index);
    }
    StudioEnvironment StudioPreset(StudioProfile profile)
    {
        StudioEnvironment s;s.profile=profile;
        switch(profile){
        case StudioProfile::Daylight:
            s.background=StudioBackground::Skybox;s.keyColor={1.f,.96f,.88f};s.intensity=3.6f;s.yaw=-30.f;s.elevation=53.f;s.floor=false;break;
        case StudioProfile::Dark:
            s.background=StudioBackground::Solid;s.bottom={.075f,.085f,.105f};s.intensity=2.45f;s.yaw=52.f;s.elevation=29.f;break;
        case StudioProfile::Geometry:
            s.bottom={.12f,.15f,.18f};s.top={.27f,.30f,.33f};s.floor=false;s.grid=true;s.yaw=48.f;s.elevation=42.f;break;
        default:break;
        }
        return s;
    }
    struct ThumbnailService::State
    {
        SceneDocument& doc;
        std::map<std::string,Card,std::less<>> cards;
        std::vector<Job> visible;
        struct Exposure {std::string uri;int frame;double since;bool missing{};};
        std::vector<Exposure> sceneExposure;
        double lastSceneDemand{};
        // The bounded preview caches publish into the document's registries. Adoption
        // moves the cached records without a second mesh upload or texture decode.
        MaterialCache surfaces;
        ModelCache models;
        std::optional<RenderTarget> target;
        struct StudioImage {
            std::optional<RenderTarget> target;
            std::optional<FrameBuffer> resolved;
            std::optional<Asset::Texture> image;
            int width{},extent{};
            float anisotropy{};
            std::optional<BloomSettings> refusedPost;
            void RefreshPost(BloomSettings bloom,std::string& status){
                if(!target || !resolved || refusedPost==bloom)return;
                if(refusedPost){refusedPost.reset();status.clear();}
                if(target->Description().bloom==bloom)return;
                if(auto changed=target->SetBloom(bloom);!changed){refusedPost=bloom;status=changed.error().message;return;}
                if(auto shown=target->RefreshDisplay(*resolved);!shown)status=shown.error().message;
            }
        };
        struct SkyReview : StudioImage {MaterialStudioView camera;SceneAssetRef ref;std::string status;bool rendered{};} skyReview;
        bool releaseSkyView{};
        size_t skyFrames{};
        std::vector<SceneAssetRef> retiredSkies;
        enum class CacheState { Unavailable, Writing, Stored, Restored, MemoryOnly };
        struct FaceAtlas {EnvironmentRecord record;std::optional<FrameBuffer> buffer;std::optional<Asset::Texture> image;std::shared_ptr<std::atomic<CacheState>> cache;};
        std::map<std::string,FaceAtlas,std::less<>> atlases;
        struct SkyLoad {
            SceneAssetRef ref;
            std::future<Result<PreparedEnvironment>> read;
            std::shared_ptr<PreparedEnvironment> prepared;
            std::shared_ptr<std::atomic_bool> cancel;
            std::unique_ptr<EnvironmentProcessing> baking;
            std::optional<EnvironmentRecord> request;
            std::optional<EnvironmentRecord> openingRecord;
            bool reimport{},save{},skipResident{};
            std::string_view traceStage;
            std::optional<Asset::StagedRgbaUpload> upload;
            size_t offset{};
        } skyLoad;
        struct EnvironmentExport {
            std::unique_ptr<EnvironmentProcessing> processing;
            EnvironmentRecord record;
            float peak{};
            std::shared_ptr<std::atomic<CacheState>> status;
        };
        std::optional<EnvironmentExport> environmentExport;
        void PumpEnvironmentExport();
        std::map<std::string,int,std::less<>> tracedDemand;
        struct EnvironmentInspector {
            std::optional<FrameBuffer> target;
            std::optional<Asset::Texture> image;
            std::weak_ptr<const EnvironmentGeneration> generation;
            EnvironmentPreview mode{};
            unsigned mip{};
            float exposure{};
            EnvironmentFraming framing;
            bool raw{};
        } environmentInspector,environmentFaces;
        struct OriginalInspection {
            std::string revision,error;
            std::future<std::expected<Asset::RadiancePanorama,Asset::TextureError>> read;
            std::shared_ptr<std::atomic_bool> cancel;
            std::optional<Asset::RadiancePanorama> pixels;
            std::unique_ptr<EnvironmentOriginalPanorama> gpu;
            bool ready{};
        } originalInspection;
        void ReleaseOriginal(){
            if(originalInspection.cancel)originalInspection.cancel->store(true);
            originalInspection={};
        }
        int skyUploadFrame=-1;
        std::map<std::string,std::string,std::less<>> skyErrors;
        SceneAssetRef activeProjectSky;
        std::shared_ptr<void> studioSkyLease;
        Result<bool> LoadSky(const SceneAssetRef&,std::shared_ptr<PreparedEnvironment> prepared={},bool opening=false,const State* active=nullptr);
        struct DraftPreview : StudioImage {
            SceneAssetRef asset;
            MaterialHandle material;
            MaterialStudioView view;
            std::array<std::optional<TextureReference>,6> bindings;
            std::uint64_t applied{}, rendered{};
            size_t frames{};
            double submitMs{};
            _Entity subject;
            Asset::MeshHandle mesh;
            int provider=-1;
            std::string status;
        } draft;
        struct ModelPreview : StudioImage {
            SceneAssetRef asset;
            _Entity root;
            ModelInstanceBinding binding;
            std::vector<EntityRenderId> highlight,hidden;
            std::vector<MaterialHandle> assigned;
            std::set<std::string,std::less<>> retainedMaterials;
            Vec3f minimum{},maximum{},focusMin{},focusMax{},scale{1};
            std::vector<Project::ModelNodeEdit> poses;
            std::uint64_t session{};
            std::vector<FrameDebugLine> guides;
            struct Part { EntityRenderId id; Vec3f lo,hi; };
            std::vector<Part> parts;
            std::uint64_t revision{},bindings{};
            MaterialStudioView camera;
            size_t frames{};
            double submitMs{};
            std::string status;
        } modelStage;
        _Entity keyLight,studioFloor,studioSky;
        MaterialHandle floorMaterial;
        Vec3f keyDirection{},floorPosition{},floorScale{};
        Component::RenderLightComponent publishedKey;
        std::vector<FrameDebugLine> studioGuides;
        std::optional<InstalledVisual> activeSky,preparingSky;
        using SkyPixels=std::expected<Asset::DecodedTextureFile,Asset::TextureError>;
        std::future<SkyPixels> skyResult;
        bool PrepareInstalledSky(InstalledVisual,std::string&);
        bool PrepareSky(const StudioEnvironment&,std::string&);
        bool PrepareStudioFloor(SceneRenderResources&,Vec3f,Vec3f,std::string&);
        bool preparingEnvironment{};
        std::optional<FrameSubmission> submission;
        _Scene studio;
        EntityRenderId view;
        MaterialHandle clay,defaultSurface;
        size_t renders{},adoptions{};
        std::uint64_t revision=1;
        std::filesystem::path cacheDirectory;
        std::string device;
        std::vector<SceneAssetRef> invalidated;
        std::map<std::string,int,std::less<>> touched;
        std::optional<FrameBuffer> spare;
        struct ScenePreview {
            std::unique_ptr<SceneOpening> opening;
            std::optional<FrameSubmission> submission;
            std::optional<RenderTarget> color;
            PointShadowFrameBuffer point;
            CascadeShadowFrameBuffer sun;
            bool rendererReady{},sceneReady{},probeReady{},probeFallback{};
            double lastUse{};
            std::string failure;
        } scenePreview;
        bool StageScene(const Job&,Card&,MousePickFrameBuffer&);
        std::optional<Asset::StagedRgbaUpload> uploading;
        std::map<std::string,ThumbnailDisk::Signature> signatures;
        std::map<Asset::TextureHandle,size_t> ownedImageBytes;
        size_t imageBytes{};
        static constexpr size_t CachedImageBudget=128*1024*1024;
        static constexpr size_t ImageChunk=4*1024*1024;
        std::optional<Job> active;
        std::unique_ptr<const Asset::AssetDecodeJob> waitingCard;
        double retryCardAt{};
        // Cache reads precede cold generation and share the existing decode queue.
        std::optional<Asset::UploadTicket> sceneRead,inventoryTicket;
        std::unique_ptr<ThumbnailPreparation::Prepared> sceneReply;
        std::shared_ptr<ThumbnailDisk::SceneSignatures> sceneSignatures;
        std::string readingScene;
        uint64_t readingRevision{};
        bool cancelledRead{};
        void ReadVisibleScenes(bool defer,bool scrollingCards);
        void PublishCard(const std::string& uri,Card&& card);
        std::unique_ptr<ThumbnailPreparation::Prepared> pending,reply;
        std::optional<Asset::UploadTicket> ticket,writeTicket,authorTicket,prefetchTicket,environmentWrite;
        size_t openingImageBytes{};
        std::unique_ptr<Asset::AsyncUploadQueue> ownedQueue;
        Asset::AsyncUploadQueue* queue{};
        std::array<ThumbnailTransfer,2> transfers;
        bool obsolete{},decodingImage{},trim{},queueChecked{};
        GLuint imageReadFbo{};
        static constexpr size_t Reservation=DefaultModelRequestBytes+1024*1024;

        State(SceneDocument& owner,std::filesystem::path directory,Asset::AsyncUploadQueue* sharedWorker,size_t openingBytes)
            :doc(owner),cacheDirectory(std::move(directory)),openingImageBytes(openingBytes),queue(sharedWorker),queueChecked(sharedWorker!=nullptr)
        {
            visible.reserve(MaxPending);sceneExposure.reserve(MaxPending);
            auto string=[](GLenum field){auto s=glGetString(field);return s?reinterpret_cast<const char*>(s):"";};
            device=std::format("{}|{}|{}",string(GL_VENDOR),string(GL_RENDERER),string(GL_VERSION));
        }
        bool EnsureQueue()
        {
            if(queueChecked)return bool(queue);
            queueChecked=true;
            Asset::UploadLimits limits;limits.workers=1;limits.requests=3;limits.decodedPayloads=2;limits.queuedRequests=2;
            limits.frameBytes=limits.decodedBytes=limits.queuedBytes=std::max(Reservation+ThumbnailDisk::MaxBytes,EnvironmentCacheJobBytes);
            if(openingImageBytes){
                limits.workers=2;
                limits.decodedBytes=std::max(limits.decodedBytes,2*openingImageBytes);
                const auto openingLimit = std::max(openingImageBytes, StaticLighting::Maximum + (16u << 20));
                limits.queuedBytes=limits.frameBytes=std::max(limits.queuedBytes,openingLimit);
                limits.decodedBytes=std::max(limits.decodedBytes,openingLimit);
            }
            auto created=Asset::AsyncUploadQueue::Create(doc.Resources().Publication(),limits);
            if(created){ownedQueue=std::move(*created);queue=ownedQueue.get();}
            return bool(queue);
        }
        ~State(){
            ReleaseOriginal();
            if(scenePreview.opening)scenePreview.opening->cancelled.store(true,std::memory_order_release);
            if(ownedQueue)ownedQueue->Shutdown();
            Discard();
            if(imageReadFbo)glDeleteFramebuffers(1,&imageReadFbo);
        }
        std::expected<FrameBuffer,FramebufferError> Buffer(int w,int h)
        {
            if(spare && spare->Description().Width==w && spare->Description().Height==h){
                auto b=std::move(*spare);spare.reset();return b;
            }
            return FrameBuffer::Create(Storage(w,h));
        }
        void Discard()
        {
            if(pending)for(auto mesh:pending->model.meshes)(void)doc.Resources().RetireProjectMesh(mesh);
            scenePreview.opening.reset();scenePreview.sceneReady=false;scenePreview.failure.clear();
            waitingCard.reset();retryCardAt=0;uploading.reset();pending.reset();reply.reset();active.reset();obsolete=false;decodingImage=false;
        }
        void RetireModel(const std::string& uri)
        {
            auto node=models.models.extract(uri);if(!node)return;
            for(auto h:node.mapped().meshes)(void)doc.Resources().RetireProjectMesh(h);
            for(auto h:node.mapped().mirrored)if(h)(void)doc.Resources().RetireProjectMesh(h);
            touched.erase(uri);
        }
        void RetireMaterial(const std::string& uri)
        {
            auto node=surfaces.materials.extract(uri);if(!node)return;
            const auto handle=node.mapped().handle;auto live=doc.MaterialAssets().materials.find(uri);
            if(live==doc.MaterialAssets().materials.end()||live->second.handle!=handle){
                auto pub=doc.Resources().Publication().BeginPublication();
                (void)doc.Resources().Materials().Destroy(pub,handle);doc.Resources().Materials().Collect(pub);
            }
            touched.erase(uri);
        }
        void RetireImage(const std::string& uri)
        {
            auto node=surfaces.textures.extract(uri);signatures.erase(uri);if(!node)return;
            const auto handle=node.mapped().handle;
            auto shares=[&](const auto& pair){return pair.second.handle==handle;};
            if(!std::ranges::any_of(surfaces.textures,shares)){
                if(auto bytes=ownedImageBytes.extract(handle);bytes)imageBytes-=bytes.mapped();
                if(!std::ranges::any_of(doc.MaterialAssets().textures,shares))(void)doc.Resources().RetireProjectImage(handle);
            }
            touched.erase(uri);
        }
        void Trim()
        {
            if(!trim)return;
            auto oldest=[&](const auto& values,const auto& eligible){
                const std::string* key=nullptr;int age=INT_MAX;
                for(const auto& [uri,record]:values){
                    auto it=touched.find(uri);const int last=it==touched.end()?0:it->second;
                    if(last<age && eligible(uri)){age=last;key=&uri;}
                }
                return key?*key:std::string{};
            };
            auto any=[&](const std::string& uri){
                if(modelStage.asset.uri==uri || modelStage.retainedMaterials.contains(uri) || (active && active->item.ref.uri==uri))return false;
                if(!pending)return true;
                return !std::ranges::any_of(pending->images,[&](const auto& im){return im.uri==uri;}) &&
                    !std::ranges::any_of(pending->materials,[&](const auto& m){return m.first==uri;});
            };
            if(models.models.size()>2){RetireModel(oldest(models.models,any));return;}
            if(surfaces.materials.size()>12){auto key=oldest(surfaces.materials,any);if(!key.empty()){RetireMaterial(key);return;}}
            if(surfaces.textures.size()>16 || imageBytes>CachedImageBudget){
                auto unused=[&](const std::string& uri){
                    if(!any(uri))return false;
                    for(const auto& t:draft.bindings)if(t && t->asset.uri==uri)return false;
                    for(const auto& [k,m]:surfaces.materials)for(const auto& t:m.record.bindings)
                        if(t&&t->asset.uri==uri)return false;
                    return true;
                };
                auto uri=oldest(surfaces.textures,unused);
                if(!uri.empty()){RetireImage(uri);return;}
                auto key=oldest(surfaces.materials,any);if(!key.empty()){RetireMaterial(key);return;}
            }
            trim=false;
        }
        void InvalidateNow(const SceneAssetRef&);
        bool Start(ThumbnailPreparation::Work work,std::unique_ptr<ThumbnailPreparation::Prepared>* destination,
            std::optional<Asset::UploadTicket>& slot,size_t bytes)
        {
            if(!EnsureQueue())return false;
            auto task=std::make_unique<ThumbnailPreparation::Task>();task->work=std::move(work);task->destination=destination;
            std::unique_ptr<const Asset::AssetDecodeJob> job=std::move(task);
            auto submitted=queue->Submit(job,bytes);
            if(!submitted)return false;
            slot=*submitted;return true;
        }
        bool Poll(std::optional<Asset::UploadTicket>& slot)
        {
            if(!slot)return true;
            auto s=queue->Status(*slot);
            if(!s){slot.reset();return true;} // A retired generation has no result to wait for.
            if(s->state!=Asset::AsyncAssetState::Ready && s->state!=Asset::AsyncAssetState::Cancelled && s->state!=Asset::AsyncAssetState::Failed)return false;
            if(!queue->Release(*slot))return false;
            slot.reset();return true;
        }
        void Transfers();
        bool AdmitCard(Card& card)
        {
            if(!EnsureQueue()){card.error="The thumbnail worker is unavailable.";return true;}
            const double now=ImGui::GetTime();
            if(now<retryCardAt)return false;
            // Submit keeps the same job and its source ownership on backpressure.
            // A scene can also stage its validated lightmap. Stay within the
            // existing largest single job, including the descriptor envelope.
            auto result=queue->Submit(waitingCard,active->item.kind==AssetKind::Scene?EnvironmentCacheJobBytes:Reservation);
            if(result){ticket=*result;return false;}
            if(result.error().code==Asset::UploadCode::Capacity){
                if(!retryCardAt)LoadingEvent("card","waiting-for-capacity",active->item.ref.uri);
                retryCardAt=now+.025;return false;
            }
            card.error="The thumbnail worker could not admit this preview (queue code "+
                std::to_string(int(result.error().code))+").";
            return true;
        }
        bool Stage(const Job&,Card&,MousePickFrameBuffer&,PointShadowFrameBuffer&,CascadeShadowFrameBuffer&);
        void BorrowImage(const SceneAssetRef& ref){
            auto found=doc.MaterialAssets().textures.find(ref.uri);
            if(found!=doc.MaterialAssets().textures.end() && found->second.record.id==ref.id)
                surfaces.textures.try_emplace(ref.uri,found->second);
        }
        void AdoptImage(const std::string& uri){
            if(!doc.MaterialAssets().textures.contains(uri))if(auto node=surfaces.textures.extract(uri);node){
                const auto h=node.mapped().handle;
                doc.MaterialAssets().textures.insert(std::move(node));signatures.erase(uri);touched.erase(uri);
                if(auto bytes=ownedImageBytes.extract(h);bytes)imageBytes-=bytes.mapped();
                ++adoptions;
            }
        }
        void AdoptMaterial(const std::string& uri){
            auto it=surfaces.materials.find(uri);if(it==surfaces.materials.end())return;
            for(const auto& t:it->second.record.bindings)if(t)AdoptImage(t->asset.uri);
            if(!doc.MaterialAssets().materials.contains(uri)){
                doc.MaterialAssets().materials.insert(surfaces.materials.extract(it));touched.erase(uri);++adoptions;
            }
        }
        bool PrepareModelSubject(const AssetItem&,const ModelStudioView&,SceneRenderResources&,MaterialCache&,ModelCache&,Vec3f&,Vec3f&,std::string&);
        void Generate(const AssetItem&,Card&,MousePickFrameBuffer&,PointShadowFrameBuffer&,CascadeShadowFrameBuffer&);
        void Render(const AssetItem&,Card&,SceneRenderResources&,MaterialCache&,ModelCache&,
            MousePickFrameBuffer&,PointShadowFrameBuffer&,CascadeShadowFrameBuffer&, const MaterialStudioView* interactive=nullptr,const ModelStudioView* modelView=nullptr);
    };
    ThumbnailService::ThumbnailService(SceneDocument& d,const std::filesystem::path& directory,Asset::AsyncUploadQueue* sharedWorker,size_t openingBytes)
        :state(std::make_unique<State>(d,directory,sharedWorker,openingBytes)){}
    ThumbnailService::ThumbnailService(ThumbnailService&&) noexcept=default;
    Asset::AsyncUploadQueue* ThumbnailService::Queue() const
    {
        if(const auto& opening=state->scenePreview.opening)
            if(auto* queue=opening->worker.Queue())return queue;
        if(state->prefetchTicket && !state->Poll(state->prefetchTicket))return state->queue;
        return state->ticket||state->sceneRead||state->writeTicket||state->environmentWrite||
            state->authorTicket||state->inventoryTicket?state->queue:nullptr;
    }
    ThumbnailService::~ThumbnailService()=default;
    bool ThumbnailService::RetireScenePreview()
    {
        auto& s=*state;
        if(s.sceneRead){
            (void)s.queue->Cancel(*s.sceneRead);
            if(!s.Poll(s.sceneRead))return false;
            s.sceneReply.reset();
            s.readingScene.clear();
        }
        s.visible.clear();
        if (s.environmentExport) {
            s.environmentExport->status->store(State::CacheState::MemoryOnly);
            s.environmentExport.reset();
        }
        if(s.active && (s.active->item.kind==AssetKind::Scene || !s.active->needResource)){
            s.obsolete=true;
            if(auto& opening=s.scenePreview.opening){
                opening->cancelled.store(true,std::memory_order_release);
                auto& worker=*opening->worker.state;
                if(!worker.Poll(worker.authorTicket))return false;
            }
            if(s.ticket){(void)s.queue->Cancel(*s.ticket);if(!s.Poll(s.ticket))return false;}
            // A partial preview can own a whole lighting generation and
            // gigabytes of material images. Release it before admission.
            s.Discard();
        }
        s.scenePreview=State::ScenePreview();
        return true;
    }
    std::optional<Asset::SamplerDesc> ThumbnailService::Sampler(const SceneAssetRef& ref) const
    {
        auto i=state->cards.find(ref.uri);
        if(i==state->cards.end())return {};
        if(i->second.inheritsWorldSampler){
            auto& resources=state->doc.Resources();auto access=resources.Publication().BeginFrame();
            auto bindings=resources.ForFrame(access).bindings;
            if(auto sampler=bindings.samplers.Acquire(access,bindings.worldSampler))return (*sampler)->Description();
            return {};
        }
        return i->second.sampler;
    }
    bool ThumbnailService::CardsPending() const {return state->active || !state->visible.empty() || state->sceneRead;}
    size_t ThumbnailService::Entries() const{return state->cards.size();}
    size_t ThumbnailService::RenderCount() const{return state->renders;}
    void ThumbnailService::RetryFailedCard(const AssetItem& item)
    {
        auto it=state->cards.find(item.ref.uri);
        if(it!=state->cards.end() && !it->second.error.empty())state->cards.erase(it);
    }

    const char* ThumbnailService::Error(const AssetItem& item) const
    {
        auto it=state->cards.find(item.ref.uri);return it!=state->cards.end()?it->second.error.c_str():"";
    }
    const ModelCache::Published* ThumbnailService::Model(const SceneAssetRef& ref) const
    {
        const auto& live=state->doc.ModelAssets().models;
        if(auto it=live.find(ref.uri);it!=live.end() && it->second.record.id==ref.id)return &it->second;
        if(auto it=state->models.models.find(ref.uri);it!=state->models.models.end() && it->second.record.id==ref.id)return &it->second;
        return nullptr;
    }
    size_t ThumbnailService::Adoptions() const{return state->adoptions;}
    void ThumbnailService::Adopt(const SceneAssetRef& ref)
    {
        auto& s=*state;
        if(auto model=s.models.models.find(ref.uri);model!=s.models.models.end()){
            const auto base=ref.uri.substr(0,ref.uri.rfind('/'))+"/Materials/";
            for(auto id:model->second.record.materialIds)s.AdoptMaterial(base+FormatId(id)+".gematerial");
            for(const auto& [key,mat]:model->second.record.defaults)s.AdoptMaterial(mat.uri);
            if(!s.doc.ModelAssets().models.contains(ref.uri)){
                s.doc.ModelAssets().models.insert(s.models.models.extract(model));s.touched.erase(ref.uri);++s.adoptions;
            }
        }else if(ref.uri.ends_with(".gematerial"))s.AdoptMaterial(ref.uri);
        else if(ref.uri.ends_with(".getexture"))s.AdoptImage(ref.uri);
    }
    bool ThumbnailService::DrawCached(const AssetItem& item, ImVec2 a, ImVec2 b)
    {
        const auto found = state->cards.find(item.ref.uri);
        if (found == state->cards.end() || !found->second.image) return false;
        if (b.x > a.x && b.y > a.y && ImGui::IsRectVisible(a, b)) {
            found->second.lastFrame = ImGui::GetFrameCount();
            DrawCardImage(found->second, a, b);
        }
        return true;
    }

    void ThumbnailService::Draw(const AssetItem& item,ImVec2 a,ImVec2 b,bool priority,bool compact)
    {
        if(b.x<=a.x || b.y<=a.y || !ImGui::IsRectVisible(a,b))return;
        auto& s=*state;auto it=s.cards.find(item.ref.uri);
        const int frame=ImGui::GetFrameCount();
        if(it!=s.cards.end()) {
            auto& card=it->second;
            if(card.image && card.lastFrame<frame-1)LoadingEvent("card","resident-visible",item.ref.uri);
            card.lastFrame=frame;
            if(card.image) {
                DrawCardImage(card,a,b);
            }else if(!card.error.empty()){
                auto& draw=*ImGui::GetWindowDrawList();
                D::TextClipped(draw,a,b,compact?"!":"Preview unavailable",D::Font(D::Type::Caption),D::Muted);
            }
            if(!priority || item.kind!=AssetKind::Model || Model(item.ref) || !card.error.empty())return;
        }else{
            auto& draw=*ImGui::GetWindowDrawList();
            if(compact)D::Glyph(draw,D::Icon::Environments,{(a.x+b.x)*.5f,(a.y+b.y)*.5f},(b.x-a.x)*.68f,D::Muted);
            else D::TextClipped(draw,a,b,"Loading preview",D::Font(D::Type::Caption),D::Muted);
        }
        if(item.kind==AssetKind::Scene){
            std::erase_if(s.sceneExposure,[&](const auto& e){return e.frame<frame-1;});
            auto seen=std::ranges::find(s.sceneExposure,item.ref.uri,&State::Exposure::uri);
            if(seen==s.sceneExposure.end()){
                if(s.sceneExposure.size()>=MaxPending)return;
                s.sceneExposure.push_back({item.ref.uri,frame,ImGui::GetTime()});
            }else seen->frame=frame;
        }
        QueueRequest(item,priority);
    }
    void ThumbnailService::RequestModel(const AssetItem& item){if(!Model(item.ref))QueueRequest(item,true);}
    bool ThumbnailService::ScheduleAuthoring(std::function<void()> work,size_t reservation,bool inventory)
    {
        auto& s=*state;
        auto& ticket=inventory?s.inventoryTicket:s.authorTicket;
        if((inventory && s.skyLoad.ref.id) || !s.Poll(ticket))return false;
        return s.Start([work=std::move(work)](const Asset::UploadCancellation& stop){
            if(!stop.StopRequested())work();
            return std::unique_ptr<ThumbnailPreparation::Prepared>{};
        },nullptr,ticket,reservation);
    }
    bool ThumbnailService::ScheduleOpeningPrefetch(std::function<void()> work,size_t reservation)
    {
        auto& s=*state;
        if(!s.openingImageBytes || !s.Poll(s.prefetchTicket))return false;
        return s.Start([work=std::move(work)](const Asset::UploadCancellation& stop){
            if(!stop.StopRequested())work();
            return std::unique_ptr<ThumbnailPreparation::Prepared>{};
        },nullptr,s.prefetchTicket,reservation);
    }
    bool ThumbnailService::OpeningPrefetchAvailable(){return state->openingImageBytes && state->Poll(state->prefetchTicket);}
    bool ThumbnailService::DrainOpeningJobs(bool cancel)
    {
        auto& s = *state;
        if (cancel && s.skyLoad.cancel) s.skyLoad.cancel->store(true);
        bool drained = true;
        for (auto* ticket : {&s.authorTicket, &s.prefetchTicket, &s.inventoryTicket, &s.environmentWrite, &s.ticket, &s.sceneRead}) {
            if (!*ticket) continue;
            if (cancel) (void)s.queue->Cancel(**ticket);
            drained &= s.Poll(*ticket);
        }
        return drained;
    }
    void ThumbnailService::FinishOpeningJobs()
    {
        auto& s=*state;
        if(!s.openingImageBytes)return;
        // All opening futures have been consumed. Return the live browser to its
        // original single-worker, thumbnail-sized budget on its next request.
        s.ownedQueue.reset();
        s.authorTicket.reset();s.prefetchTicket.reset();s.environmentWrite.reset();s.inventoryTicket.reset();
        s.queue=nullptr;s.queueChecked=false;s.openingImageBytes=0;
    }
    void ThumbnailService::QueueRequest(const AssetItem& item,bool priority,bool needResource)
    {
        auto& s=*state;const int frame=ImGui::GetFrameCount();
        auto pending=std::ranges::find_if(s.visible,[&](auto& job){return job.item.ref==item.ref;});
        if(pending!=s.visible.end()){pending->priority|=priority;pending->needResource|=needResource;pending->frame=frame;return;}
        if(s.visible.size()==MaxPending) {
            if(!priority)return;
            s.visible.pop_back();
        }
        if(LoadingTrace()){
            auto [entry,first]=s.tracedDemand.try_emplace(item.ref.uri,frame);
            if(first)LoadingEvent("card","visible-demand",item.ref.uri);
            entry->second=frame;
        }
        s.visible.push_back({item,frame,priority,needResource});
    }
    void ThumbnailService::Invalidate(const SceneAssetRef& ref)
    {
        auto& s=*state;
        s.invalidated.push_back(ref);
    }
    void ThumbnailService::State::InvalidateNow(const SceneAssetRef& ref)
    {
        for(auto& e:sceneExposure)if(e.uri==ref.uri)e.missing=false;
        if(std::ranges::any_of(draft.bindings,[&](const auto& t){return t && t->asset==ref;}))draft.applied=draft.rendered=0;
        std::erase_if(cards,[&](const auto& x){return x.first==ref.uri||x.second.dependencies.contains(ref.id);});
        modelStage.bindings=modelStage.revision=0;
        // A reload can retire a document-owned image borrowed by another
        // preview. Its finished pixels remain valid, but retire stale GPU bindings.
        std::vector<std::string> stale;
        {
            auto access=doc.Resources().Publication().BeginFrame();
            const auto& textures=doc.Resources().ForFrame(access).bindings.textures;
            for(const auto& [uri,image]:surfaces.textures)
                if(!textures.Acquire(access,image.handle))stale.push_back(uri);
        }
        for(auto it=models.models.begin();it!=models.models.end();){
            const auto& record=it->second.record;
            const bool affected=it->first==ref.uri||std::ranges::contains(record.materialIds,ref.id)
                ||std::ranges::any_of(record.textureAssets,[&](const auto& t){return t.id==ref.id;});
            auto here=it++;if(affected && here->first!=modelStage.asset.uri)RetireModel(std::string(here->first));
        }
        for(auto it=surfaces.materials.begin();it!=surfaces.materials.end();){
            const bool affected=it->first==ref.uri||std::ranges::any_of(it->second.record.bindings,[&](const auto& t){return t&&(t->asset.id==ref.id||std::ranges::contains(stale,t->asset.uri));});
            auto here=it++;if(affected)RetireMaterial(std::string(here->first));
        }
        for(const auto& uri:stale)RetireImage(uri);
        RetireImage(ref.uri);
        if(active && (!pending||active->item.kind==AssetKind::Scene||active->item.ref==ref||pending->entry.ids.contains(ref.id)))obsolete=true;
        ++revision;
    }
    void ThumbnailService::State::Transfers()
    {
        if(!Poll(writeTicket))return;
        for(auto& transfer:transfers){
            if(!transfer.fence)continue;
            const auto ready=transfer.PollFence();
            if(ready==GL_WAIT_FAILED){transfer.Clear();continue;}
            if(ready!=GL_ALREADY_SIGNALED && ready!=GL_CONDITION_SATISFIED)continue;
            if(!transfer.reading){
                auto it=cards.find(transfer.uri);
                if(it==cards.end()||it->second.revision!=transfer.revision||!it->second.pixels){transfer.Clear();continue;}
                transfer.Read(*it->second.pixels,it->second.packedPreview!=0);return;
            }
            if(transfer.Copy()){
                auto work=[directory=cacheDirectory,project=doc.Project(),proof=sceneSignatures,entry=std::move(transfer.entry)](const Asset::UploadCancellation& stop) mutable {
                    if(!entry.pendingFiles.empty()){
                        if(!proof)return std::unique_ptr<ThumbnailPreparation::Prepared>{};
                        auto lease=proof->Begin(directory);
                        for(const auto& uri:entry.pendingFiles){
                            auto path=ThumbnailDisk::DependencyPath(project,uri);
                            std::error_code error;
                            if(stop.StopRequested() || !path || std::filesystem::last_write_time(*path,error)>entry.started ||
                               error || !entry.ChargeFile(uri.size()))return std::unique_ptr<ThumbnailPreparation::Prepared>{};
                            auto signature=proof->Get(*path,stop);
                            if(!signature)return std::unique_ptr<ThumbnailPreparation::Prepared>{};
                            entry.files.push_back({uri,*signature});
                        }
                        proof->Flush();
                    }
                    if(!stop.StopRequested())ThumbnailDisk::Save(directory,entry);
                    return std::unique_ptr<ThumbnailPreparation::Prepared>{};
                };
                Start(std::move(work),nullptr,writeTicket,ThumbnailDisk::MaxBytes);
            }
            transfer.Clear();return;
        }
    }
    bool ThumbnailService::State::Stage(const Job& job,Card& card,MousePickFrameBuffer& picking,
        PointShadowFrameBuffer& point,CascadeShadowFrameBuffer& sun)
    {
        const auto& item=job.item;const auto& uri=item.ref.uri;
        const auto& project=item.collection?*item.collection:doc.Project();
        if(!pending){
            if(reply)pending=std::move(reply);
            else{
                if(authorTicket)return false;
                if(waitingCard)return AdmitCard(card);
                const bool needResources=item.kind==AssetKind::Scene || job.needResource || (job.priority&&item.kind==AssetKind::Model);
                std::optional<ModelRecord> imported;
                auto& candidate=doc.ModelAssets().pendingImport;
                if(item.kind==AssetKind::Model && item.stageLease && item.stageLease->model){
                    imported=std::move(item.stageLease->model);item.stageLease->model.reset();
                }else if(item.kind==AssetKind::Model && !item.stageLease && candidate && candidate->id==item.ref.id && candidate->uri==uri){
                    imported=std::move(candidate);candidate.reset();
                }
                std::string shareKey;std::vector<std::uint64_t> sharedMaterials;
                if(item.kind==AssetKind::Model && !item.collection){
                    const auto folder=uri.substr(0,uri.rfind('/')+1);const auto& live=doc.ModelAssets().models;
                    if(auto other=live.lower_bound(folder);other!=live.end() && other->first.starts_with(folder)){
                        shareKey=other->second.record.geometryKey;sharedMaterials=other->second.record.materialIds;
                    }
                }
                std::map<std::string,EnvironmentRecord,std::less<>> residentSkies;
                if(item.kind==AssetKind::Scene)for(const auto& [key,atlas]:atlases)
                    if(atlas.record.IsHdr() && doc.EnvironmentProducts({atlas.record.id,key}))residentSkies.emplace(key,atlas.record);
                if(!sceneSignatures)sceneSignatures=std::make_shared<ThumbnailDisk::SceneSignatures>();
                auto task=std::make_unique<ThumbnailPreparation::Task>();
                task->destination=&reply;
                constexpr size_t maxLighting=EnvironmentCacheJobBytes-Reservation-16*StaticLighting::MiB;
                const auto lightingBudget=item.kind==AssetKind::Scene?std::min(maxLighting,StaticLighting::Device().Ceiling()):0;
                ThumbnailPreparation::PreviewBudget preview;
                if (item.kind == AssetKind::Scene) {
                    preview.available = GpuMemoryCharge::Forecast(StaticLighting::Legacy + 1).available;
                    preview.resident = SceneTransitionPlan::Snapshot(&doc);
                }
                task->work=[project,item,needResources,directory=cacheDirectory,driver=device,lightingBudget,preview=std::move(preview),proof=sceneSignatures,residentSkies=std::move(residentSkies),
                    imported=std::move(imported),shareKey=std::move(shareKey),sharedMaterials=std::move(sharedMaterials)](const Asset::UploadCancellation& stop) mutable {
                    if(item.kind==AssetKind::Environment){
                        auto p=std::make_unique<ThumbnailPreparation::Prepared>();p->entry.topLeft=true;
                        std::filesystem::path file;
                        if(item.provider==-2)file=PathFromUtf8(item.folder);
                        else if(item.ref.id){
                            auto env=ReadEnvironment(project,item.ref.uri);
                            if(!env || env->id!=item.ref.id){p->error=env?"Environment identity changed.":env.error().detail;return p;}
                            auto uri=env->IsHdr()?item.ref.uri.substr(0,item.ref.uri.rfind('/')+1)+"Preview-"+env->panorama.revision+".bmp":env->faces[4].uri;
                            auto face=ResolveProjectUri(project.Root(),uri);
                            if(!face){p->error=face.error().detail;return p;}file=*face;
                        }
                        p->cached=SkyFace(item.provider,p->entry.pixels,file);
                        if(!p->cached)p->error="Could not read the published preview image for "+item.label+".";
                        LoadingEvent("card",p->cached?"preview-restored":"preview-read-failed",item.ref.uri);
                        return p;
                    }
                    auto result=ThumbnailPreparation::Prepare(project,item,needResources,directory,driver,stop,std::move(imported),std::move(shareKey),std::move(sharedMaterials),std::move(residentSkies),proof.get(),lightingBudget,&preview);
                    LoadingEvent("card",result && result->cached?"disk-hit":"prepared-source",item.ref.uri);
                    return result;
                };
                waitingCard=std::move(task);
                return AdmitCard(card);
            }
        }
        auto& work=*pending;
        if(!work.error.empty()){card.error=work.error;return true;}
        if(work.cached){
            auto& hit=work.entry;
            auto frame=Buffer(hit.w,hit.h);
            if(!frame||!RestoreThumbnail(*frame,hit)){card.error="Cached preview could not be published.";return true;}
            card.size={hit.w,hit.h};card.topLeft=hit.topLeft;card.dependencies=std::move(hit.ids);
            if(work.sampler){
                card.inheritsWorldSampler=work.inheritsWorldSampler;
                auto sampler=Manager::AssetsManager::GetSampler(*work.sampler);
                if(sampler){
                    auto access=doc.Resources().Publication().BeginFrame();
                    auto actual=doc.Resources().ForFrame(access).bindings.samplers.Acquire(access,*sampler);
                    if(actual)card.sampler=(*actual)->Description();
                }
            }
            card.pixels.emplace(std::move(*frame));
            return true;
        }
        if(item.kind==AssetKind::Scene)return StageScene(job,card,picking);
        if(authorTicket)return false;
        if(work.imageIndex<work.images.size()){
            auto& image=work.images[work.imageIndex];const auto& t=image.record;auto& resources=doc.Resources();
            BorrowImage({t.id,image.uri});
            const auto prior=surfaces.textures.find(image.uri);
            if(prior==surfaces.textures.end()){
                const auto revisionText=std::format("{:016x}",image.content?image.content->revision:0);
                auto matches=[&](const auto& entry){
                    const auto& i=entry.second;
                    auto known=signatures.find(entry.first);
                    return image.content && i.revision==revisionText &&
                        (!i.digest || *i.digest==image.content->sha256) &&
                        (i.record.source==t.source || (known!=signatures.end() && known->second==*image.content)) &&
                        i.record.colorSpace==t.colorSpace &&
                        i.record.mips==t.mips && i.record.orientation==t.orientation;
                };
                const MaterialCache::Image* shared=nullptr;
                if(auto it=std::ranges::find_if(surfaces.textures,matches);it!=surfaces.textures.end())shared=&it->second;
                else if(auto it=std::ranges::find_if(doc.MaterialAssets().textures,matches);it!=doc.MaterialAssets().textures.end())shared=&it->second;
                if(shared){
                    if(t.Sampling().UsesBorder2D()){
                        auto full=resources.PrepareProjectImageBorder(shared->handle);
                        if(!full){card.error=DescribeSceneResourceError(full.error());return true;}
                    }
                    surfaces.textures.emplace(image.uri,MaterialCache::Image{t,shared->revision,shared->handle,shared->digest});
                }
                else{
                    if(!image.decoded && !decodingImage){
                        if(!Start([project,t](const Asset::UploadCancellation& stop){
                            auto p=std::make_unique<ThumbnailPreparation::Prepared>();
                            if(stop.StopRequested())return p;
                            auto im=PrepareProjectImage(project,t);
                            if(im){ThumbnailPreparation::Orient(im->image,t);p->singleImage.emplace(std::move(*im));}
                            else p->error=im.error().detail;
                            return p;
                        },&reply,ticket,Reservation)){card.error="Texture preparation is unavailable.";return true;}
                        decodingImage=true;return false;
                    }
                    if(image.decodedRevision.empty())image.decodedRevision=revisionText;
                    if(decodingImage){
                        decodingImage=false;
                        if(!reply||!reply->singleImage){card.error=reply&&!reply->error.empty()?reply->error:"Texture preparation failed.";return true;}
                        image.decodedRevision=std::move(reply->singleImage->revision);
                        if(image.content&&image.decodedRevision!=revisionText){card.error="Texture source changed during preparation. Reload the asset.";return true;}
                        image.decoded.emplace(std::move(reply->singleImage->image));reply.reset();
                    }
                    const auto& im=*image.decoded;Asset::TextureDesc desc;
                    desc.width=im.width;desc.height=im.height;desc.colorSpace=t.colorSpace;desc.mips=t.mips;desc.orientation=t.orientation;
                    std::expected<Asset::TextureHandle,SceneResourceError> uploaded;
                    if(im.rgba.size()<=ImageChunk)uploaded=resources.PublishProjectImage(desc,im.rgba);
                    else{
                        if(!uploading){
                            auto begun=Asset::StagedRgbaUpload::Begin(desc);
                            if(!begun){card.error=begun.error().message;return true;}
                            uploading.emplace(std::move(*begun));return false;
                        }
                        if(uploading->Rows()<im.height){
                            const size_t stride=size_t(im.width)*4;
                            const auto offset=size_t(uploading->Rows())*stride;
                            const auto bytes=std::min(im.rgba.size()-offset,std::max<size_t>(1,ImageChunk/stride)*stride);
                            auto wrote=uploading->Append(std::span(im.rgba).subspan(offset,bytes));
                            if(!wrote){card.error=wrote.error().message;return true;}
                            return false;
                        }
                        auto gpu=uploading->Finish();uploading.reset();
                        if(!gpu){card.error=gpu.error().message;return true;}
                        uploaded=resources.PublishProjectImage(std::move(*gpu));
                    }
                    if(!uploaded){card.error=DescribeSceneResourceError(uploaded.error());return true;}
                    const size_t bytes=im.rgba.size()+(t.mips==Asset::TextureMipIntent::Generate?im.rgba.size()/3:0);
                    ownedImageBytes.emplace(*uploaded,bytes);imageBytes+=bytes;
                    surfaces.textures.emplace(image.uri,MaterialCache::Image{t,std::move(image.decodedRevision),*uploaded});++surfaces.uploads;
                }
            }
            if(image.content)signatures.insert_or_assign(image.uri,*image.content);
            image.decoded.reset();reply.reset();decodingImage=false;uploading.reset();
            touched[image.uri]=job.frame;++work.imageIndex;trim=true;return false;
        }
        if(work.materialIndex<work.materials.size()){
            const auto& [key,m]=work.materials[work.materialIndex++];
            if(auto live=doc.MaterialAssets().materials.find(key);live!=doc.MaterialAssets().materials.end())surfaces.materials.try_emplace(key,live->second);
            if(!surfaces.materials.contains(key)){
                auto published=PublishPreparedMaterial(project,key,m,doc.Resources(),surfaces);
                if(!published){card.error=published.error().detail;return true;}
            }
            touched[key]=job.frame;trim=true;return false;
        }
        if(work.sharedModel){
            auto& live=doc.ModelAssets();
            bool shared=false;
            for(const auto& [other,source]:live.models)if(ShareModelGeometry(source,*work.sharedModel,live)){shared=true;break;}
            if(!shared){card.error="Shared source geometry has retired. Reopen the model.";return true;}
            for(auto& [key,mat]:work.materials)AdoptMaterial(key);
        }
        if(work.model.record.id){
            auto& built=work.model;auto& meshes=built.record.model.meshes;
            if(!models.models.contains(uri) && built.meshes.size()<meshes.size()){
                auto& mesh=meshes[built.meshes.size()];
                auto h=doc.Resources().PublishProjectMesh(std::move(*mesh.geometry));
                mesh.geometry.reset();
                if(!h){card.error=DescribeSceneResourceError(h.error());return true;}
                built.meshes.push_back(h->handle);return false;
            }
            if(!models.models.contains(uri)){models.models.emplace(uri,std::move(built));built.meshes.clear();}
            touched[uri]=job.frame;trim=true;
        }
        if(auto prior=cards.find(uri);prior!=cards.end()&&prior->second.image){
            // The Inspector requested resources for an existing cached card.
            card=std::move(prior->second);card.image.reset();card.lastFrame=job.frame;return true;
        }
        Generate(item,card,picking,point,sun);++renders;
        if(card.pixels&&!work.entry.files.empty()){
            card.dependencies.insert(work.entry.ids.begin(),work.entry.ids.end());
            auto& e=work.entry;e.w=card.size.x;e.h=card.size.y;e.topLeft=card.topLeft;
            for(auto& t:transfers)if(!t.fence){t.Arm(std::move(e),uri,card.revision);break;}
        }
        return true;
    }
    bool ThumbnailService::State::StageScene(const Job& job,Card& card,MousePickFrameBuffer& picking)
    {
        auto& preview=scenePreview;
        preview.lastUse=ImGui::GetTime();
        const auto fail=[&](std::string detail){
            if(preview.opening){
                auto& opening=*preview.opening;
                opening.cancelled.store(true,std::memory_order_release);
                auto& loader=*opening.worker.state;
                if(!loader.Poll(loader.authorTicket)){preview.failure=std::move(detail);return false;}
            }
            card.error=std::move(detail);return true;
        };
        if(!preview.failure.empty())return fail(std::exchange(preview.failure,{}));
        if(!preview.opening){
            if(!pending->scene)return fail("The saved scene could not be read.");
            auto next=doc.BeginPreview(job.item.ref.uri,std::move(*pending->scene),std::move(pending->lightmap));
            pending->scene.reset();
            if(!next)return fail(next.error().detail);
            preview.opening=std::make_unique<SceneOpening>(std::move(*next),cacheDirectory,queue,&doc);
            preview.opening->plan.retained = std::move(pending->retained);
            return false;
        }
        auto& opening=*preview.opening;
        if(!pending->installedSkies.empty()){
            auto& loader=*opening.worker.state;
            loader.preparingEnvironment=false;
            std::string status;
            if(!loader.PrepareInstalledSky(*pending->installedSkies.begin(),status))
                return loader.preparingEnvironment?false:fail(std::move(status));
            pending->installedSkies.erase(pending->installedSkies.begin());
            return false;
        }
        if(!preview.sceneReady){
            opening.Dispatch();
            auto ready=opening.Advance();
            if(!ready)return fail(ready.error().detail);
            preview.sceneReady=*ready;
            return false;
        }
        auto& saved=*opening.doc;
        auto skies=saved.PendingSkies();
        if(!skies.empty()){
            const auto [id,ref]=skies.front();
            Result<bool> ready=false;
            auto verified=pending->verifiedSkies.find(ref.uri);
            const auto atlas=atlases.find(ref.uri);
            if(verified!=pending->verifiedSkies.end() && atlas!=atlases.end() && verified->second==atlas->second.record)
                ready=saved.ReusePreviewEnvironment(doc,ref);
            if(ready && !*ready)ready=opening.worker.PrepareSky(ref);
            if(!ready)return fail(ready.error().detail);
            if(!*ready)return false;
            // The thumbnail document is transient. Retain its completed HDR generation in
            // the project's admitted cache so another card or an explicit open can reuse it.
            if(!doc.HasSky(ref)){
                const auto* record=opening.worker.SkyDetails(ref);
                if(record && record->IsHdr()){
                    auto retained=doc.ReusePreviewEnvironment(saved,ref);
                    if(retained && *retained){
                        std::erase_if(atlases,[&](const auto& entry){return !doc.HasSky({entry.second.record.id,entry.first});});
                        auto& atlas=atlases[ref.uri];atlas.record=*record;
                        const auto cache=saved.EnvironmentProducts(ref)->Restored()?CacheState::Restored:CacheState::MemoryOnly;
                        atlas.cache=std::make_shared<std::atomic<CacheState>>(cache);
                        LoadingEvent("environment","retained-thumbnail-generation",ref.uri);
                    }
                }
            }
            if(auto bound=saved.BindProjectSky(saved.Scene(),id,ref);!bound)return fail(bound.error().detail);
            saved.FinishSky(id);
            return false;
        }
        auto& loader=*opening.worker.state;
        if(!loader.Poll(loader.authorTicket))return false;
        const auto& local=saved.ViewSettings().localProbe;
        const bool field=saved.ViewSettings().NeedsIndirectReceiver();
        if(field){
            auto linked=saved.Resources().PrepareLocalProbeReceivers(saved.ActiveIndirectReceiver());
            if(!linked)return fail(DescribeSceneResourceError(linked.error()));
            if(!*linked)return false;
        }
        if(local && local->Active() && saved.ViewSettings().iblEnabled && !preview.probeReady){
            auto ready=loader.LoadSky(local->environment,{},true,this);
            if(ready && !*ready)return false;
            if(ready && saved.LocalProbeProducts(*local)){
                auto linked=saved.Resources().PrepareLocalProbeReceivers(saved.ActiveIndirectReceiver());
                if(linked && !*linked)return false;
                preview.probeFallback=!linked;
            }else preview.probeFallback=true;
            preview.probeReady=true;
        }
        if(!preview.rendererReady){
            if(!preview.submission){
                auto created=FrameSubmission::BeginCreate();
                if(!created)return fail(DescribeSubmissionError(created.error()));
                preview.submission.emplace(std::move(*created));
            }
            auto ready=preview.submission->AdvanceCreation();
            if(!ready)return fail(DescribeSubmissionError(ready.error()));
            preview.rendererReady=*ready;return false;
        }
        constexpr auto width=ThumbnailDisk::SceneWidth,height=ThumbnailDisk::SceneHeight;
        if(!preview.color){
            auto target=PreviewTarget(width,height,saved.ViewSettings().bloom[0]);
            if(!target)return fail(target.error().message);
            preview.color.emplace(std::move(*target));return false;
        }
        auto transfer=std::ranges::find_if(transfers,[](const auto& t){return !t.fence;});
        if(transfer==transfers.end())return false;

        auto& scene=saved.Scene();
        auto& resources=saved.Resources();
        const auto& settings=saved.ViewSettings();
        auto identity=scene.CreateEditorViewIdentity();
        if(!identity)return fail("The scene camera is unavailable.");
        auto access=resources.Publication().BeginFrame();
        auto bindings=resources.ForFrame(access);
        CameraSnapshotDesc lens;
        lens.exposureEV=settings.exposureEV[0];
        lens.toneMapping=settings.toneMapping[0];
        lens.viewport.logicalSize={width,height};lens.viewport.pixelSize={width,height};
        lens.orientation=glm::dquat(glm::dvec3(-.40,.45,0));
        lens.position=lens.orientation*glm::dvec3(0,0,10);
        const EntityRecord* primary=nullptr;
        for(const auto& e:saved.Entities())if(e.camera && e.camera->primary){
            if(primary){primary=nullptr;break;}
            primary=&e;
        }
        if(primary)if(auto id=saved.Resolve(primary->id))
            if(auto authored=scene.SnapshotSceneCamera(*id,bindings,lens.viewport))lens=authored->Description();
        lens.visibleLayers&=settings.visibleLayers;
        auto snapshot=CameraSnapshot::Create(lens);
        if(!snapshot)return fail("The saved camera projection is invalid.");
        auto camera=FrameCamera::FromSnapshot(*identity,*snapshot);
        auto& submit=*preview.submission;
        submit.InvalidatePassContents();
        submit.PrepareProjectLightView(camera);
        RenderExtractionStats stats;
        auto frame=ExtractRenderFrame(scene,bindings,stats,{&camera,1});
        if(!frame){
            if(auto cause=std::get_if<FrameError>(&frame.error().cause);cause && cause->section==FrameSection::Lights)
                return fail("The saved view exceeds its light capacity.");
            return fail("The saved scene could not be rendered.");
        }
        const auto splits=EditorCore::CameraCascadeSplits(settings.cascadeSplits,.1,1000,lens.nearPlane,lens.farPlane).value_or(settings.cascadeSplits);
        FrameSubmissionDesc draw{*preview.color,picking,preview.point,preview.sun,resources.Pipelines(),splits,
            float(lens.verticalFovRadians),float(width)/height,float(lens.nearPlane),float(lens.farPlane)};
        // Card-sized shadow maps are private to this renderer. Never overwrite the viewport's cached depths.
        draw.shadowOwner=&preview;
        draw.ensureShadows=[](void* owner,bool cascade,bool point)->FramebufferResult{
            auto& view=*static_cast<ScenePreview*>(owner);
            if(cascade && !view.sun){
                auto made=CascadeShadowFrameBuffer::Create(width,width,5);
                if(!made)return std::unexpected(made.error());
                view.sun=std::move(*made);
            }
            if(point && !view.point){
                auto made=PointShadowFrameBuffer::Create(width,width);
                if(!made)return std::unexpected(made.error());
                view.point=std::move(*made);
            }
            return {};
        };
        const Vec4f clear(settings.background==BackgroundType::Gradient?settings.gradientBottom:settings.backgroundColor,1);
        draw.pickingEnabled=false;draw.texelScaledPointShadows=true;draw.smoothPunctualFalloff=true;
        float skyScale=1.f;draw.projectSkySrgb=saved.UsesProjectSky(&skyScale,settings.iblEnabled?&draw.environmentLighting:nullptr);
        draw.iblIntensity=settings.iblIntensity;
        if(settings.localProbe || settings.NeedsIndirectReceiver())saved.ApplyLocalProbe(draw);
        draw.skyDegrees=settings.skyDegrees;draw.skyIntensity=settings.skyIntensity*skyScale;
        draw.hideSkybox=settings.background!=BackgroundType::Skybox || !settings.skyVisible;
        if(draw.hideSkybox)draw.backgroundColor=&clear;
        if(settings.background==BackgroundType::Gradient)draw.gradientTop=&settings.gradientTop;
        EntityPickTable picks;
        if(auto result=submit.Submit(*frame,draw,picks);!result)return fail(DescribeSubmissionError(result.error()));
        auto out=Buffer(width,height);
        if(!out)return fail(out.error().message);
        if(auto copied=preview.color->ResolveForDisplay(*out);!copied)return fail(copied.error().message);
        card.size={width,height};card.pixels.emplace(std::move(*out));++renders;

        auto& entry=pending->entry;
        for(const auto& [uri,m]:saved.ModelAssets().models){
            entry.ids.insert(m.record.id);entry.pendingFiles.insert(uri);
            const auto folder=uri.substr(0,uri.rfind('/')+1)+"Source/";
            for(const auto& source:m.record.model.sources)entry.pendingFiles.insert(folder+source.relativePath);
        }
        for(const auto& [uri,m]:saved.MaterialAssets().materials)
            if(m.record.id){entry.ids.insert(m.record.id);entry.pendingFiles.insert(uri);}
        for(const auto& [uri,t]:saved.MaterialAssets().textures){
            entry.ids.insert(t.record.id);entry.pendingFiles.insert(uri);entry.pendingFiles.insert(t.record.source);
        }
        for(const auto& e:saved.Entities()){
            if(e.environment){
                entry.ids.insert(e.environment->id);entry.pendingFiles.insert(e.environment->uri);
                auto* sky=opening.worker.SkyDetails(*e.environment);
                if(!sky)if(auto found=pending->verifiedSkies.find(e.environment->uri);found!=pending->verifiedSkies.end())sky=&found->second;
                if(sky){
                    if(sky->IsHdr())entry.pendingFiles.insert(sky->panorama.uri);
                    else for(const auto& face:sky->faces)entry.pendingFiles.insert(face.uri);
                }
            }
            if(e.visual)if(const auto* sky=InstalledSkyDirectory(*e.visual))
                for(const auto* face:{"posx.png","negx.png","posy.png","negy.png","posz.png","negz.png"})
                    entry.pendingFiles.insert(std::string("runtime://Images/")+sky+face);
        }
        if(local && local->Active() && settings.iblEnabled){
            entry.ids.insert(local->environment.id);entry.pendingFiles.insert(local->environment.uri);
            if(auto record=opening.worker.SkyDetails(local->environment);record && record->IsHdr())
                entry.pendingFiles.insert(record->panorama.uri);
        }
        card.dependencies=entry.ids;entry.w=width;entry.h=height;
        if(!preview.probeFallback && entry.Fits(entry.files.size()+entry.pendingFiles.size(),entry.ids.size()))
            transfer->Arm(std::move(entry),job.item.ref.uri,card.revision);
        return true;
    }

    void ThumbnailService::State::ReadVisibleScenes(bool defer,bool scrollingCards)
    {
        const auto now=ImGui::GetTime();
        const int frame=ImGui::GetFrameCount();
        std::erase_if(sceneExposure,[&](const auto& e){return e.frame<frame-1;});
        auto demand=[&](const std::string& uri){return std::ranges::find(sceneExposure,uri,&Exposure::uri);};
        if(sceneRead){
            const auto wanted=std::ranges::find_if(visible,[&](const Job& j){return j.item.ref.uri==readingScene;});
            if(!cancelledRead && (wanted==visible.end() || readingRevision!=revision)){
                (void)queue->Cancel(*sceneRead);cancelledRead=true;
            }
            // Defer the graphics-owner upload during navigation, but drain obsolete work.
            if((!defer || cancelledRead) && Poll(sceneRead)){
                if(!cancelledRead && sceneReply && wanted!=visible.end()){
                    if(sceneReply->cached){
                        auto& hit=sceneReply->entry;
                        Card card;card.lastFrame=frame;card.revision=revision;card.size={hit.w,hit.h};
                        card.dependencies=std::move(hit.ids);card.topLeft=hit.topLeft;
                        auto buffer=Buffer(hit.w,hit.h);
                        if(buffer && RestoreThumbnail(*buffer,hit))card.pixels.emplace(std::move(*buffer));
                        else card.error="Cached preview could not be published.";
                        PublishCard(readingScene,std::move(card));
                    }else if(auto e=demand(readingScene);e!=sceneExposure.end())e->missing=true;
                }
                sceneReply.reset();readingScene.clear();
            }
        }
        const Job* next=nullptr;
        for(const auto& j:visible){
            if(j.item.kind!=AssetKind::Scene || cards.contains(j.item.ref.uri))continue;
            const auto e=demand(j.item.ref.uri);
            if(e!=sceneExposure.end() && !e->missing && (!next || (j.priority && !next->priority)))next=&j;
        }
        if(next && !sceneRead && !defer && !authorTicket){
            if(!sceneSignatures)sceneSignatures=std::make_shared<ThumbnailDisk::SceneSignatures>();
            const auto& project=next->item.collection?*next->item.collection:doc.Project();
            readingScene=next->item.ref.uri;readingRevision=revision;cancelledRead=false;
            Start([project,uri=readingScene,directory=cacheDirectory,driver=device,signatures=sceneSignatures](const Asset::UploadCancellation& stop){
                const auto start=std::chrono::steady_clock::now();
                auto result=std::make_unique<ThumbnailPreparation::Prepared>();
                result->entry.key=ThumbnailPreparation::SceneKey(project,uri,driver);
                auto lease=signatures->Begin(directory);
                result->cached=ThumbnailDisk::Load(directory,project,result->entry,stop,signatures.get());
                signatures->Flush();
                if(const char* path=SDL_getenv("GENGINE_PASS_TIMING_OUTPUT");path && *path){
                    std::ofstream trace(PathFromUtf8(path)/"scene-card-reads.tsv",std::ios::app);
                    trace<<uri<<'\t'<<(stop.StopRequested()?"cancelled":result->cached?"hit":"miss")<<'\t'
                        <<signatures->reused<<'\t'<<signatures->hashed<<'\t'<<signatures->readBytes<<'\t'
                        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
                }
                return result;
            },&sceneReply,sceneRead,ThumbnailDisk::SceneMetadataBytes+ThumbnailDisk::MaxBytes);
        }
        // Only a verified miss becomes a rendering job. A visible active job
        // keeps its demand across probes so that scrolling cannot restart it.
        std::erase_if(visible,[&](const Job& j){
            if(j.item.kind!=AssetKind::Scene)return false;
            if(active && active->item.ref==j.item.ref)return false;
            const auto e=demand(j.item.ref.uri);
            return scrollingCards || cards.contains(j.item.ref.uri) || e==sceneExposure.end() || !e->missing || now-e->since<.15;
        });
    }
    void ThumbnailService::Generate(MousePickFrameBuffer& picking,PointShadowFrameBuffer& point,CascadeShadowFrameBuffer& sun,bool defer,bool scrollingCards,bool environmentPreparing)
    {
        auto& s=*state;
        defer|=environmentPreparing;
        for(const auto& ref:s.invalidated)s.InvalidateNow(ref);
        s.invalidated.clear();s.Poll(s.authorTicket);s.Poll(s.environmentWrite);
        if(s.inventoryTicket)s.Poll(s.inventoryTicket);
        if(!defer && !s.skyLoad.ref.id)s.PumpEnvironmentExport();
        if(LoadingTrace()){
            const int frame=ImGui::GetFrameCount();
            std::erase_if(s.tracedDemand,[&](const auto& entry){return entry.second<frame-1;});
        }
        if(!defer)s.Transfers();
        else s.Poll(s.writeTicket);
        s.Trim();
        // Cards own their resolved images. Reuse the renderer within a batch, then
        // release its MSAA, shadows and submission state after the final fenced copy.
        if(s.scenePreview.submission && !s.scenePreview.opening && ImGui::GetTime()-s.scenePreview.lastUse>.75 &&
            std::ranges::all_of(s.transfers,[](const auto& transfer){
                if(transfer.reading)return true; // The earlier resolve fence already signalled.
                const auto result=transfer.PollFence();
                return result==GL_ALREADY_SIGNALED || result==GL_CONDITION_SATISFIED;
            }))
            s.scenePreview=State::ScenePreview();
        struct ResetRequests{std::vector<Job>& jobs;~ResetRequests(){jobs.clear();}} reset{s.visible};
        if(s.sceneRead || !s.sceneExposure.empty())s.ReadVisibleScenes(defer,scrollingCards);
        const auto eligible=[&](const Job& job){
            return !defer || (!environmentPreparing && job.item.kind==AssetKind::Environment);
        };
        if(s.active){
            const auto match=std::ranges::find_if(s.visible,[&](const auto& j){return j.item.ref==s.active->item.ref;});
            if(match==s.visible.end()){
                if(!s.obsolete && s.active->item.kind==AssetKind::Scene && ImGui::GetTime()-s.lastSceneDemand<.15)return;
                s.obsolete=true;
            }else {
                s.lastSceneDemand=ImGui::GetTime();s.active->frame=match->frame;
                s.active->priority|=match->priority;s.active->needResource|=match->needResource;
                if(s.active->item.kind==AssetKind::Scene && !s.active->priority && s.scenePreview.opening &&
                   std::ranges::any_of(s.visible,[](const auto& job){return job.priority && job.item.kind==AssetKind::Scene;}))
                    s.obsolete=true;
            }
            // An interactive scene may defer rendered previews indefinitely. A visible
            // published environment image needs only the worker and a small upload.
            if(!eligible(*s.active) && !s.active->needResource && std::ranges::any_of(s.visible,eligible))s.obsolete=true;
            if(s.obsolete && s.scenePreview.opening){
                auto& opening=*s.scenePreview.opening;
                opening.cancelled.store(true,std::memory_order_release);
                auto& work=*opening.worker.state;
                if(!work.Poll(work.authorTicket))return; // Drain asynchronously before retiring the document.
            }
            if(s.obsolete&&s.ticket)(void)s.queue->Cancel(*s.ticket);
            const bool hadTicket=s.ticket.has_value();
            if(!s.Poll(s.ticket))return;
            if(s.obsolete){s.Discard();return;}
            if(hadTicket&&!s.reply){
                Card failed;failed.lastFrame=s.active->frame;failed.error="The thumbnail worker finished without a preview.";
                s.PublishCard(s.active->item.ref.uri,std::move(failed));s.Discard();return;
            }
            if(!eligible(*s.active) || (scrollingCards && s.active->item.kind==AssetKind::Scene))return;
        }else{
            auto it=std::ranges::find_if(s.visible,[&](const Job& job){return eligible(job) && job.priority;});
            if(it==s.visible.end())it=std::ranges::find_if(s.visible,eligible);
            if(it==s.visible.end())return;
            auto& next=*it;
            if(s.cards.size()>=MaxCards && !next.priority && !s.cards.contains(next.item.ref.uri) &&
                std::ranges::none_of(s.cards,[&](const auto& c){return c.second.lastFrame<next.frame;}))return;
            s.active=std::move(next);s.lastSceneDemand=ImGui::GetTime();
        }
        auto& job=*s.active;const auto& item=job.item;const auto& uri=item.ref.uri;
        auto& doc=s.doc;
        const bool live=(!item.ref.id&&item.kind!=AssetKind::Environment&&item.kind!=AssetKind::Scene)||item.kind==AssetKind::Geometry||
            (item.kind==AssetKind::Texture&&doc.MaterialAssets().textures.contains(uri))||
            (item.kind==AssetKind::Material&&doc.MaterialAssets().materials.contains(uri))||
            (item.kind==AssetKind::Model&&doc.ModelAssets().models.contains(uri));
        Card card;card.lastFrame=job.frame;card.revision=s.revision;
        if(live){s.Generate(item,card,picking,point,sun);++s.renders;}
        else if(!s.Stage(job,card,picking,point,sun))return;
        s.PublishCard(uri,std::move(card));
        s.Discard();
    }
    void ThumbnailService::State::PublishCard(const std::string& uri,Card&& card)
    {
        if(cards.size()>=MaxCards && !cards.contains(uri)){
            auto oldest=std::ranges::min_element(cards,{},[](const auto& x){return x.second.lastFrame;});
            if(oldest!=cards.end()){
                oldest->second.image.reset();
                if(oldest->second.pixels){
                    if(oldest->second.packedPreview){
                        const GLint identity[]{GL_RED,GL_GREEN,GL_BLUE,GL_ALPHA};
                        glTextureParameteriv(oldest->second.packedPreview,GL_TEXTURE_SWIZZLE_RGBA,identity);
                    }
                    spare.emplace(std::move(*oldest->second.pixels));
                }
                cards.erase(oldest);
            }
        }
        auto& resident=cards.insert_or_assign(uri,std::move(card)).first->second;
        // AttachmentView observes its framebuffer object. Bind only after the
        // framebuffer has reached its stable map node.
        if(resident.pixels){
            auto view=resident.pixels->ColorView();
            if(view)resident.image.emplace(Asset::TextureView(std::move(*view)),"Editor thumbnail");
            else resident.error=view.error().message;
        }
        LoadingEvent("card",resident.error.empty()?"published":"failed",uri);
        if(!resident.error.empty())LoadingEvent("card-error",resident.error.c_str(),uri);
    }
    void ThumbnailService::State::Generate(const AssetItem& item,Card& card,MousePickFrameBuffer& picking,
        PointShadowFrameBuffer& point,CascadeShadowFrameBuffer& sun)
    {
        const auto& project=item.collection?*item.collection:doc.Project();
        const auto& uri=item.ref.uri;
        const bool live=item.kind==AssetKind::Geometry || item.kind==AssetKind::Environment || (item.kind==AssetKind::Material && !item.ref.id) ||
            (item.kind==AssetKind::Texture && doc.MaterialAssets().textures.contains(uri)) ||
            (item.kind==AssetKind::Material && doc.MaterialAssets().materials.contains(uri)) ||
            (item.kind==AssetKind::Model && doc.ModelAssets().models.contains(uri));
        auto& resources=doc.Resources();
        auto& mats=live?doc.MaterialAssets():surfaces;
        auto& modelCache=live?doc.ModelAssets():models;
        if(item.kind==AssetKind::Texture) {
            auto bound=ResolveTextureAsset(project,item.ref.id,uri,resources,mats);
            if(!bound){card.error=bound.error().detail;return;}
            card.inheritsWorldSampler=bound->inheritWorldSampler;
            auto access=resources.Publication().BeginFrame();
            auto img=resources.ForFrame(access).bindings.textures.Acquire(access,bound->texture);
            if(!img){card.error="Texture image is unavailable.";return;}
            auto sampler=resources.ForFrame(access).bindings.samplers.Acquire(access,bound->sampler);
            if(sampler)card.sampler=(*sampler)->Description();
            const auto& desc=(*img)->Description();
            card.topLeft=desc.orientation==Asset::ImageOrientation::TopLeft;
            const float scale=float(Pixels)/std::max(desc.width,desc.height);
            card.size={std::max(1,int(desc.width*scale)),std::max(1,int(desc.height*scale))};
            auto out=Buffer(card.size.x,card.size.y);
            if(!out){card.error=out.error().message;return;}
            Asset::TextureView lease(std::move(*img));
            if(!ReduceImage(lease,{desc.width,desc.height},*out,imageReadFbo,
                desc.format==Asset::TextureFormat::PackedMaterialBG8?&card.packedPreview:nullptr)){card.error="Image could not be sampled.";return;}
            card.pixels.emplace(std::move(*out));
        } else Render(item,card,resources,mats,modelCache,picking,point,sun);
    }
    const MaterialRecord* ThumbnailService::PreparedMaterial(const SceneAssetRef& ref) const
    {
        for(const auto* cache:{&state->doc.MaterialAssets(),&state->surfaces}){
            const auto i=cache->materials.find(ref.uri);
            if(i!=cache->materials.end() && i->second.record.id==ref.id)return &i->second.record;
        }
        return nullptr;
    }
    const TextureRecord* ThumbnailService::PreparedTexture(const SceneAssetRef& ref) const
    {
        for(const auto* cache:{&state->doc.MaterialAssets(),&state->surfaces}){
            const auto i=cache->textures.find(ref.uri);
            if(i!=cache->textures.end() && i->second.record.id==ref.id)return &i->second.record;
        }
        return nullptr;
    }
    std::optional<glm::ivec2> ThumbnailService::TextureExtent(const SceneAssetRef& ref) const
    {
        for (auto* cache : {&state->doc.MaterialAssets(), &state->surfaces}) {
            auto image=cache->textures.find(ref.uri);
            if(image==cache->textures.end() || image->second.record.id!=ref.id)continue;
            auto access=state->doc.Resources().Publication().BeginFrame();
            auto lease=state->doc.Resources().ForFrame(access).bindings.textures.Acquire(access,image->second.handle);
            if(lease){const auto& d=(*lease)->Description();return glm::ivec2{d.width,d.height};}
        }
        return {};
    }

#include "EnvironmentStudio.inl"
#include "PreviewStudio.inl"
#include "ModelStudio.inl"

    void ThumbnailService::RenderDraft(const AssetItem& item,const MaterialRecord& record,std::uint64_t change,
        const MaterialStudioView& view,MousePickFrameBuffer& picking,PointShadowFrameBuffer& point,CascadeShadowFrameBuffer& sun)
    {
        auto& s=*state;auto& p=s.draft;
        if(p.asset!=item.ref){p.asset=item.ref;p.rendered=p.applied=0;}
        if(p.rendered==change && p.view==view && p.anisotropy==s.doc.EffectiveAnisotropy()){
            p.RefreshPost(s.doc.ViewSettings().bloom[0],p.status);return;
        }
        p.anisotropy=s.doc.EffectiveAnisotropy();
        if(p.applied!=change){
            p.bindings=record.bindings;
            for(const auto& t:p.bindings)if(t){
                s.BorrowImage(t->asset);
                auto found=s.surfaces.textures.find(t->asset.uri);
                if(found==s.surfaces.textures.end()){
                    const bool staged=item.stageLease && t->asset.uri.starts_with(item.ref.uri.substr(0,item.ref.uri.rfind('/')+1));
                    AssetItem texture{t->asset,AssetKind::Texture,{},0,{},{},item.stageLease && !staged?nullptr:item.collection,staged?item.stageLease:nullptr};
                    if(const char* error=Error(texture);*error){p.status=error;p.rendered=change;p.view=view;return;}
                    QueueRequest(texture,true,true);p.status="Preparing texture bindings…";return;
                }
                if(found->second.record.id!=t->asset.id){p.status="Texture identity changed. Replace its binding.";p.rendered=change;p.view=view;return;}
            }
            auto& r=s.doc.Resources();
            auto desc=BindPreparedMaterial(item.collection?*item.collection:s.doc.Project(),record,r,s.surfaces);
            if(!desc){p.status=desc.error().detail;p.rendered=change;p.view=view;return;}
            if(p.material){
                auto edited=r.EditMaterial(p.material,*desc);
                if(!edited){p.status=DescribeSceneResourceError(edited.error());p.rendered=change;p.view=view;return;}
            }else{
                auto created=r.CreateMaterial(*desc);
                if(!created){p.status=DescribeSceneResourceError(created.error());p.rendered=change;p.view=view;return;}
                p.material=*created;
            }
            p.applied=change;
        }
        Card result;
        const auto start=std::chrono::steady_clock::now();
        s.Render(item,result,s.doc.Resources(),s.surfaces,s.models,picking,point,sun,&view);
        p.submitMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        p.status=std::move(result.error);if(s.preparingEnvironment)return;p.view=view;p.rendered=change;if(p.status.empty())++p.frames;
    }

    void ThumbnailService::DrawDraft(ImVec2 a,ImVec2 b,const SceneAssetRef* expected) const
    {
        if(expected && state->draft.asset!=*expected)return;
        if(auto& image=state->draft.image;image)UI::DrawImage(&*image,a,b,{0,1},{1,0},{1,1,1,1});
    }
    const std::string& ThumbnailService::DraftStatus() const{return state->draft.status;}
    size_t ThumbnailService::DraftFrames() const{return state->draft.frames;}
    double ThumbnailService::DraftSubmitMs() const{return state->draft.submitMs;}
    void ThumbnailService::CloseDraft()
    {
        auto& s=*state;
        if(s.draft.subject)(void)s.studio.DestroyEntity(s.draft.subject);
        if(s.draft.material){
            auto publish=s.doc.Resources().Publication().BeginPublication();
            (void)s.doc.Resources().Materials().Destroy(publish,s.draft.material);s.doc.Resources().Materials().Collect(publish);
        }
        s.draft={};s.trim=true;
    }

    void ThumbnailService::State::Render(const AssetItem& item,Card& card,SceneRenderResources& r,
        MaterialCache& mats,ModelCache& cache,MousePickFrameBuffer& picking,PointShadowFrameBuffer& point,CascadeShadowFrameBuffer& sun,const MaterialStudioView* interactive,const ModelStudioView* modelView)
    {
        preparingEnvironment=false;
        const auto& project=item.collection?*item.collection:doc.Project();
        if(!view) {
            auto id=studio.CreateEditorViewIdentity();
            auto lamp=studio.CreateEntity("Studio key");
            if(!id || !lamp){card.error="Preview view is unavailable.";return;}
            auto l=studio.RenderData().Identify(static_cast<entt::entity>(*lamp));Component::RenderLightComponent key;
            key.intensity=1.85f;
            if(!l || !studio.RenderData().Add(*l,key) || !studio.SetLocalPose(*lamp,{},
                glm::quatLookAt(glm::normalize(Vec3f(-.6f,-.95f,-.75f)),Vec3f(0,1,0)))){card.error="Preview light is unavailable.";return;}
            view=*id;keyLight=*lamp;publishedKey=key;keyDirection=glm::normalize(Vec3f(-.6f,-.95f,-.75f));
        }
        const auto* env=interactive?&interactive->environment:nullptr;
        if(env && env->background==StudioBackground::Skybox && !PrepareSky(*env,card.error))return;
        const int extent=interactive?interactive->pixels:Pixels;
        const int width=interactive && interactive->width?interactive->width:extent;
        const double aspect=double(width)/extent;
        const bool skyOnly=interactive && item.kind==AssetKind::Environment;
        StudioImage& stage=skyOnly?static_cast<StudioImage&>(skyReview):modelView?static_cast<StudioImage&>(modelStage):static_cast<StudioImage&>(draft);
        auto& destination=interactive?stage.target:target;
        if(!destination || (interactive && (stage.extent!=extent || stage.width!=width))){
            auto t=PreviewTarget(width,extent,interactive?doc.ViewSettings().bloom[0]:BloomSettings{});
            if(!t){card.error=t.error().message;return;}
            destination.emplace(std::move(*t));
            if(interactive){stage.width=width;stage.extent=extent;}
        }else if(interactive) {
            if(auto changed=destination->SetBloom(doc.ViewSettings().bloom[0]);!changed){card.error=changed.error().message;return;}
        }
        const Vec3f direction=env?Vec3f(-std::sin(glm::radians(env->yaw))*std::cos(glm::radians(env->elevation)),
            -std::sin(glm::radians(env->elevation)),-std::cos(glm::radians(env->yaw))*std::cos(glm::radians(env->elevation))):
            glm::normalize(Vec3f(-.6f,-.95f,-.75f));
        Component::RenderLightComponent key;key.intensity=env?env->intensity:1.85f;
        if(env)key.color={env->keyColor.r,env->keyColor.g,env->keyColor.b};
        if(key!=publishedKey){
            const auto id=studio.RenderData().Identify(static_cast<entt::entity>(keyLight));
            if(!id || !studio.RenderData().Replace(*id,key)){card.error="Studio key is unavailable.";return;}
            publishedKey=key;
        }
        if(direction!=keyDirection){
            if(!studio.SetLocalPose(keyLight,{},glm::quatLookAt(direction,Vec3f(0,1,0)))){card.error="Studio key is unavailable.";return;}
            keyDirection=direction;
        }
        if(!submission){auto s=FrameSubmission::Create();if(!s){card.error=DescribeSubmissionError(s.error());return;}submission.emplace(std::move(*s));}
        // Only one studio subject is visible. Camera-only redraws retain the draft subject and mesh.
        if(!skyOnly && (!interactive || modelView) && draft.subject){
            (void)studio.DestroyEntity(draft.subject);draft.subject={};draft.provider=-1;
        }
        _Entity subject=modelView?modelStage.root:interactive?draft.subject:_Entity{};
        if(!skyOnly && !subject){
            auto created=studio.CreateEntity("Preview subject");
            if(!created){card.error="Preview subject is unavailable.";return;}
            subject=*created;if(modelView)modelStage.root=subject;else if(interactive)draft.subject=subject;
        }
        const auto* root=&subject;
        struct Release { _Scene& scene; _Entity root;~Release(){if(root)(void)scene.DestroyEntity(root);} } cleanup{studio,interactive?_Entity{}:subject};
        Vec3f lo(FLT_MAX),hi(-FLT_MAX);
        auto bound=[&](Asset::MeshHandle mesh,const Mat4& mat) {
            auto g=r.GeometrySource(mesh);if(!g || g->geometry.bounds.empty)return;
            const auto& b=g->geometry.bounds;
            for(unsigned mask=0;mask<8;++mask){Vec3f v;
                for(unsigned i=0;i<3;++i)v[i]=float(mask&(1u<<i)?b.maximum[i]:b.minimum[i]);
                auto p=Vec3f(mat*glm::vec4(v,1));lo=glm::min(lo,p);hi=glm::max(hi,p);}
        };
        auto dependencies=[&](const MaterialRecord& m) {
            card.dependencies.insert(m.id);for(const auto& t:m.bindings)if(t)card.dependencies.insert(t->asset.id);
        };
        if(skyOnly){lo=Vec3f(-1);hi=Vec3f(1);}
        else if(modelView){
            if(!PrepareModelSubject(item,*modelView,r,mats,cache,lo,hi,card.error))return;
        }else if(item.kind==AssetKind::Model) {
            ProjectModelInstance instance;instance.asset=item.ref;
            auto binding=InstantiateModel(project,studio,*root,instance,{},r,mats,cache);
            if(!binding){card.error=binding.error().detail;return;}
            const auto& published=cache.models.at(item.ref.uri);
            for(const auto& draw:binding->draws){
                auto matrix=EditorCore::GizmoWorldMatrix(studio,studio.GetEntityByUUID(draw.entity));
                if(!matrix){card.error="Model transform is unavailable.";return;}
                bound(published.meshes.at(draw.mesh),*matrix);
                auto mat=mats.materials.find(draw.defaultMaterialUri);if(mat!=mats.materials.end())dependencies(mat->second.record);
            }
        } else {
            MaterialHandle material;
            if(interactive)material=draft.material;
            else if(item.kind==AssetKind::Geometry) {
                if(!clay){MaterialAuthoringDesc paint;paint.baseColor={.58f,.68f,.78f,1.f};paint.roughness=.43f;paint.doubleSided=true;
                    auto m=r.CreateMaterial(paint);if(!m){card.error=DescribeSceneResourceError(m.error());return;}clay=*m;}
                material=clay;
            }else if(!item.ref.id){
                if(!defaultSurface){auto result=r.CreateMaterial(MaterialAuthoringDesc{});if(!result){card.error=DescribeSceneResourceError(result.error());return;}defaultSurface=*result;}
                material=defaultSurface;
            } else {
                auto m=ResolveMaterial(project,item.ref.id,item.ref.uri,r,mats);
                if(!m){card.error=m.error().detail;return;}material=*m;dependencies(mats.materials.at(item.ref.uri).record);
            }
            const int provider=interactive?interactive->geometry:item.kind==AssetKind::Geometry?item.provider:4;
            Asset::MeshHandle mesh=draft.mesh;
            if(!interactive || draft.provider!=provider){
                auto shared=r.PublishGeometry(GeometryProvider(provider));
                if(!shared){card.error=DescribeSceneResourceError(shared.error());return;}
                mesh=*shared;
                if(auto a=r.AssignRenderable(*root,{mesh,material,0,false,false,false});!a){card.error=DescribeSceneResourceError(a.error());return;}
                if(interactive){draft.mesh=mesh;draft.provider=provider;}
            }
            bound(mesh,Mat4(1));
        }
        if(lo.x>hi.x){card.error="Asset contains no visible geometry.";return;}
        const Vec3f center=(lo+hi)*.5f;const double radius=std::max(.001f,glm::length(hi-lo)*.5f);
        const Vec3f floorLo=modelView?modelStage.minimum:lo,floorHi=modelView?modelStage.maximum:hi;
        if(env && env->floor && !PrepareStudioFloor(r,floorLo,floorHi,card.error))return;
        CameraSnapshotDesc d;d.visibleLayers=(skyOnly?0u:modelView?2u:1u)|(env && env->floor?4u:0u)|(env && env->background==StudioBackground::Skybox?8u:0u);
        d.viewport.logicalSize={width,extent};d.viewport.pixelSize={width,extent};
        glm::dvec3 eye=glm::normalize(glm::dvec3(.92,.67,1.38));
        if(item.kind==AssetKind::Material)eye=glm::normalize(glm::dvec3(.26,.1,1));
        if(interactive)eye={std::sin(interactive->azimuth)*std::cos(interactive->elevation),std::sin(interactive->elevation),std::cos(interactive->azimuth)*std::cos(interactive->elevation)};
        d.orientation=glm::quatLookAt(-eye,glm::dvec3(0,1,0));d.verticalFovRadians=glm::radians(skyOnly?78.:34.);
        double distance=radius;
        for(int i=0;i<8;++i) {
            glm::dvec3 v{i&1?hi.x:lo.x,i&2?hi.y:lo.y,i&4?hi.z:lo.z};
            const auto local=glm::inverse(d.orientation)*(v-glm::dvec3(center));
            distance=std::max(distance,local.z+1.13*std::max(std::abs(local.x)/aspect,std::abs(local.y))/std::tan(d.verticalFovRadians*.5));
        }
        if((item.kind==AssetKind::Material && (!interactive || interactive->geometry==4)) || (item.kind==AssetKind::Geometry && item.provider==4))
            distance=(hi.y-lo.y)*.56/(std::min(1.,aspect)*std::sin(d.verticalFovRadians*.5));
        if(interactive)distance*=interactive->distance;
        d.position=glm::dvec3(center)+eye*distance;d.nearPlane=radius*.005;d.farPlane=distance+radius*3;
        if(env && (env->floor || env->grid))d.farPlane=std::max(d.farPlane,distance+16.*double(glm::length(floorHi-floorLo)));
        if(modelView)d.farPlane=std::max(d.farPlane,glm::distance(d.position,glm::dvec3((modelStage.minimum+modelStage.maximum)*.5f))+
            double(glm::length(modelStage.maximum-modelStage.minimum)));
        if(skyOnly){d.position={0,0,0};d.nearPlane=.01;d.farPlane=20.;}
        auto snap=CameraSnapshot::Create(d);if(!snap){card.error="Preview camera bounds are invalid.";return;}
        auto camera=FrameCamera::FromSnapshot(view,*snap);
        std::array<float,5> splits{};for(int i=0;i<5;++i)splits[i]=float(d.farPlane*(i+1)/5.);
        auto access=r.Publication().BeginFrame();RenderExtractionStats stats;
        // The Grid and Plane defaults share their silhouette. Show the grid provider's actual cell boundaries.
        auto& topology=studioGuides;topology.clear();
        if(modelView)topology.insert(topology.end(),modelStage.guides.begin(),modelStage.guides.end());
        if(env && env->grid){
            const Vec3f origin=(floorHi+floorLo)*.5f;
            const float step=std::pow(10.f,std::floor(std::log10(std::max(.001f,glm::length(floorHi-floorLo))*.5f)));
            const float y=floorLo.y-std::max(.00001f,glm::length(floorHi-floorLo)*.0005f);
            const float x=std::round(origin.x/step)*step,z=std::round(origin.z/step)*step;
            for(int i=-8;i<=8;++i){const Vec4f ink=i?Vec4f(.34f,.39f,.44f,1):Vec4f(.54f,.59f,.64f,1);
                topology.push_back({{x+i*step,y,z-8*step},{x+i*step,y,z+8*step},ink});
                topology.push_back({{x-8*step,y,z+i*step},{x+8*step,y,z+i*step},ink});}
        }
        if(item.kind==AssetKind::Geometry && item.provider==3){
            const auto& grid=std::get<GeometryTemplates::Grid>(GeometryProvider(item.provider));
            const float y=hi.y+std::max(hi.x-lo.x,hi.z-lo.z)*.001f;
            constexpr Vec4f ink{.18f,.24f,.31f,1};
            for(unsigned i=0;i<=grid.cellsX;++i){
                float x=std::lerp(lo.x,hi.x,float(i)/grid.cellsX);topology.push_back({{x,y,lo.z},{x,y,hi.z},ink});
            }
            for(unsigned i=0;i<=grid.cellsZ;++i){
                float z=std::lerp(lo.z,hi.z,float(i)/grid.cellsZ);topology.push_back({{lo.x,y,z},{hi.x,y,z},ink});
            }
        }
        auto frameResources=r.ForFrame(access);
        // Disk thumbnails are shared across scene settings. Interactive studios use the live scene policy.
        if(!interactive)frameResources.bindings.worldSampler={};
        auto frame=ExtractRenderFrame(studio,frameResources,stats,{&camera,1},topology);
        if(!frame){card.error="Preview geometry could not be extracted.";return;}
        FrameSubmissionDesc desc{*destination,picking,point,sun,r.Pipelines(),splits,float(d.verticalFovRadians),float(aspect),float(d.nearPlane),float(d.farPlane)};
        constexpr glm::vec4 transparentStudio{39.f/255,44.f/255,53.f/255,0.f};
        const Vec4f background=env?Vec4f(env->bottom,1):transparentStudio;
        desc.backgroundColor=&background;desc.hideSkybox=!env || env->background!=StudioBackground::Skybox;
        if(env){
            desc.skyDegrees=env->skyDegrees;desc.skyIntensity=env->skyIntensity;desc.projectSkySrgb=env->projectSky.id!=0;
            if(desc.projectSkySrgb)if(auto products=doc.EnvironmentProducts(env->projectSky))desc.skyIntensity*=products->RadianceScale();
        }
        if(env && env->background==StudioBackground::Gradient)desc.gradientTop=&env->top;
        if(modelView){desc.selectedEntities=modelStage.highlight;desc.sortedSelection=true;desc.editorHiddenEntities=modelStage.hidden;}
        desc.pickingEnabled=false;EntityPickTable picks;submission->InvalidatePassContents();
        if(auto result=submission->Submit(*frame,desc,picks);!result){card.error=DescribeSubmissionError(result.error());return;}
        if(interactive){
            if(!stage.resolved || stage.resolved->Description().Width!=width || stage.resolved->Description().Height!=extent){
                auto next=FrameBuffer::Create(Storage(width,extent));if(!next){card.error=next.error().message;return;}
                if(auto result=destination->ResolveForDisplay(*next);!result){card.error=result.error().message;return;}
                stage.image.reset();stage.resolved.emplace(std::move(*next));
                auto v=stage.resolved->ColorView();if(!v){card.error=v.error().message;return;}
                stage.image.emplace(Asset::TextureView(std::move(*v)),"Asset workspace");
            }else if(auto result=destination->ResolveForDisplay(*stage.resolved);!result){card.error=result.error().message;}
            return;
        }
        auto out=Buffer(Pixels,Pixels);if(!out){card.error=out.error().message;return;}
        if(auto copied=target->ResolveForDisplay(*out);!copied){card.error=copied.error().message;return;}
        card.pixels.emplace(std::move(*out));
    }
}
