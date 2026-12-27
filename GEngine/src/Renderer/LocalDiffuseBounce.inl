// Bounded local diffuse return of direct, analytic lighting. Never mix
// this estimate with authored transport or use a view-dependent shadow window.
struct LocalDiffuseBounce {
    using Source=RenderBackend::PackedLight;
    using Batch=RenderBackend::MaterialBatch;
    struct Grid {
        std::array<unsigned,4> dimensions;
        glm::vec4 world,limits;
        std::uint64_t Count()const{return std::uint64_t(dimensions[0])*dimensions[1]*dimensions[2];}
    };
    static_assert(sizeof(Grid)==48);
    static constexpr unsigned stride=4;
    static constexpr unsigned wordsPerProbe=18; // 12 radiance/moment, 5 support, 1 hit offset
    // Reserve a bounded pool for sparse surfaces, then recycle the sample
    // lists as an optional geometry-only ray cache. SSBO 2 holds both the
    // direction table and the current analytic source packets.
    static constexpr std::uint64_t maxProbes=1ull<<20;
    static constexpr unsigned rays=128;
    // Match pathCount in local_bounce.comp. The two span tables are
    // global to the domain and do not double per-probe cache storage.
    static constexpr std::uint64_t tableBytes=2ull*rays*(16ull+76*16+288*4);
    static constexpr std::uint64_t sourceBytes=tableBytes+sizeof(Source)*MaxFrameLights;
    Shader raster,integrate;
    GLuint voxels{},probes{},sources{},statusBuffer{},target{};
    GLsync pending{};
    GpuMemoryCharge memory;
    std::uint64_t capacity{},probeCapacity{},poolWords{};
    struct Counts { GLuint samples{},surfaces{},active{},overflow{1}; };
    static_assert(sizeof(Counts)==16);
    // The GPU publishes one record on capture or replay. The render thread
    // reads the coherent mapping only after that generation's fence signals.
    const void* statusData{};
    // A re-capture may use the two temporary radiance arrays and the
    // unallocated interval below the first-hit cache. No new GPU store.
    GLuint replayStart{},replayLimit{};
    bool updatingMaterial{},hasCutouts{};
    std::vector<std::uint64_t> surfaceColors,colorWork;
    std::vector<std::uint64_t> prior,work;
    std::vector<std::uint64_t> captured,captureWork;
    std::vector<Source> previousLights;
    Grid grid{};
    bool incomplete{};
    std::uint64_t retryAt{}, blockedLive{};
    const char* refusal{};
    const char* lastReason{};
    LocalDiffuseState lastState{};

    bool Unavailable(const char* why){
        refusal=why;
        return false;
    }
    void Report(FrameSubmissionStats::Lighting& lighting, bool bound, const char* why){
        const auto state=bound ? (pending ? LocalDiffuseState::Pending : LocalDiffuseState::Active) :
                         why ? LocalDiffuseState::Fallback : LocalDiffuseState::Off;
        lighting.localDiffuse=state;
        lighting.localDiffuseReason=why;
        if(state==lastState && lastReason==why)return;
        lastState=state;
        lastReason=why;
        if(auto& log=Log::GetCoreLogger()){
            if(state==LocalDiffuseState::Active){
                const auto& n=grid.dimensions;
                log->info("Local diffuse bounce active, {} sources, {}x{}x{} probes, {} m pitch, {} bytes",
                    previousLights.size(),n[0],n[1],n[2],grid.world.w,memory.Bytes());
            }else if(why)log->warn("Local diffuse bounce inactive. Using scene lighting. {}",why);
        }
    }
    void ForgetStatus(){
        if(pending)glDeleteSync(pending);
        pending=nullptr;
    }
    void PollStatus(){
        if(!pending)return;
        const auto state=glClientWaitSync(pending,0,0);
        if(state==GL_TIMEOUT_EXPIRED)return;
        ForgetStatus();
        Counts result;
        if(state!=GL_WAIT_FAILED)std::memcpy(&result,statusData,sizeof(result));
        incomplete=result.overflow!=0;
        // A local refresh writes a subset of the fragments. Keep the
        // original full capacity for a later, possibly larger edit.
        if(!incomplete && !updatingMaterial){
            replayStart=replayLimit=0;
            const auto base=5ull*(grid.Count()+result.surfaces);
            const auto firstHits=std::uint64_t(result.active)*(result.surfaces<=0xfffffu?80:96);
            if(result.samples && base+grid.Count()+5ull*result.samples+firstHits<=poolWords){
                replayStart=GLuint(base);
                replayLimit=result.samples;
            }
        }else if(incomplete){
            replayStart=replayLimit=0;
            if(updatingMaterial)prior.clear(); // retry from geometry only
        }
        updatingMaterial=false;
    }

