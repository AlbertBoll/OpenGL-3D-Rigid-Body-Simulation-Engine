// Included in FrameSubmission::Storage. Compact fields have their own
// reflected primitive table. Forward views use either a small complete
// draw set or an aperture cut from a larger scene. Both use real materials.
struct ForwardReflections {
    struct View {
        size_t receiver{};
        glm::vec4 plane{};
        float area{};
        PassViewport aperture{};
        float confidence{};
        bool filtered{};
        struct Receiver {size_t index; bool glossy;};
        std::vector<Receiver> members;
        // Count each lobe's footprint independently. A small glossy
        // neighbour must never subtract from a smooth pane's priority.
        PassViewport broadWindow{};
        float sharpArea{},broadArea{};
        // A single sharp receiver can consume the native 4x scratch
        // immediately. Only the other results need an array slot.
        int slot=-1;
        float separation{};
        unsigned page{};
        PassViewport destination{};
        bool Member(size_t index)const{
            return index==receiver || (members.size()>1 &&
                std::ranges::find(members,index,&Receiver::index)!=members.end());
        }
    };
    struct Plan {
        std::array<View,4> views{};
        size_t count{};
        unsigned masks{},replayMasks{};
        bool projected{},indexed{};
        unsigned stored{},pages{};
        // A sharp receiver fetches a single texel. Its complete native
        // aperture can share a page with other disjoint storage rectangles.
        // Glossy views own a full page and an independent filtered chain.
        void Place(size_t index,unsigned width,unsigned height){
            auto& v=views[index];
            auto& area=v.destination;
            area={0,0,v.filtered?width:v.aperture.width,v.filtered?height:v.aperture.height};
            for(unsigned page=0;page<pages;++page){
                const auto present=[&](size_t i){return views[i].slot>=0 && views[i].page==page;};
                for(size_t y=0;y<=index;++y){
                    if(y && !present(y-1))continue;
                    area.y=y?views[y-1].destination.y+views[y-1].destination.height:0;
                    if(area.y+area.height>height)continue;
                    for(size_t x=0;x<=index;++x){
                        if(x && !present(x-1))continue;
                        area.x=x?views[x-1].destination.x+views[x-1].destination.width:0;
                        if(area.x+area.width>width)continue;
                        bool overlaps=false;
                        for(size_t j=0;j<index;++j){
                            if(!present(j))continue;
                            const auto& b=views[j].destination;
                            if(b.x<area.x+area.width && area.x<b.x+b.width &&
                               b.y<area.y+area.height && area.y<b.y+b.height){overlaps=true;break;}
                        }
                        if(!overlaps){v.page=page;return;}
                    }
                }
            }
            area.x=area.y=0;
            v.page=pages++;
        }
        void Layout(unsigned width,unsigned height){
            for(size_t i=0;i<count;++i){
                auto& v=views[i];
                if(!v.filtered && v.members.size()==1 &&
                   std::none_of(views.begin(),views.begin()+i,[&](const View& other){
                       return other.slot<0 && other.receiver==v.receiver;
                   }))continue;
                v.slot=int(stored++);
                Place(i,width,height);
            }
        }
        void Limit(unsigned admitted){
            if(admitted>=pages)return;
            // A failed growth request can affect only the additional
            // layers. Keep the strongest immediate view on every distinct
            // draw. When sharp faces share a draw, fade across a change of
            // winner using the same rule as at the four-camera boundary.
            pages=admitted;
            const auto first=std::find_if(views.begin(),views.begin()+count,[&](const View& v){
                return v.slot>=0 && v.page==admitted;
            });
            stored=unsigned(first->slot);
            const float next=first->area;
            for(size_t i=0;i<count;++i){
                auto& v=views[i];
                if(v.slot>=int(stored)){
                    v.confidence=0.f;
                    continue;
                }
                float competing=next;
                if(v.slot<0){
                    competing=0.f;
                    for(size_t j=i+1;j<count;++j){
                        const auto& b=views[j];
                        if(!b.filtered && b.members.size()==1 && b.receiver==v.receiver){
                            competing=std::min(b.area,next);
                            break;
                        }
                    }
                    if(!competing)continue;
                }
                v.confidence=std::min(v.confidence,glm::smoothstep(competing,competing+.03f,v.area));
            }
        }
        const View* Find(size_t index) const {
            const View* storedView=nullptr;
            for(size_t i=0;i<count;++i){
                const auto& v=views[i];
                if(projected && !v.confidence)continue;
                if(v.slot<0 && v.receiver==index)return &v;
                if(v.slot>=0 && v.Member(index))storedView=&v;
            }
            return storedView;
        }
    };
    static bool Included(const PreparedDraw& d,const FrameCamera& camera,const FrameSubmissionDesc& desc){
        return (d.draw->layers&camera.visibleLayers) && desc.SceneVisible(d.draw->entity);
    }
    static std::optional<View> Plane(size_t index,const PreparedDraw& d,const FrameCamera& camera){
        // Only constant smooth metal can qualify from its declaration.
        // Do not infer a mirror from the name of a mesh or material.
        const auto& material=d.resources->Material();
        const auto& source=*material.Source();
        const auto slots=source.Declaration()->Textures();
        for(size_t i=0;i<slots.size();++i){
            const auto& name=slots[i].declaration.name;
            if((name=="roughnessMap" || name=="normalMap" || name=="metallicMap") &&
               material.Textures()[i].texture)return {};
        }
        const auto params=source.Declaration()->Parameters();
        float metal=0,rough=1;
        for(size_t i=0;i<params.size();++i){
            const auto& name=params[i].declaration.name;
            if(name=="roughnessScale" || name=="metallicFactor"){
                auto p=std::get_if<float>(&source.Values()[i]);
                if(!p)return {};
                (name=="roughnessScale"?rough:metal)=*p;
            }
        }
        if(rough>.02f || metal<.5f)return {};
        const auto bounds=d.resources->Mesh()->Bounds();
        if(bounds.empty)return {};
        const auto& model=d.draw->worldTransform;
        const auto basis=glm::mat3(model);
        if(!(glm::determinant(basis)>1.e-12f))return {};
        glm::vec3 extent,center;
        for(int i=0;i<3;++i){
            extent[i]=float(bounds.maximum[i]-bounds.minimum[i])*glm::length(basis[i]);
            center[i]=float(bounds.sphereCenter[i]);
        }
        int axis=extent.x<extent.y?0:1;
        if(extent.z<extent[axis])axis=2;
        const auto narrow=std::min(extent[(axis+1)%3],extent[(axis+2)%3]);
        if(!(narrow>.1f && extent[axis]<narrow*.1f))return {};
        auto n=glm::normalize(glm::transpose(glm::inverse(basis))[axis]);
        const float eye=glm::dot(n,camera.worldPosition-glm::vec3(model*glm::vec4(center,1.f)));
        center[axis]=float(eye>0?bounds.maximum[axis]:bounds.minimum[axis]);
        if(eye<0)n=-n;
        const auto offset=-glm::dot(n,glm::vec3(model*glm::vec4(center,1.f)));
        if(!(glm::dot(n,camera.worldPosition)+offset>.001f))return {};
        return View{index,glm::vec4(n,offset),extent[(axis+1)%3]*extent[(axis+2)%3]};
    }
    static constexpr std::size_t completeViewBudget=128u*1024u;
    static bool Small(std::span<const PreparedDraw> draws,const FrameCamera& camera,const FrameSubmissionDesc& desc){
        if(draws.size()>=32)return false;
        size_t remaining=completeViewBudget;
        for(const auto& d:draws){
            if(d.role->kind!=SceneMaterialKind::Lit || !Included(d,camera,desc))continue;
            const auto n=d.draw->submesh.elementCount/3;
            if(n>remaining)return false;
            remaining-=n;
        }
        return true;
    }
    static Plan Select(std::span<PreparedDraw> draws,const FrameCamera& camera,const FrameSubmissionDesc& desc){
        Plan plan;
        // Do not rank by the current frustum. A turn cannot displace a
        // different reflector. Limit the complete reflected workload including
        // offscreen objects, which cannot use the eye's culling or tile list.
        size_t triangles=0;
        for(size_t i=0;i<draws.size();++i){
            const auto& d=draws[i];
            if(!Included(d,camera,desc))continue;
            if(d.role->kind==SceneMaterialKind::Unlit)return {};
            if(d.role->kind!=SceneMaterialKind::Lit)continue;
            const auto& p=d.resources->Material().Pipeline();
            if(!d.role->typedMaterial || p.Alpha()==AlphaMode::Transparent || p.Depth().compare!=DepthCompare::Less ||
               !p.Depth().write || p.Blend().enabled || d.lightmapFirst!=-1)return {};
            triangles+=d.draw->submesh.elementCount/3;
            if(p.Alpha()==AlphaMode::Masked){
                plan.masks|=1u<<unsigned(d.extendedMask);
                if(d.denseMask)plan.replayMasks|=1u<<unsigned(d.extendedMask);
            }else if(auto plane=Plane(i,d,camera)){
                // Prefer larger physical surfaces. Break ties in frame
                // order without a per-camera projected-area ranking.
                size_t at=0;
                while(at<plan.count && plan.views[at].area>=plane->area)++at;
                if(at==plan.views.size())continue;
                plan.count=std::min(plan.count+1,plan.views.size());
                for(auto j=plan.count-1;j>at;--j)plan.views[j]=plan.views[j-1];
                plan.views[at]=*plane;
            }
        }
        if(triangles)plan.count=std::min(plan.count,completeViewBudget/triangles);
        // Each primary receiver must retain its own plane even when four
        // otherwise identical instances are simultaneously visible.
        for(size_t i=0;i<plan.count;++i)draws[plan.views[i].receiver].planarReceiver=true;
        return plan;
    }

