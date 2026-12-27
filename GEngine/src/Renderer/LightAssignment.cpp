#include "gepch.h"
#include "LightAssignment.h"
#include "RenderCpuBacking.h"
#include <bit>
#include <cmath>
#include <cstring>

namespace GEngine::RenderBackend
{
    namespace
    {
        template<class F> void ForLights(const RenderFrame& frame,F&& visit)
        {
            for(const auto& v:frame.DirectionalLights())visit(v);
            for(const auto& v:frame.PointLights())visit(v);
            for(const auto& v:frame.SpotLights())visit(v);
        }
        template<class T> PackedLight Pack(const T& v)
        {
            constexpr bool directional=std::is_same_v<T,DirectionalLightData>;
            constexpr bool spot=std::is_same_v<T,SpotLightData>;
            PackedLight result{};
            if constexpr(!directional)result.positionRange={v.position.x,v.position.y,v.position.z,v.range};
            if constexpr(directional || spot)result.directionOuterCos={v.direction.x,v.direction.y,v.direction.z,0};
            auto radiance=v.color*v.intensity;
            result.radianceInnerCos={radiance.x,radiance.y,radiance.z,0};
            result.meta={directional?0u:spot?2u:1u,v.layers,0u,UINT32_MAX};
            if(v.shadows.castShadows)result.meta[0]|=1u<<8;
            if constexpr(!directional){
                result.meta[0]|=std::uint32_t(v.attenuation.distance)<<16;
                result.meta[0]|=std::uint32_t(v.attenuation.angular)<<24;
                result.meta[2]=std::bit_cast<std::uint32_t>(v.attenuation.fadeStart);
            }
            if constexpr(spot){
                result.directionOuterCos[3]=std::cos(v.outerConeRadians);
                result.radianceInnerCos[3]=std::cos(v.innerConeRadians);
            }
            return result;
        }

        constexpr unsigned DepthSlices=64;
        // Four mantissa intervals per binary exponent. End slices remain open-ended.
        unsigned DepthSlice(double distance)
        {
            const float value=static_cast<float>(std::clamp(distance,0.0625,4096.0));
            return std::min((std::bit_cast<unsigned>(value)>>21u)-492u,DepthSlices-1);
        }
        void AssignDepth(const PackedLight& light,const glm::dvec4& row,unsigned local,
            unsigned words,std::span<std::uint32_t> masks)
        {
            const auto& p=light.positionRange;
            const glm::dvec3 center(p[0],p[1],p[2]),normal(row);
            const double depth=-(glm::dot(normal,center)+row.w);
            const double radius=glm::length(normal)*p[3];
            const double error=64*std::numeric_limits<float>::epsilon()*
                (1.+glm::dot(glm::abs(center),glm::abs(normal))+std::abs(row.w)+radius);
            unsigned first=0,last=DepthSlices-1;
            if(std::isfinite(depth) && std::isfinite(radius) && std::isfinite(error)){
                first=DepthSlice(depth-radius-error);
                last=DepthSlice(depth+radius+error);
            }
            for(unsigned slice=first;slice<=last;++slice)
                masks[slice*words+local/32]|=1u<<(local%32);
        }
        struct TileBounds { unsigned left{},bottom{},right{},top{}; };
        TileBounds Project(const PackedLight& light,const glm::dmat4& rows,unsigned w,unsigned h)
        {
            const auto& p=light.positionRange;
            const glm::dvec3 center(p[0],p[1],p[2]);
            const double radius=p[3];
            const auto& d=light.directionOuterCos;
            glm::dvec3 axis(d[0],d[1],d[2]);
            const bool spot=(light.meta[0]&255u)==2u;
            double outer=-1, radial=0;
            constexpr double tolerance=32*std::numeric_limits<float>::epsilon();
            if(spot){
                const double length=glm::length(axis);
                if(length>0){
                    axis/=length;
                    // The fragment shader compares against the original packed direction.
                    outer=std::clamp(d[3]/length-tolerance,-1.,1.);
                    radial=std::sqrt(std::max(0.,1.-outer*outer));
                }
            }
            // A tile edge is a homogeneous world-space plane. Test the farthest
            // point of the sphere or spherical sector along its inward normal.
            // This avoids dividing by clip w, including when the near plane cuts the light.
            const auto reaches=[&](const glm::dvec4& plane){
                const glm::dvec3 normal(plane);
                const double magnitude=glm::length(normal);
                double reach=magnitude;
                if(spot){
                    const double along=glm::dot(normal,axis);
                    if(along<outer*magnitude){
                        const double across=glm::length(normal-along*axis);
                        reach=std::max(0.,along*outer+across*radial);
                    }
                }
                const double error=tolerance*(1.+glm::dot(glm::abs(normal),glm::abs(center))+
                    std::abs(plane.w)+radius*magnitude);
                return glm::dot(normal,center)+plane.w+radius*reach>=-error;
            };
            const auto edge=[&](const glm::dvec4& row,unsigned pixels,bool upper){
                const auto last=(pixels-1)/LightTileEdge;
                const auto touches=[&](unsigned fromEdge){
                    const auto tile=upper?last-fromEdge:fromEdge;
                    // Extend the boundary by a pixel for raster rounding and MSAA.
                    const double pixel=double(tile)*LightTileEdge+(upper?-1.:LightTileEdge+1.);
                    const auto plane=row-(2.*pixel/pixels-1.)*rows[3];
                    return reaches(upper?plane:-plane);
                };
                unsigned lo=0,hi=last;
                if(!touches(0))while(lo<hi){
                    const auto mid=lo+(hi-lo)/2;
                    if(touches(mid))hi=mid;else lo=mid+1;
                }
                return upper?last-lo:lo;
            };
            return {edge(rows[0],w,false),edge(rows[1],h,false),edge(rows[0],w,true),edge(rows[1],h,true)};
        }
    }