    ~LocalDiffuseBounce(){Clear();}
    void Clear(){
        if(target)glDeleteFramebuffers(1,&target);
        ForgetStatus();
        GLuint stores[]{voxels,probes,sources,statusBuffer};
        if(statusData)glUnmapNamedBuffer(statusBuffer);
        statusData=nullptr;
        if(voxels)glDeleteBuffers(4,stores);
        voxels=probes=sources=statusBuffer=target=0;
        memory={};capacity=probeCapacity=retryAt=blockedLive=0;
        incomplete=updatingMaterial=false;
        lastState=LocalDiffuseState::Off;
        lastReason=refusal=nullptr;
        prior.clear();work.clear();previousLights.clear();
        captured.clear();captureWork.clear();
        surfaceColors.clear();colorWork.clear();
        poolWords=replayStart=replayLimit=0;
        updatingMaterial=hasCutouts=false;
    }
    static std::uint64_t BrickBytes(std::uint64_t count){
        return 16ull+std::max(4ull<<20,96ull*count);
    }
    std::expected<bool,SubmissionError> Allocate(Grid& g,size_t maxBlock){
        const auto minimumOutput=sizeof(Grid)+sizeof(GLuint)*(std::uint64_t(g.limits.y)+
            std::uint64_t(g.limits.z)*(1+8*wordsPerProbe));
        // Optional one-word verification per physical slot. Stay inside
        // both admission margins and keep the ordinary full refresh when
        // a larger allocation would be required on an existing store.
        const auto extended=minimumOutput+8ull*sizeof(GLuint)*std::uint64_t(g.limits.z);
        if(capacity>=g.Count() && probeCapacity>=minimumOutput){
            g.limits.w=probeCapacity>=extended ? 1.f : 0.f;
            retryAt=blockedLive=0;
            return true;
        }
        auto output=minimumOutput;
        // In a small, dense interior the old fixed floor could exhaust
        // storage during compaction, or leave almost no reusable ray hits.
        // Allow up to four surface records per block plus a full 24-bit
        // hit list, bounded independently of the larger sparse city pool.
        constexpr auto words=5ull+4ull*7ull+3ull*rays/4;
        const auto minimum=BrickBytes(g.Count());
        const auto preferred=16ull+std::min(12ull<<20,words*sizeof(GLuint)*g.Count());
        auto bricks=std::max(minimum,preferred);
        auto bytes=bricks+output+sourceBytes+sizeof(Counts);
        // Allow for subsequent owner, reflection and depth allocations too.
        if(minimum>maxBlock || minimumOutput>maxBlock)
            return Unavailable("The field exceeds the device storage block limit.");
        const auto fits=[&]{
            const auto forecast=bytes+(64ull<<20)+(224ull<<20);
            return bricks<=maxBlock && output<=maxBlock && EmissiveReplay::Fits(forecast) &&
                GpuMemoryCharge::AvailableForNewStore()>=forecast;
        };
        const auto defer=[&](){
            // The trial viewport is drawn before the previous session dies.
            // Release of managed bytes permits an immediate retry. Recheck
            // slower changes in driver pressure without spinning every frame.
            blockedLive=GpuMemoryCharge::Usage().live;
            retryAt=SDL_GetTicks64()+500;
            if(lastState!=LocalDiffuseState::Fallback){
                const auto r=GpuMemoryCharge::Forecast();
                if(auto& log=Log::GetCoreLogger())
                    log->info("Local diffuse admission deferred. Field {} bytes, managed {}, device free {}, reserve {}, available {}",
                        bytes,blockedLive,r.device,r.reserve,r.available);
            }
            return Unavailable("GPU headroom unavailable. Retrying after retirement or a pressure change.");
        };
        if(!fits()){
            if(bricks==minimum)return defer();
            bytes-=bricks-minimum;
            bricks=minimum;
            if(!fits())return defer();
        }
        output=extended;
        bytes+=extended-minimumOutput;
        if(fits())g.limits.w=1.f;
        else{
            output=minimumOutput;
            bytes-=extended-minimumOutput;
        }
        if(!raster.IsLinked()){
            auto p=SceneShaders::Create(LocalBounceSurfaces());
            if(!p)return std::unexpected(SubmissionError{"local bounce raster",p.error()});
            raster=std::move(*p);
        }
        if(!integrate.IsLinked()){
            auto p=SceneShaders::Create(LocalBounceVisibility());
            if(!p)return std::unexpected(SubmissionError{"local bounce integration",p.error()});
            integrate=std::move(*p);
        }
        GpuMemoryCharge next;
        // Linking may itself change the sampled headroom.
        if(!fits() || !next.Resize(GpuMemoryKind::Submission,bytes))return defer();
        retryAt=blockedLive=0;
        if(target)glDeleteFramebuffers(1,&target);
        ForgetStatus();
        GLuint stores[]{voxels,probes,sources,statusBuffer};
        if(statusData)glUnmapNamedBuffer(statusBuffer);
        statusData=nullptr;
        if(voxels)glDeleteBuffers(4,stores);
        memory=std::move(next);
        capacity=0;
        glCreateBuffers(4,stores);
        voxels=stores[0];probes=stores[1];sources=stores[2];statusBuffer=stores[3];
        constexpr GLbitfield access=GL_MAP_READ_BIT|GL_MAP_PERSISTENT_BIT|GL_MAP_COHERENT_BIT;
        glNamedBufferStorage(statusBuffer,sizeof(Counts),nullptr,access);
        statusData=glMapNamedBufferRange(statusBuffer,0,sizeof(Counts),access);
        glNamedBufferStorage(voxels,bricks,nullptr,0);
        glNamedBufferStorage(probes,output,nullptr,GL_DYNAMIC_STORAGE_BIT);
        glNamedBufferStorage(sources,sourceBytes,nullptr,GL_DYNAMIC_STORAGE_BIT);
        glCreateFramebuffers(1,&target);
        glNamedFramebufferParameteri(target,GL_FRAMEBUFFER_DEFAULT_WIDTH,2048);
        glNamedFramebufferParameteri(target,GL_FRAMEBUFFER_DEFAULT_HEIGHT,2048);
        glNamedFramebufferDrawBuffer(target,GL_NONE);
        glNamedFramebufferReadBuffer(target,GL_NONE);
        const auto status=glCheckNamedFramebufferStatus(target,GL_DRAW_FRAMEBUFFER);
        if(glGetError()!=GL_NO_ERROR || status!=GL_FRAMEBUFFER_COMPLETE || !statusData){
            Clear();return Error("local bounce stores",Code::Driver);
        }
        capacity=g.Count();probeCapacity=output;poolWords=(bricks-sizeof(Counts))/sizeof(GLuint);
        return true;
    }
    // Index a regular world lattice in pages of 2 x 2 x 2 probes. A probe
    // outside the one-block dilation of every mesh cannot be used by the
    // receiver. Allocate conservatively from world bounds, never eye bounds.
    // The forward table contains word addresses (zero means empty). The
    // inverse table feeds compute without a GPU count readback or CPU wait.
    struct Region {glm::vec3 lo,hi;};
    static std::vector<unsigned> Pages(Grid& g,const std::vector<Region>& regions){
        const auto& d=g.dimensions;
        glm::uvec3 n=(glm::uvec3(d[0],d[1],d[2])+1u)/2u;
        const unsigned count=n.x*n.y*n.z;
        const float pitch=g.world.w;
        const auto origin=glm::vec3(g.world)-pitch*((stride/2+.5f)/stride);
        std::vector<unsigned> result;
        result.reserve(2*count);
        result.resize(count);
        for(const auto& box:regions){
            // Cover rounding at cell faces as well as the gather neighbourhood.
            const auto pad=.0001f*(1.f+glm::abs(box.lo)+glm::abs(box.hi)+glm::abs(origin));
            auto tile=[&](glm::vec3 point,int step){
                const auto p=glm::floor((point-origin)/pitch)+float(step);
                return glm::uvec3(glm::clamp(p*.5f,glm::vec3(0),glm::vec3(n)-1.f));
            };
            const auto begin=tile(box.lo-pad,-1),end=tile(box.hi+pad,1);
            for(unsigned z=begin.z;z<=end.z;++z)for(unsigned y=begin.y;y<=end.y;++y){
                const auto offset=n.x*(y+n.y*z);
                std::fill(result.begin()+offset+begin.x,result.begin()+offset+end.x+1,1u);
            }
        }
        for(unsigned p=0;p<count;++p){
            if(!result[p])continue;
            const auto x=p%n.x,y=p/n.x%n.y,z=p/(n.x*n.y);
            result.push_back(x|(y<<8)|(z<<16));
        }
        unsigned address=unsigned(result.size());
        for(unsigned p=0;p<count;++p)if(result[p]){
            result[p]=address;
            address+=8*wordsPerProbe;
        }
        g.limits.y=float(count);
        g.limits.z=float(result.size()-count);
        return result;
    }
    static std::optional<Grid> Domain(std::span<const PreparedDraw> draws,
          const FrameCamera& camera,const FrameSubmissionDesc& desc,std::vector<Region>& regions,
          bool conservative=false){
        // A light edit, finite range or camera turn cannot move the lattice.
        // Include every potential occluder plus a guard for interpolation.
        glm::vec3 lo(std::numeric_limits<float>::max()),hi(-std::numeric_limits<float>::max());
        for(const auto& d:draws){
            if(d.role->kind!=SceneMaterialKind::Lit || !ForwardReflections::Included(d,camera,desc))continue;
            const auto box=d.resources->Mesh()->Bounds();
            if(box.empty)return {};
            const auto& m=d.draw->worldTransform;
            glm::vec3 p(m[3]),q(p);
            for(int i=0;i<3;++i){
                const auto a=glm::vec3(m[i])*float(box.minimum[i]);
                const auto b=glm::vec3(m[i])*float(box.maximum[i]);
                p+=glm::min(a,b);q+=glm::max(a,b);
            }
            lo=glm::min(lo,p);hi=glm::max(hi,q);
            if(conservative){
                // An absolute product bound also covers transforms with
                // large terms which cancel in world coordinates.
                auto scale=glm::abs(glm::vec3(m[3]));
                for(int i=0;i<3;++i)
                    scale+=glm::abs(glm::vec3(m[i]))*
                        std::max(std::abs(float(box.minimum[i])),std::abs(float(box.maximum[i])));
                const auto error=32.f*std::numeric_limits<float>::epsilon()*scale;
                if(!glm::all(glm::lessThan(error,glm::vec3(1.f))))return {};
                p-=error;q+=error;
            }
            regions.push_back({p,q});
        }
        for(float width:{.25f,.375f,.5f,.625f,.75f}){
            const float pitch=width*stride;
            const auto first=glm::floor(lo/pitch)-2.f;
            const auto count=glm::ceil(hi/pitch)-first+2.f;
            if(!glm::all(glm::lessThanEqual(count,glm::vec3(2048/stride))) ||
               !glm::all(glm::greaterThanEqual(count,glm::vec3(4))))continue;
            Grid g{{unsigned(count.x),unsigned(count.y),unsigned(count.z),stride},
                glm::vec4(first*pitch+width*(stride/2+.5f),pitch),glm::vec4(std::min(162.f,81.f/width),0,0,0)};
            if(g.Count()<=maxProbes)return g;
        }
        return {};
    }