    // Intersect the fitted sheet's enclosing prism with the real
    // homogeneous frustum. A corner behind the eye must not turn a
    // distant doorway or a floor behind the camera into a full view.
    static PassViewport Aperture(const GeometryArena::PlanePatch& patch,const glm::mat4& transform,
                                 unsigned width,unsigned height){
        const auto n=glm::abs(patch.normal);
        int k=n.x>n.y?0:1;
        if(n.z>n[k])k=2;
        const int u=(k+1)%3,v=(k+2)%3;
        std::array<glm::vec4,8> vertices;
        for(int i=0;i<8;++i){
            glm::vec3 p=patch.origin;
            p[u]=(i&1)?patch.hi[u]:patch.lo[u];
            p[v]=(i&2)?patch.hi[v]:patch.lo[v];
            p[k]+=(((i&4)?patch.deviation:-patch.deviation)-glm::dot(p-patch.origin,patch.normal))/patch.normal[k];
            vertices[i]=transform*glm::vec4(p,1.f);
        }
        const glm::vec2 size(width,height);
        auto lo=size,hi=glm::vec2(0);
        constexpr unsigned faces[6][4]{{0,1,3,2},{4,5,7,6},{0,2,6,4},{1,3,7,5},{0,1,5,4},{2,3,7,6}};
        for(const auto& face:faces){
            std::array<glm::vec4,16> a,b;
            unsigned count=4;
            for(unsigned i=0;i<4;++i)a[i]=vertices[face[i]];
            for(int edge=0;edge<6 && count;++edge){
                const auto distance=[edge](glm::vec4 p){return p.w+((edge&1)?-p[edge/2]:p[edge/2]);};
                unsigned out=0;
                auto p=a[count-1];
                float from=distance(p);
                for(unsigned i=0;i<count;++i){
                    const auto q=a[i];
                    const float to=distance(q);
                    if((from<0.f)!=(to<0.f))b[out++]=glm::mix(p,q,from/(from-to));
                    if(to>=0.f)b[out++]=q;
                    from=to;p=q;
                }
                count=out;
                std::copy_n(b.begin(),count,a.begin());
            }
            for(unsigned i=0;i<count;++i)if(a[i].w>0.f){
                const auto pixel=(glm::vec2(a[i])*(.5f/a[i].w)+.5f)*size;
                lo=glm::min(lo,pixel);hi=glm::max(hi,pixel);
            }
            if(!patch.deviation)break;
        }
        if(hi.x<=lo.x || hi.y<=lo.y)return {};
        lo=glm::clamp(glm::floor(lo-2.f),glm::vec2(0),size);
        hi=glm::clamp(glm::ceil(hi+2.f),glm::vec2(0),size);
        return {unsigned(lo.x),unsigned(lo.y),unsigned(hi.x-lo.x),unsigned(hi.y-lo.y)};
    }
    static void Include(PassViewport& a,const PassViewport& b){
        const auto x=std::min(a.x,b.x),y=std::min(a.y,b.y);
        a={x,y,std::max(a.x+a.width,b.x+b.width)-x,std::max(a.y+a.height,b.y+b.height)-y};
    }

