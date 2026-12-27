#include "gepch.h"
#include "ShadowPool.h"
#include "../Core/FramebufferBackend.h"
#include <bit>
#include <format>
#include <glm/gtc/matrix_transform.hpp>

namespace GEngine::RenderDetail
{
    namespace
    {
        using Kind=Component::RenderLightKind;
        // Per-layer visibility needs only outside versus retained. Precompute plane signs
        // and bound magnitudes once; use the original conservative arithmetic for unusual inputs.
        struct LayerPlanes {
            struct Plane {glm::dvec4 value{};std::array<unsigned,3> positive{};};
            std::array<Plane,6> planes{};bool valid{};
            void Fit(const glm::dmat4& projection){
                const auto clip=glm::dmat4(projection);
                const double det=glm::determinant(clip);
                if(!std::isfinite(det) || det==0)return;
                const auto row=glm::transpose(clip);
                for(unsigned i=0;i<6;++i){
                    auto p=row[3]+((i&1)?-row[i/2]:row[i/2]);
                    const auto len=std::hypot(p.x,p.y,p.z);
                    if(!std::isfinite(len) || len==0)return;
                    p/=len;
                    if(!(std::abs(p.w)<1e200))return;
                    planes[i]={p,{p.x>=0,p.y>=0,p.z>=0}};
                }
                valid=true;
            }
            bool Excludes(const std::array<std::array<double,2>,3>& edges,const std::array<double,3>& maximum) const{
                for(const auto& plane:planes){
                    const auto& p=plane.value;const auto& side=plane.positive;
                    double high=p.w,mag=std::abs(p.w);
                    for(unsigned k=0;k<3;++k){high+=p[k]*edges[k][side[k]];mag+=std::abs(p[k])*maximum[k];}
                    if(high < -32*std::numeric_limits<float>::epsilon()*(1+mag))return true;
                }
                return false;
            }
        };

