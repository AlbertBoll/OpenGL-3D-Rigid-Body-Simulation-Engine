#include "gepch.h"
#include "ShadowPool.h"
#include "../Core/FramebufferBackend.h"
#include <bit>
#include <format>

namespace GEngine::RenderDetail
{
    namespace
    {
        using Kind=Component::RenderLightKind;
        std::uint64_t PageBytes(unsigned width,unsigned layers) {return std::uint64_t(width)*width*layers*sizeof(float);}
        void Count(ShadowCasterStats& stats,bool visible,bool conservative)
        {
            ++stats.candidates;
            if(visible)++stats.visible;else ++stats.culled;
            if(conservative)++stats.conservative;
        }
    }
    struct ShadowPool::SpotPage
    {
        FrameBuffer depth;
        unsigned occupied{};
        std::uint64_t bytes;
        SpotPage(FrameBuffer&& target,std::uint64_t size):depth(std::move(target)),bytes(size){liveDepthBytes_+=bytes;}
        ~SpotPage(){liveDepthBytes_-=bytes;}
        struct Lease {
            std::shared_ptr<SpotPage> page;
            unsigned layer;
            Lease(std::shared_ptr<SpotPage> p,unsigned i):page(std::move(p)),layer(i){page->occupied|=1u<<layer;}
            ~Lease(){page->occupied&=~(1u<<layer);}
        };
    };
    void ShadowPool::Begin()
    {
        ++serial_;
        for(auto& entry:cache_)entry.used=false;
        for(auto& next:std::span(work).first(workCount)){
            next.depth=nullptr;next.dirtyMask=0;next.visibility={};next.reused=false;
            next.draws.clear();next.masks.clear();
        }
        workCount=FirstSpot;spotBindingCount=0;spotBindings.fill(nullptr);
        priorCasters.swap(casters);casters.clear();
    }
    void ShadowPool::FinishCasters()
    {
        if(!casterRevision || casters.size()!=priorCasters.size() || !std::ranges::equal(casters,priorCasters,
            [](const ShadowCasterInput& a,const ShadowCasterInput& b){return a.key==b.key;}))
            ++casterRevision;
    }
    std::uint64_t ShadowPool::Bytes() const noexcept
    {
        std::uint64_t bytes=0;
        for(const auto& entry:cache_)if(entry.image && entry.kind!=Kind::Spot)bytes+=PageBytes(entry.resolution,6);
        for(const auto& weak:spotPages_)if(auto page=weak.lock())bytes+=page->bytes;
        return bytes;
    }
    std::expected<void,SubmissionError> ShadowPool::CheckBudget(std::uint64_t budget,std::uint64_t externalBytes)
    {
        auto fitsBudget=[&]{return externalBytes<=budget && liveDepthBytes_<=budget-externalBytes;};
        if(fitsBudget())return {};
        for(auto& entry:cache_)if(!entry.used && entry.image && entry.image.use_count()==1){
            entry={};
            if(fitsBudget())return {};
        }
        return std::unexpected(SubmissionError{std::format("Active shadow depth uses {} MiB (limit {} MiB). Lower Shadow Quality or disable Cast Shadow.",
            (liveDepthBytes_+externalBytes)>>20,budget>>20),SubmissionCode::InvalidShadowSettings});
    }
    void ShadowPool::Invalidate() noexcept
    {
        for(auto& entry:cache_)entry.valid=false;
    }
    void ShadowPool::RetireView(EntityRenderId view) noexcept
    {
        for(auto& entry:cache_)if(entry.image && entry.kind==Kind::Directional && entry.view==view)entry={};
        for(auto& fit:fits)if(fit.view==view)fit={};
    }
    void ShadowPool::RetireViews() noexcept
    {
        for(auto& entry:cache_)if(entry.image && entry.kind==Kind::Directional && entry.image.use_count()==1)entry={};
        fits={};
    }
    std::expected<void,SubmissionError> ShadowPool::Prepare(unsigned slot,const ShadowProjection& p,
        std::uint64_t budget,std::uint64_t externalBytes,bool cull)
    {
        auto& next=work[slot];
        next.projection=p;
        auto& stats=next.visibility;stats.light=p.light;stats.layerCount=p.layers;
        Cache* previous=nullptr;
        for(auto& entry:cache_)
            if(entry.image && entry.light==p.light && entry.view==p.view && entry.kind==p.kind &&
               entry.resolution==p.resolution && (!previous || entry.touched>previous->touched))previous=&entry;
        // Radial fragment depth uses the exact origin and range independently
        // of the rounded face projection matrices.
        const bool sameRadialDepth=p.kind!=Kind::Point || (previous && previous->pointOrigin==p.position && previous->pointRange==p.range);
        auto bind=[&](Cache& entry)->std::expected<void,SubmissionError>{
            next.depth=entry.image.get();next.cache=static_cast<std::size_t>(&entry-cache_.data());
            next.imageLayer=entry.imageLayer;
            if(p.kind==Kind::Spot){
                const auto pages=std::span(spotBindings).first(spotBindingCount);
                auto found=std::ranges::find(pages,next.depth);
                next.pageBinding=static_cast<unsigned>(found-pages.begin());
                if(found==pages.end()){
                    if(spotBindingCount==spotBindings.size())return std::unexpected(SubmissionError{
                        "Spot shadow page bindings are full for this view. Use matching map sizes or disable a shadow.",SubmissionCode::InvalidShadowSettings});
                    spotBindings[spotBindingCount++]=next.depth;
                }
            }
            workCount=std::max(workCount,slot+1);
            return {};
        };
        if(previous && previous->valid && sameRadialDepth && previous->casterRevision==casterRevision &&
           previous->casterLayers==p.receiverLayers && previous->culled==cull){
            bool equal=true;
            for(unsigned i=0;i<p.layers;++i)equal&=previous->layer[i].matrix==p.matrix[i];
            if(equal){
                next.visibility=previous->visibility;next.reused=true;previous->used=true;
                return bind(*previous);
            }
        }

        // The scratch layer lists belong to the candidate projection until Commit.
        // Bounds that cannot be classified retain the caster in the relevant layers.
        std::array<CameraFrustum,6> frusta;
        for(unsigned i=0;i<p.layers;++i){
            FrameCamera camera;camera.view=glm::mat4(1);camera.projection=p.matrix[i];
            frusta[i]=CameraFrustum::FromCamera(camera);
        }
        Cache* entry=previous;
        if(!entry){auto allocated=Acquire(p,previous,budget,externalBytes);if(!allocated)return std::unexpected(allocated.error());entry=*allocated;}
        for(unsigned i=0;i<p.layers;++i)entry->layer[i].next.clear();
        for(const auto& caster:casters){
            if(!(caster.key.layers&p.receiverLayers))continue;
            const auto range=p.kind!=Kind::Directional?TestShadowRange(caster.bounds,{p.position,p.range}):BoundsVisibility::Intersecting;
            unsigned mask=0;bool conservative=false;
            for(unsigned i=0;i<p.layers;++i){
                const auto test=cull?TestShadowVolume(caster.bounds,frusta[i],range):BoundsVisibility::Inside;
                const bool visible=test!=BoundsVisibility::Outside,uncertain=test==BoundsVisibility::Conservative;
                Count(stats.layers[i],visible,uncertain);conservative|=uncertain;
                if(visible){mask|=1u<<i;entry->layer[i].next.push_back(caster.key);}
            }
            Count(stats.total,mask!=0,conservative);
            if(mask){next.draws.push_back(caster.ordinal);next.masks.push_back(mask);}
        }
        for(unsigned i=0;i<p.layers;++i){
            const auto& layer=entry->layer[i];
            if(!entry->valid || !sameRadialDepth || layer.matrix!=p.matrix[i] || layer.keys!=layer.next)next.dirtyMask|=1u<<i;
        }
        if(next.dirtyMask && entry->image.use_count()>1){
            auto allocated=Acquire(p,previous,budget,externalBytes);if(!allocated)return std::unexpected(allocated.error());
            for(unsigned i=0;i<p.layers;++i)(*allocated)->layer[i].next.swap(entry->layer[i].next);
            entry=*allocated;next.dirtyMask=(1u<<p.layers)-1;
        }
        // A retained generation always gets fresh storage before a write. The
        // receiver binds only this submission's inspected generation and matrices.
        entry->used=true;entry->culled=cull;
        // A later admission may still fail. Only Commit certifies these keys.
        entry->casterRevision=0;
        std::size_t used=0;
        for(std::size_t i=0;i<next.draws.size();++i)if(const unsigned mask=next.masks[i]&next.dirtyMask){
            next.draws[used]=next.draws[i];next.masks[used++]=mask;
        }
        next.draws.resize(used);next.masks.resize(used);
        return bind(*entry);
    }
    std::expected<ShadowPool::Cache*,SubmissionError> ShadowPool::Acquire(const ShadowProjection& p,
        Cache* previous,std::uint64_t budget,std::uint64_t externalBytes)
    {
        const bool spot=p.kind==Kind::Spot;
        // A resolution change must leave this light's last usable image intact
        // if allocation of the replacement fails.
        if(!previous && spot){
            for(auto& entry:cache_)if(entry.valid && entry.kind==p.kind && entry.light==p.light &&
                entry.view==p.view && (!previous || entry.touched>previous->touched))previous=&entry;
        }
        std::shared_ptr<SpotPage> page;
        const auto reusable=[&](const Cache& entry){return &entry!=previous && !entry.used &&
            entry.touched+1<serial_ && entry.image.use_count()==1;};
        if(spot){
            for(const auto& weak:spotPages_){
                auto candidate=weak.lock();
                if(candidate && candidate->depth.Description().Width==p.resolution &&
                   candidate->occupied!=((1u<<SpotShadowPageLayers)-1)){page=std::move(candidate);break;}
            }
            if(!page)for(auto& entry:cache_){
                if(!reusable(entry) || entry.kind!=Kind::Spot || entry.resolution!=p.resolution)continue;
                for(const auto& weak:spotPages_)if(auto candidate=weak.lock();candidate && &candidate->depth==entry.image.get()){
                    page=std::move(candidate);break;
                }
                if(page){entry={};break;}
            }
        }
        const auto layers=spot?SpotShadowPageLayers:6u;
        const auto bytes=page?0:PageBytes(p.resolution,layers);
        auto fits=[&]{return externalBytes<=budget && liveDepthBytes_<=budget-externalBytes &&
            bytes<=budget-externalBytes-liveDepthBytes_;};
        for(auto& entry:cache_){
            if(fits())break;
            if(reusable(entry))entry={};
        }
        if(!fits())return std::unexpected(SubmissionError{std::format(
            "Shadow budget for light {}: {} MiB requested, {} MiB live, {} MiB limit.",
            p.light.index,bytes>>20,(liveDepthBytes_+externalBytes)>>20,budget>>20),SubmissionCode::InvalidShadowSettings});
        Cache* free=nullptr;
        for(auto& entry:cache_){
            if(!entry.image){free=&entry;break;}
            if(reusable(entry) && (!free || entry.touched<free->touched))free=&entry;
        }
        if(!free)return std::unexpected(SubmissionError{"Shadow generation capacity reached. Release an older view or disable a shadow.",SubmissionCode::InvalidShadowSettings});
        unsigned imageLayer=0;
        std::shared_ptr<FrameBuffer> image;
        try{
            if(!page){
                FrameBufferSpecification desc;
                desc.Width=desc.Height=p.resolution;desc.Kind=p.kind==Kind::Point?FramebufferKind::CubeArray:FramebufferKind::Array;
                desc.Layers=layers;desc.Depth=FramebufferFormat::Depth32Float;
                auto target=FrameBuffer::Create(desc);
                if(!target)return std::unexpected(SubmissionError{"Allocate light shadow depth",target.error()});
                if(spot){
                    // Preserve the legacy Spot profile's linear depth samples at the edge.
                    const auto name=FramebufferDetail::Backend::Depth(*target);
                    glTextureParameteri(name,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                    glTextureParameteri(name,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                    glTextureParameteri(name,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
                    glTextureParameteri(name,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
                }
                page=std::make_shared<SpotPage>(std::move(*target),bytes);
                if(spot){
                    auto weak=std::ranges::find_if(spotPages_,[](const auto& v){return v.expired();});
                    if(weak==spotPages_.end())return std::unexpected(SubmissionError{"Spot shadow page generation capacity reached.",SubmissionCode::InvalidShadowSettings});
                    *weak=page;
                }
            }
            if(spot){
                imageLayer=std::countr_one(page->occupied);
                auto lease=std::make_shared<SpotPage::Lease>(page,imageLayer);
                image=std::shared_ptr<FrameBuffer>(lease,&page->depth);
            }else image=std::shared_ptr<FrameBuffer>(page,&page->depth);
        }catch(const std::bad_alloc&){return std::unexpected(SubmissionError{"Shadow depth lease",SubmissionCode::Allocation});}
        *free={};free->light=p.light;free->view=p.view;free->kind=p.kind;free->resolution=p.resolution;
        free->layers=p.layers;free->imageLayer=imageLayer;free->image=std::move(image);free->touched=serial_;
        return free;
    }
    std::expected<void,SubmissionError> ShadowPool::ReserveSpot(EntityRenderId light,unsigned resolution,
        std::uint64_t budget,std::uint64_t externalBytes)
    {
        for(const auto& entry:cache_)if(entry.image && entry.kind==Kind::Spot && entry.light==light && entry.resolution==resolution)return {};
        ShadowProjection p;p.kind=Kind::Spot;p.light=light;p.resolution=resolution;p.layers=1;
        auto reserved=Acquire(p,nullptr,budget,externalBytes);
        if(!reserved)return std::unexpected(reserved.error());
        return {};
    }
    void ShadowPool::Commit(unsigned slot,FrameSubmissionStats::OwnedShadow& out,bool retain)
    {
        auto& next=work[slot];if(!next.depth)return;
        auto& entry=cache_[next.cache];const auto& p=next.projection;
        entry.valid=true;entry.touched=serial_;entry.casterRevision=casterRevision;entry.casterLayers=p.receiverLayers;
        entry.pointOrigin=p.position;entry.pointRange=p.range;
        for(unsigned i=0;i<p.layers;++i){
            auto& layer=entry.layer[i];layer.matrix=p.matrix[i];if(!next.reused)layer.keys.swap(layer.next);
            next.visibility.layers[i].submittedCasters=(next.dirtyMask&(1u<<i))?next.visibility.layers[i].visible:0;
        }
        next.visibility.total.submittedCasters=next.draws.size();
        entry.visibility=next.visibility;
        out.light=p.light;out.view=p.view;out.generation=entry.image->StorageIdentity();out.layers=p.layers;
        out.resolution=p.resolution;out.matrices=p.matrix;out.dirtyMask=next.dirtyMask;out.visibility=next.visibility;
        out.firstLayer=entry.imageLayer;
        if(retain)out.retainedDepth=entry.image;
    }
}