    static Plan Project(std::span<PreparedDraw> draws,const FrameCamera& camera,const FrameSubmissionDesc& desc){
        Plan plan;
        plan.projected=true;
        const auto& size=desc.color.Description().Storage;
        const auto* rig=desc.reflectionVisibility.get();
        const auto transform=camera.projection*camera.view;
        std::vector<View> candidates;
        for(size_t i=0;i<draws.size();++i){
            const auto& d=draws[i];
            if(!Included(d,camera,desc))continue;
            if(d.role->kind==SceneMaterialKind::Unlit)return {};
            if(d.role->kind!=SceneMaterialKind::Lit)continue;
            const auto& m=d.resources->Material();
            const auto& p=m.Pipeline();
            if(!d.role->typedMaterial)return {};
            if(p.Alpha()==AlphaMode::Transparent)continue;
            if(!p.Depth().write ||
               p.Depth().compare!=DepthCompare::Less || p.Blend().enabled)return {};
            if(!d.primaryOpaque)continue;
            const auto* range=GeometryArena::Surface(*d.resources->Mesh().Get(),d.submesh);
            if(!range || range->planes.empty())continue;
            // Only a scheduling hint. Material sampling in the original
            // receiver determines the actual lobe and normal at each pixel.
            const auto& src=*m.Source();
            const auto params=src.Declaration()->Parameters();
            float roughness=1.f;
            unsigned channel=0;
            for(size_t k=0;k<params.size();++k){
                const auto& name=params[k].declaration.name;
                if(name=="roughnessScale"){
                    if(const auto* value=std::get_if<float>(&src.Values()[k]))roughness=*value;
                }else if(name=="materialChannels"){
                    if(const auto* value=std::get_if<std::uint32_t>(&src.Values()[k]))channel=(*value>>2)&3u;
                }
            }
            const auto slots=src.Declaration()->Textures();
            float proposal=roughness<=.02f?1.f:0.f,gloss=roughness<=.5f?1.f:0.f;
            if(!proposal)for(size_t k=0;k<slots.size();++k){
                if(slots[k].declaration.name!="roughnessMap" || !m.Textures()[k].texture)continue;
                const auto hints=Asset::AssetDetail::TextureBackend::Lobes(*m.Textures()[k].texture,channel);
                proposal=hints.narrow;
                gloss=std::max(gloss,hints.glossy);
                break;
            }
            const bool current=rig && rig->planes && desc.reflectionGeometryCurrent && desc.directionalLightmap;
            if(proposal<.5f && gloss<.65f && !current)continue;
            const auto& model=d.draw->worldTransform;
            const auto basis=glm::mat3(model);
            const float det=glm::determinant(basis);
            if(!(std::abs(det)>1.e-12f))continue;
            const auto inverse=glm::transpose(glm::inverse(basis));
            for(const auto& patch:range->planes){
                const auto normal=inverse*patch.normal;
                const float scale=glm::length(normal);
                if(!(scale>0.f) || patch.deviation/scale>.025f)continue;
                const auto n=normal/scale;
                const auto onPlane=glm::vec3(model*glm::vec4(patch.origin,1));
                const glm::vec4 surface(n,-glm::dot(n,onPlane));
                float extent=proposal;
                if(current){
                    const auto& q=rig->projection;
                    if(glm::dot(n,glm::vec3(q[0],q[1],q[2]))>=.9999f && std::abs(surface.w+q[3])<=.025f)extent=1.f;
                }
                const bool filtered=extent<.5f;
                if(filtered){
                    if(gloss<.65f || patch.area<.35f*range->area)continue;
                    extent=gloss*.42f;
                }
                const float distance=glm::dot(surface,glm::vec4(camera.worldPosition,1));
                if(distance<=.002f)continue;
                const auto center=glm::vec3(model*glm::vec4(.5f*(patch.lo+patch.hi),1));
                const auto relative=camera.worldPosition-center;
                const float r2=glm::dot(relative,relative);
                const float area=patch.area*std::abs(det)*scale;
                const float score=area*distance/(r2*std::sqrt(r2));
                if(!(score>0.f && std::isfinite(score)))continue;
                const auto aperture=Aperture(patch,transform*model,size.Width,size.Height);
                if(!aperture.width || !aperture.height)continue;
                const float pixels=float(aperture.width)*float(aperture.height);
                const float weight=extent*std::min(score,pixels/float(size.Width*size.Height));
                // Co-planar material boundaries share one visibility
                // solution. Preserve a stable geometric representative.
                // A material range may also contain other storefronts
                // in front of this one. Bound the fitted patch's thickness
                // in the representative's coordinates, including any small
                // normal mismatch across a coplanar material boundary.
                const auto separation=[&](glm::vec4 plane){
                    const auto m=glm::vec3(glm::transpose(model)*plane);
                    const float along=glm::dot(m,patch.normal);
                    const auto radius=glm::max(glm::abs(patch.hi-patch.origin),glm::abs(patch.lo-patch.origin));
                    return std::abs(glm::dot(plane,glm::vec4(onPlane,1)))+std::abs(along)*patch.deviation+
                        glm::dot(radius,glm::abs(m-along*patch.normal))+
                        2.e-6f*(1.f+std::abs(plane.w)+glm::dot(glm::abs(onPlane),glm::abs(n)));
                };
                auto same=std::ranges::find_if(candidates,[&](const View& v){
                    return glm::dot(glm::vec3(v.plane),n)>.999999f &&
                           std::abs(glm::dot(v.plane,glm::vec4(onPlane,1)))<.002f && separation(v.plane)<.028f;
                });
                if(same==candidates.end()){
                    candidates.push_back({i,surface});
                    same=std::prev(candidates.end());
                }
                auto& v=*same;
                v.separation=std::max(v.separation,separation(v.plane));
                auto& window=filtered?v.broadWindow:v.aperture;
                if(window.width)Include(window,aperture);
                else window=aperture;
                (filtered?v.broadArea:v.sharpArea)+=weight;
                if(v.members.empty() || v.members.back().index!=i)v.members.push_back({i,filtered});
            }
        }
        // Limit priority by penetration through the nearest edge. The
        // ranking is continuous even on a rapid turn, without history.
        const auto priority=[&](float area,PassViewport a){
            if(area<=0.f)return 0.f;
            const float ingress=std::min(float(std::min(a.x+a.width,size.Width-a.x))/size.Width,
                                         float(std::min(a.y+a.height,size.Height-a.y))/size.Height);
            const float knee=.012f+.15f*ingress;
            if(area<=knee)return area;
            const float excess=area-knee;
            const float limited=knee+.004f*excess/(.004f+excess);
            return glm::mix(limited,area,glm::smoothstep(.22f,.55f,ingress));
        };
        for(auto& v:candidates){
            // The broad lobe pays for a filtered chain only in its own
            // bid. Once selected, both materials share the view and its
            // confidence, never the width of their specular lobes.
            v.area=priority(v.sharpArea,v.aperture)+priority(v.broadArea-.04f,v.broadWindow);
            v.filtered=v.broadWindow.width!=0;
            if(!v.aperture.width)v.aperture=v.broadWindow;
            else if(v.filtered)Include(v.aperture,v.broadWindow);
        }
        std::stable_sort(candidates.begin(),candidates.end(),[](const View& a,const View& b){return a.area>b.area;});
        const float threshold=std::max(.016f,candidates.size()>4?candidates[4].area:0.f);
        for(auto& v:candidates){
            if(plan.count==4 || !(v.area>threshold))break;
            v.confidence=glm::smoothstep(threshold,threshold+.03f,v.area);
            for(const auto& member:v.members){
                auto& d=draws[member.index];
                d.layers|=1u<<plan.count;
                if(member.glossy)d.glossyLayers|=1u<<plan.count;
                d.planarReceiver=true;
            }
            plan.views[plan.count++]=std::move(v);
        }
        plan.Layout(size.Width,size.Height);
        return plan;
    }

