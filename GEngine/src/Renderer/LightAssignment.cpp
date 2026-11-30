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
        TileBounds Project(const FloatLane& sphere,const glm::dmat4& clip,unsigned w,unsigned h)
        {
            const TileBounds full{0,0,(w-1)/LightTileEdge,(h-1)/LightTileEdge};
            glm::dvec2 lo(1),hi(-1);
            for(unsigned k=0;k<8;++k){
                const glm::dvec3 corner=glm::dvec3(sphere[0],sphere[1],sphere[2])+double(sphere[3])*
                    glm::dvec3(k&1?1:-1,k&2?1:-1,k&4?1:-1);
                const auto p=clip*glm::dvec4(corner,1);
                if(!std::isfinite(p.w) || p.w<=0 || p.z<=-p.w)return full;
                const auto ndc=glm::dvec2(p)/p.w;
                if(!std::isfinite(ndc.x)||!std::isfinite(ndc.y))return full;
                lo=glm::min(lo,ndc);hi=glm::max(hi,ndc);
            }
            // Projecting all eight corners bounds this convex box when w stays
            // positive. A pixel of outward padding includes edge and MSAA samples.
            auto tile=[](double ndc,unsigned extent,double padding){
                const double pixel=(ndc*.5+.5)*extent+padding;
                return static_cast<unsigned>(std::clamp(pixel,0.,double(extent-1)))/LightTileEdge;
            };
            return {tile(lo.x,w,-1),tile(lo.y,h,-1),tile(hi.x,w,1),tile(hi.y,h,1)};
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
            bool sameVolumes=bool(old) && old->directional==dirs && old->packed.size()==dirs+locals;
            if(same)next->records=old;
            else{
                auto records=std::make_shared<ViewLightRecords>();records->directional=dirs;records->point=points;
                records->sceneVersions=sceneVersions;
                records->versions.reserve(dirs+locals);records->packed.reserve(dirs+locals);
                bool finite=true;
                ForLights(frame,[&](const auto& v){
                    const auto i=records->packed.size();const auto value=Pack(v);
                    for(float c:value.radianceInnerCos)finite &= std::isfinite(c);
                    if(sameVolumes && i>=dirs && old->packed[i].positionRange!=value.positionRange)sameVolumes=false;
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
                const double determinant=glm::determinant(clip);
                const bool projectable=std::isfinite(determinant) && determinant!=0;
                const TileBounds full{0,0,cols-1,rows-1};
                std::array<std::uint32_t,(MaxFrameLights+31)/32> fullScreen{};
                for(unsigned i=0;i<locals;++i){
                    const auto bounds=projectable?Project(next->records->packed[dirs+i].positionRange,clip,port[2],port[3]):full;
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