    void AssignLightVolumes(const ViewLightRecords& records,const glm::mat4& projection,
        const glm::mat4& view,std::span<std::uint32_t> masks)
    {
        const unsigned dirs=masks[4],locals=masks[5],cols=masks[6],words=masks[7];
        const unsigned rows=(masks[3]-1)/LightTileEdge+1;
        const auto tileEnd=8+std::size_t(cols)*rows*words;
        const bool depthMasks=masks.size()>tileEnd;
        const auto clip=glm::dmat4(projection)*glm::dmat4(view);
        const auto clipRows=glm::transpose(clip);
        const double determinant=glm::determinant(clip);
        const bool projectable=std::isfinite(determinant) && determinant!=0;
        const TileBounds full{0,0,cols-1,rows-1};
        std::array<std::uint32_t,(MaxFrameLights+31)/32> fullScreen{};
        const auto depthRow=glm::transpose(glm::dmat4(view))[2];
        for(unsigned i=0;i<locals;++i){
            if(depthMasks)AssignDepth(records.packed[dirs+i],depthRow,i,words,
                masks.subspan(tileEnd));
            const auto bounds=projectable?Project(records.packed[dirs+i],clipRows,masks[2],masks[3]):full;
            if(!bounds.left && !bounds.bottom && bounds.right==full.right && bounds.top==full.top){
                fullScreen[i/32]|=1u<<(i%32);
                continue;
            }
            for(unsigned y=bounds.bottom;y<=bounds.top;++y)
                for(unsigned x=bounds.left;x<=bounds.right;++x)
                    masks[8+(std::size_t(y)*cols+x)*words+i/32]|=1u<<(i%32);
        }
        if(std::any_of(fullScreen.begin(),fullScreen.begin()+words,[](auto mask){return mask!=0;}))
            for(std::size_t tile=8;tile<tileEnd;tile+=words)
                for(unsigned word=0;word<words;++word)masks[tile+word]|=fullScreen[word];
    }

    std::expected<RenderFrame,FrameError> IncludeOffscreenLights(const RenderFrame& frame) noexcept
    {
        const auto& extra=RenderCpu::FrameAccess::Storage(frame)->offscreen;
        FrameCapacity capacity{1};
        capacity.directionalLights=frame.DirectionalLights().size();
        capacity.pointLights=frame.PointLights().size()+extra.points.size();
        capacity.spotLights=frame.SpotLights().size()+extra.spots.size();
        if(extra.incomplete)return std::unexpected(FrameError{FrameErrorCode::LightLimitExceeded,FrameSection::Lights});
        auto next=RenderFrameBuilder::Create(capacity,frame.LightRevision());
        if(!next)return std::unexpected(next.error());
        if(auto r=next->AddCamera(frame.Cameras().front());!r)return std::unexpected(r.error());
        for(const auto& light:frame.DirectionalLights())
            if(auto r=next->AddLight(light);!r)return std::unexpected(r.error());
        const auto append=[&](auto primary,const auto& clipped)->std::expected<void,FrameError>{
            size_t index=0;
            for(const auto& entry:clipped){
                while(index<entry.before){
                    if(auto r=next->AddLight(primary[index++]);!r)return r;
                }
                if(auto r=next->AddLight(entry.light);!r)return r;
            }
            for(;index<primary.size();++index)
                if(auto r=next->AddLight(primary[index]);!r)return r;
            return {};
        };
        if(auto r=append(frame.PointLights(),extra.points);!r)return std::unexpected(r.error());
        if(auto r=append(frame.SpotLights(),extra.spots);!r)return std::unexpected(r.error());
        return std::move(*next).Finalize();
    }