    // Plane tests in homogeneous clip space. Pull each half-space into
    // object coordinates and reject only when the whole box is outside.
    static glm::mat4 Reflect(glm::vec4 plane){
        return glm::mat4(1)-2.f*glm::outerProduct(glm::vec4(glm::vec3(plane),0),plane);
    }
    struct Frustum {
        std::array<glm::vec4,7> planes{};
        Frustum(const View& v,const FrameCamera& camera,unsigned w,unsigned h,bool primary=false){
            const auto& a=v.aperture;
            const auto t=glm::transpose(camera.projection*camera.view*(primary?glm::mat4(1):Reflect(v.plane)));
            planes={v.plane,t*glm::vec4(1,0,0,1.f-2.f*a.x/w),t*glm::vec4(-1,0,0,2.f*(a.x+a.width)/w-1.f),
                    t*glm::vec4(0,1,0,1.f-2.f*a.y/h),t*glm::vec4(0,-1,0,2.f*(a.y+a.height)/h-1.f),
                    t*glm::vec4(0,0,1,1),t*glm::vec4(0,0,-1,1)};
        }
        bool Intersects(const PreparedDraw& d) const {
            const auto* part=GeometryArena::Surface(*d.resources->Mesh().Get(),d.submesh);
            const auto box=d.resources->Mesh()->Bounds();
            if(!part && box.empty)return true;
            const auto toLocal=glm::transpose(d.draw->worldTransform);
            for(const auto& world:planes){
                const auto p=toLocal*world;
                double value=p.w,scale=std::abs(p.w);
                for(unsigned i=0;i<3;++i){
                    const double term=p[i]*(part?double(p[i]<0?part->lo[i]:part->hi[i]):
                                               (p[i]<0?box.minimum[i]:box.maximum[i]));
                    value+=term;scale+=std::abs(term);
                }
                if(value<-.0001*(1.+scale))return false;
            }
            return true;
        }
    };

