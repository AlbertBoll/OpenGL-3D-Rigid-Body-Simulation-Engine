// Included inside FrameSubmission::Storage. Optional for complete, static,
// UV-mapped receivers. Never owns a second copy of mesh or texture payloads.
struct CompactVisibility {
    using Backend=Asset::AssetDetail::TextureBackend;
    struct alignas(16) Row {
        glm::mat4 model;
        glm::uvec4 range;
        GLuint64 vertices{},indices{},base{},normal{},metallic{},roughness{},emission{},reserved{};
        glm::vec4 albedo{},dielectric{},radiance{},factors{};
        glm::uvec4 flags{};
    };
    static_assert(sizeof(Row)==224 && offsetof(Row,albedo)==144);
    struct Input {
        MeshView mesh;
        int first;
        SceneObjectRow object;
        std::vector<ResolvedMaterialTexture> textures;
    };
    std::vector<Input> inputs;
    std::vector<GLuint> views;
    std::vector<GLuint64> handles;
    std::map<std::pair<GLuint,GLenum>,GLuint64> buffers;
    std::map<std::pair<GLuint,GLuint>,GLuint64> maps;
    Shader opaque,masked,material,reflection,lighting;
    bool compactLight{};
    Shader claim,fill,refine;
    GLuint incident{};
    // Dedicate some cache space to reflected visibility and radiance.
    // Only the number of reusable incident records changes. Preserve both
    // 16-byte lists, all eight lobes, and the 32-byte stream per 4x lane.
    static constexpr unsigned fullSlots=3u<<19,localSlots=fullSlots/2,refills=fullSlots/8;
    // The low 21 bits of a stream entry address a completed incident
    // record. The remaining bits carry the pixel, mask and contact index.
    static constexpr unsigned maxSlots=1u<<21,sharedBits=18,sharedSlots=1u<<sharedBits;
    unsigned incidentSlots=fullSlots;
    bool Expanded() const {return local && incidentSlots>localSlots;}
    static constexpr unsigned span=128,localSpan=96,narrowSpan=64;
    static_assert(localSpan%8==0 && narrowSpan%8==0 && narrowSpan<localSpan && localSpan<=span);
    unsigned hybridSpan{}; // Selected once per generation. Zero for non-hybrid storage.
    static_assert(sharedSlots<localSlots && localSlots<fullSlots && fullSlots<=maxSlots && refills%64==0);
    static constexpr std::uint64_t CacheBytes(unsigned h,unsigned localWidth=0,unsigned slots=fullSlots){
        return 32ull+72ull*slots+32ull*refills+128ull*(localWidth?localWidth:span)*h;
    }
    GLuint winner{},records{},table{},buckets{};
    GLsync lastUse{};
    unsigned width{},height{},rate{};
    GLint maxBufferTexels{};
    GpuMemoryCharge memory;
#include "CompactReflections.inl"
    ~CompactVisibility(){
        // Only a generation change, resize or teardown waits. Keep the leases
        // and charge through the last GPU access to any resident handle.
        if(lastUse){
            const auto result=glClientWaitSync(lastUse,GL_SYNC_FLUSH_COMMANDS_BIT,GL_TIMEOUT_IGNORED);
            if(result!=GL_CONDITION_SATISFIED && result!=GL_ALREADY_SIGNALED)glFinish();
            glDeleteSync(lastUse);
        }
        for(auto handle:handles)glMakeTextureHandleNonResidentARB(handle);
        glDeleteTextures(GLsizei(views.size()),views.data());
        glDeleteTextures(1,&winner);
        glDeleteTextures(1,&records);
        glDeleteBuffers(1,&table);
        glDeleteBuffers(1,&buckets);
        glDeleteBuffers(1,&incident);
        if(memory.Bytes())Log::GetCoreLogger()->info("Compact visibility retired {} bytes, {} handles",memory.Bytes(),handles.size());
    }
    static bool Requested(bool preferCompact){
        static const bool enabled=[]{
            const char* value=SDL_getenv("GENGINE_COMPACT_VISIBILITY");
            return value && std::string_view(value)=="1";
        }();
        return (preferCompact || enabled) && GLAD_GL_ARB_bindless_texture && GLAD_GL_NV_gpu_shader5;
    }
    bool Matches(std::span<const PreparedDraw> draws,const SceneResident& scene) const {
        if(draws.size()!=inputs.size())return false;
        for(size_t j=0;j<draws.size();++j){
            const auto& d=draws[j];
            const auto& in=inputs[j];
            if(!d.sceneSlot || d.lightmapFirst!=in.first || d.resources->Mesh().Get()!=in.mesh.Get() ||
                scene.rows[d.sceneSlot]!=in.object)return false;
            auto now=d.resources->Material().Textures();
            if(now.size()!=in.textures.size())return false;
            for(size_t k=0;k<now.size();++k)
                if(now[k].texture.Get()!=in.textures[k].texture.Get() ||
                   now[k].sampler.Get()!=in.textures[k].sampler.Get())return false;
        }
        return true;
    }
    GLuint64 Resident(GLuint64 handle){
        if(!handle || glGetError()!=GL_NO_ERROR)return 0;
        if(glIsTextureHandleResidentARB(handle))return 0;
        glMakeTextureHandleResidentARB(handle);
        if(glGetError()!=GL_NO_ERROR)return 0;
        handles.push_back(handle);
        return handle;
    }
    GLuint64 Buffer(GLuint name,GLenum format){
        auto& handle=buffers[{name,format}];
        if(!handle){
            // A texture buffer may silently expose only a prefix of a larger arena.
            GLint64 bytes{};
            glGetNamedBufferParameteri64v(name,GL_BUFFER_SIZE,&bytes);
            if(bytes<=0 || bytes/(format==GL_R16UI?2:4)>maxBufferTexels)return 0;
            auto& alias=views.emplace_back();
            glCreateTextures(GL_TEXTURE_BUFFER,1,&alias);
            glTextureBuffer(alias,format,name);
            handle=Resident(glGetTextureHandleARB(alias));
        }
        return handle;
    }
    GLuint64 Texture(GLuint source,const Asset::SamplerView& sampler){
        if(!source || !sampler || !sampler->Bind(0))return 0;
        GLint policy=0;
        glGetIntegeri_v(GL_SAMPLER_BINDING,0,&policy);
        if(!policy)return 0;
        auto& handle=maps[{source,GLuint(policy)}];
        if(!handle){
            // Getting a bindless handle freezes texture parameters. Use
            // a private view, retaining the published swizzle and mip chain.
            GLint format{},levels{},swizzle[4]{};
            glGetTextureLevelParameteriv(source,0,GL_TEXTURE_INTERNAL_FORMAT,&format);
            glGetTextureParameteriv(source,GL_TEXTURE_IMMUTABLE_LEVELS,&levels);
            glGetTextureParameteriv(source,GL_TEXTURE_SWIZZLE_RGBA,swizzle);
            // Staged scalar and constant images may use glTexImage. Their
            // published sampling state, like the sampler, is immutable for
            // the registry generation. No texture view can alias these.
            if(!levels){
                handle=Resident(glGetTextureSamplerHandleARB(source,policy));
                return handle;
            }
            auto& alias=views.emplace_back();
            glGenTextures(1,&alias);
            glTextureView(alias,GL_TEXTURE_2D,source,format,0,levels,0,1);
            glTextureParameteriv(alias,GL_TEXTURE_SWIZZLE_RGBA,swizzle);
            handle=Resident(glGetTextureSamplerHandleARB(alias,policy));
        }
        return handle;
    }
    static bool Supports(const PreparedDraw& d,const RenderBackend::MaterialBatch& batch){
        if(!d.sceneSlot || d.lightmapFirst<0 || d.lightmapFirst>=int(HighFidelityLighting::MaskAddress) ||
           d.lightmapCells || !d.draw->submesh.elementCount || d.draw->submesh.elementCount%3 ||
           !d.role->typedMaterial || d.role->kind!=SceneMaterialKind::Lit)return false;
        const auto& m=d.resources->Material();
        const auto& pipeline=m.Pipeline();
        if(pipeline.Alpha()==AlphaMode::Transparent || !pipeline.Depth().write ||
           pipeline.Depth().compare!=DepthCompare::Less || pipeline.Blend().enabled)return false;
        const auto layout=d.resources->Mesh()->Layout();
        if(layout.strideBytes!=56 || layout.attributes.size()!=5)return false;
        constexpr unsigned offsets[]{0,24,12,32,44};
        for(const auto& a:layout.attributes)
            if(a.slot>=5 || a.scalar!=VertexScalarFormat::Float32 || a.offsetBytes!=offsets[a.slot] ||
                a.components!=(a.slot==1?2:3))return false;
        const auto* header=batch.words.get()+4*batch.offsets[d.draw->resources];
        return header[8]==0 && (!(header[7]&2u) || (header[7]&64u));
    }
    bool Populate(Row& row,const PreparedDraw& d,const RenderBackend::MaterialBatch& batch){
        const auto& range=d.sceneRange;
        GLint vertex=0,index=0;
        glGetVertexArrayIndexediv(range.vao,0,GL_VERTEX_BINDING_BUFFER,&vertex);
        glGetVertexArrayiv(range.vao,GL_ELEMENT_ARRAY_BUFFER_BINDING,&index);
        if(!vertex || !index || range.baseVertex<0 ||
           (range.type!=GL_UNSIGNED_SHORT && range.type!=GL_UNSIGNED_INT))return false;
        row.vertices=Buffer(vertex,GL_R32F);
        row.indices=Buffer(index,range.type==GL_UNSIGNED_SHORT?GL_R16UI:GL_R32UI);
        if(!row.vertices || !row.indices)return false;
        row.model=d.draw->worldTransform;
        const auto& sub=d.draw->submesh;
        row.range={unsigned(d.lightmapFirst),unsigned(d.lightmapFirst+sub.elementCount/3),
                   unsigned(range.firstIndex+sub.firstElement),unsigned(range.baseVertex)};
        const auto& mat=d.resources->Material();
        const auto& decl=*mat.Source()->Declaration();
        const auto* header=batch.words.get()+4*batch.offsets[d.draw->resources];
        const auto value=[](unsigned x){return std::bit_cast<float>(x);};
        row.factors={value(header[4]),value(header[5]),0,0};
        row.flags={header[7],0,header[0],0};
        auto params=decl.Parameters();
        unsigned fields=0;
        int convention=0;
        float metallicFactor{},roughnessScale{};
        for(size_t i=0;i<params.size();++i){
            const auto& name=params[i].declaration.name;
            const auto* word=mat.PackedWords().data()+mat.Parameters()[i].wordOffset;
            auto rgb=[&]{return glm::vec4(value(word[0]),value(word[1]),value(word[2]),0.f);};
            // The compact mesh-emission kernel has no sheet or post-filter lanes.
            if(name=="workingSheet" && value(*word)!=0.f)return false;
            if(name=="baseColor"){row.albedo=rgb();fields|=1;}
            if(name=="metalness"){row.dielectric=rgb();fields|=2;}
            if(name=="emissive"){row.radiance=rgb();fields|=4;}
            if(name=="normalStrength"){row.factors.z=value(*word);fields|=8;}
            if(name=="normalConvention"){convention=int(*word);fields|=16;}
            if(name=="materialChannels"){row.flags.y=*word;fields|=32;}
            if(name=="metallicFactor"){metallicFactor=value(*word);fields|=64;}
            if(name=="roughnessScale"){roughnessScale=value(*word);fields|=128;}
        }
        if(fields!=255)return false;
        row.albedo.w=metallicFactor;
        row.dielectric.w=roughnessScale;
        row.factors.w=convention==0?-row.factors.z:row.factors.z;
        auto slots=decl.Textures();
        for(size_t i=0;i<slots.size();++i){
            const auto& slot=slots[i].declaration.name;
            const auto& t=mat.Textures()[i];
            if(!t.texture || slot=="aoMap")continue;
            auto* handle=slot=="albedoMap"?&row.base:slot=="normalMap"?&row.normal:
                slot=="metallicMap"?&row.metallic:slot=="roughnessMap"?&row.roughness:
                slot=="emissiveMap"?&row.emission:nullptr;
            if(!handle)return false;
            const bool scalar=handle==&row.metallic || handle==&row.roughness;
            GLuint name=0;
            if((row.flags.x&256u) && handle!=&row.emission){
                if(scalar)continue;
                name=Backend::PlaneName(*t.texture,0);
            }else if(scalar && Backend::Split(*t.texture)){
                unsigned channel=(row.flags.y>>(handle==&row.metallic?0:2))&3u;
                name=Backend::ScalarName(Asset::TextureView(t.texture),channel).value_or(0);
            }else name=Backend::Name(Asset::TextureView(t.texture)).value_or(0);
            *handle=Texture(name,t.sampler);
            if(!*handle){
                Log::GetCoreLogger()->warn("Compact texture unavailable {} name {}",slot,name);
                return false;
            }
        }
        return true;
    }
    static bool UseCompactLight(bool preferCompact,unsigned samples,unsigned height,GLint64& limit,unsigned& sites){
        const char* value=SDL_getenv("GENGINE_COMPACT_LIGHTING");
        // A packed stripe location has seven x bits and eleven y bits.
        if((!preferCompact && (!value || std::string_view(value)!="1")) || samples!=4 || height>2048)return false;
        if(!GLAD_GL_KHR_shader_subgroup)return false;
        GLint stages{},features{},size{};
        glGetIntegerv(GL_SUBGROUP_SUPPORTED_STAGES_KHR,&stages);
        glGetIntegerv(GL_SUBGROUP_SUPPORTED_FEATURES_KHR,&features);
        glGetIntegerv(GL_SUBGROUP_SIZE_KHR,&size);
        constexpr int required=GL_SUBGROUP_FEATURE_SHUFFLE_BIT_KHR|GL_SUBGROUP_FEATURE_BALLOT_BIT_KHR;
        if(!(stages&GL_COMPUTE_SHADER_BIT) || (features&required)!=required || size!=32)return false;
        glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE,&limit);
        if(limit<GLint64(CacheBytes(height,narrowSpan,localSlots)))return false;
        // Once per authenticated generation, after first-use admission. Only
        // specialize the VDC3 byte stream. Other layouts keep the original kernel.
        GLint buffer{};
        glGetIntegeri_v(GL_SHADER_STORAGE_BUFFER_BINDING,HighFidelityLighting::Geometry,&buffer);
        if(!buffer)return false;
        GLuint header[16]{},tag{};
        glGetNamedBufferSubData(buffer,0,sizeof(header),header);
        const auto extra=header[14]+8ull*header[8];
        if(header[1]!=4 || header[8]>=255 || extra>=header[10])return false;
        sites=header[7];
        glGetNamedBufferSubData(buffer,4*extra,sizeof(tag),&tag);
        return tag==0x33434456u;
    }
    // The installed reference stays unmodified. Every consumer uses the
    // same compute specialization for surface addressing and coverage.
    static SceneShaders::Recipe Transport(unsigned samples,bool rays,const char* kernel=nullptr,unsigned localWidth=0,
                                          unsigned slots=fullSlots){
        auto defs=std::format("#define GENGINE_MESH_COMPUTE 1\n#define COVERAGE {}\n",samples);
        if(rays)defs+="#define GENGINE_REFLECTION_PASS 1\n";
        if(kernel)defs+=std::format("#define {} 1\n#define CACHE_SLOTS {}u\n#define CACHE_REFILLS {}u\n",
                                    kernel,rays && localWidth?localSlots:slots,refills);
        if(kernel && !rays){
            defs+=std::format("#define CACHE_SHARED_BITS {}u\n",sharedBits);
            if(localWidth && slots>localSlots)defs+="#define GE_WIDE_CACHE 1\n";
        }
        if(localWidth)defs+=std::format("#define GE_LOCAL_REFLECTIONS 1\n#define RECORD_LAYERS 6\n#define CACHE_WIDTH {}u\n",localWidth);
        const auto file=kernel?(rays?"compact_reflection.comp":"compact_lighting.comp"):SceneShaders::Surface;
        return SceneShaders::Files(kernel?kernel:"compact transport",{{Asset::COMPUTE,file}},
            samples*2+unsigned(rays),defs,[samples,kernel](auto,std::string& text){
                using RenderBackend::ReplaceAll;
                if(kernel)ReplaceAll(text,"#version 450 core","// Included surface kernel");
                if(kernel)ReplaceAll(text,"// FRAME_BLOCK",RenderBackend::FrameBlock);
                ReplaceAll(text,"const int samples=4;","const int samples=COVERAGE;");
                for(int plane=0;plane<7;++plane)
                    ReplaceAll(text,std::format("meSamples,ivec3(meLocal,{}),meLane",plane),
                        std::format("meSamples,ivec3(meLocal,7*meLane+{})",plane));
                ReplaceAll(text,"image2DMSArray meSamples","image2DArray meSamples");
                if(samples==1){
                    ReplaceAll(text,"image2DMS meResult","image2D meResult");
                    ReplaceAll(text,"imageStore(meResult,target,meLane,","imageStore(meResult,target,");
                }
            });
    }
    std::expected<bool,SubmissionError> Prepare(unsigned w,unsigned h,unsigned samples,bool preferCompact,
            std::span<const PreparedDraw> draws,const SceneResident& scene,const RenderBackend::MaterialBatch& batch,
            bool allowExpansion,FrameSubmissionDesc::OpeningPrograms* opening){
        width=w;height=h;rate=samples;
        glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE,&maxBufferTexels);
        if(samples>1){
            GLint counts[16]{};
            glGetInternalformativ(GL_TEXTURE_2D_MULTISAMPLE,GL_R32UI,GL_SAMPLES,16,counts);
            if(std::ranges::find(counts,GLint(rate))==std::end(counts))return false;
        }
        if(!std::ranges::all_of(draws,[&](const auto& d){return Supports(d,batch);}))return false;
        std::vector<const PreparedDraw*> sorted;
        for(auto& d:draws)sorted.push_back(&d);
        std::ranges::sort(sorted,{},&PreparedDraw::lightmapFirst);
        std::uint64_t triangles=0;
        for(auto* d:sorted){
            if(triangles!=unsigned(d->lightmapFirst))return false;
            triangles+=d->draw->submesh.elementCount/3;
        }
        if(!triangles || triangles>HighFidelityLighting::MaskAddress)return false;
        const auto groups=(triangles+63)/64;
        const auto common=4ull*w*h*rate+sizeof(Row)*draws.size()+groups*4;
        auto bytes=common+112ull*span*h*rate;
        if(!EmissiveReplay::Fits(bytes))return false;
        GLint64 limit{};
        unsigned sites=0;
        const bool canLight=UseCompactLight(preferCompact,rate,h,limit,sites);
        // The local path recycles the emission plane after shading. No
        // parallel secondary image or second scene acceleration store.
        if(canLight && CompactReflections::Requested(preferCompact,draws.size(),triangles)){
            const auto growth=CompactReflections::Storage(draws.size(),w,h,unsigned(groups));
            // Keep the native targets, samples, cache capacity and driver
            // allowance. A narrower scratch stripe can avoid the larger
            // non-hybrid allocation when the regular stripe just misses.
            for(unsigned stripe:{localSpan,narrowSpan}){
                const auto cache=CacheBytes(h,stripe,localSlots);
                const auto total=common+96ull*stripe*h*rate+growth+cache;
                if(limit<GLint64(cache) || !EmissiveReplay::Fits(total+CompactReflections::driverRoom))continue;
                local=std::make_unique<CompactReflections>();
                hybridSpan=stripe;
                compactLight=true;
                bytes=total;
                incidentSlots=localSlots;
                // Expand only after the normal 96-column path fits. Keep
                // the 64-column pressure fallback and both admission margins.
                const auto demand=std::min<std::uint64_t>({1ull*w*h,sites,maxSlots});
                if(allowExpansion && stripe==localSpan && demand>localSlots){
                    const auto n=std::bit_ceil(static_cast<unsigned>(demand));
                    const auto larger=CacheBytes(h,stripe,n);
                    const auto cost=total-cache+larger;
                    if(limit>=GLint64(larger) && EmissiveReplay::Fits(cost+CompactReflections::driverRoom)){
                        bytes=cost;
                        incidentSlots=n;
                    }
                }
                break;
            }
        }
        if(!local && canLight && limit>=GLint64(CacheBytes(h)) && EmissiveReplay::Fits(bytes+CacheBytes(h))){
            compactLight=true;
            bytes+=CacheBytes(h);
        }
        const unsigned planes=local?6:7;
        auto m=SceneShaders::Files("compact material",{{Asset::COMPUTE,"compact_material.comp"}},rate,
            std::format("#define COVERAGE {}\n#define RECORD_LAYERS {}\n",rate,planes),
            [](auto,std::string& text){RenderBackend::ReplaceAll(text,"// FRAME_BLOCK",RenderBackend::FrameBlock);});
        // Discover only the specialization selected by this verified field,
        // draw set, device, extent and pressure sample. No leases or GL
        // destinations enter the generation. Recheck the plan on retry.
        std::vector<SceneShaders::Recipe> requests;
        std::vector<Shader*> destinations;
        auto add=[&](Shader& dest,SceneShaders::Recipe recipe,bool dispatch=false){
            recipe.replay=true;
            recipe.prepareDispatch=dispatch;
            requests.push_back(std::move(recipe));
            destinations.push_back(&dest);
        };
        add(opaque,VisibilityRecipe(VisibilityRaster::Opaque));
        add(masked,VisibilityRecipe(VisibilityRaster::Masked));
        add(material,std::move(m),true);
        // Local reflection samples two resident handles supplied only on
        // the real view. Do not issue a dummy dispatch with unbound handles.
        add(reflection,Transport(rate,true,local?"GE_REFLECT":nullptr,hybridSpan),!local);
        add(lighting,Transport(rate,false,compactLight?"GE_SHADE":nullptr,hybridSpan,incidentSlots),true);
        if(compactLight){
            for(auto [dest,kernel]:{std::pair{&claim,"GE_CLAIM"},std::pair{&fill,"GE_FILL"},std::pair{&refine,"GE_REFINE"}}){
                add(*dest,Transport(rate,false,kernel,hybridSpan,incidentSlots),true);
            }
        }
        if(local){
            for(auto [dest,kernel]:{std::pair{&local->survey,"GE_REGIONS"},std::pair{&local->capture,"GE_CAPTURE"},
                                    std::pair{&local->filter,"GE_FILTER"},std::pair{&local->bounds,"GE_BOUNDS"},
                                    std::pair{&local->classify,"GE_CLASSIFY"},std::pair{&local->selectView,"GE_SELECT"},
                                    std::pair{&local->cull,"GE_CULL"},std::pair{&local->pack,"GE_PACK"}}){
                add(*dest,Transport(rate,true,kernel,hybridSpan),true);
            }
            add(local->project,SceneShaders::Files("planar visibility",
                {{Asset::VERTEX,"compact_planar.vert"},{Asset::FRAGMENT,"compact_planar.frag"}}));
        }
        if(opening){
            OpeningTrace::Scope timer{"compact-programs"};
            auto ready=SceneShaders::Prepare(requests,destinations);
            if(!ready)opening->failure=ready.error().log;
            if(!ready || !*ready){
                opening->pending=true;
                return false;
            }
        }
        else for(size_t i=0;i<requests.size();++i){
            auto shader=SceneShaders::Create(requests[i]);
            if(!shader)return std::unexpected(SubmissionError{requests[i].label,shader.error()});
            *destinations[i]=std::move(*shader);
        }
        OpeningTrace::Scope stores{"compact-residency"};
        const auto room=GpuMemoryCharge::Forecast();
        if(!EmissiveReplay::Fits(bytes+(local?CompactReflections::driverRoom:0)) ||
           !memory.Resize(GpuMemoryKind::Submission,bytes))return false;
        Log::GetCoreLogger()->info("Compact admission {} bytes, available {} above reserve {}",
                                   bytes,room.available,room.reserve);
        std::vector<Row> rows(draws.size());
        std::vector<GLuint> directory(groups);
        handles.reserve(7*draws.size());
        views.reserve(7*draws.size());
        for(size_t i=0;i<draws.size();++i){
            const auto& d=draws[i];
            auto textures=d.resources->Material().Textures();
            inputs.push_back({d.resources->Mesh(),d.lightmapFirst,scene.rows[d.sceneSlot],
                              {textures.begin(),textures.end()}});
            if(!Populate(rows[i],*sorted[i],batch)){
                Log::GetCoreLogger()->warn("Compact view unavailable at row {} GL {}",i,glGetError());
                return false;
            }
        }
        for(unsigned block=0,j=0;block<groups;++block){
            while(rows[j].range.y<=block*64)++j;
            directory[block]=j;
        }
        glCreateBuffers(1,&table);
        glNamedBufferStorage(table,rows.size()*sizeof(Row),rows.data(),0);
        glCreateBuffers(1,&buckets);
        glNamedBufferStorage(buckets,directory.size()*sizeof(GLuint),directory.data(),0);
        glCreateTextures(rate==1?GL_TEXTURE_2D:GL_TEXTURE_2D_MULTISAMPLE,1,&winner);
        if(rate==1)glTextureStorage2D(winner,1,GL_R32UI,width,height);
        else glTextureStorage2DMultisample(winner,rate,GL_R32UI,width,height,GL_TRUE);
        glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&records);
        glTextureStorage3D(records,1,GL_RGBA32F,local?hybridSpan:span,height,planes*rate);
        if(compactLight){
            glCreateBuffers(1,&incident);
            glNamedBufferStorage(incident,CacheBytes(h,hybridSpan,incidentSlots),nullptr,0);
            glClearNamedBufferData(incident,GL_R32UI,GL_RED_INTEGER,GL_UNSIGNED_INT,nullptr);
        }
        if(local){
            if(!local->Allocate(draws.size(),w,h,unsigned(groups)))return Error("reflection storage",Code::Driver);
            local->sampler=Resident(glGetTextureHandleARB(local->atlas));
            local->visibility=Resident(glGetTextureHandleARB(local->faces));
            if(!local->sampler || !local->visibility)return false;
        }
        if(glGetError()!=GL_NO_ERROR)return Error("compact surface storage",Code::Driver);
        if(!EmissiveReplay::Fits(0))return false;
        if(compactLight)Log::GetCoreLogger()->info("Compact lighting active (VDC3), {} bytes, stripe {}, {} incident slots",
            CacheBytes(h,hybridSpan,incidentSlots),local?hybridSpan:span,incidentSlots);
        Log::GetCoreLogger()->info("Compact visibility {}x{} {}x {} bytes, {} draws, {} triangles, {} handles",
                                   w,h,rate,bytes,draws.size(),triangles,handles.size());
        return true;
    }
    bool Attach(GLuint fbo,bool clear) const{
        glNamedFramebufferTexture(fbo,GL_COLOR_ATTACHMENT1,winner,0);
        const GLenum dst[]{GL_NONE,GL_COLOR_ATTACHMENT1};
        glNamedFramebufferDrawBuffers(fbo,2,dst);
        if(glCheckNamedFramebufferStatus(fbo,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return false;
        const GLuint zero[4]{};
        if(clear)glClearNamedFramebufferuiv(fbo,GL_COLOR,1,zero);
        return glGetError()==GL_NO_ERROR;
    }
    void Evaluate(GLuint color){
        // Visibility is complete for both groups. Bind only after detaching.
        if(local){
            if(!local->count){
                OpeningTrace::Scope timer{"compact-probes"};
                local->Generate(unsigned(inputs.size()));
            }
            local->Project(winner);
            BindProgram(reflection);
            glUniform1i(1,local->count);
            glUniformHandleui64ARB(2,local->sampler);
            glUniformHandleui64ARB(3,local->visibility);
        }
        GLfloat positions[8]{};
        if(rate>1)for(unsigned s=0;s<rate;++s){
            glGetMultisamplefv(GL_SAMPLE_POSITION,s,positions+2*s);
            positions[2*s]-=.5f;
            positions[2*s+1]-=.5f;
        }
        BindProgram(material);
        glUniform2fv(1,rate,positions);
        glBindImageTexture(1,records,0,GL_TRUE,0,GL_READ_WRITE,GL_RGBA32F);
        glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        const unsigned stripe=local?hybridSpan:span;
        for(unsigned x=0;x<width;x+=stripe){
            const unsigned nx=(std::min(stripe,width-x)+7)/8,ny=(height+7)/8;
            BindProgram(material);
            glUniform1i(0,x);
            glBindImageTexture(0,winner,0,GL_FALSE,0,GL_READ_ONLY,GL_R32UI);
            glDispatchCompute(nx,ny,1);
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            glBindImageTexture(0,color,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA16F);
            auto dispatch=[&](Shader& shader,unsigned gx,unsigned gy,unsigned gz){
                BindProgram(shader);
                glUniform1i(0,x);
                glDispatchCompute(gx,gy,gz);
            };
            if(!local){
                dispatch(reflection,nx,ny,rate);
                glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            }
            if(compactLight){
                glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
                // Primary claims are disjoint by stripe. Reset them once per
                // frame. Only counters and collision slots cross a boundary.
                const unsigned clearSlots=x?sharedSlots:incidentSlots;
                glClearNamedBufferSubData(incident,GL_R32UI,0,32+4*clearSlots,GL_RED_INTEGER,GL_UNSIGNED_INT,nullptr);
                dispatch(claim,nx,ny,1);
                glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
                glBindImageTexture(0,winner,0,GL_FALSE,0,GL_READ_ONLY,GL_R32UI);
                dispatch(fill,refills/64,1,1);
                glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
                glBindImageTexture(0,color,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA16F);
                const unsigned blocks=(std::min(stripe,width-x)*height*rate+63)/64;
                dispatch(lighting,blocks,1,1);
                glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
                dispatch(refine,blocks,1,1);
                glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
            }else{
                dispatch(lighting,nx,ny,rate);
            }
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            if(local){
                dispatch(reflection,nx,ny,rate);
                glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            }
        }
        glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_TEXTURE_FETCH_BARRIER_BIT);
        if(lastUse)glDeleteSync(lastUse);
        lastUse=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
        if(!lastUse)glFinish();
    }
};
std::unique_ptr<CompactVisibility> compact;