    // Store exact identities, generations and revisions in one traversal.
    // Neither the main frustum nor the current shadow window restricts them.
    struct GeometryKey {
        std::vector<std::uint64_t>& words;
        void U(std::uint64_t v){words.push_back(v);}
        void M(const glm::mat4& m){
            for(int c=0;c<4;++c)for(int r=0;r<4;++r)U(std::bit_cast<std::uint32_t>(m[c][r]));
        }
        template<class Tag> void Id(Asset::AssetHandle<Tag> h){U(h.index);U(h.generation);U(h.registry);}
    };
    bool Inputs(std::span<const PreparedDraw> draws,const Batch& batch,
                const FrameCamera& camera,const FrameSubmissionDesc& desc){
        work.clear();
        GeometryKey w{work};
        for(const auto& d:draws){
            if(!ForwardReflections::Included(d,camera,desc) || d.role->kind==SceneMaterialKind::Sky ||
               d.role->kind==SceneMaterialKind::Helper)continue;
            const auto& m=d.resources->Material();
            const auto& g=d.resources->Mesh();
            const auto* h=batch.words.get()+4*batch.offsets[d.draw->resources];
            if(!d.role->typedMaterial || d.role->kind!=SceneMaterialKind::Lit || h[8]!=0)
                return Unavailable("A participating material is unsupported.");
            if(m.Pipeline().Alpha()==AlphaMode::Transparent)
                return Unavailable("A participating material is transparent.");
            if(!(std::abs(glm::determinant(glm::mat3(d.draw->worldTransform)))>1.e-12f))
                return Unavailable("A participating transform is singular or too small.");
            w.U(d.draw->castShadows);w.U(d.draw->receiveShadows);
            w.U(h[0]);w.U(h[1]);w.U(h[2]);w.U(h[6]);w.U(h[7]&5u);
            w.Id(d.draw->entity);w.M(d.draw->worldTransform);
            w.Id(g.Identity());w.U(g.Revision());w.U(d.submesh);
            w.Id(m.Instance());w.U(m.PublicationRevision());w.U(m.Revision());
            w.Id(m.Source()->Template());w.U(m.Source()->TemplateRevision());
            w.U(m.Source()->Declaration()->PipelineRevision());
            w.U(m.Textures().size());
            for(const auto& t:m.Textures()){
                w.Id(t.texture.Identity());w.U(t.texture.Revision());
                w.Id(t.sampler.Identity());w.U(t.sampler.Revision());
            }
        }
        return !work.empty() || Unavailable("No eligible lit surfaces.");
    }
    static constexpr unsigned colorWords=7; // tint RGB and four reflectance factors
    struct Sample {
        glm::vec4 tint{1.f},factors{.04f,.04f,.04f,0.f},sampling{};
        unsigned flags{};
    };
    static Sample Parameters(const PreparedDraw& d,const Batch& batch){
        const auto& m=d.resources->Material();
        const auto* h=batch.words.get()+4*batch.offsets[d.draw->resources];
        const auto scalar=[](unsigned x){return std::bit_cast<float>(x);};
        const auto params=m.Source()->Declaration()->Parameters();
        unsigned channel=0;
        Sample sample;
        auto& base=sample.tint;
        auto& factors=sample.factors;
        for(size_t j=0;j<params.size();++j){
            const auto& name=params[j].declaration.name;
            const auto* v=m.PackedWords().data()+m.Parameters()[j].wordOffset;
            if(name=="baseColor")base={scalar(v[0]),scalar(v[1]),scalar(v[2]),scalar(v[3])};
            if(name=="metalness"){
                factors.x=scalar(v[0]);factors.y=scalar(v[1]);factors.z=scalar(v[2]);
            }
            if(name=="materialChannels")channel=*v&3u;
            if(name=="metallicFactor")factors.w=scalar(*v);
        }
        sample.flags=(h[7]&5u)|(h[0]==1u?2u:0u)|((h[6]&2u)<<2u)|(channel<<8)|
            (d.draw->receiveShadows?16u:0u)|(d.draw->castShadows?32u:0u);
        sample.sampling={scalar(h[4]),scalar(h[5]),scalar(h[2]),h[0]==1u?scalar(h[1]):0.f};
        return sample;
    }
    // The material revision is a fast invalidation hint. On a change
    // compare exactly what the surface capture reads. A new normal map,
    // roughness or emissive preview must not discard unchanged geometry.
    void CaptureKey(std::span<const PreparedDraw> draws,const Batch& batch,
                    const FrameCamera& camera,const FrameSubmissionDesc& desc){
        captureWork.clear();colorWork.clear();hasCutouts=false;
        GeometryKey w{captureWork},color{colorWork};
        for(const auto& d:draws){
            if(d.role->kind!=SceneMaterialKind::Lit || !ForwardReflections::Included(d,camera,desc))continue;
            const auto& g=d.resources->Mesh();
            w.Id(d.draw->entity);w.M(d.draw->worldTransform);
            w.Id(g.Identity());w.U(g.Revision());w.U(d.submesh);
            const auto sample=Parameters(d,batch);
            w.U(sample.flags);
            hasCutouts|=(sample.flags&2u)!=0;
            w.U(std::bit_cast<std::uint32_t>(sample.tint.w));
            for(int j=0;j<4;++j)w.U(std::bit_cast<std::uint32_t>(sample.sampling[j]));
            // Only constant reflectance factors may reuse ray visibility.
            // Changes to alpha, UVs, textures, samplers or sides still
            // require a new coverage and first-hit solve.
            for(int j=0;j<3;++j)color.U(std::bit_cast<std::uint32_t>(sample.tint[j]));
            for(int j=0;j<4;++j)color.U(std::bit_cast<std::uint32_t>(sample.factors[j]));
            const auto& m=d.resources->Material();
            const auto slots=m.Source()->Declaration()->Textures();
            for(size_t i=0;i<slots.size();++i){
                const auto& key=slots[i].declaration.name;
                if(key!="albedoMap" && key!="metallicMap")continue;
                const auto& t=m.Textures()[i];
                if(!t.texture)continue;
                w.U(key=="albedoMap"?1u:2u);
                w.Id(t.texture.Identity());w.U(t.texture.Revision());
                w.Id(t.sampler.Identity());w.U(t.sampler.Revision());
            }
            w.U(0u);
        }
    }
    struct RefreshRegion {
        glm::uvec3 first{},extent{};
        std::vector<Region> bounds;
        bool local{};
    };
    // Only use this when capture keys, document generation and materials'
    // coverage inputs agree. Work on a box of entire blocks. Every draw
    // intersecting those blocks participates in the original stable resolve.
    RefreshRegion Refresh(std::span<const PreparedDraw> draws,const FrameCamera& camera,
                          const FrameSubmissionDesc& desc)const{
        RefreshRegion result;
        const auto& n=grid.dimensions;
        result.extent={n[0],n[1],n[2]};
        if(!grid.limits.w || surfaceColors.size()!=colorWork.size())return result;
        const auto domain=Domain(draws,camera,desc,result.bounds,true);
        if(!domain || domain->dimensions!=n || domain->world!=grid.world ||
           colorWork.size()!=colorWords*result.bounds.size())return result;
        const auto pitch=grid.world.w;
        const auto base=glm::vec3(grid.world)-pitch*((stride/2+.5f)/stride);
        glm::vec3 lo(result.extent),hi(-1.f);
        for(size_t i=0;i<result.bounds.size();++i){
            auto& b=result.bounds[i];
            // Dilate for raster rounding and conservative mesh extents.
            const auto pad=.0001f*(1.f+glm::abs(b.lo)+glm::abs(b.hi)+glm::abs(base));
            b.lo=glm::floor((b.lo-pad-base)/pitch)-1.f;
            b.hi=glm::floor((b.hi+pad-base)/pitch)+1.f;
            const auto index=colorWords*i;
            if(std::equal(colorWork.data()+index,colorWork.data()+index+colorWords,
                          surfaceColors.data()+index))continue;
            lo=glm::min(lo,b.lo);
            hi=glm::max(hi,b.hi);
        }
        lo=glm::max(lo,glm::vec3(0.f));
        hi=glm::min(hi,glm::vec3(result.extent)-1.f);
        if(!glm::all(glm::lessThanEqual(lo,hi)))return result;
        const auto extent=glm::uvec3(hi-lo+1.f);
        if(extent==result.extent)return result;
        result.first=glm::uvec3(lo);
        result.extent=extent;
        result.local=true;
        return result;
    }
    std::expected<void,SubmissionError> Surface(const PreparedDraw& d,const Batch& batch,FrameSubmissionStats& stats){
        const auto& m=d.resources->Material();
        const auto sample=Parameters(d,batch);
        unsigned channel=sample.flags>>8;
        const auto slots=m.Source()->Declaration()->Textures();
        for(size_t i=0;i<slots.size();++i){
            const auto& t=m.Textures()[i];
            if(!t.texture)continue;
            const auto& key=slots[i].declaration.name;
            if(key!="albedoMap" && key!="metallicMap")continue;
            const auto unit=key=="albedoMap"?0u:1u;
            if(unit && Asset::AssetDetail::TextureBackend::Split(*t.texture)){
                if(auto r=BindTexture(Asset::TextureView(t.texture),unit,channel);!r)
                    return std::unexpected(SubmissionError{"bounce metal",r.error()});
                channel=0;
            }else if(auto r=BindTexture(Asset::TextureView(t.texture),unit);!r)
                return std::unexpected(SubmissionError{"bounce material",r.error()});
            if(auto r=t.sampler->Bind(unit);!r)
                return std::unexpected(SubmissionError{"bounce sampler",r.error()});
        }
        SetUniform(raster,"u_model",d.draw->worldTransform);
        SetUniform(raster,"flags",(sample.flags&255u)|(channel<<8));
        glUniform4fv(Location(raster,"tint"),1,glm::value_ptr(sample.tint));
        glUniform4fv(Location(raster,"dielectricMetal"),1,glm::value_ptr(sample.factors));
        glUniform4fv(Location(raster,"sampling"),1,glm::value_ptr(sample.sampling));
        if(auto result=d.resources->Mesh()->DrawSubmeshInstanced(d.submesh,3,MeshPrimitive::Triangles);!result)
            return std::unexpected(SubmissionError{"local bounce surfaces",result.error()});
        ++stats.submittedDrawCalls;++stats.instancedDrawCalls;
        stats.submittedInstances+=3;stats.submittedTriangles+=d.draw->submesh.elementCount;
        PassTiming::Submitted(3,1);
        return {};
    }
    std::expected<bool,SubmissionError> Prepare(std::span<const PreparedDraw> draws,const Batch& batch,
             const FrameCamera& camera,const FrameSubmissionDesc& desc,const RenderBackend::ViewLightData& all,
             size_t maxBlock,FrameSubmissionStats& stats){
        const std::span<const Source> emitters=all.records->packed;
        refusal=nullptr;
        if(emitters.empty())return Unavailable("No eligible analytic lights.");
        if(emitters.size()>MaxFrameLights)return Unavailable("The analytic light count exceeds the field limit.");
        if(std::ranges::any_of(emitters,[](const Source& s){return s.meta[1]!=~0u;}))
            return Unavailable("Layer-restricted lights cannot populate this field.");
        if(!Inputs(draws,batch,camera,desc))return false;
        PollStatus();
        bool fresh=prior!=work;
        if(!fresh)retryAt=blockedLive=0;
        if(retryAt && SDL_GetTicks64()<retryAt && GpuMemoryCharge::Usage().live>=blockedLive)
            return Unavailable("GPU headroom unavailable. Retrying after retirement or a pressure change.");
        bool repaint=false;
        if(fresh){
            CaptureKey(draws,batch,camera,desc);
            if(!prior.empty() && !incomplete && captured==captureWork){
                if(surfaceColors==colorWork){
                    // Keep work current for a simultaneous light edit.
                    prior=work;
                    fresh=false;
                }else if(!pending && replayStart){
                    repaint=true;
                    fresh=false;
                }
            }
        }
        unsigned reuseVisibility=0u;
        if(incomplete && !fresh)return Unavailable("The surface pool or GPU generation status is incomplete.");
        const float farEdge=(std::numeric_limits<float>::max)();
        glm::vec3 dirtyMin(farEdge),dirtyMax(-farEdge);
        auto include=[&](const Source& s){
            if((s.meta[0]&255u)==0u){dirtyMin=glm::vec3(-farEdge);dirtyMax=glm::vec3(farEdge);return;}
            const auto& r=s.positionRange;
            const glm::vec3 p{r[0],r[1],r[2]};
            dirtyMin=glm::min(dirtyMin,p-r[3]);dirtyMax=glm::max(dirtyMax,p+r[3]);
        };
        std::vector<unsigned> pages;
        if(fresh){
            std::vector<Region> regions;
            auto domain=Domain(draws,camera,desc,regions);
            if(!domain)return Unavailable("Scene bounds are unavailable or exceed the field limit.");
            pages=Pages(*domain,regions);
            if(pages.empty() || domain->limits.z==0.f)return Unavailable("No active field pages.");
            const auto ready=Allocate(*domain,maxBlock);
            if(!ready)return std::unexpected(ready.error());
            if(!*ready)return false;
            grid=*domain;
            dirtyMin=glm::vec3(-farEdge);dirtyMax=glm::vec3(farEdge);
        }else{
            // Union old and new influence, including removed lights. A
            // reordered list is safe, even when the dirty set is larger.
            unsigned bit=1u,oldBit=1u;
            for(size_t i=0;i<std::max(emitters.size(),previousLights.size());++i){
                if(i<emitters.size() && i<previousLights.size()){
                    const auto& a=emitters[i];
                    const auto& b=previousLights[i];
                    const bool sameShape=a.positionRange==b.positionRange &&
                        a.directionOuterCos==b.directionOuterCos && a.meta==b.meta;
                    const bool casts=(a.meta[0]&256u)!=0u;
                    const bool sameSlot=!casts || bit==oldBit;
                    if(casts && sameShape && sameSlot)reuseVisibility|=bit;
                    if(casts)bit<<=1u;
                    if(b.meta[0]&256u)oldBit<<=1u;
                    if(sameShape && sameSlot && a.radianceInnerCos==b.radianceInnerCos)continue;
                }
                if(i<emitters.size())include(emitters[i]);
                if(i<previousLights.size())include(previousLights[i]);
            }
            if(repaint){
                dirtyMin=glm::vec3(-farEdge);dirtyMax=glm::vec3(farEdge);
            }else if(dirtyMin.x>dirtyMax.x)return true;
        }
        prior.clear();
        const auto& g=grid;
        const auto& n=g.dimensions;
        const auto width=g.world.w/float(stride);
        ProjectedReplay::Keep<2,2> inputs;
        ProjectedReplay::Keep<6,2> field;
        glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
        // The private copy carries one bit per shadow owner. Later owners
        // are always traced. The main pass light packet is never changed.
        static_assert(MaxFrameLights<=256);
        std::array<Source,MaxFrameLights> local;
        unsigned bit=1u;
        for(size_t i=0;i<emitters.size();++i){
            auto& s=local[i];
            s=emitters[i];
            s.meta[3]=(s.meta[0]&256u)?bit:0u;
            if(s.meta[3])bit<<=1u;
        }
        glNamedBufferSubData(sources,tableBytes,emitters.size_bytes(),local.data());
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,2,sources);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,3,voxels);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,6,probes);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,7,statusBuffer);

        const auto refresh=repaint?Refresh(draws,camera,desc):RefreshRegion{};
        auto dispatch=[&](int phase){
            SetUniform(integrate,"phase",phase);
            if(phase==0)glDispatchCompute(2*rays/32,1,1);
            else if(phase==8)glDispatchCompute(1,1,1);
            else if(phase==1)glDispatchCompute(n[0],n[1],n[2]);
            else if(phase==7){
                glUniform3uiv(Location(integrate,"replayOrigin"),1,glm::value_ptr(refresh.first));
                glDispatchCompute(refresh.extent.x,refresh.extent.y,refresh.extent.z);
            }
            else{
                const auto count=unsigned(g.limits.z);
                const unsigned rows=std::min(count,512u);
                glDispatchCompute(8,rows,(count+rows-1)/rows);
            }
            glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        };
        if(fresh || repaint){
            auto edge=stride*std::max({n[0],n[1],n[2]});
            // Only masked materials project into half-width subcells.
            if(hasCutouts && edge<=1024u)edge*=2u;
            const auto lo=glm::vec3(g.world)-width*(stride/2+.5f);
            GLuint zero{};
            if(fresh){
                glNamedBufferSubData(probes,0,sizeof(g),&g);
                glNamedBufferSubData(probes,sizeof(g),pages.size()*sizeof(unsigned),pages.data());
                glClearNamedBufferSubData(voxels,GL_R32UI,0,sizeof(Counts)+20*g.Count(),GL_RED_INTEGER,GL_UNSIGNED_INT,&zero);
            }else{
                glClearNamedBufferSubData(voxels,GL_R32UI,0,sizeof(GLuint),GL_RED_INTEGER,GL_UNSIGNED_INT,&zero);
                glClearNamedBufferSubData(voxels,GL_R32UI,sizeof(Counts)+4ull*replayStart,
                    4ull*g.Count(),GL_RED_INTEGER,GL_UNSIGNED_INT,&zero);
            }
            auto& state=State::Get();
            state.Framebuffer(GL_DRAW_FRAMEBUFFER,target);
            RenderPassDesc pass{};
            pass.viewport={0,0,edge,edge};
            RenderBackend::ApplyPassState(state,pass);
            BindProgram(raster);
            glUniform2ui(Location(raster,"materialReplay"),repaint?replayStart:0u,repaint?replayLimit:0u);
            SetUniform(raster,"albedoMap",0);SetUniform(raster,"metallicMap",1);
            glUniform4f(Location(raster,"volume"),lo.x,lo.y,lo.z,1.f/width);
            glUniform3i(Location(raster,"size"),stride*n[0],stride*n[1],stride*n[2]);
            glUniform1f(Location(raster,"pixelScale"),2.f/edge);
            std::size_t index=0;
            for(const auto& d:draws){
                if(d.role->kind!=SceneMaterialKind::Lit || !ForwardReflections::Included(d,camera,desc))continue;
                if(refresh.local){
                    const auto& box=refresh.bounds[index++];
                    if(glm::any(glm::lessThan(box.hi,glm::vec3(refresh.first))) ||
                       glm::any(glm::greaterThanEqual(box.lo,glm::vec3(refresh.first+refresh.extent))))continue;
                }
                if(auto r=Surface(d,batch,stats);!r)return std::unexpected(r.error());
            }
            glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
            BindProgram(integrate);
            glUniform2ui(Location(integrate,"materialReplay"),repaint?replayStart:0u,repaint?replayLimit:0u);
            if(fresh)dispatch(0); // Translated ray spans.
            dispatch(fresh?1:7); // Compact or refresh surface records.
            ForgetStatus();
            incomplete=false;
        }else BindProgram(integrate);
        SetUniform(integrate,"reuseVisibility",reuseVisibility);
        SetUniform(integrate,"sourceCount",int(emitters.size()));
        dirtyMin-=width;dirtyMax+=width;
        glUniform3fv(Location(integrate,"dirtyMinimum"),1,glm::value_ptr(dirtyMin));
        glUniform3fv(Location(integrate,"dirtyMaximum"),1,glm::value_ptr(dirtyMax));
        dispatch(2); // Evaluate current analytic lighting on dirty surfaces.
        dispatch(fresh?3:4); // Compute the complete current first transfer.
        dispatch(5); // Scatter that transfer once at the actual hit surfaces.
        dispatch(6); // Integrate both orders, without temporal feedback.
        if(fresh || repaint){
            // The compute shader disables an incomplete generation before
            // shading. Inspect its status only after the GPU signals completion.
            // Do not copy out of a busy surface store. On some drivers
            // even a small buffer copy waits for all preceding dispatches.
            dispatch(8);
            updatingMaterial=repaint;
            pending=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
            if(!pending)return Error("local bounce status",Code::Driver);
        }
        if(glGetError()!=GL_NO_ERROR)return Error("local bounce generation",Code::Driver);
        if(fresh)captured.swap(captureWork);
        if(fresh || repaint)surfaceColors.swap(colorWork);
        previousLights.assign(emitters.begin(),emitters.end());
        prior.swap(work);
        return true;
    }
} localBounce;