        std::uint64_t PageBytes(unsigned width,unsigned layers) {return std::uint64_t(width)*width*layers*sizeof(float);}
        // The cache represents the complete map. Limit a write only when the previous
        // image is exclusively held and the complete set of changed casters is known.
        bool ExtendDirtyRect(const WorldBounds& bounds,const glm::mat4& projection,
                             unsigned resolution,std::array<int,4>& rect)
        {
            if(!CullableShadowBounds(bounds))return false;
            const auto matrix=glm::dmat4(projection);
            glm::dvec2 lower(1),upper(-1);
            for(unsigned corner=0;corner<8;++corner){
                glm::dvec4 point(1);
                for(unsigned axis=0;axis<3;++axis)
                    point[axis]=(corner&(1u<<axis))?bounds.maximum[axis]:bounds.minimum[axis];
                const auto clip=matrix*point;
                glm::dvec4 error(1);
                for(unsigned axis=0;axis<4;++axis)error+=glm::abs(matrix[axis]*point[axis]);
                error*=64*std::numeric_limits<float>::epsilon();
                if(!(clip.w>error.w) || !std::isfinite(clip.w))return false;
                for(unsigned axis=0;axis<2;++axis){
                    const double ndc=clip[axis]/clip.w;
                    const double pad=(error[axis]+std::abs(ndc)*error.w)/(clip.w-error.w);
                    if(!std::isfinite(ndc) || !std::isfinite(pad))return false;
                    lower[axis]=std::min(lower[axis],ndc-pad);
                    upper[axis]=std::max(upper[axis],ndc+pad);
                }
            }
            for(unsigned axis=0;axis<2;++axis){
                const double low=(std::clamp(lower[axis],-1.,1.)*.5+.5)*resolution;
                const double high=(std::clamp(upper[axis],-1.,1.)*.5+.5)*resolution;
                rect[axis]=std::min(rect[axis],std::max(0,int(std::floor(low))-2));
                rect[axis+2]=std::max(rect[axis+2],std::min(int(resolution),int(std::ceil(high))+2));
            }
            return true;
        }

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
            next.depth=nullptr;next.dirtyMask=0;next.rectangle={};next.visibility={};next.reused=false;
            next.draws.clear();next.masks.clear();
            next.regions.clear();next.regionDraws.clear();
        }
        workCount=FirstSpot;spotBindingCount=0;spotBindings.fill(nullptr);
        priorCasters.swap(casters);casters.clear();
    }
    void ShadowPool::FinishCasters()
    {
        // One ticket certifies one full depth-producing value at this caster position.
        // Layers retain ordered, collision-free tickets; fresh/changed keys cannot reuse depth.
        const bool wrap=casters.size()>UINT64_MAX-nextDepthVersion_;
        if(wrap){Invalidate();fits={};projectionBounds={};nextDepthVersion_=0;}
        priorRevision_=casterRevision;
        changedCount_=wrap || casters.size()!=priorCasters.size()?changes_.size()+1:0;
        bool changed=wrap || !casterRevision || casters.size()!=priorCasters.size();
        for(std::size_t i=0;i<casters.size();++i){
            auto& row=casters[i];
            if(!wrap && i<priorCasters.size() && row.key==priorCasters[i].key)
                row.depthVersion=priorCasters[i].depthVersion;
            else {
                if(changedCount_<changes_.size())changes_[changedCount_]=i;
                if(changedCount_<=changes_.size())++changedCount_;
                row.depthVersion=++nextDepthVersion_;changed=true;
            }
        }
        if(changed)++casterRevision;
    }
    std::uint64_t ShadowPool::Bytes() const noexcept
    {
        std::uint64_t bytes=0;
        for(const auto& entry:cache_)if(entry.image && entry.kind!=Kind::Spot)bytes+=PageBytes(entry.resolution,entry.layers);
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
    std::uint64_t ShadowPool::ReclaimForViewport(EntityRenderId view,std::uint64_t requested) noexcept
    {
        const auto shadowBytes=[] {return GpuMemoryCharge::Usage().byKind[static_cast<size_t>(GpuMemoryKind::Shadow)];};
        const auto original=shadowBytes();
        // A new frustum will need fresh directional coverage. Prefer its depth, then
        // small spot pages, before discarding any expensive six-face point depth.
        const auto release=[&](auto eligible){
            for(auto& entry:cache_){
                if(entry.light.registry!=view.registry || entry.image.use_count()!=1 || !eligible(entry))continue;
                entry={};
                // Spot layers can share a page. Count only actual, finally released bytes.
                if(original-shadowBytes()>=requested)return true;
            }
            return false;
        };
        if(!release([&](const Cache& entry){return entry.kind==Kind::Directional && entry.view==view;}) &&
           !release([](const Cache& entry){return entry.kind==Kind::Spot;}))
            release([](const Cache&){return true;});
        return original-shadowBytes();
    }
    void ShadowPool::RetireScene(std::uint64_t registry) noexcept
    {
        if(!registry)return;
        // Held generations keep their layer leases and physical memory charges.
        for(auto& entry:cache_)if(entry.image && entry.light.registry==registry)entry={};
        for(auto& fit:fits)if(fit.light.registry==registry)fit={};
    }
    void ShadowPool::RetireViews() noexcept
    {
        for(auto& entry:cache_)if(entry.image && entry.kind==Kind::Directional && entry.image.use_count()==1)entry={};
        fits={};
    }
    glm::mat4 ShadowPool::CascadeFit::Window(const glm::mat4& basis,glm::vec2 opticalCenter,float radius,
        unsigned resolution,const Envelope& scene,std::span<const ShadowCasterInput> casters,
        std::span<const ProjectedBounds> projected)
    {
        // Retain the logical fit on this object for the next coverage proof.
        // Only the copy controls where the current depth values live.
        windowed=true;
        auto fit=*this;
        const float texel=2.f*extent/float(resolution);
        const float step=std::max(texel,.125f);
        // Cover the intersection of the logical page with the
        // complete scene plus filter support. Snap the last possible
        // tap outwards on the existing light-space texel grid.
        const float guard=14.f*texel;
        for(unsigned j=0;j<2;++j){
            const float anchor=std::round(scene.center[j]/texel)*texel;
            const float edge=scene.half[j]+guard-extent;
            const float right=std::max(anchor,std::ceil((scene.center[j]+edge)/texel)*texel);
            const float left=std::min(anchor,std::floor((scene.center[j]-edge)/texel)*texel);
            fit.center[j]=std::clamp(fit.center[j],left,right);
        }
        const float radiusZ=std::max(.875f*radius,scene.half.z+2.f*step);
        const float z0=std::floor((scene.center.z-radiusZ)/step)*step;
        const float z1=std::ceil((scene.center.z+radiusZ)/step)*step;
        if(z1-z0<=fit.high-fit.low){
            fit.low=z0;
            fit.high=z1;
        }else if(projected.size()==casters.size()){
            // Bound the union of every possible window centred in
            // this grid cell. Intersect its light-space column with
            // each caster's world slabs. Include noncasting receivers
            // unconditionally and round the result outwards.
            const float side=2.f*extent;
            const auto centre=(glm::floor(fit.center/side)+.5f)*side;
            const auto axes=glm::transpose(glm::mat3(basis));
            const auto offset=axes[0]*centre.x+axes[1]*centre.y;
            const auto spread=(glm::abs(axes[0])+glm::abs(axes[1]))*side;
            float lower=scene.receiverDepth.x,upper=scene.receiverDepth.y;
            for(std::size_t n=0;n<projected.size();++n){
                const auto& row=projected[n];
                const float pad=256.f*std::numeric_limits<float>::epsilon()*
                    (1.f+side+glm::dot(glm::abs(row.center)+row.radius+glm::abs(offset),glm::vec3(1.f)));
                if(glm::any(glm::greaterThan(glm::abs(glm::vec2(row.center)-centre),
                    glm::vec2(row.radius)+side+pad)))continue;
                const auto& b=casters[n].bounds;
                auto a=row.center.z-row.radius.z-pad,z=row.center.z+row.radius.z+pad;
                for(unsigned j=0;j<3;++j){
                    const float slope=axes[2][j];
                    if(std::abs(slope)<.0625f)continue;
                    const float u=(float(b.minimum[j])-offset[j]-spread[j]-pad)/slope;
                    const float v=(float(b.maximum[j])-offset[j]+spread[j]+pad)/slope;
                    a=std::max(a,std::min(u,v));
                    z=std::min(z,std::max(u,v));
                }
                if(a<=z){lower=std::min(lower,a);upper=std::max(upper,z);}
            }
            if(lower<=upper){
                lower=std::floor(lower/step)*step-step;
                upper=std::ceil(upper/step)*step+step;
                if(upper-lower<=fit.high-fit.low){fit.low=lower;fit.high=upper;}
            }
        }
        // Light-space high maps to depth zero. Preserve the physical
        // blocker search distance and the logical receiver confidence.
        const float span=high-low;
        depthRemap={high-fit.high,(fit.high-fit.low)/span-1.f,
                    ((high-fit.high)+(low-fit.low))/span};
        opticalShift=(fit.center-opticalCenter)/extent;
        const auto cells=glm::round(fit.center/texel);
        // Represent the integer translation exactly on power-of-two pages.
        auto page=glm::ortho(-extent,extent,-extent,extent,-fit.high,-fit.low);
        page[3].x=-cells.x*(2.f/resolution);
        page[3].y=-cells.y*(2.f/resolution);
        return page*basis;
    }

    // A world texel always occupies the same location modulo the page size.
    // Split each entering strip at the physical seams. Each piece has its
    // own fixed orthographic projection, independent of the route to it.
    void ShadowPool::PlanRegions(ShadowWork& next,const Cache& entry)
    {
        const auto& p=next.projection;
        const int width=int(p.resolution);
        const auto origin=[&](const glm::mat4& m){
            return glm::ivec2(glm::vec2(m[3])*(-.5f*width));
        };
        const bool stable=entry.valid && entry.wrapped && entry.casterRevision==casterRevision &&
            entry.casterLayers==p.receiverLayers && entry.culled;
        for(unsigned i=0;i<p.requiredLayers;++i){
            if(!(next.dirtyMask&(1u<<i)))continue;
            const auto& matrix=p.matrix[i];
            const auto paint=[&](glm::ivec2 lo,glm::ivec2 hi){
                if(lo.x>=hi.x || lo.y>=hi.y)return;
                for(int y=lo.y&-width;y<hi.y;y+=width)for(int x=lo.x&-width;x<hi.x;x+=width){
                    const glm::ivec2 base{x,y};
                    const auto a=glm::max(lo-base,glm::ivec2(0));
                    const auto b=glm::min(hi-base,glm::ivec2(width));
                    auto page=matrix;
                    page[3][0]=-2.f*(x/width);
                    page[3][1]=-2.f*(y/width);
                    auto crop=glm::dmat4(1);
                    for(int j=0;j<2;++j){
                        crop[j][j]=double(width)/(b[j]-a[j]);
                        crop[3][j]=double(width-a[j]-b[j])/(b[j]-a[j]);
                    }
                    LayerPlanes planes;
                    planes.Fit(crop*glm::dmat4(page));
                    auto& draws=next.regionDraws;
                    const auto first=draws.size();
                    for(std::size_t n=0;n<casters.size();++n){
                        if(!(entry.pendingMasks[n]&(1u<<i)))continue;
                        const auto& bounds=casters[n].bounds;
                        std::array<std::array<double,2>,3> ends{};
                        std::array<double,3> magnitude{};
                        for(unsigned j=0;j<3;++j){
                            ends[j]={bounds.minimum[j],bounds.maximum[j]};
                            magnitude[j]=std::max(std::abs(ends[j][0]),std::abs(ends[j][1]));
                        }
                        if(!planes.valid || !planes.Excludes(ends,magnitude))draws.push_back(casters[n].ordinal);
                    }
                    // Even an empty patch clears depth from the previous tile.
                    next.regions.push_back({page,{a.x,a.y,b.x-a.x,b.y-a.y},i,first,draws.size()-first});
                }
            };
            const auto start=origin(matrix),end=start+width;
            const auto& old=entry.layer[i].matrix;
            if(stable && i<entry.validLayers && glm::mat3(matrix)==glm::mat3(old) && matrix[3].z==old[3].z){
                const auto prior=origin(old);
                const auto lo=glm::max(start,prior),hi=glm::min(end,prior+width);
                if(lo.x<hi.x && lo.y<hi.y){
                    paint(start,{lo.x,end.y});
                    paint({hi.x,start.y},end);
                    paint({lo.x,start.y},{hi.x,lo.y});
                    paint({lo.x,hi.y},{hi.x,end.y});
                    continue;
                }
            }
            paint(start,end);
        }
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
        if(previous && previous->valid && previous->wrapped==p.wrapped && sameRadialDepth && previous->casterRevision==casterRevision &&
           previous->casterLayers==p.receiverLayers && previous->culled==cull && previous->validLayers==p.requiredLayers){
            bool equal=true;
            for(unsigned i=0;i<p.requiredLayers;++i)equal&=previous->layer[i].matrix==p.matrix[i];
            if(equal){
                next.visibility=previous->visibility;next.reused=true;previous->used=true;
                return bind(*previous);
            }
        }

        // The scratch layer lists belong to the candidate projection until Commit.
        // Bounds that cannot be classified retain the caster in the relevant layers.
        std::array<CameraFrustum,6> frusta;
        std::array<LayerPlanes,6> fastPlanes;
        const bool broad=cull && casters.size()>=128;
        for(unsigned i=0;i<p.requiredLayers;++i){
            FrameCamera camera;camera.view=glm::mat4(1);camera.projection=p.matrix[i];
            frusta[i]=CameraFrustum::FromCamera(camera);if(broad)fastPlanes[i].Fit(glm::dmat4(p.matrix[i]));
        }
        Cache* entry=previous;
        if(!entry){auto allocated=Acquire(p,previous,budget,externalBytes);if(!allocated)return std::unexpected(allocated.error());entry=*allocated;}
        const bool samePlacement=cull && entry->valid && entry->wrapped==p.wrapped && sameRadialDepth && entry->casterLayers==p.receiverLayers &&
            entry->culled==cull && p.requiredLayers==entry->validLayers &&
            (p.kind==Kind::Directional || (entry->pointOrigin==p.position && entry->pointRange==p.range)) &&
            std::equal(p.matrix.begin(),p.matrix.begin()+p.requiredLayers,entry->layer.begin(),
                       [](const auto& matrix,const auto& layer){return matrix==layer.matrix;});
        const bool store=broad && casters.size()<=8192;
        // Region culling reads the current candidate's per-caster membership.
        if(p.wrapped && (!store || p.kind!=Kind::Directional))
            return std::unexpected(SubmissionError{"Directional window metadata",SubmissionCode::InvalidShadowSettings});
        const bool incremental=store && samePlacement && entry->casterRevision==priorRevision_ &&
            priorCasters.size()==casters.size() && entry->masks.size()==casters.size();
        entry->pendingMasks.clear();if(store)entry->pendingMasks.resize(casters.size());
        membership.clear();
        const bool track=!p.wrapped && store && samePlacement && entry->casterRevision==priorRevision_ && changedCount_ &&
            changedCount_<=changes_.size();
        for(unsigned i=0;i<p.layers;++i)entry->layer[i].next.clear();
        for(const auto& caster:casters){
            if(!(caster.key.layers&p.receiverLayers))continue;
            const auto ordinal=std::size_t(&caster-casters.data());
            unsigned mask=0,uncertainMask=0;
            if(incremental && caster.depthVersion==priorCasters[ordinal].depthVersion){
                const unsigned saved=entry->masks[ordinal];mask=saved&63u;uncertainMask=saved>>6;
            }else{
            const auto range=p.kind!=Kind::Directional?TestShadowRange(caster.bounds,{p.position,p.range}):BoundsVisibility::Intersecting;
            std::array<std::array<double,2>,3> edges{};
            std::array<double,3> maximum{};
            bool bounded=broad && range!=BoundsVisibility::Conservative && CullableShadowBounds(caster.bounds);
            if(bounded)for(unsigned k=0;k<3;++k){
                edges[k]={caster.bounds.minimum[k],caster.bounds.maximum[k]};
                maximum[k]=std::max(std::abs(edges[k][0]),std::abs(edges[k][1]));
                bounded&=maximum[k]<1e100;
            }

            for(unsigned i=0;i<p.requiredLayers;++i){
                const auto test=bounded && fastPlanes[i].valid ?
                    (range==BoundsVisibility::Outside || fastPlanes[i].Excludes(edges,maximum)?BoundsVisibility::Outside:BoundsVisibility::Intersecting) :
                    (cull?TestShadowVolume(caster.bounds,frusta[i],range):BoundsVisibility::Inside);
                const bool visible=test!=BoundsVisibility::Outside,uncertain=test==BoundsVisibility::Conservative;
                if(visible)mask|=1u<<i;
                if(uncertain)uncertainMask|=1u<<i;
            }
            }
            if(store)entry->pendingMasks[ordinal]=std::uint16_t(mask|(uncertainMask<<6));
            for(unsigned i=0;i<p.requiredLayers;++i){
                const bool visible=(mask&(1u<<i))!=0;
                Count(stats.layers[i],visible,(uncertainMask&(1u<<i))!=0);
                if(visible)entry->layer[i].next.push_back(caster.depthVersion);
            }
            Count(stats.total,mask!=0,uncertainMask!=0);
            if(mask){if(track)membership.push_back(ordinal);next.draws.push_back(caster.ordinal);next.masks.push_back(mask);}
        }
        for(unsigned i=0;i<p.requiredLayers;++i){
            const auto& layer=entry->layer[i];
            // A mirror can temporarily be the only user of a far page.
            // An inactive slice is still in the same array. Revalidate its
            // exact transform and ordered depth keys before using it again.
            if(!entry->valid || entry->wrapped!=p.wrapped || i>=entry->storedLayers || !sameRadialDepth || layer.matrix!=p.matrix[i] || layer.keys!=layer.next)next.dirtyMask|=1u<<i;
        }
        if(track && next.dirtyMask && entry->valid && entry->image.use_count()==1){
            std::array<int,4> rect{int(p.resolution),int(p.resolution),0,0};
            bool valid=true;
            for(unsigned i=0;valid && i<changedCount_;++i){
                const auto index=changes_[i];
                for(const auto* row:{&priorCasters[index],&casters[index]}){
                    if(!(row->key.layers&p.receiverLayers))continue;
                    for(unsigned face=0;valid && face<p.requiredLayers;++face){
                        if(!(next.dirtyMask&(1u<<face)))continue;
                        if(TestShadowVolume(row->bounds,frusta[face],BoundsVisibility::Intersecting)==BoundsVisibility::Outside)continue;
                        valid=ExtendDirtyRect(row->bounds,p.matrix[face],p.resolution,rect);
                    }
                }
            }
            const int width=rect[2]-rect[0],height=rect[3]-rect[1];
            if(valid && width>0 && height>0 && std::int64_t(width)*height<std::int64_t(p.resolution)*p.resolution/2){
                next.rectangle={rect[0],rect[1],width,height};
                // Keep uncertain geometry. A caster entirely outside these four clip-space
                // side planes cannot write a texel in the rectangle being restored.
                auto crop=glm::dmat4(1);
                crop[0][0]=double(p.resolution)/width;crop[1][1]=double(p.resolution)/height;
                crop[3][0]=double(int(p.resolution)-rect[0]-rect[2])/width;
                crop[3][1]=double(int(p.resolution)-rect[1]-rect[3])/height;
                std::array<LayerPlanes,6> cropped{};
                for(unsigned face=0;face<p.requiredLayers;++face)if(next.dirtyMask&(1u<<face))
                    cropped[face].Fit(crop*glm::dmat4(p.matrix[face]));
                for(std::size_t n=0;n<next.masks.size();++n){
                    const auto& bounds=casters[membership[n]].bounds;
                    if(!CullableShadowBounds(bounds))continue;
                    std::array<std::array<double,2>,3> edges{};
                    std::array<double,3> magnitude{};
                    bool bounded=true;
                    for(unsigned axis=0;axis<3;++axis){
                        edges[axis]={bounds.minimum[axis],bounds.maximum[axis]};
                        magnitude[axis]=std::max(std::abs(edges[axis][0]),std::abs(edges[axis][1]));
                        bounded&=magnitude[axis]<1e100;
                    }
                    for(unsigned face=0;bounded && face<p.requiredLayers;++face)
                        if((next.masks[n]&next.dirtyMask&(1u<<face)) && cropped[face].valid && cropped[face].Excludes(edges,magnitude))
                            next.masks[n]&=~(1u<<face);
                }
            }
        }

        if(next.dirtyMask && entry->image.use_count()>1){
            auto allocated=Acquire(p,previous,budget,externalBytes);if(!allocated)return std::unexpected(allocated.error());
            for(unsigned i=0;i<p.layers;++i)(*allocated)->layer[i].next.swap(entry->layer[i].next);
            (*allocated)->pendingMasks.swap(entry->pendingMasks);entry=*allocated;next.dirtyMask=(1u<<p.requiredLayers)-1;
        }
        next.configureWrap=p.kind==Kind::Directional && (!entry->valid || entry->wrapped!=p.wrapped);
        if(p.wrapped && next.dirtyMask)PlanRegions(next,*entry);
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
        Cache* previous,std::uint64_t budget,std::uint64_t externalBytes,bool preserve)
    {
        const bool spot=p.kind==Kind::Spot;
        // A resolution change must leave this light's last usable image intact
        // if allocation of the replacement fails.
        if(!previous){
            for(auto& entry:cache_)if(entry.valid && entry.kind==p.kind && entry.light==p.light &&
                entry.view==p.view && (!previous || entry.touched>previous->touched))previous=&entry;
        }
        std::shared_ptr<SpotPage> page;
        const auto reusable=[&](const Cache& entry){return !preserve && &entry!=previous && !entry.used && !entry.staged &&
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
        const auto layers=spot?SpotShadowPageLayers:p.layers;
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
                desc.memoryKind=GpuMemoryKind::Shadow;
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
    std::expected<void,SubmissionError> ShadowPool::Reserve(const ShadowProjection& p,
        std::uint64_t budget,std::uint64_t externalBytes,bool stageQuality)
    {
        for(auto& entry:cache_)
            if(entry.image && entry.kind==p.kind && entry.light==p.light && entry.view==p.view && entry.resolution==p.resolution){
                entry.staged|=stageQuality;
                return {};
            }
        // Spots can share an existing page. A new cube or cascade array
        // needs all of its layers while the last valid generation is live.
        if(p.kind!=Kind::Spot){
            const auto bytes=PageBytes(p.resolution,p.layers);
            const auto room=GpuMemoryCharge::AvailableForNewStore();
            if(bytes>room)return std::unexpected(SubmissionError{std::format(
                "Shadow edit requires {} MiB of GPU memory. {} MiB available. Previous settings kept.",
                bytes>>20,room>>20),SubmissionCode::InvalidShadowSettings});
        }
        auto reserved=Acquire(p,nullptr,budget,externalBytes,stageQuality);
        if(!reserved)return std::unexpected(reserved.error());
        (*reserved)->staged=(*reserved)->newTarget=stageQuality;
        return {};
    }

    void ShadowPool::FinishQuality(bool publish) noexcept
    {
        // No draw or submission runs inside this frame-boundary transaction.
        // On refusal only remove pages allocated for this attempt. On success
        // release replaced depth for the same owner, retaining external leases.
        if(publish)for(const auto& next:cache_)if(next.staged)
            for(auto& prior:cache_)
                if(!prior.staged && prior.image && prior.light==next.light && prior.view==next.view &&
                   prior.kind==next.kind && prior.resolution!=next.resolution)prior={};
        for(auto& entry:cache_)if(entry.staged){
            if(!publish && entry.newTarget)entry={};
            else entry.staged=entry.newTarget=false;
        }
    }
    void ShadowPool::Commit(unsigned slot,FrameSubmissionStats::OwnedShadow& out,bool retain)
    {
        auto& next=work[slot];if(!next.depth)return;
        auto& entry=cache_[next.cache];const auto& p=next.projection;
        if(!next.reused)entry.masks.swap(entry.pendingMasks);
        entry.storedLayers=entry.valid && entry.wrapped==p.wrapped && p.kind==Kind::Directional ?
            std::max(p.requiredLayers,entry.storedLayers) : p.requiredLayers;
        entry.wrapped=p.wrapped;
        entry.valid=true;entry.validLayers=p.requiredLayers;entry.touched=serial_;entry.casterRevision=casterRevision;entry.casterLayers=p.receiverLayers;
        entry.pointOrigin=p.position;entry.pointRange=p.range;
        for(unsigned i=0;i<p.requiredLayers;++i){
            auto& layer=entry.layer[i];layer.matrix=p.matrix[i];if(!next.reused)layer.keys.swap(layer.next);
            next.visibility.layers[i].submittedCasters=(next.dirtyMask&(1u<<i))?next.visibility.layers[i].visible:0;
        }
        if(next.rectangle[2]){
            for(unsigned layer=0;layer<p.requiredLayers;++layer)next.visibility.layers[layer].submittedCasters=0;
            for(const auto mask:next.masks)for(unsigned layer=0;layer<p.requiredLayers;++layer)
                next.visibility.layers[layer].submittedCasters+=(mask>>layer)&1u;
        }
        next.visibility.total.submittedCasters=next.draws.size();
        if(!next.regions.empty()){
            for(auto& layer:next.visibility.layers)layer.submittedCasters=0;
            for(const auto& region:next.regions)next.visibility.layers[region.layer].submittedCasters+=region.count;
            next.visibility.total.submittedCasters=next.regionDraws.size();
        }
        entry.visibility=next.visibility;
        out.light=p.light;out.view=p.view;out.generation=entry.image->StorageIdentity();out.layers=p.layers;
        out.resolution=p.resolution;out.matrices=p.matrix;out.dirtyMask=next.dirtyMask;out.visibility=next.visibility;
        out.firstLayer=entry.imageLayer;
        if(retain)out.retainedDepth=entry.image;
    }
}
