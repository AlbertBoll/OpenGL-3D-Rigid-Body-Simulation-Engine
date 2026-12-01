#include "gepch.h"
#include "ShadowPool.h"
#include <bit>
#include <format>

namespace GEngine::RenderDetail
{
    namespace
    {
        std::uint64_t PageBytes(unsigned width) {return std::uint64_t(width)*width*6*sizeof(float);}
        void Count(ShadowCasterStats& stats,bool visible,bool conservative)
        {
            ++stats.candidates;
            if(visible)++stats.visible;else ++stats.culled;
            if(conservative)++stats.conservative;
        }
    }
    void ShadowPool::Begin()
    {
        ++serial_;
        for(auto& entry:cache_)entry.used=false;
        for(auto& next:work){
            next.depth=nullptr;next.dirtyMask=0;next.visibility={};next.reused=false;
            next.draws.clear();next.masks.clear();
        }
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
        for(const auto& entry:cache_)if(entry.image)bytes+=PageBytes(entry.resolution);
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
        for(auto& entry:cache_)if(entry.image && !entry.point && entry.view==view)entry={};
        for(auto& fit:fits)if(fit.view==view)fit={};
    }
    void ShadowPool::RetireViews() noexcept
    {
        for(auto& entry:cache_)if(entry.image && !entry.point && entry.image.use_count()==1)entry={};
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
            if(entry.image && entry.light==p.light && entry.view==p.view && entry.point==p.point &&
               entry.resolution==p.resolution && (!previous || entry.touched>previous->touched))previous=&entry;
        // Radial fragment depth uses the exact origin and range independently
        // of the rounded face projection matrices.
        const bool sameRadialDepth=!p.point || (previous && previous->pointOrigin==p.position && previous->pointRange==p.range);
        if(previous && previous->valid && sameRadialDepth && previous->casterRevision==casterRevision &&
           previous->casterLayers==p.receiverLayers && previous->culled==cull){
            bool equal=true;
            for(unsigned i=0;i<p.layers;++i)equal&=previous->layer[i].matrix==p.matrix[i];
            if(equal){
                next.visibility=previous->visibility;next.reused=true;previous->used=true;
                next.depth=previous->image.get();next.cache=static_cast<std::size_t>(previous-cache_.data());return {};
            }
        }

        // The scratch layer lists belong to the candidate projection until Commit.
        // Bounds that cannot be classified retain the caster in the relevant layers.
        std::array<CameraFrustum,6> frusta;
        for(unsigned i=0;i<p.layers;++i){
            FrameCamera camera;camera.view=glm::mat4(1);camera.projection=p.matrix[i];
            frusta[i]=CameraFrustum::FromCamera(camera);
        }
        auto acquire=[&]()->std::expected<Cache*,SubmissionError>{
            const auto bytes=PageBytes(p.resolution);
            auto fitsBudget=[&] {return externalBytes<=budget && liveDepthBytes_<=budget-externalBytes &&
                bytes<=budget-externalBytes-liveDepthBytes_;};
            for(auto& entry:cache_){
                if(fitsBudget())break;
                if(entry.image && &entry!=previous && !entry.used && entry.touched+1<serial_ && entry.image.use_count()==1)
                    entry={};
            }
            if(!fitsBudget())
                return std::unexpected(SubmissionError{std::format("Shadow budget for light {} in view {}: {} MiB requested, {} MiB live, {} MiB limit. Lower this light's Shadow Quality or disable Cast Shadow.",
                    p.light.index,p.view.index,bytes>>20,(liveDepthBytes_+externalBytes)>>20,budget>>20),SubmissionCode::InvalidShadowSettings});
            Cache* free=nullptr;
            for(auto& entry:cache_){
                if(!entry.image){free=&entry;break;}
                if(&entry!=previous && !entry.used && entry.touched+1<serial_ && entry.image.use_count()==1 &&
                    (!free || entry.touched<free->touched))free=&entry;
            }
            if(!free)return std::unexpected(SubmissionError{"Shadow generation capacity reached. Release an older view or disable a shadow.",SubmissionCode::InvalidShadowSettings});
            FrameBufferSpecification desc;
            desc.Width=desc.Height=p.resolution;desc.Kind=p.point?FramebufferKind::CubeArray:FramebufferKind::Array;
            desc.Layers=6;desc.Depth=FramebufferFormat::Depth32Float;
            auto target=FrameBuffer::Create(desc);
            if(!target)return std::unexpected(SubmissionError{"Allocate light shadow depth",target.error()});
            // The page stays owned by the submission pool while a retained version
            // is in use. Account for overlap across session replacement as well.
            struct AccountedPage {
                FrameBuffer depth;std::uint64_t bytes;
                AccountedPage(FrameBuffer&& d,std::uint64_t n):depth(std::move(d)),bytes(n){liveDepthBytes_+=bytes;}
                ~AccountedPage(){liveDepthBytes_-=bytes;}
            };
            auto allocation=std::make_shared<AccountedPage>(std::move(*target),bytes);
            auto image=std::shared_ptr<FrameBuffer>(allocation,&allocation->depth);
            *free={};free->image=std::move(image);
            free->light=p.light;free->view=p.view;free->point=p.point;free->resolution=p.resolution;free->layers=p.layers;
            return free;
        };
        Cache* entry=previous;
        if(!entry){auto allocated=acquire();if(!allocated)return std::unexpected(allocated.error());entry=*allocated;}
        for(unsigned i=0;i<p.layers;++i)entry->layer[i].next.clear();
        for(const auto& caster:casters){
            if(!(caster.key.layers&p.receiverLayers))continue;
            const auto range=p.point?TestShadowRange(caster.bounds,{p.position,p.range}):BoundsVisibility::Intersecting;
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
            auto allocated=acquire();if(!allocated)return std::unexpected(allocated.error());
            for(unsigned i=0;i<p.layers;++i)(*allocated)->layer[i].next.swap(entry->layer[i].next);
            entry=*allocated;next.dirtyMask=(1u<<p.layers)-1;
        }
        // A retained generation always gets fresh storage before a write. The
        // receiver binds only this submission's inspected generation and matrices.
        entry->used=true;entry->culled=cull;
        // A later admission may still fail. Only Commit certifies these keys.
        entry->casterRevision=0;next.cache=static_cast<std::size_t>(entry-cache_.data());
        next.depth=entry->image.get();
        std::size_t used=0;
        for(std::size_t i=0;i<next.draws.size();++i)if(const unsigned mask=next.masks[i]&next.dirtyMask){
            next.draws[used]=next.draws[i];next.masks[used++]=mask;
        }
        next.draws.resize(used);next.masks.resize(used);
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
        if(retain)out.retainedDepth=entry.image;
    }
}
