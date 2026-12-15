#pragma once
#include "ThumbnailDiskCache.h"
#include "SceneTransitionPlan.h"
#include "../../GEngine/src/Renderer/DirectionalLightmap.h"
#include "Core/Utf8Path.h"
#include "Project/AssetIntake.h"
#include "ThumbnailService.h"
#include "Assets/AsyncUploadQueue.h"
#include "Core/RuntimeAssets.h"
#include <functional>

namespace GEngine::Editor::ThumbnailPreparation
{
    using namespace Project;
    struct Image
    {
        std::string uri;
        TextureRecord record;
        std::optional<ThumbnailDisk::Signature> content;
        std::optional<ModelImage> decoded;
        std::string decodedRevision;
    };
    struct Prepared
    {
        ThumbnailDisk::Entry entry;
        std::optional<SceneContents> scene;
        std::shared_ptr<PreparedDirectionalLightmap> lightmap;
        std::set<InstalledVisual> installedSkies;
        std::map<std::string,EnvironmentRecord,std::less<>> verifiedSkies;
        std::map<std::string, MaterialCache::Image> retained;
        ModelCache::Published model;
        std::optional<ModelSettings> sharedModel;
        std::vector<std::pair<std::string,MaterialRecord>> materials;
        std::vector<Image> images;
        std::optional<PreparedProjectImage> singleImage;
        std::optional<Asset::SamplerDesc> sampler;
        bool inheritsWorldSampler{};
        std::string error;
        size_t imageIndex{},materialIndex{};
        bool cached{};
    };

