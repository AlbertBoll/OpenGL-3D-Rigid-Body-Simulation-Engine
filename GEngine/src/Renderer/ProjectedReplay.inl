// Primary and reflected UV masks share this scratch sequentially.
// Compact only after rasterization determined ownership. Replay the
// original triangles and their derivatives, or use the full indexed draw.
struct ProjectedReplay {
    static constexpr unsigned firstOwner=HighFidelityLighting::MaskAddress;
    static constexpr unsigned threshold=512*1024;
    struct Command {
        GeometryArena::Command draw;
        GLuint source,triangles,narrow;
        GeometryArena::Command coverage;
        GLuint lo,hi,reserved;
    };
    static_assert(sizeof(Command)==64 && offsetof(Command,coverage)==32);
    struct Input {
        GeometryArena::Range range;
        size_t index;
    };
    std::vector<Input> inputs;
    std::vector<Command> jobs;
    std::vector<unsigned> lookup;
    Shader kernel;
    GpuMemoryCharge memory;
    GLuint bits{},elements{},commands{},addresses{};
    unsigned capacity{},slots{};
    size_t blockLimit{};
    bool reported{};
    ~ProjectedReplay(){Clear();}
    void Clear(){
        if(bits){
            GLuint names[]{bits,elements,commands,addresses};
            glDeleteBuffers(4,names);
        }
        bits=elements=commands=addresses=capacity=slots=0;
        memory={};reported=false;
    }
    std::expected<bool,SubmissionError> Prepare(unsigned n,size_t count,size_t maxBlock){
        if(n<threshold || count>65535 || !count)return false;
        blockLimit=maxBlock;
        if(12ull*n>maxBlock || count*sizeof(Command)>maxBlock)return false;
        if(capacity>=n && slots>=count)return true;
        // Streaming may add a handful of cutouts with every upload.
        // Round the high-water mark only when that fits with both guards.
        const auto required=[](unsigned triangles,size_t draws){
            return 16ull*triangles+4ull*((triangles+31)/32)+draws*sizeof(Command);
        };
        constexpr auto budget=128ull<<20;
        if(required(n,count)>budget)return false;
        const auto next=(n+threshold-1)/threshold*threshold;
        const auto groups=std::min<size_t>((count+255)/256*256,65535);
        const auto growth=required(next,groups);
        if(growth<=budget && 12ull*next<=maxBlock && groups*sizeof(Command)<=maxBlock &&
           EmissiveReplay::Fits(growth+(64ull<<20))){
            n=next;
            count=groups;
        }
        const auto bitBytes=4ull*((n+31)/32);
        const auto bytes=required(n,count);
        Clear();
        if(!EmissiveReplay::Fits(bytes+(64ull<<20)) ||
           GpuMemoryCharge::AvailableForNewStore()<bytes+(64ull<<20))return false;
        if(!kernel.IsLinked()){
            auto built=SceneShaders::Create(ProjectedIndexRecipe());
            if(!built)return std::unexpected(SubmissionError{"projected cutout compaction",built.error()});
            kernel=std::move(*built);
        }
        if(!memory.Resize(GpuMemoryKind::Submission,bytes))return false;
        GLuint names[4]{};
        glCreateBuffers(4,names);
        bits=names[0];elements=names[1];commands=names[2];addresses=names[3];
        glNamedBufferStorage(bits,bitBytes,nullptr,0);
        glNamedBufferStorage(elements,12ull*n,nullptr,0);
        glNamedBufferStorage(commands,count*sizeof(Command),nullptr,GL_DYNAMIC_STORAGE_BIT);
        glNamedBufferStorage(addresses,4ull*n,nullptr,0);
        if(glGetError()!=GL_NO_ERROR){
            Clear();
            return Error("projected cutout storage",Code::Driver);
        }
        capacity=n;slots=unsigned(count);
        return true;
    }