    std::expected<std::shared_ptr<const ViewLightData>,FrameError> PrepareViewLights(const RenderFrame& frame) noexcept
    {
        try {
            if(frame.Cameras().size()!=1)
                return std::unexpected(FrameError{FrameErrorCode::InvalidCamera,FrameSection::Cameras});
            const auto& camera=frame.Cameras().front();
            const auto previous=camera.previousLights.lock();
            const auto dirs=static_cast<unsigned>(frame.DirectionalLights().size());
            const auto points=static_cast<unsigned>(frame.PointLights().size());
            const auto locals=points+static_cast<unsigned>(frame.SpotLights().size());
            const std::array port{camera.viewportX,camera.viewportY,camera.viewportWidth,camera.viewportHeight};
            const bool sameCamera=previous && previous->view==camera.entity && previous->camera==camera.view &&
                previous->projection==camera.projection && previous->viewport==port;
            auto old=previous?previous->records:nullptr;
            const auto* storage=RenderCpu::FrameAccess::Storage(frame);
            const bool sceneVersions=storage && storage->owner!=std::thread::id{};
            bool same=old && old->directional==dirs && old->point==points && old->versions.size()==dirs+locals;
            std::size_t index=0;
            if(same)ForLights(frame,[&](const auto& v){
                const auto& key=old->versions[index];
                same=same && key.entity==v.entity && key.revision==v.revision && key.layers==v.layers;
                // Manually built frames may omit scene revision certification.
                if(same && (!sceneVersions || !old->sceneVersions || v.entity==camera.entity)){
                    const auto packed=Pack(v);same=std::memcmp(&packed,&old->packed[index],sizeof(packed))==0;
                }
                ++index;
            });
            if(same && sameCamera)return previous;
            auto next=std::make_shared<ViewLightData>();
            next->view=camera.entity;next->camera=camera.view;next->projection=camera.projection;next->viewport=port;
            bool sameVolumes=bool(old) && old->directional==dirs && old->point==points && old->packed.size()==dirs+locals;
            if(same)next->records=old;
            else{
                auto records=std::make_shared<ViewLightRecords>();records->directional=dirs;records->point=points;
                records->sceneVersions=sceneVersions;
                records->versions.reserve(dirs+locals);records->packed.reserve(dirs+locals);
                bool finite=true;
                ForLights(frame,[&](const auto& v){
                    const auto i=records->packed.size();const auto value=Pack(v);
                    for(float c:value.radianceInnerCos)finite &= std::isfinite(c);
                    if(sameVolumes && i>=dirs){
                        const auto& prior=old->packed[i];
                        sameVolumes=prior.positionRange==value.positionRange &&
                            (i<dirs+points || prior.directionOuterCos==value.directionOuterCos);
                    }
                    records->versions.push_back({v.entity,v.revision,v.layers});records->packed.push_back(value);
                });
                if(!finite)return std::unexpected(FrameError{FrameErrorCode::InvalidLight,FrameSection::Lights});
                next->records=std::move(records);
            }
            const unsigned cols=(port[2]-1)/LightTileEdge+1,rows=(port[3]-1)/LightTileEdge+1;
            const unsigned words=locals<=SparseLocalLights?0:(locals+31)/32;
            if(previous && sameVolumes && previous->viewport==port && (!words || sameCamera)){
                next->assignment=previous->assignment;return next;
            }
            const std::uint64_t tiles=std::uint64_t(cols)*rows;
            if(words && tiles>(MaxTileBytes/sizeof(std::uint32_t)-8)/words)
                return std::unexpected(FrameError{FrameErrorCode::CapacityExceeded,FrameSection::Lights});
            const auto tileEnd=8+std::size_t(tiles*words);
            const bool depthMasks=words && tileEnd+DepthSlices*words<=MaxTileBytes/sizeof(std::uint32_t);
            auto masks=std::make_shared<std::vector<std::uint32_t>>(tileEnd+(depthMasks?DepthSlices*words:0),0);
            std::copy(port.begin(),port.end(),masks->begin());
            (*masks)[4]=dirs;(*masks)[5]=locals;(*masks)[6]=cols;(*masks)[7]=words;
            if(words)AssignLightVolumes(*next->records,camera.projection,camera.view,*masks);
            next->assignment=std::move(masks);
            return next;
        }catch(const std::bad_alloc&){return std::unexpected(FrameError{FrameErrorCode::AllocationFailed,FrameSection::Lights});}
    }
}