    inline void Orient(ModelImage& image,const TextureRecord& t)
    {
        if(t.orientation!=Asset::ImageOrientation::BottomLeft)return;
        const size_t stride=size_t(image.width)*4;
        for(int y=0;y<image.height/2;++y){
            auto first=image.rgba.begin()+y*stride;
            std::swap_ranges(first,first+stride,image.rgba.begin()+(image.height-y-1)*stride);
        }
    }
    inline uint64_t ShaderRevision()
    {
        static const auto value=[]{
            auto h=ThumbnailDisk::Seed;
            for(auto file:{"Shaders/pbr_cascade_shadow.vert","Shaders/pbr_cascade_shadow.frag","Shaders/skybox_environment.frag","Shaders/basic.vert","Shaders/basic.frag"}){
                auto p=RuntimeAssets::TryFile(file);
                if(p)if(auto digest=ThumbnailDisk::Fingerprint(PathFromUtf8(*p)))
                    h=ThumbnailDisk::Hash(std::as_bytes(std::span(digest->sha256)),h);
            }
            return h;
        }();return value;
    }
    inline std::string SceneKey(const Descriptor& project,std::string_view uri,std::string_view device)
    {
        return std::format("scene-v4-pbr-neutral/512x288/{:x}/{}/{:x}/{:x}/{}",ShaderRevision(),device,project.id,
            ThumbnailDisk::Hash(std::as_bytes(std::span(project.file.native()))),uri);
    }
    struct PreviewBudget {
        size_t available{};
        SceneTransitionPlan::ResidentImages resident;
    };
    inline std::unique_ptr<Prepared> Prepare(const Descriptor& project,const AssetItem& item,bool requireResources,
        const std::filesystem::path& directory,std::string_view device,const Asset::UploadCancellation& stop,
        std::optional<ModelRecord> imported={},std::string shareKey={},std::vector<std::uint64_t> sharedMaterials={},
        std::map<std::string,EnvironmentRecord,std::less<>> residentSkies={},ThumbnailDisk::SceneSignatures* signatures=nullptr,
        size_t lightingBudget=0, const PreviewBudget* budget=nullptr)
    {
        auto out=std::make_unique<Prepared>();auto& entry=out->entry;
        const auto& uri=item.ref.uri;
        const bool rendered=item.kind!=AssetKind::Texture && item.kind!=AssetKind::Environment;
        entry.key=std::format("{}/192x4/{:x}/{}/{:x}/{:x}/{}",rendered?"studio-v3-pbr-neutral":"studio-v2",
            ShaderRevision(),device,project.id,item.ref.id,uri);
        if(item.kind==AssetKind::Scene)entry.key=SceneKey(project,uri,device);
        auto restore=[&]{
            if(!signatures)return ThumbnailDisk::Load(directory,project,entry,stop);
            auto lease=signatures->Begin(directory);
            const bool hit=ThumbnailDisk::Load(directory,project,entry,stop,signatures);
            signatures->Flush();
            return hit;
        };
        if(!requireResources && restore()){
            if(item.kind==AssetKind::Texture){
                auto t=ReadTexture(project,uri);if(!t){out->error=t.error().detail;return out;}
                out->sampler=t->Sampling();out->inheritsWorldSampler=t->UsesWorldSampler();
            }
            out->cached=true;return out;
        }
        if(stop.StopRequested())return out;
        if(item.kind==AssetKind::Scene){
            entry.w=ThumbnailDisk::SceneWidth;entry.h=ThumbnailDisk::SceneHeight;
            entry.started=std::filesystem::file_time_type::clock::now();
            if(!entry.Track(project,uri,&stop)){out->error="The saved scene is unavailable.";return out;}
            auto scene=SceneDocument::ReadPreview(project,uri);
            if(!scene){out->error=scene.error().detail;return out;}
            // Disk hits and live cards bypass this test. An uncached preview
            // cannot park the active document or borrow an explicit opening's budget.
            if (budget) {
                auto saved = InventoryScene(project, scene->entities, scene->view, [&stop] { return stop.StopRequested(); });
                if (!saved) { out->error = saved.error().detail; return out; }
                SceneTransitionPlan plan;
                plan.inventory = std::move(*saved);
                plan.EstimateImages(budget->resident);
                out->retained = std::move(plan.retained);
                for (const auto& [uri, record] : residentSkies) {
                    auto it = plan.inventory.skies.find(uri);
                    if (it != plan.inventory.skies.end() && it->second == record) plan.inventory.skies.erase(it);
                }
                plan.EstimateSkies(nullptr);
                const size_t required = plan.inventory.geometry + plan.inventory.lighting + plan.EnvironmentPeak() +
                                        (plan.optionalRepresentation ? plan.images / 4 : plan.images);
                if (required > budget->available) {
                    out->error = "Not enough spare GPU memory for this preview. Open the scene directly or retry after freeing space.";
                    if (auto* path = SDL_getenv("GENGINE_REVIEW_LOADING_TRACE"))
                        std::ofstream(PathFromUtf8(path), std::ios::app) << "preview-deferred," << required << ','
                            << budget->available << ',' << uri << '\n';
                    return out;
                }
            }
            // Hashing a saved map and its full source set can span an entire
            // drag gesture. Do it in this cancellable job, never in StageScene.
            if(const auto& ref=scene->view.directionalLightmap){
                if(stop.StopRequested())return out;
                auto path=ResolveProjectUri(project.Root(),ref->uri);
                if(!path){out->error=path.error().detail;return out;}
                auto prepared=DirectionalLightmap::Prepare(project,*path,ref->sha256,lightingBudget,
                    [&stop]{return stop.StopRequested();});
                if(!prepared){out->error=prepared.error().detail;return out;}
                out->lightmap=std::move(*prepared);
            }
            for(auto& entity:scene->entities){
                if(entity.environment){
                    auto candidate=residentSkies.extract(entity.environment->uri);
                    if(candidate && candidate.mapped().id==entity.environment->id){
                        auto saved=ReadEnvironment(project,candidate.key());
                        if(saved && *saved==candidate.mapped()){
                            auto path=ResolveAssetUri(project,saved->panorama.uri);
                            auto digest=path?ThumbnailDisk::Fingerprint(*path,&stop):std::nullopt;
                            if(digest){
                                std::string hex;hex.reserve(64);
                                for(auto byte:digest->sha256)std::format_to(std::back_inserter(hex),"{:02x}",byte);
                                if(hex==saved->panorama.revision)out->verifiedSkies.insert(std::move(candidate));
                            }
                        }
                    }
                }
                if(entity.light && entity.light->kind==Component::RenderLightKind::Spot && !ValidateSpotShadow(entity.light->spotShadow)){
                    // This saved-scene copy is used only for card rendering.
                    auto& size=entity.light->spotShadow.resolution;
                    size=std::min(size,ThumbnailDisk::SceneWidth);
                }
                if(!entity.visual)continue;
                if(InstalledSkyDirectory(*entity.visual))out->installedSkies.insert(*entity.visual);
                else entity.visual.reset();
            }
            out->scene.emplace(std::move(*scene));
            return out;
        }
        bool persist=true;
        auto track=[&](const std::string& key){if(persist)persist=entry.Track(project,key,&stop);};
        track(uri);
        auto image=[&](const SceneAssetRef& ref)->bool{
            if(std::ranges::any_of(out->images,[&](const Image& i){return i.uri==ref.uri;}))return true;
            auto t=ReadTexture(project,ref.uri);
            if(!t||t->id!=ref.id){out->error=t?"Texture identity changed.":t.error().detail;return false;}
            track(ref.uri);track(t->source);entry.ids.insert(t->id);
            auto dep=std::ranges::find(entry.files,t->source,&ThumbnailDisk::Dependency::uri);
            out->images.push_back({ref.uri,std::move(*t),dep==entry.files.end()?std::nullopt:std::optional(dep->hash)});
            return true;
        };
        auto material=[&](const SceneAssetRef& ref)->bool{
            if(!ref.id && ref.uri=="engine://materials/default")return true;
            if(std::ranges::any_of(out->materials,[&](const auto& entry){return entry.first==ref.uri;}))return true;
            auto m=ReadMaterial(project,ref.uri);
            if(!m||m->id!=ref.id){out->error=m?"Material identity changed.":m.error().detail;return false;}
            track(ref.uri);entry.ids.insert(m->id);
            for(const auto& binding:m->bindings)if(binding && !image(binding->asset))return false;
            out->materials.emplace_back(ref.uri,std::move(*m));return true;
        };
        if(item.kind==AssetKind::Model){
            if(!shareKey.empty() && !imported){
                auto settings=ReadModelSettings(project,uri);
                if(!settings || settings->asset!=item.ref){out->error=settings?"Model identity changed.":settings.error().detail;return out;}
                if(settings->geometryKey==shareKey){
                    const auto base=uri.substr(0,uri.rfind('/')+1)+"Materials/";
                    for(auto id:sharedMaterials)if(!material({id,base+FormatId(id)+".gematerial"}))return out;
                    for(const auto& [key,ref]:settings->defaults)if(!material(ref))return out;
                    out->sharedModel=std::move(*settings);entry.files.clear();return out;
                }
            }
            MeshImportControl control{DefaultModelRequestBytes,&stop,[](const void* p) noexcept {
                return static_cast<const Asset::UploadCancellation*>(p)->StopRequested();
            }};
            auto record=imported?Result<ModelRecord>(std::move(*imported)):OpenModel(project,uri,control);
            if(!record||record->id!=item.ref.id){out->error=record?"Model identity changed.":record.error().detail;return out;}
            const auto base=uri.substr(0,uri.rfind('/'));
            for(auto id:record->materialIds){
                if(stop.StopRequested()||!material({id,base+"/Materials/"+FormatId(id)+".gematerial"}))return out;
            }
            for(const auto& [key,ref]:record->defaults)if(stop.StopRequested() || !material(ref))return out;
            for(auto& source:record->model.sources){
                const auto key=base+"/Source/"+source.relativePath;track(key);
                const auto hash=ThumbnailDisk::Hash(source.bytes);
                for(auto& t:out->images){
                    if(t.record.source!=key||!t.content||t.content->revision!=hash)continue;
                    auto decoded=std::ranges::find(record->model.images,source.relativePath,&ModelImage::sourceKey);
                    if(decoded==record->model.images.end()||decoded->rgba.empty())continue;
                    t.decoded.emplace(ModelImage{"",decoded->sourceKey,decoded->width,decoded->height,std::move(decoded->rgba)});
                    Orient(*t.decoded,t.record);
                }
                std::vector<std::byte>().swap(source.bytes);
            }
            for(auto& im:record->model.images)std::vector<std::byte>().swap(im.rgba);
            out->model.mirrored.resize(record->model.meshes.size());out->model.record=std::move(*record);
        }else if(item.kind==AssetKind::Material){if(!material(item.ref))return out;}
        else if(item.kind==AssetKind::Texture){
            if(!image(item.ref))return out;
            const auto& record=out->images.front().record;
            out->sampler=record.Sampling();out->inheritsWorldSampler=record.UsesWorldSampler();
        }
        if(item.stageLease){
            for(auto& im:out->images)if(!im.decoded){
                auto node=item.stageLease->decodedSources.extract(im.record.source);
                if(!node.empty()){
                    im.decodedRevision=std::move(node.mapped().revision);
                    im.decoded=std::move(node.mapped().image);Orient(*im.decoded,im.record);
                }
            }
            entry.files.clear(); // Unpublished candidates do not enter the persistent thumbnail catalogue.
        }
        if(!persist)entry.files.clear();
        return out;
    }
    // Worker output moves to a single owner mailbox at the normal scheduler safe
    // point. Actual OpenGL upload is independently budgeted by the thumbnail service.
    using Work=std::move_only_function<std::unique_ptr<Prepared>(const Asset::UploadCancellation&)>;
    struct Delivery final:Asset::UploadRequest
    {
        mutable std::unique_ptr<Prepared> result;
        std::unique_ptr<Prepared>* destination{};
        size_t reservation{};
        size_t Bytes() const noexcept override{return reservation;}
        Asset::UploadResult Apply(const Asset::AssetPublication::Publication&) const noexcept override
        {if(destination)*destination=std::move(result);return {};}
    };
    struct Task final:Asset::AssetDecodeJob
    {
        mutable Work work;
        std::unique_ptr<Prepared>* destination{};
        auto Decode(Asset::UploadCancellation stop,size_t bytes) const noexcept
            ->std::expected<std::unique_ptr<const Asset::UploadRequest>,Asset::UploadError> override
        {
            try{
                auto delivery=std::make_unique<Delivery>();delivery->destination=destination;delivery->reservation=bytes;
                delivery->result=work(stop);return delivery;
            }catch(...){return std::unexpected(Asset::UploadError{Asset::UploadCode::DecodeFailed});}
        }
    };
}