    // Restore the enclosing pass even if a material binding fails. Slots
    // 1-4 are restored before any vertex or light program resumes.
    using Bindings=RenderBackend::UploadBindings;
    template<unsigned Start,unsigned Count>
    struct Keep {
        std::array<Bindings::Binding,Count> bindings;
        GLint generic{};
        Keep(){
            glGetIntegerv(GL_SHADER_STORAGE_BUFFER_BINDING,&generic);
            for(unsigned k=0;k<Count;++k)bindings[k]=Bindings::Capture(GL_SHADER_STORAGE_BUFFER_BINDING,
                GL_SHADER_STORAGE_BUFFER_START,GL_SHADER_STORAGE_BUFFER_SIZE,Start+k);
        }
        ~Keep(){
            for(unsigned k=0;k<Count;++k)Bindings::Restore(GL_SHADER_STORAGE_BUFFER,Start+k,bindings[k]);
            glBindBuffer(GL_SHADER_STORAGE_BUFFER,generic);
        }
    };
    struct Scope {
        Keep<5,1> remap;
        GLint indirect{};
        Scope(){glGetIntegerv(GL_DRAW_INDIRECT_BUFFER_BINDING,&indirect);}
        ~Scope(){glBindBuffer(GL_DRAW_INDIRECT_BUFFER,GLuint(indirect));}
    };
    bool active{},cull{};
    void Select(std::span<const PreparedDraw> draws,std::span<const size_t> indices,bool primary=false){
        active=cull=false;
        inputs.clear();
        size_t cost=0;
        for(auto index:indices){
            const auto& d=draws[index];
            if(!d.projectedOwner)continue;
            auto range=GeometryArena::Resolve(*d.resources->Mesh().Get());
            const auto& sub=d.draw->submesh;
            if(!range.elements || (range.type!=GL_UNSIGNED_INT && range.type!=GL_UNSIGNED_SHORT) ||
               range.firstIndex+sub.firstElement+sub.elementCount>range.indexCapacity ||
               std::uint64_t(range.indexCapacity)*(range.type==GL_UNSIGNED_SHORT?2:4)>blockLimit)continue;
            // SSBO uint loads read pairs of 16-bit indices.
            if(range.type==GL_UNSIGNED_SHORT && (range.indexCapacity&1u) &&
               range.firstIndex+sub.firstElement+sub.elementCount==range.indexCapacity)continue;
            inputs.push_back({range,index});
            cost+=sub.elementCount/3;
        }
        if(cost<threshold || (primary && inputs.size()!=indices.size()))return;
        // Draws within a single element store retain their original order.
        // A primary multi-draw cannot span stores.
        if(primary)std::stable_sort(inputs.begin(),inputs.end(),[](const auto& a,const auto& b){
            return a.range.elements<b.range.elements;
        });
        else std::sort(inputs.begin(),inputs.end(),[](const auto& a,const auto& b){
            return a.range.elements<b.range.elements;
        });
        jobs.clear();lookup.assign(draws.size(),0);
        for(const auto& [range,index]:inputs){
            const auto& d=draws[index];
            const auto& sub=d.draw->submesh;
            const auto base=d.projectedOwner-firstOwner;
            if(base+sub.elementCount/3>capacity || jobs.size()>=slots)return;
            jobs.push_back({{0,1,base*3u,range.baseVertex,0},range.firstIndex+GLuint(sub.firstElement),
                            GLuint(sub.elementCount/3),unsigned(range.type==GL_UNSIGNED_SHORT)});
            if(primary)jobs.back().draw.baseInstance=d.sceneSlot<<6;
            lookup[index]=unsigned(jobs.size());
        }
        active=true;
        cull=!primary && cost>=4*threshold;
    }

