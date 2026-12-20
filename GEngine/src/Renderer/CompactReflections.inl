// Inside CompactVisibility. This cache has exactly the lifetime of the
// authenticated field, receivers, textures and view resources. The caller
// holds its charge and both resident handles until the last-use fence.
struct CompactReflections {
    struct alignas(16) Region {
        glm::vec4 low{0.f},high{0.f},center{0.f},normal{0.f},mapped{0.f};
    };
    static_assert(sizeof(Region)==80);
    static constexpr unsigned edge=80,levels=5,limit=32;
    static constexpr std::uint64_t driverRoom=64ull<<20;
    static_assert(edge%8==0 && edge%(1u<<(levels-1))==0);
    // Projected in compact_planes.glsl. Four command words, 16 screen
    // rectangles, 16 counts and four selected views. One list and one
    // mask per view. The native depth/ID pair is still shared by all.
    static constexpr unsigned maxViews=4;
    static constexpr unsigned resetBytes=16+16*16+16*4;
    static constexpr std::uint64_t ProjectedBytes(unsigned blocks){
        return resetBytes+maxViews*112+4ull*((8+maxViews)*blocks+maxViews*((blocks+31)/32));
    }
    static constexpr std::uint64_t Storage(size_t draws,unsigned w,unsigned h,unsigned blocks){
        std::uint64_t bytes=sizeof(Region)*(draws+48)+ProjectedBytes(blocks)+8ull*w*h;
        for(unsigned j=0;j<levels;++j)bytes+=8ull*6*limit*(edge>>j)*(edge>>j);
        return bytes;
    }
    static bool Requested(bool preferCompact,size_t draws,std::uint64_t triangles){
        const char* value=SDL_getenv("GENGINE_COMPACT_REFLECTIONS");
        if((!preferCompact && (!value || std::string_view(value)!="1")) || draws>65535 || (triangles+63)/64>65535)return false;
        GLint vertex{},fragment{},images{};
        glGetIntegerv(GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS,&vertex);
        glGetIntegerv(GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS,&fragment);
        glGetIntegerv(GL_MAX_FRAGMENT_IMAGE_UNIFORMS,&images);
        if(vertex<2 || fragment<5 || images<1)return false;
        // Allocation uses the coverage count. Culling and indirect vertex
        // fetch use the authenticated detail count. Require exact agreement.
        GLint scene{};
        glGetIntegeri_v(GL_SHADER_STORAGE_BUFFER_BINDING,HighFidelityLighting::Detail,&scene);
        if(!scene)return false;
        GLuint header[4]{};
        glGetNamedBufferSubData(scene,0,sizeof(header),header);
        return header[0]==0x32485642u && header[1] && header[2]==triangles &&
               4ull+8ull*header[1]+12ull*triangles<=(1ull<<30); // upper two bits tag the view
    }
    Shader survey,capture,filter,bounds,classify,selectView,cull,pack,project;
    GLuint regions{},atlas{},batches{},faces{},depth{},target{},vao{};
    GLuint64 sampler{},visibility{};
    unsigned width{},height{},blocks{};
    int count{};
    ~CompactReflections(){
        glDeleteFramebuffers(1,&target);
        glDeleteVertexArrays(1,&vao);
        glDeleteTextures(1,&faces);
        glDeleteRenderbuffers(1,&depth);
        glDeleteBuffers(1,&batches);
        if(atlas)glDeleteTextures(1,&atlas);
        if(regions)glDeleteBuffers(1,&regions);
    }
    // Use actual reflective material samples. Anchor wide, coherent faces
    // on their front side. Give curved objects several exterior viewpoints.
    // Placement and tie order are independent of camera and draw submission.
    static std::vector<Region> Place(std::span<const Region> draws){
        struct Candidate {float priority;size_t order;Region probe;};
        std::vector<Candidate> candidates;
        for(auto& r:draws){
            if(!(r.center.w>0.))continue;
            const glm::vec3 center(r.center),low(r.low),high(r.high),normal(r.normal);
            const auto span=high-low;
            const float area=std::min(36.f,r.center.w),diameter=glm::length(span);
            const float priority=std::sqrt(area)*(1.f-r.normal.w);
            auto offer=[&](glm::vec3 p,float scale){
                candidates.push_back({priority*scale,candidates.size(),{r.low,r.high,glm::vec4(p,8.f),r.normal}});
            };
            if(glm::length(normal)>.96f){
                const auto n=glm::normalize(normal);
                const auto p=center+n*std::clamp(.1f*diameter,.12f,.6f);
                offer(p,1.f);
                if(diameter>4.f){
                    int axis=span.x>span.y?0:1;
                    if(span.z>span[axis])axis=2;
                    glm::vec3 dir(0.f);
                    dir[axis]=1.f;
                    dir-=n*glm::dot(dir,n);
                    if(glm::length(dir)>.1f){
                        auto delta=glm::normalize(dir)*(.32f*span[axis]);
                        offer(p+delta,.8f);
                        offer(p-delta,.8f);
                    }
                }
            }else{
                for(int axis=0;axis<3;++axis)for(float sign:{-1.f,1.f}){
                    auto p=(low+high)*.5f;
                    p[axis]+=sign*(.5f*span[axis]+.16f);
                    offer(p,.85f);
                }
            }
        }
        std::sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b){
            return a.priority==b.priority?a.order<b.order:a.priority>b.priority;
        });
        std::vector<Region> out;
        for(auto& c:candidates){
            if(std::ranges::any_of(out,[&](const Region& other){
                return glm::distance(glm::vec3(other.center),glm::vec3(c.probe.center))<.5f;
            }))continue;
            out.push_back(c.probe);
            if(out.size()==limit)break;
        }
        return out;
    }
    // Collect only near-delta, coherent surfaces. Adjacent coplanar
    // receivers can share one virtual camera. The geometric plane clips
    // the scene, while the measured material normal reflects the view.
    void Upload(const std::vector<Region>& records,const std::vector<Region>& probes){
        std::vector<Region> table(48+records.size());
        std::copy(probes.begin(),probes.end(),table.begin());
        std::vector<size_t> mirrors;
        for(size_t i=0;i<records.size();++i){
            const auto& r=records[i];
            if(r.center.w>=.02f && r.normal.w<=.02f && glm::length(glm::vec3(r.normal))>=.98f &&
               glm::length(glm::vec3(r.mapped))>=.98f)mirrors.push_back(i);
        }
        // Favor large surfaces if the field contains more than 16 groups.
        std::stable_sort(mirrors.begin(),mirrors.end(),[&](size_t a,size_t b){
            return records[a].center.w>records[b].center.w;
        });
        unsigned planes=0;
        for(auto i:mirrors){
            const auto& r=records[i];
            const auto n=glm::normalize(glm::vec3(r.normal));
            const auto m=glm::normalize(glm::vec3(r.mapped));
            if(glm::dot(n,m)<.995f)continue;
            unsigned j=0;
            for(;j<planes;++j){
                auto& t=table[32+j];
                if(glm::dot(n,glm::vec3(t.normal))>.9995f && glm::dot(m,glm::vec3(t.mapped))>.9995f &&
                   std::abs(glm::dot(n,glm::vec3(t.center-r.center)))<.08f)break;
            }
            if(j==16)continue;
            if(j==planes){
                auto& t=table[32+planes++];
                t=r;
                t.normal=glm::vec4(n,0.f);
                t.mapped=glm::vec4(m,0.f);
            }
            table[i+48].high.w=float(j+1);
        }
        glNamedBufferSubData(regions,0,table.size()*sizeof(Region),table.data());
    }
    bool Allocate(size_t draws,unsigned w,unsigned h,unsigned clusters){
        width=w;height=h;blocks=clusters;
        glCreateBuffers(1,&batches);
        glNamedBufferStorage(batches,ProjectedBytes(blocks),nullptr,0);
        glCreateVertexArrays(1,&vao);
        glCreateTextures(GL_TEXTURE_2D,1,&faces);
        glTextureStorage2D(faces,1,GL_R32UI,w,h);
        glTextureParameteri(faces,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTextureParameteri(faces,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glCreateRenderbuffers(1,&depth);
        glNamedRenderbufferStorage(depth,GL_DEPTH_COMPONENT32F,w,h);
        glCreateFramebuffers(1,&target);
        glNamedFramebufferTexture(target,GL_COLOR_ATTACHMENT0,faces,0);
        glNamedFramebufferRenderbuffer(target,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
        if(glCheckNamedFramebufferStatus(target,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return false;
        glCreateBuffers(1,&regions);
        glNamedBufferStorage(regions,sizeof(Region)*(draws+48),nullptr,GL_DYNAMIC_STORAGE_BIT);
        glCreateTextures(GL_TEXTURE_CUBE_MAP_ARRAY,1,&atlas);
        glTextureStorage3D(atlas,levels,GL_RGBA16F,edge,edge,6*limit);
        glTextureParameteri(atlas,GL_TEXTURE_MAX_LEVEL,levels-1);
        glTextureParameteri(atlas,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(atlas,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        for(auto axis:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T,GL_TEXTURE_WRAP_R})
            glTextureParameteri(atlas,axis,GL_CLAMP_TO_EDGE);
        return glGetError()==GL_NO_ERROR;
    }
    // Called only on first use. Bindings 0 and 1 are restored by the
    // enclosing compact pass. No frame color or camera enters these maps.
    void Generate(unsigned draws){
        BindProgram(survey);
        glDispatchCompute(draws,1,1);
        glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
        std::vector<Region> records(draws);
        glGetNamedBufferSubData(regions,0,draws*sizeof(Region),records.data());
        auto probes=Place(records);
        count=int(probes.size());
        if(!count){
            // A textured draw can have very small smooth islands missed
            // by placement. Fall back to the field bounds for this case.
            GLint scene{};
            glGetIntegeri_v(GL_SHADER_STORAGE_BUFFER_BINDING,HighFidelityLighting::Detail,&scene);
            float bounds[6]{};
            glGetNamedBufferSubData(scene,16,sizeof(bounds),bounds);
            auto center=.5f*(glm::make_vec3(bounds)+glm::make_vec3(bounds+3));
            probes.push_back({{},{},glm::vec4(center,8.f),{}});
            count=1;
        }
        Upload(records,probes);
        BindProgram(bounds);
        glDispatchCompute(blocks,1,1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        BindProgram(capture);
        glBindImageTexture(0,atlas,0,GL_TRUE,0,GL_WRITE_ONLY,GL_RGBA16F);
        glDispatchCompute(edge/8,edge/8,6*count);
        BindProgram(filter);
        for(unsigned mip=1;mip<levels;++mip){
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            glBindImageTexture(0,atlas,mip-1,GL_TRUE,0,GL_READ_ONLY,GL_RGBA16F);
            glBindImageTexture(1,atlas,mip,GL_TRUE,0,GL_WRITE_ONLY,GL_RGBA16F);
            const unsigned n=((edge>>mip)+7)/8;
            glDispatchCompute(n,n,6*count);
        }
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        Log::GetCoreLogger()->info("Compact reflections active, {} local probes, edge {}, {} levels, {} bytes",
                                   count,edge,levels,Storage(draws,width,height,blocks));
    }
    void Project(GLuint owners){
        glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        glClearNamedBufferSubData(batches,GL_R32UI,0,resetBytes,GL_RED_INTEGER,GL_UNSIGNED_INT,nullptr);
        glBindImageTexture(0,owners,0,GL_FALSE,0,GL_READ_ONLY,GL_R32UI);
        BindProgram(classify);
        glDispatchCompute((width+31)/32,(height+31)/32,1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        BindProgram(selectView);
        glUniform2f(1,float(width),float(height));
        glDispatchCompute(1,1,1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        BindProgram(cull);
        glDispatchCompute((blocks+63)/64,1,1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        BindProgram(pack);
        glDispatchCompute(1,1,1);
        glMemoryBarrier(GL_COMMAND_BARRIER_BIT|GL_SHADER_STORAGE_BARRIER_BIT);

        GLint fbo{},array{},indirect{},depthFunc{};
        GLboolean color[4]{},write{};
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&array);
        glGetIntegerv(GL_DRAW_INDIRECT_BUFFER_BINDING,&indirect);
        glGetIntegerv(GL_DEPTH_FUNC,&depthFunc);
        glGetBooleanv(GL_COLOR_WRITEMASK,color);
        glGetBooleanv(GL_DEPTH_WRITEMASK,&write);
        auto& state=State::Get();
        constexpr GLenum caps[]={GL_CULL_FACE,GL_STENCIL_TEST,GL_BLEND,GL_SCISSOR_TEST,
                                 GL_POLYGON_OFFSET_FILL,GL_SAMPLE_SHADING,GL_DEPTH_TEST,GL_CLIP_DISTANCE0};
        GLboolean saved[std::size(caps)]{};
        for(size_t i=0;i<std::size(caps);++i){
            saved[i]=glIsEnabled(caps[i]);
            state.Toggle(caps[i],caps[i]==GL_DEPTH_TEST || caps[i]==GL_CLIP_DISTANCE0);
        }
        state.DepthMask(GL_TRUE);
        state.DepthFunc(GL_LESS);
        state.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        state.Framebuffer(GL_DRAW_FRAMEBUFFER,target);
        constexpr GLuint clear[4]{};
        constexpr GLfloat farDepth=1.f;
        glClearNamedFramebufferuiv(target,GL_COLOR,0,clear);
        glClearNamedFramebufferfv(target,GL_DEPTH,0,&farDepth);
        BindProgram(project);
        state.VertexArray(vao);
        glBindBuffer(GL_DRAW_INDIRECT_BUFFER,batches);
        glDrawArraysIndirect(GL_TRIANGLES,nullptr);
        glBindBuffer(GL_DRAW_INDIRECT_BUFFER,indirect);
        state.VertexArray(array);
        state.Framebuffer(GL_DRAW_FRAMEBUFFER,fbo);
        state.DepthMask(write);
        state.DepthFunc(depthFunc);
        state.ColorMask(color[0],color[1],color[2],color[3]);
        for(size_t i=0;i<std::size(caps);++i)state.Toggle(caps[i],saved[i]!=0);
        glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT|GL_TEXTURE_FETCH_BARRIER_BIT);
    }
};
std::unique_ptr<CompactReflections> local;
