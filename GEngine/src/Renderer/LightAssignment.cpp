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
            auto masks=std::make_shared<std::vector<std::uint32_t>>(8+std::size_t(tiles*words),0);
            std::copy(port.begin(),port.end(),masks->begin());
            (*masks)[4]=dirs;(*masks)[5]=locals;(*masks)[6]=cols;(*masks)[7]=words;
            if(words){
                const auto clip=glm::dmat4(camera.projection)*glm::dmat4(camera.view);
                const auto clipRows=glm::transpose(clip);
                const double determinant=glm::determinant(clip);
                const bool projectable=std::isfinite(determinant) && determinant!=0;
                const TileBounds full{0,0,cols-1,rows-1};
                std::array<std::uint32_t,(MaxFrameLights+31)/32> fullScreen{};
                for(unsigned i=0;i<locals;++i){
                    const auto bounds=projectable?Project(next->records->packed[dirs+i],clipRows,port[2],port[3]):full;
                    if(!bounds.left && !bounds.bottom && bounds.right==full.right && bounds.top==full.top){
                        fullScreen[i/32]|=1u<<(i%32);
                        continue;
                    }
                    for(unsigned y=bounds.bottom;y<=bounds.top;++y)
                        for(unsigned x=bounds.left;x<=bounds.right;++x)
                            (*masks)[8+(std::size_t(y)*cols+x)*words+i/32]|=1u<<(i%32);
                }
                if(std::any_of(fullScreen.begin(),fullScreen.begin()+words,[](auto mask){return mask!=0;}))
                    for(std::size_t tile=8;tile<masks->size();tile+=words)
                        for(unsigned word=0;word<words;++word)(*masks)[tile+word]|=fullScreen[word];
            }
            next->assignment=std::move(masks);
            return next;
        }catch(const std::bad_alloc&){return std::unexpected(FrameError{FrameErrorCode::AllocationFailed,FrameSection::Lights});}
    }
}
