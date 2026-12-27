// Camera-independent glossy radiance for an authenticated mixed surface.
// Capture only from the mixed outgoing provider. Direct lights, shadows,
// emission ownership and the projected camera remain current-frame work.
struct MixedRadiance {
    static constexpr unsigned unit=30,edge=40,levels=5,limit=224;
    static constexpr unsigned capacity=16384;
    MixedGloss refinement;
    GLintptr counters{};
    // Receiver-space rejection shared by the primary and reflected eyes.
    // One local word is optional. Longer lists retain the tiled shader.
    static constexpr unsigned cells=24,gridWords=8+cells*cells*cells;
    unsigned grid{},lightMask{};
    bool simplePoints{};
    std::vector<RenderBackend::FloatLane> volumes;
    GLuint texture{},buffer{},program{};
    Shader capture;
    GpuMemoryCharge memory;
    std::weak_ptr<const EnvironmentGeneration> environment;
    float yaw{},intensity{};
    ~MixedRadiance(){
        if(texture)glDeleteTextures(1,&texture);
        if(buffer)glDeleteBuffers(1,&buffer);
    }
    bool Matches(const FrameSubmissionDesc& desc) const {
        return desc.environmentLighting && environment.lock()==desc.environmentLighting &&
            desc.skyDegrees==yaw && desc.iblIntensity==intensity &&
            Asset::ShaderBackendAccess::Program(capture)==program;
    }
    // It is safe to link programs while the first resident frame is in
    // flight. No table, counters or images are allocated on that path.
    // Use the maximum placement and index dimensions for this preflight.
    static constexpr unsigned maxWords=12+4*limit+2*41*41*41+6*80+4+36*capacity+gridWords;
    static constexpr std::uint64_t Growth(unsigned layers,std::uint64_t size){
        for(unsigned i=0;i<levels;++i){
            const auto side=std::bit_ceil(edge)>>i;
            size+=8ull*layers*side*side;
        }
        return size;
    }
    std::expected<void,SubmissionError> Link(){
        auto linked=SceneShaders::Create(SceneShaders::Files("mixed radiance capture",
            {{Asset::COMPUTE,SceneShaders::Surface}},0,
            std::string("#define GENGINE_MESH_COMPUTE 1\n#define GENGINE_MIXED_SURFACE 1\n#define GENGINE_MIXED_CAPTURE 1\n")+RenderBackend::FrameBlock));
        if(!linked)return std::unexpected(SubmissionError{"mixed radiance capture",linked.error()});
        capture=std::move(*linked);
        program=Asset::ShaderBackendAccess::Program(capture);
        return refinement.Link(true);
    }
    void Start() const {
        glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
        const GLuint zero=0;
        glClearNamedBufferSubData(buffer,GL_R32UI,counters,2*sizeof(GLuint),GL_RED_INTEGER,GL_UNSIGNED_INT,&zero);
    }
    std::expected<void,SubmissionError> IndexLights(const RenderBackend::ViewLightRecords& lights){
        lightMask=0;
        const auto local=std::span(lights.packed).subspan(lights.directional);
        // Directional lights are never indexed. A mask bit names the local
        // ordinal, not an entity. Even with unchanged bounds recheck whether
        // every local is a default-falloff, unshadowed point this frame.
        simplePoints=std::ranges::all_of(local,[](const auto& l){
            constexpr unsigned type=255u,shadow=256u,falloff=255u<<16u;
            return (l.meta[0]&(type|shadow|falloff))==1u;
        });
        if(local.size()<=RenderBackend::SparseLocalLights || local.size()>32)return {};
        if(std::ranges::equal(volumes,local,{},std::identity{},&RenderBackend::PackedLight::positionRange)){
            lightMask=grid;
            return {};
        }
        glm::dvec3 lower(std::numeric_limits<double>::max()),upper=-lower;
        for(const auto& l:local){
            const auto& v=l.positionRange;
            const glm::dvec3 p(v[0],v[1],v[2]);
            if(!(v[3]>0.f) || !std::ranges::all_of(v,[](float f){return std::isfinite(f);}))return {};
            lower=glm::min(lower,p-double(v[3]));
            upper=glm::max(upper,p+double(v[3]));
        }
        const glm::vec3 origin(lower),scale(double(cells)/(upper-lower));
        std::vector<unsigned> words(gridWords);
        words[3]=cells;
        for(int a=0;a<3;++a){
            if(!std::isfinite(origin[a]) || !std::isnormal(scale[a]) || scale[a]<=0.f)return {};
            words[a]=std::bit_cast<unsigned>(origin[a]);
            words[4+a]=std::bit_cast<unsigned>(scale[a]);
        }
        // Use the actual uploaded floats for the inverse mapping. Expand
        // by more than the error of the rounded cell and radial tests,
        // including large world coordinates and the two clamped end cells.
        const glm::dvec3 step=1./glm::dvec3(scale);
        constexpr double pad=64.*std::numeric_limits<float>::epsilon();
        for(unsigned i=0;i<local.size();++i){
            const auto& v=local[i].positionRange;
            const glm::dvec3 p(v[0],v[1],v[2]);
            const glm::dvec3 delta=p-glm::dvec3(origin);
            const double radius=double(v[3])+pad*(1.+v[3]+glm::length(p)+glm::length(glm::dvec3(origin)));
            auto bin=[&](glm::dvec3 d){return glm::ivec3(glm::clamp(d/step,0.,double(cells-1)));};
            const auto lo=bin(delta-radius),hi=bin(delta+radius);
            const auto distance=[&](int axis,int j){
                const double d=std::max(0.,std::abs(delta[axis]-(j+.5)*step[axis])-.5*step[axis]);
                return d*d;
            };
            for(int z=lo.z;z<=hi.z;++z)for(int y=lo.y;y<=hi.y;++y){
                const double yz=distance(1,y)+distance(2,z);
                for(int x=lo.x;x<=hi.x;++x)if(yz+distance(0,x)<=radius*radius)
                    words[8+x+cells*(y+cells*z)]|=1u<<i;
            }
        }
        glNamedBufferSubData(buffer,GLintptr(grid)*4,GLsizeiptr(gridWords)*4,words.data());
        if(glGetError()!=GL_NO_ERROR)return Error("mixed light index",Code::Driver);
        volumes.clear();
        for(const auto& l:local)volumes.push_back(l.positionRange);
        lightMask=grid;
        return {};
    }
    struct Binding {
        GLint cube{},sampler{},active{};
        explicit Binding(GLuint texture){
            glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
            glActiveTexture(GL_TEXTURE0+unit);
            glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP_ARRAY,&cube);
            glGetIntegeri_v(GL_SAMPLER_BINDING,unit,&sampler);
            glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY,texture);
            glBindSampler(unit,0);
            glActiveTexture(active);
        }
        ~Binding(){
            glActiveTexture(GL_TEXTURE0+unit);
            glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY,cube);
            glBindSampler(unit,sampler);
            glActiveTexture(active);
        }
    };
    // Match the compact provider's receiver-oriented placement. Survey
    // the complete mapped draw set, independent of frustum and draw order.
    // Texture statistics influence placement only, never sample eligibility.
    static std::vector<glm::vec4> Place(std::span<const PreparedDraw> draws,const DirectionalLightmap& map){
        struct Offer {glm::vec3 p;float spacing,weight;unsigned first,order;};
        std::vector<Offer> offers;
        for(const auto& d:draws){
            if(d.lightmapFirst<0 || d.role->kind!=SceneMaterialKind::Lit || !d.role->typedMaterial)continue;
            const auto* fit=GeometryArena::Surface(*d.resources->Mesh().Get(),d.submesh);
            if(!fit)continue;
            const auto& material=d.resources->Material();
            const auto& src=*material.Source();
            const auto params=src.Declaration()->Parameters();
            float rough=1.f;
            unsigned channel=0;
            for(size_t i=0;i<params.size();++i){
                const auto& name=params[i].declaration.name;
                if(name=="roughnessScale"){
                    if(const auto* value=std::get_if<float>(&src.Values()[i]))rough=*value;
                }else if(name=="materialChannels"){
                    if(const auto* value=std::get_if<unsigned>(&src.Values()[i]))channel=(*value>>2)&3;
                }
            }
            const auto slots=src.Declaration()->Textures();
            float gloss=rough<.5f && rough>0.f?1.f:0.f;
            for(size_t i=0;i<slots.size();++i){
                if(slots[i].declaration.name!="roughnessMap" || !material.Textures()[i].texture)continue;
                const auto hint=Asset::AssetDetail::TextureBackend::Lobes(*material.Textures()[i].texture,channel);
                if(rough>0.f)gloss=std::max(gloss,hint.glossy);
                break;
            }
            const unsigned first=unsigned(d.lightmapFirst);
            const auto it=std::ranges::lower_bound(map.draws,first,{},&DirectionalLightmap::Draw::first);
            const bool back=it!=map.draws.end() && it->first==first && it->mixedBack;
            const auto& model=d.draw->worldTransform;
            const auto basis=glm::mat3(model);
            const auto det=glm::determinant(basis);
            if(!(std::abs(det)>1.e-12f))continue;
            const auto normal=glm::transpose(glm::inverse(basis));
            const auto center=glm::vec3(model*glm::vec4((fit->lo+fit->hi)*.5f,1.f));
            const auto span=fit->hi-fit->lo;
            glm::vec3 size;
            for(int i=0;i<3;++i)size[i]=glm::length(basis[i])*span[i];
            const auto diameter=glm::length(size);
            if(!(diameter>0.f && std::isfinite(diameter)))continue;
            const float spacing=std::clamp(.16f*diameter,.10f,1.1f);
            const float lift=std::clamp(.08f*diameter,.035f,.4f);
            // A zero-width lobe uses exact visibility. Prioritize separated
            // sides of glossy sheets over additional points on large mirrors.
            const bool sheet=back && gloss>0.f;
            const float weight=std::sqrt(std::max(.003f,gloss))*(sheet?4.f:std::clamp(diameter,.5f,3.f));
            unsigned order=0;
            auto offer=[&](glm::vec3 p,float score){
                if(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z))
                    offers.push_back({p,spacing,weight*score,first,order++});
            };
            const bool enclosed=sheet && fit->planes.size()>=3;
            if(enclosed)offer(center,1.f);
            if(!fit->planes.empty()){
                for(const auto& patch:fit->planes){
                    const auto n=glm::normalize(normal*patch.normal);
                    const auto origin=glm::vec3(model*glm::vec4(patch.origin,1.f));
                    auto c=glm::vec3(model*glm::vec4((patch.lo+patch.hi)*.5f,1.f));
                    c+=glm::dot(origin-c,n)*n;
                    const auto value=std::sqrt(patch.area/fit->area);
                    const float separation=glm::dot(c-center,n);
                    if(enclosed && std::abs(separation)>.08f*diameter){
                        offer(c+n*std::copysign(1.5f*lift,separation),value);
                    }else{
                        offer(c+n*lift,value);
                        if(back)offer(c-n*lift,value);
                    }
                    for(int axis=0;axis<3;axis++){
                        auto step=basis[axis]*((patch.hi[axis]-patch.lo[axis])*.32f);
                        step-=glm::dot(n,step)*n;
                        if(glm::length(step)>1.2f){
                            offer(c+n*lift+step,value*.75f);
                            offer(c+n*lift-step,value*.75f);
                        }
                    }
                }
            }else{
                for(int axis=0;axis<3;axis++)for(float sign:{-1.f,1.f})
                    offer(center+glm::normalize(basis[axis])*sign*(.5f*size[axis]+lift),.65f);
            }
        }
        std::sort(offers.begin(),offers.end(),[](const Offer& a,const Offer& b){
            if(a.weight!=b.weight)return a.weight>b.weight;
            return a.first==b.first?a.order<b.order:a.first<b.first;
        });
        std::vector<glm::vec4> result;
        for(const auto& c:offers){
            if(std::ranges::any_of(result,[&](auto& v){
                return glm::distance(c.p,glm::vec3(v))<std::min(v.w,c.spacing);
            }))continue;
            result.emplace_back(c.p,c.spacing);
            if(result.size()==limit)break;
        }
        return result;
    }
    // Four words per capture, then two words per lookup cell containing
    // eight nearest centre indices. A cell never owns a light sample.
    static std::vector<unsigned> Table(const std::vector<glm::vec4>& centers){
        auto lo=glm::vec3(centers.front()),hi=lo;
        for(const auto& c:centers){lo=glm::min(lo,glm::vec3(c));hi=glm::max(hi,glm::vec3(c));}
        const auto span=hi-lo;
        const float pitch=std::max(.1f,std::max({span.x,span.y,span.z})/40.f);
        lo-=.5f*pitch;
        const auto dims=glm::uvec3(glm::min(span/pitch,glm::vec3(40.f)))+1u;
        const auto bits=[](float f){return std::bit_cast<unsigned>(f);};
        std::vector<unsigned> words={bits(lo.x),bits(lo.y),bits(lo.z),bits(1.f/pitch),
            dims.x,dims.y,dims.z,0,unsigned(centers.size()),0,0,0};
        words.reserve(12+4*centers.size()+2*dims.x*dims.y*dims.z);
        for(auto c:centers)words.insert(words.end(),{bits(c.x),bits(c.y),bits(c.z),bits(c.w)});
        std::vector<std::pair<float,unsigned>> nearBy(centers.size());
        const size_t n=std::min<size_t>(8,centers.size());
        for(unsigned z=0;z<dims.z;++z)for(unsigned y=0;y<dims.y;++y)for(unsigned x=0;x<dims.x;++x){
            const auto p=lo+(glm::vec3(x,y,z)+.5f)*pitch;
            for(unsigned i=0;i<centers.size();++i){
                const auto v=glm::vec3(centers[i])-p;
                nearBy[i]={glm::dot(v,v),i};
            }
            std::partial_sort(nearBy.begin(),nearBy.begin()+n,nearBy.end());
            for(size_t k:{0u,4u}){
                unsigned value=0;
                for(size_t j=0;j<4 && k+j<n;++j)value|=nearBy[k+j].second<<(j*8);
                words.push_back(value);
            }
        }
        // One extent per authenticated skin and a coarse extent per four
        // skins. Capture reduces both from the same conservative leaves.
        words[9]=unsigned(words.size());
        for(unsigned i=0;i<64+16;++i)words.insert(words.end(),{~0u,~0u,~0u,0u,0u,0u});
        return words;
    }
    std::expected<bool,SubmissionError> Prepare(const FrameSubmissionDesc& desc,
        std::span<const PreparedDraw> draws,std::size_t blockLimit,std::uint64_t pending){
        const auto before=GpuMemoryCharge::Forecast().available;
        if(!EmissiveReplay::Fits(pending))return false;
        const auto centers=Place(draws,*desc.directionalLightmap);
        if(centers.empty())return false;
        const unsigned layers=6*unsigned(centers.size());
        GLint maxLayers{};
        glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS,&maxLayers);
        if(GLint(layers)>maxLayers)return false;
        auto table=Table(centers);
        table[10]=unsigned(table.size());
        counters=GLintptr(table.size()*sizeof(unsigned));
        grid=unsigned(table.size())+4+36*capacity;
        table.resize(grid+gridWords);
        const auto size=table.size()*sizeof(unsigned);
        std::uint64_t bytes=size;
        for(unsigned i=0;i<levels;++i)bytes+=8ull*layers*(edge>>i)*(edge>>i);
        // Cube-array layers can incur substantial tile padding. Preflight
        // full power-of-two faces as well as charging the logical payload.
        const auto growth=Growth(layers,size+pending);
        if(size>blockLimit || !EmissiveReplay::Fits(growth))return false;
        if(!program || Asset::ShaderBackendAccess::Program(capture)!=program)
            if(auto linked=Link();!linked)return std::unexpected(linked.error());
        if(!EmissiveReplay::Fits(growth) || !memory.Resize(GpuMemoryKind::Submission,bytes))return false;
        glCreateBuffers(1,&buffer);
        glNamedBufferStorage(buffer,size,table.data(),GL_DYNAMIC_STORAGE_BIT);
        glCreateTextures(GL_TEXTURE_CUBE_MAP_ARRAY,1,&texture);
        glTextureStorage3D(texture,levels,GL_RGBA16F,edge,edge,layers);
        for(auto k:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T,GL_TEXTURE_WRAP_R})glTextureParameteri(texture,k,GL_CLAMP_TO_EDGE);
        glTextureParameteri(texture,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTextureParameteri(texture,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(texture,GL_TEXTURE_MAX_LEVEL,levels-1);
        if(glGetError()!=GL_NO_ERROR || !texture || !buffer)return Error("mixed radiance storage",Code::Driver);
        const auto allocated=GpuMemoryCharge::Forecast().available;
        if(!EmissiveReplay::Fits(pending)){
            Log::GetCoreLogger()->warn("Mixed radiance preflight {} to {} available, {} pending",before,allocated,pending);
            return false;
        }
        const auto previous=RenderBackend::UploadBindings::Capture(GL_SHADER_STORAGE_BUFFER_BINDING,
            GL_SHADER_STORAGE_BUFFER_START,GL_SHADER_STORAGE_BUFFER_SIZE,MixedGloss::binding);
        EmissiveReplay::Pass::Image saved{};
        glGetIntegeri_v(GL_IMAGE_BINDING_NAME,1,&saved.name);
        if(saved.name){
            glGetIntegeri_v(GL_IMAGE_BINDING_LEVEL,1,&saved.level);
            glGetIntegeri_v(GL_IMAGE_BINDING_LAYERED,1,&saved.layered);
            glGetIntegeri_v(GL_IMAGE_BINDING_LAYER,1,&saved.layer);
            glGetIntegeri_v(GL_IMAGE_BINDING_ACCESS,1,&saved.access);
            glGetIntegeri_v(GL_IMAGE_BINDING_FORMAT,1,&saved.format);
        }
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,MixedGloss::binding,buffer);
        glBindImageTexture(1,texture,0,GL_TRUE,0,GL_WRITE_ONLY,GL_RGBA16F);
        BindProgram(capture);
        // Keep the amount of work per dispatch independent of atlas size.
        // Never expose a partial cube or overlap the two lists. A single
        // validation read follows the complete, disjoint set of writes.
        const GLint offset=Location(capture,"mxLayerStart");
        const unsigned batch=offset<0?layers:6*16;
        for(unsigned start=0;start<layers;start+=batch){
            if(offset>=0)glUniform1ui(offset,start);
            glDispatchCompute((edge*edge+63)/64,std::min(layers-start,batch),1);
            if(start+batch<layers)glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        }
        glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|
                        GL_BUFFER_UPDATE_BARRIER_BIT|GL_SHADER_STORAGE_BARRIER_BIT);
        glBindImageTexture(1,saved.name,saved.level,GLboolean(saved.layered),saved.layer,
            saved.name?saved.access:GL_READ_ONLY,saved.name?saved.format:GL_RGBA32F);
        RenderBackend::UploadBindings::Restore(GL_SHADER_STORAGE_BUFFER,MixedGloss::binding,previous);
        // Never publish a partially populated or unrepresentable capture.
        unsigned invalid=0;
        glGetNamedBufferSubData(buffer,7*sizeof(unsigned),sizeof(unsigned),&invalid);
        if(glGetError()!=GL_NO_ERROR)return Error("mixed radiance generation",Code::Driver);
        if(invalid){
            Log::GetCoreLogger()->warn("Mixed radiance out of range. Keeping exact evaluation.");
            return false;
        }
        glGenerateTextureMipmap(texture);
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
        if(glGetError()!=GL_NO_ERROR)return Error("mixed radiance filtering",Code::Driver);
        if(!EmissiveReplay::Fits(pending))return false;
        environment=desc.environmentLighting;
        yaw=desc.skyDegrees;
        intensity=desc.iblIntensity;
        Log::GetCoreLogger()->info("Mixed radiance active, {} probes, edge {}, {} bytes ({} index, {} refinement, {} light masks), {} available before, {} allocated, {} filtered",
            centers.size(),edge,bytes,counters,4ull*grid-counters,4*gridWords,before,allocated,GpuMemoryCharge::Forecast().available);
        return true;
    }
};
std::unique_ptr<MixedRadiance> mixedRadiance,mixedPrelink;