    static std::span<const size_t> ShadowReceivers(const Plan& plan,std::span<PreparedDraw> draws,
        std::span<const size_t> primary,const FrameCamera& camera,const FrameSubmissionDesc& desc,
        std::vector<size_t>& visible){
        visible.assign(primary.begin(),primary.end());
        for(auto index:primary)draws[index].shadowReceiver=true;
        const auto& size=desc.color.Description().Storage;
        for(unsigned i=0;i<plan.count;++i){
            Frustum bounds(plan.views[i],camera,size.Width,size.Height);
            for(size_t j=0;j<draws.size();++j){
                auto& d=draws[j];
                if(d.shadowReceiver || !d.draw->receiveShadows || d.role->kind!=SceneMaterialKind::Lit ||
                   !Included(d,camera,desc) || !bounds.Intersects(d))continue;
                d.shadowReceiver=true;
                visible.push_back(j);
            }
        }
        return visible;
    }

    ProjectedLayers layers;
    ProjectedReplay replayIndex;
    Shader capture,receiver,occlusion,coverage;
    std::vector<size_t> solids,cutouts;
    std::vector<size_t> transparents;
    std::array<Shader,2> masked,replay;
    const Shader& CaptureProgram(const PreparedDraw& d,Coverage mode) const {
        if(mode==Coverage::Shade)return replay[d.extendedMask];
        return d.resources->Material().Pipeline().Alpha()==AlphaMode::Masked?masked[d.extendedMask]:capture;
    }
    // Reproject finite lights into the mirrored frustum with the same
    // conservative spot volumes and depth slices as the primary eye.
    // No radiance is cached. Sparse or constrained views visit all lights.
    struct LightTiles {
        RenderBackend::UploadBuffer gpu;
        std::vector<std::uint32_t> masks;
        std::weak_ptr<const RenderBackend::ViewLightRecords> source;
        glm::mat4 view{},projection{};
        std::uint64_t bytes{};
        bool reported{},spatial{};
        // A finite light can contribute only inside all three world
        // intervals. Store independent masks so every reflected eye uses
        // the same index, including a fragment hidden from the primary eye.
        static constexpr unsigned bins=128;
        // For short lists the GPU reads the records directly from the
        // receiver block. Estimate the benefit of an index from actual
        // overlap at the emitter centres. This affects work only.
        static bool Dispersed(std::span<const RenderBackend::PackedLight> lights){
            unsigned sum=0;
            for(const auto& source:lights){
                const auto& p=source.positionRange;
                for(const auto& sample:lights){
                    const auto& q=sample.positionRange;
                    if(std::abs(q[0]-p[0])<=p[3] && std::abs(q[1]-p[1])<=p[3] &&
                       std::abs(q[2]-p[2])<=p[3])++sum;
                }
            }
            return 2*sum<lights.size()*lights.size();
        }
        static bool Index(std::span<const RenderBackend::PackedLight> records,
            unsigned words,std::span<std::uint32_t> out){
            constexpr double epsilon=64*std::numeric_limits<float>::epsilon();
            for(unsigned k=0;k<3;++k){
                double lo=std::numeric_limits<double>::max(),hi=-lo;
                for(const auto& light:records){
                    const double p=light.positionRange[k],r=light.positionRange[3];
                    lo=std::min(lo,p-r);
                    hi=std::max(hi,p+r);
                }
                const float origin=float(lo),scale=float(bins/(hi-lo));
                if(!std::isfinite(origin) || !(scale>0.f) || !std::isfinite(scale))return false;
                out[k]=std::bit_cast<std::uint32_t>(origin);
                out[k+3]=std::bit_cast<std::uint32_t>(scale);
                const auto cell=[&](double v){
                    return unsigned(std::clamp((v-double(origin))*double(scale),0.,double(bins-1)));
                };
                for(unsigned i=0;i<records.size();++i){
                    const auto& p=records[i].positionRange;
                    const double center=p[k],r=p[3];
                    // Enclose actual packed-float range tests, conversion
                    // to the coordinate system and both rounded endpoints.
                    const auto e=epsilon*(1.+std::abs(center)+std::abs(double(origin))+r);
                    const unsigned low=cell(center-r-e),high=cell(center+r+e);
                    for(unsigned j=low;j<=high;++j)
                        out[6+(bins*k+j)*words+i/32]|=1u<<(i%32);
                }
            }
            return true;
        }
        void Clear(){
            gpu.ReleaseStores();source.reset();masks.clear();
            bytes=0;reported=spatial=false;
        }
        std::expected<bool,SubmissionError> Prepare(const RenderBackend::ViewLightData& lights,
                                                    std::optional<glm::vec4> plane){
            const auto& primary=*lights.assignment;
            if(!primary[7] || primary.size()>(1u<<18))return false;
            const auto records=std::span(lights.records->packed).subspan(primary[4],primary[5]);
            const bool useIndex=primary[4]+primary[5]<=16;
            if(useIndex && !Dispersed(records))return false;
            const auto span=useIndex?14u+3u*bins*primary[7]:primary.size();
            const auto required=std::uint64_t(span*sizeof(std::uint32_t));
            if(bytes!=required && (!EmissiveReplay::Fits(required+(64ull<<20)) ||
                GpuMemoryCharge::AvailableForNewStore()<required+(64ull<<20)))return false;
            // Reserve storage for a future eye before admitting an optional
            // radiance cache. No assignment is valid without an actual plane.
            if(!plane){
                if(bytes!=required){
                    masks.assign(span,0u);
                    auto ready=gpu.Update(std::as_bytes(std::span(masks)),GL_DYNAMIC_DRAW);
                    if(!ready){Clear();return std::unexpected(ready.error());}
                    bytes=required;
                    source.reset();
                }
                return true;
            }
            const auto next=lights.camera*Reflect(*plane);
            if(source.lock()!=lights.records || spatial!=useIndex || (!useIndex && (next!=view || projection!=lights.projection)) ||
               bytes!=required || !std::equal(primary.begin(),primary.begin()+8,masks.begin())){
                masks.resize(span);
                std::copy_n(primary.begin(),8,masks.begin());
                std::fill(masks.begin()+8,masks.end(),0u);
                if(useIndex){
                    if(!Index(records,primary[7],std::span(masks).subspan(8))){
                        Clear();
                        return false;
                    }
                }else RenderBackend::AssignLightVolumes(*lights.records,lights.projection,next,masks);
                auto ready=gpu.Update(std::as_bytes(std::span(masks)),GL_DYNAMIC_DRAW);
                if(!ready){Clear();return std::unexpected(ready.error());}
                bytes=required;
                source=lights.records;view=next;projection=lights.projection;spatial=useIndex;
                if(!reported){
                    if(auto& log=Log::GetCoreLogger())log->info(
                        "Reflected light assignment active, {} local lights, {} bytes, spatial {}",primary[5],bytes,spatial);
                    reported=true;
                }
            }
            return true;
        }
    } tiles;
    GpuMemoryCharge memory;
    GLuint target{},color{},depth{};
    unsigned width{},height{};
    bool reported{};
    std::uint64_t Bytes() const {return memory.Bytes()+replayIndex.memory.Bytes()+layers.memory.Bytes()+tiles.bytes;}
    ~ForwardReflections(){Clear();}
    void Clear(){
        replayIndex.Clear();
        tiles.Clear();
        layers.Clear();
        if(target)glDeleteFramebuffers(1,&target);
        if(depth)glDeleteTextures(1,&depth);
        if(color)glDeleteTextures(1,&color);
        target=color=depth=width=height=0;
        reported=false;
        memory={};
    }
    bool CanAllocate(unsigned w,unsigned h){
        // One native 4x HDR/depth pair is cleared and consumed immediately
        // per mirror. Never retain last frame's shading as a provider.
        const auto bytes=4ull*(8+4)*w*h;
        if(!bytes || bytes>(128ull<<20))return false;
        if(target && (width<w || height<h))Clear();
        if(!target){
            if(!EmissiveReplay::Fits(bytes+(64ull<<20)))return false;
            for(auto [type,format]:{std::pair{GL_TEXTURE_2D_MULTISAMPLE,GL_RGBA16F},
                                    std::pair{GL_TEXTURE_2D_MULTISAMPLE,GL_DEPTH_COMPONENT32F}}){
                GLint counts[8]{};
                glGetInternalformativ(type,format,GL_SAMPLES,8,counts);
                if(std::ranges::find(counts,4)==std::end(counts))return false;
            }
        }
        return true;
    }
    std::expected<bool,SubmissionError> Prepare(unsigned w,unsigned h,Plan& plan,SampleOwners& owners){
        if(!CanAllocate(w,h))return false;
        const auto bytes=4ull*(8+4)*w*h;
        if(plan.projected && !occlusion.IsLinked()){
            auto linked=SceneShaders::Create(ProjectedDepth());
            if(!linked)return std::unexpected(SubmissionError{"projected aperture depth",linked.error()});
            occlusion=std::move(*linked);
        }
        using Pass=SceneShaders::PlanarPass;
        for(auto [pass,program]:{std::pair{Pass::Capture,&capture},std::pair{Pass::Receiver,&receiver},
                std::pair{Pass::Masked,(plan.masks&1)?&masked[0]:nullptr},
                std::pair{Pass::MaskedExtended,(plan.masks&2)?&masked[1]:nullptr}}){
            if(plan.projected || !program || program->IsLinked())continue;
            auto linked=SceneShaders::Create(SceneShaders::Planar(pass));
            if(!linked)return std::unexpected(SubmissionError{"forward planar lighting",linked.error()});
            *program=std::move(*linked);
        }
        // Reserve the native pair before optional layer, ownership
        // or replay storage. Every one of those has a direct fallback.
        if(!target){
            auto ready=Allocate(w,h,bytes);
            if(!ready || !*ready)return ready;
        }
        if(plan.replayMasks){
            // The primary mask pass starts later with a fresh clear. An
            // unavailable owner image leaves direct cutout evaluation.
            auto ready=owners.Prepare(w,h,4,true);
            if(!ready)return std::unexpected(ready.error());
            if(!*ready)plan.replayMasks=0;
            if(plan.projected && plan.replayMasks){
                if(!coverage.IsLinked()){
                    auto linked=SceneShaders::Create(VisibilityRecipe(VisibilityRaster::ProjectedOwners));
                    if(!linked)return std::unexpected(SubmissionError{"projected mask coverage",linked.error()});
                    coverage=std::move(*linked);
                }
                for(unsigned i=0;i<owners.forward.size();++i){
                    if(!(plan.masks&(1u<<i)) || owners.forward[i].IsLinked())continue;
                    auto linked=SceneShaders::Create(SceneShaders::MaskReplay(i!=0));
                    if(!linked)return std::unexpected(SubmissionError{"projected mask replay",linked.error()});
                    owners.forward[i]=std::move(*linked);
                }
            }else for(unsigned i=0;i<replay.size();++i){
                if(!(plan.replayMasks&(1u<<i)) || replay[i].IsLinked())continue;
                auto linked=SceneShaders::Create(SceneShaders::MaskReplay(i!=0,true));
                if(!linked)return std::unexpected(SubmissionError{"reflected mask replay",linked.error()});
                replay[i]=std::move(*linked);
            }
        }
        if(plan.stored){
            auto available=layers.Prepare(w,h,plan.pages);
            if(!available)return std::unexpected(available.error());
            plan.Limit(*available);
        }
        return plan.count>0;
    }
    std::expected<bool,SubmissionError> Allocate(unsigned w,unsigned h,std::uint64_t bytes){
        if(!EmissiveReplay::Fits(bytes+(64ull<<20)) || !memory.Resize(GpuMemoryKind::Submission,bytes))return false;
        glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE,1,&color);
        glTextureStorage2DMultisample(color,4,GL_RGBA16F,w,h,GL_TRUE);
        glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE,1,&depth);
        glTextureStorage2DMultisample(depth,4,GL_DEPTH_COMPONENT32F,w,h,GL_TRUE);
        glCreateFramebuffers(1,&target);
        glNamedFramebufferTexture(target,GL_COLOR_ATTACHMENT0,color,0);
        glNamedFramebufferTexture(target,GL_DEPTH_ATTACHMENT,depth,0);
        const auto complete=glCheckNamedFramebufferStatus(target,GL_DRAW_FRAMEBUFFER);
        if(glGetError()!=GL_NO_ERROR || complete!=GL_FRAMEBUFFER_COMPLETE){
            Clear();
            return Error("forward planar storage",Code::Driver);
        }
        width=w;height=h;
        return true;
    }

    template<class ResolveGloss,class Submit>
    std::expected<void,SubmissionError> Render(const View& plane,const Plan& plan,
        std::span<const PreparedDraw> draws,const FrameCamera& camera,const FrameSubmissionDesc& desc,
        const SampleOwners& owners,std::span<const DrawItem> items,FrameSubmissionStats& stats,
        GLuint primaryTiles,ResolveGloss resolveGloss,Submit draw){
        // Mirror the winding. Preserve the world-space inputs for lighting.
        struct Restore {
            GLuint scene,lightTiles;
            void Primary() const {
                if(lightTiles)glBindBufferBase(GL_SHADER_STORAGE_BUFFER,RenderBackend::LightTileBinding,lightTiles);
                State::Get().Framebuffer(GL_DRAW_FRAMEBUFFER,scene);
                State::Get().FrontFace(GL_CCW);
                Toggle(GL_SCISSOR_TEST,false);
                Toggle(GL_CLIP_DISTANCE0,false);
            }
            ~Restore(){
                Primary();
                glBindImageTexture(0,0,0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA16F);
            }
        } restore{FramebufferDetail::Backend::Name(desc.color.Buffer()),primaryTiles};
        if(primaryTiles)glBindBufferBase(GL_SHADER_STORAGE_BUFFER,RenderBackend::LightTileBinding,tiles.gpu.Name());
        auto& state=State::Get();
        state.Framebuffer(GL_DRAW_FRAMEBUFFER,target);
        state.DepthMask(true);
        state.FrontFace(GL_CW);
        Toggle(GL_CLIP_DISTANCE0,true);
        solids.clear();cutouts.clear();transparents.clear();
        std::optional<Frustum> frustum;
        if(plan.projected){
            const auto& a=plane.aperture;
            const auto& size=desc.color.Description().Storage;
            frustum.emplace(plane,camera,size.Width,size.Height);
            state.Scissor(a.x,a.y,a.width,a.height);
            Toggle(GL_SCISSOR_TEST,true);
        }
        for(size_t j=0;j<draws.size();++j){
            const auto& d=draws[j];
            if(d.role->kind!=SceneMaterialKind::Lit || !Included(d,camera,desc))continue;
            if(!plan.projected && j==plane.receiver)continue;
            if(frustum && !frustum->Intersects(d))continue;
            const auto alpha=d.resources->Material().Pipeline().Alpha();
            (alpha==AlphaMode::Masked?cutouts:alpha==AlphaMode::Transparent?transparents:solids).push_back(j);
        }
        constexpr GLfloat empty[4]{},farDepth=1.f;
        // Clear the complete scratch on every view. A draw can contain
        // another face beyond the aperture of the fitted sheet.
        if(frustum)Toggle(GL_SCISSOR_TEST,false);
        glClearNamedFramebufferfv(target,GL_COLOR,0,empty);
        glClearNamedFramebufferfv(target,GL_DEPTH,0,frustum?empty:&farDepth);
        if(frustum)Toggle(GL_SCISSOR_TEST,true);
        if(frustum){
            // Open the depth buffer at receiver samples only. Keep opaque
            // LESS order for coplanar materials. The biased occluders never
            // participate in alpha testing, selection or primary depth.
            struct DepthScope {
                ~DepthScope(){
                    glDepthRange(0.,1.);
                    Toggle(GL_POLYGON_OFFSET_FILL,false);
                    auto& s=State::Get();
                    s.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
                    Toggle(GL_CLIP_DISTANCE1,false);
                    s.FrontFace(GL_CW);
                    s.DepthFunc(GL_LESS);
                }
            } depthScope;
            BindProgram(occlusion);
            Toggle(GL_STENCIL_TEST,false);
            state.ColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
            Toggle(GL_CULL_FACE,false);
            state.FrontFace(GL_CCW);
            state.DepthFunc(GL_ALWAYS);
            SetUniform(occlusion,"geForeground",false);
            SetUniform(occlusion,"geAperture",true);
            glDepthRange(1.,1.);
            glUniform4fv(Location(occlusion,"geMirrorPlane"),1,glm::value_ptr(plane.plane));
            Toggle(GL_CLIP_DISTANCE1,true);
            for(const auto& m:plane.members)
                if(auto r=Draw(draws[m.index],occlusion,{m.index},stats);!r)return r;
            Toggle(GL_CLIP_DISTANCE1,false);
            if(!plane.filtered){
                // A sharp lookup reads exactly one pixel. Close it only
                // where a single nearer, opaque primary primitive covers
                // all four samples. Never trim a glossy footprint.
                const auto& size=desc.color.Description().Storage;
                Frustum primary(plane,camera,size.Width,size.Height,true);
                glDepthRange(0.,0.);
                SetUniform(occlusion,"geForeground",true);
                state.CullFace(GL_BACK);
                for(size_t j=0;j<draws.size();++j){
                    const auto& d=draws[j];
                    if(!d.primaryOpaque || d.role->kind!=SceneMaterialKind::Lit ||
                       !primary.Intersects(d))continue;
                    Toggle(GL_CULL_FACE,d.resources->Material().Pipeline().Description().cull!=CullMode::None);
                    if(auto r=Draw(d,occlusion,{j},stats);!r)return r;
                }
                SetUniform(occlusion,"geForeground",false);
            }
            glDepthRange(0.,1.);
            state.FrontFace(GL_CW);
            state.DepthFunc(GL_LESS);
            state.CullFace(GL_BACK);
            SetUniform(occlusion,"geAperture",false);
            glUniform4fv(Location(occlusion,"geMirrorPlane"),1,glm::value_ptr(plane.plane));
            Toggle(GL_POLYGON_OFFSET_FILL,true);glPolygonOffset(1.f,4.f);
            const auto clip=Location(occlusion,"geMirrorClip");
            for(auto j:solids){
                const auto& d=draws[j];
                // Clip the actual sheet, not its entire indexed draw.
                const bool shared=plane.Member(j);
                if(shared)glUniform1f(clip,plane.separation);
                Toggle(GL_CULL_FACE,d.resources->Material().Pipeline().Description().cull!=CullMode::None);
                auto r=Draw(d,occlusion,{j},stats);
                if(shared)glUniform1f(clip,0.f);
                if(!r)return r;
            }
        }
        for(auto j:solids)if(auto result=draw(j,Coverage::Direct);!result)return result;
        if(auto result=resolveGloss(color);!result)return result;
        bool clear=true;
        const auto eligible=[&](size_t j){
            return plan.replayMasks && (plan.projected?draws[j].projectedReplay:draws[j].denseMask);
        };
        for(size_t k=0;k<cutouts.size();){
            if(!eligible(cutouts[k])){
                if(auto result=draw(cutouts[k],Coverage::Direct);!result)return result;
                ++k;
                continue;
            }
            auto end=k+1;
            while(end<cutouts.size() && eligible(cutouts[end]))++end;
            if(plan.indexed)replayIndex.Select(draws,std::span<const size_t>(cutouts).subspan(k,end-k));
            std::optional<ProjectedReplay::Scope> recording;
            if(replayIndex.cull){
                recording.emplace();
                state.Framebuffer(GL_DRAW_FRAMEBUFFER,restore.scene);
                const auto& size=desc.color.Description().Storage;
                const auto result=replayIndex.Test(depth,plane.plane,camera,draws,size.Width,size.Height);
                state.Framebuffer(GL_DRAW_FRAMEBUFFER,target);
                if(!result)return result;
            }
            auto result=owners.Run(target,clear,[&](Coverage mode)->std::expected<void,SubmissionError>{
                if(mode==Coverage::Shade)recording.reset();
                std::optional<ProjectedReplay::Scope> scope;
                if(mode==Coverage::Shade && replayIndex.active){
                    scope.emplace();
                    if(auto dispatch=replayIndex.Compact(plane.aperture);!dispatch)return dispatch;
                }
                for(auto i=k;i<end;++i)if(auto r=draw(cutouts[i],mode);!r)return r;
                return {};
            });
            replayIndex.active=false;
            replayIndex.cull=false;
            if(!result)return result;
            clear=false;
            k=end;
        }
        if(!transparents.empty()){
            auto reflected=camera;
            reflected.view=camera.view*Reflect(plane.plane);
            RenderDetail::SortTransparent(transparents,items,reflected);
            for(auto j:transparents)if(auto result=draw(j,Coverage::Direct);!result)return result;
        }
        restore.Primary();
        if(plane.slot>=0){
            if(auto r=layers.Resolve(target,color,depth,plane.page,plane.filtered,plane.aperture,plane.destination);!r)return r;
        }else{
            glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            glBindImageTexture(0,color,0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA16F);
            if(auto result=draw(plane.receiver,Coverage::Direct,false);!result)return result;
        }
        if(!reported){
            reported=true;
            if(auto& log=Log::GetCoreLogger())log->info(
                "Forward planar reflection active {}x{} 4x, {} candidate planes, {} bytes, projected {}, {} inputs",
                width,height,plan.count,Bytes(),plan.projected,draws.size());
            if(plan.projected)if(auto& log=Log::GetCoreLogger())log->info(
                "Projected aperture {}x{}, {} opaque, {} cutout ({} replay), {} transparent, {} receivers, filtered {}",
                plane.aperture.width,plane.aperture.height,solids.size(),cutouts.size(),
                std::ranges::count_if(cutouts,eligible),transparents.size(),plane.members.size(),plane.filtered);
        }
        return {};
    }
} forwardReflections;