    // A zero depth cannot pass a single strict-LESS fragment. Build an
    // occupancy map of nonzero samples using the existing replay scratch.
    // Inflate the projected box for arithmetic error and subpixel rounding.
    // Retain the whole draw for missing, unbounded or eye-crossing bounds.
    std::expected<void,SubmissionError> Test(GLuint depth,glm::vec4 plane,const FrameCamera& camera,
        std::span<const PreparedDraw> draws,unsigned w,unsigned h){
        const unsigned cols=(w+3)/4,rows=(h+3)/4;
        if(std::uint64_t(cols)*rows>3ull*capacity || cols>65535 || rows>65535){
            cull=false;
            return {};
        }
        const glm::vec2 screen(w*.5f,h*.5f);
        auto pack=[](unsigned x,unsigned y){return x|(y<<16u);};
        const auto mirror=2.f*glm::outerProduct(glm::vec4(glm::vec3(plane),0),plane);
        const auto view=camera.projection*camera.view*(glm::mat4(1)-mirror);
        const auto magnitude=[](glm::mat4 m){
            for(int i=0;i<4;++i)m[i]=glm::abs(m[i]);
            return m;
        };
        const auto energy=magnitude(camera.projection)*magnitude(camera.view)*(glm::mat4(1)+magnitude(mirror));
        for(unsigned i=0;i<inputs.size();++i){
            auto& job=jobs[i];
            job.coverage={job.triangles*3u,1,job.source,job.draw.baseVertex,0};
            const auto& d=draws[inputs[i].index];
            const auto* part=GeometryArena::Surface(*d.resources->Mesh().Get(),d.submesh);
            if(!part)continue;
            const auto& model=d.draw->worldTransform;
            const auto clip=view*model;
            const auto peak=energy*(magnitude(model)*glm::vec4(glm::max(glm::abs(part->lo),glm::abs(part->hi)),1));
            const float error=1.e-5f*(1.f+std::max({peak.x,peak.y,peak.w}));
            glm::vec2 lo(1),hi(-1);
            bool finite=true;
            for(int k=0;k<8;++k){
                const auto p=clip*glm::vec4(k&1?part->hi.x:part->lo.x,k&2?part->hi.y:part->lo.y,
                                            k&4?part->hi.z:part->lo.z,1);
                if(!(p.w>2.f*error)){finite=false;break;}
                // Only the interval inside [-1,1] can affect samples.
                const auto ndc=glm::vec2(p)/p.w;
                lo=glm::min(lo,ndc-2.f*error/p.w);
                hi=glm::max(hi,ndc+2.f*error/p.w);
            }
            if(!finite)continue;
            const auto first=glm::clamp((lo+1.f)*screen-2.f,glm::vec2(0),2.f*screen);
            const auto end=glm::clamp((hi+1.f)*screen+2.f,glm::vec2(0),2.f*screen);
            if(!(first.x<end.x && first.y<end.y))continue;
            job.coverage.instances=0;
            job.lo=pack(unsigned(first.x)>>2,unsigned(first.y)>>2);
            job.hi=pack(unsigned(std::ceil(.25f*end.x)),unsigned(std::ceil(.25f*end.y)));
        }
        Keep<3,2> keep;
        glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT|GL_SHADER_STORAGE_BARRIER_BIT);
        glNamedBufferSubData(commands,0,GLsizeiptr(jobs.size()*sizeof(Command)),jobs.data());
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,3,elements);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,4,commands);
        GLint activeUnit{},previous{};
        glGetIntegerv(GL_ACTIVE_TEXTURE,&activeUnit);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D_MULTISAMPLE,&previous);
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE,depth);
        BindProgram(kernel);
        glUniform4ui(0,w,h,cols,rows);
        glUniform1i(1,-2);
        glDispatchCompute((cols+63)/64,rows,1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        glUniform1i(1,-3);
        glDispatchCompute(GLuint(jobs.size()),1,1);
        glMemoryBarrier(GL_COMMAND_BARRIER_BIT|GL_SHADER_STORAGE_BARRIER_BIT);
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE,GLuint(previous));
        glActiveTexture(activeUnit);
        glBindBuffer(GL_DRAW_INDIRECT_BUFFER,commands);
        if(glGetError()!=GL_NO_ERROR)return Error("projected cutout aperture test",Code::Driver);
        return {};
    }
    std::expected<void,SubmissionError> Record(size_t index,const PreparedDraw& d,const Shader& shader,FrameSubmissionStats& stats){
        const auto at=lookup[index]-1u;
        const auto& range=inputs[at].range;
        SetUniform(shader,"u_model",d.draw->worldTransform);
        State::Get().VertexArray(range.vao);
        glDrawElementsIndirect(GL_TRIANGLES,range.type,reinterpret_cast<const void*>(at*sizeof(Command)+offsetof(Command,coverage)));
        if(glGetError()!=GL_NO_ERROR)return Error("projected cutout visibility",Code::Driver);
        ++stats.submittedDrawCalls;++stats.submittedInstances;
        stats.submittedTriangles+=jobs[at].triangles;
        PassTiming::Submitted(1,1);
        return {};
    }
    std::expected<void,SubmissionError> Compact(PassViewport aperture){
        Keep<1,4> keep;
        glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT|GL_SHADER_STORAGE_BARRIER_BIT);
        constexpr GLuint zero{};
        glClearNamedBufferData(bits,GL_R32UI,GL_RED_INTEGER,GL_UNSIGNED_INT,&zero);
        if(!cull)glNamedBufferSubData(commands,0,GLsizeiptr(jobs.size()*sizeof(Command)),jobs.data());
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,1,bits);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,3,elements);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,4,commands);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,5,addresses);
        BindProgram(kernel);
        glUniform4ui(0,aperture.x,aperture.y,aperture.width,aperture.height);
        glUniform1i(1,-1);
        glUniform1ui(2,capacity);
        glDispatchCompute((aperture.width+63)/64,aperture.height,1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        unsigned pages=0;
        for(size_t at=0;at<inputs.size();){
            auto last=at;
            const auto buffer=inputs[at].range.elements;
            unsigned largest=0;
            while(last<inputs.size() && inputs[last].range.elements==buffer){
                largest=std::max(largest,jobs[last].triangles);
                ++last;
            }
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER,2,buffer);
            glUniform1i(1,GLint(at));
            glDispatchCompute((largest+31+2047)/2048,GLuint(last-at),1);
            ++pages;at=last;
        }
        glMemoryBarrier(GL_ELEMENT_ARRAY_BARRIER_BIT|GL_COMMAND_BARRIER_BIT|GL_SHADER_STORAGE_BARRIER_BIT);
        glBindBuffer(GL_DRAW_INDIRECT_BUFFER,commands);
        if(glGetError()!=GL_NO_ERROR)return Error("projected cutout commands",Code::Driver);
        if(!reported){
            reported=true;
            if(auto& log=Log::GetCoreLogger())log->info(
                "Projected UV visibility replay active, {} jobs in {} index stores, {} bytes",jobs.size(),pages,memory.Bytes());
        }
        return {};
    }
    std::expected<void,SubmissionError> Issue(size_t index,const PreparedDraw& d,const Shader& shader,FrameSubmissionStats& stats){
        const auto at=lookup[index]-1u;
        const auto& range=inputs[at].range;
        SetUniform(shader,"geInstanced",false);
        SetUniform(shader,"u_model",d.draw->worldTransform);
        SetUniform(shader,"geReplayIndexed",true);
        State::Get().VertexArray(range.vao);
        glVertexArrayElementBuffer(range.vao,elements);
        glDrawElementsIndirect(GL_TRIANGLES,GL_UNSIGNED_INT,reinterpret_cast<const void*>(at*sizeof(Command)));
        glVertexArrayElementBuffer(range.vao,range.elements);
        SetUniform(shader,"geReplayIndexed",false);
        if(glGetError()!=GL_NO_ERROR)return Error("projected indexed visibility replay",Code::Driver);
        ++stats.submittedDrawCalls;++stats.submittedInstances;
        // Keep the input count as a conservative upper bound. Do not
        // synchronize the GPU to read a generated command back into stats.
        stats.submittedTriangles+=jobs[at].triangles;
        PassTiming::Submitted(1,1);
        return {};
    }
};
