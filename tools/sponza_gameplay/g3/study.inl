// Included only by the local instrumented copy of the Editor host.
namespace {
// Matched control frames only. Keep all material, geometry, visibility and
// light records intact. Override a copy of the per-draw aperture uniforms.
// No interposition on timed frames or on any ordinary Editor run.
PFNGLUNIFORM4FVPROC ordinary4fv{};
PFNGLUNIFORM3FVPROC ordinary3fv{};
int apertureMode{},changed{};
void APIENTRY noSlabs(GLint loc,GLsizei count,const GLfloat* data)
{
    if(count==1 && loc>=0){
        GLint program{};
        glGetIntegerv(GL_CURRENT_PROGRAM,&program);
        if(program && loc==glGetUniformLocation(program,"gePointScale")){
            ++changed;glUniform3f(loc,0.f,0.f,0.f);return;
        }
    }
    ordinary3fv(loc,count,data);
}
void APIENTRY control4fv(GLint loc,GLsizei count,const GLfloat* data)
{
    if(count==58 && loc>=0 && apertureMode){
        GLint program{};
        glGetIntegerv(GL_CURRENT_PROGRAM,&program);
        if(program && loc==glGetUniformLocation(program,"geFixture[0]")){
            std::array<float,58*4> values;
            std::copy_n(data,values.size(),values.begin());
            // Mode 1 is an opaque, unpowered pane. Mode 2 restores the
            // analytic-only contract. No negative or extra light sources.
            for(int i=0;i<29;++i){
                if(apertureMode==1)std::fill_n(&values[i*8+4],3,0.f);
                else if(apertureMode==2)values[i*8]=0.f;
                else values[i*8+3]=values[i*8+7]=0.f;
            }
            ordinary4fv(loc,count,values.data());
            ++changed;
            return;
        }
    }
    ordinary4fv(loc,count,data);
}
struct ReturnStudy {
    bool requested{},armed{},prepared{},done{};
    std::ifstream schedule;
    std::ofstream rows;
    std::string action;
    int frame{},shot{};
    double offset{};
    uint64_t camera{},point{},spot{},box{};
    static constexpr uint64_t fixed=0x576ebee0764b831aull;

    static void verify(const auto& r) {
        if(!r)throw std::runtime_error(r.error().detail);
    }
    static EntityRecord kinematic(const char* name,Vec3f p) {
        EntityRecord e;
        e.name=name;e.transform.translation=p;
        e.body.emplace().properties.type=Component::BodyType::Kinematic;
        e.body->colliderAttached=false;
        return e;
    }
    void update(SceneDocument& doc) {
        if(prepared || done || doc.SceneId()!=0x96dcf5ea39ca73fbull)return;
        if(!armed){
            armed=true;
            schedule.open("poses.txt");rows.open("received.csv");
            rows<<"step,action,shot,clock,qpc,revision,dirty,draws,depth,local,map,surface,grid,stationary,boxes,pairs,"
                  "directional,lights,suns,points,spots,spotLayers,spotDirty,spotCasters,spotSize,pool,profile,complete,"
                  "live,peak,refused,width,height,msaa,af,resolution,ev,swap,limit,error\n";
        }
        if(!(schedule>>frame>>action>>shot>>std::hex>>camera>>std::dec>>offset)){
            if(doc.Dirty())throw std::runtime_error("Unreverted diagnostic");
            done=true;rows.close();std::ofstream("complete.txt")<<"done";return;
        }
        prepared=true;
        auto move=[&](uint64_t id,Vec3f position){
            auto pose=doc.Find(id)->transform;
            pose.translation=position;
            verify(doc.SetTransform(id,pose));
        };
        auto add=[&](EntityRecord e){
            auto id=doc.Create(std::move(e));verify(id);return *id;
        };
        if(action=="slabs"){
            apertureMode=4;changed=0;
            ordinary3fv=glUniform3fv;glUniform3fv=&noSlabs;
            return;
        }
        if(action=="dark" || action=="analytic" || action=="short"){
            apertureMode=action=="dark"?1:action=="analytic"?2:3;
            changed=0;
            ordinary4fv=glUniform4fv;
            glUniform4fv=&control4fv;
            return;
        }
        if(action=="view")return;
        std::ofstream("actions.txt",std::ios::app)<<frame<<" "<<action<<std::endl;
        if(action=="boxA"){
            auto e=kinematic("G3 movable receiver and caster",{.58f,.22f,1.57f});
            e.mesh.emplace().geometry=GeometryTemplates::Cube{.27f,.44f,.27f};
            e.mesh->castShadows=false;
            box=add(e);
        }else if(action=="casts" || action=="clear"){
            verify(doc.SetMeshFlags(box,action=="casts",true,true));
        }else if(action=="boxB"){
            move(box,{.97f,.22f,1.79f});
        }else if(action=="boxReturn"){
            move(box,{.58f,.22f,1.57f});
        }else if(action=="red"){
            auto e=kinematic("G3 movable Point",{1.04f,1.13f,1.16f});
            auto& light=e.light.emplace();
            light.kind=Component::RenderLightKind::Point;
            light.range=2.8f;light.intensity=.018f;light.color={1.f,.02f,.01f};
            light.attenuation.distance=Component::DistanceFalloff::Quadratic;
            point=add(e);
        }else if(action=="blue" || action=="double" || action=="unlit"){
            auto light=*doc.Find(point)->light;
            if(action=="blue")light.color={.01f,.02f,1.f};
            if(action=="double")light.intensity*=2;
            verify(doc.SetLight(point,light,action!="unlit"));
        }else if(action=="pointMove"){
            move(point,{.15f,1.16f,1.82f});
        }else if(action=="spot"){
            auto e=kinematic("G3 movable Spot",{.03f,2.f,1.47f});
            e.transform.rotation=glm::angleAxis(glm::radians(-90.f),Vec3f(1,0,0));
            auto& light=e.light.emplace();
            light.kind=Component::RenderLightKind::Spot;
            light.range=4.f;light.intensity=.055f;light.color={.02f,1.f,.04f};
            light.innerConeRadians=.53f;light.outerConeRadians=.74f;
            light.castShadows=true;light.spotShadow.resolution=1024;
            spot=add(e);
        }else if(action=="spotMove"){
            move(spot,{1.22f,2.f,1.17f});
        }else if(action=="restore"){
            for(unsigned n=0;n<36 && doc.Dirty();++n)verify(doc.Undo());
            if(doc.Dirty())throw std::runtime_error("Remaining unsaved diagnostic state");
        }else if(action=="source"){
            auto light=*doc.Find(fixed)->light;
            light.intensity*=.5f;
            verify(doc.SetLight(fixed,light));
        }else if(action=="origin"){
            auto p=doc.Find(fixed)->transform.translation;p.x+=.24f;
            move(fixed,p);
        }else if(action=="geometry"){
            const auto root=doc.Find(fixed)->parent;
            auto p=doc.Find(root)->transform.translation;p.x+=.24f;
            move(root,p);
        }else throw std::runtime_error("Unexpected test step");
    }

    void pose(SceneDocument& doc,CameraSnapshotDesc& desc) const {
        if(!prepared)return;
        auto access=doc.Resources().Publication().BeginFrame();
        auto lens=doc.Scene().SnapshotSceneCamera(*doc.Resolve(camera?camera:0xa88daca40b3c568bull),
                                                   doc.Resources().ForFrame(access),desc.viewport);
        if(!lens)throw std::runtime_error("Camera unavailable");
        const auto original=desc.viewport;
        desc=lens->Description();
        desc.viewport=original;
        if(!camera){
            desc.position={1.93,1.81,.06};
            desc.orientation=glm::quatLookAt(glm::normalize(glm::dvec3(.61,0.,1.47)-desc.position),glm::dvec3(0,1,0));
        }
        if(!camera && shot>=40){
            desc.position={1.382,.195,2.13};
            desc.orientation=glm::quatLookAt(glm::normalize(glm::dvec3(-1.,-.82,0.)),glm::dvec3(0,1,0));
        }
        desc.position+=desc.orientation*glm::dvec3(offset,0.,0.);
    }

    void record(SceneDocument& doc,const CameraSnapshot& snapshot,const FrameSubmissionDesc& inputs,
                const FrameSubmissionStats& stats,auto& color,uint64_t clock,int resolution,int limit) {
        if(!prepared)return;
        if(apertureMode){
            if(apertureMode==4)glUniform3fv=ordinary3fv;
            else glUniform4fv=ordinary4fv;
            if(shot>=0)std::ofstream("controls.txt",std::ios::app)<<shot<<" "<<action<<" "<<changed<<std::endl;
            if(!changed)throw std::runtime_error("Fixture control was not bound");
            apertureMode=0;
        }
        const auto& stat=stats.lighting;
        const auto& owner=stats.ownedShadows[4];
        auto usage=GpuMemoryCharge::Usage();
        rows<<frame<<','<<action<<','<<shot<<','<<clock<<','<<SDL_GetPerformanceCounter()<<','<<doc.Revision()<<','
            <<doc.Dirty()<<','<<inputs.lightmapDraws.size()<<','<<inputs.reflectionGeometryCurrent<<','
            <<bool(inputs.localProbe)<<','<<bool(inputs.directionalLightmap)<<','<<bool(inputs.highFidelity)<<','
            <<stat.sceneReturn<<','<<stat.stationaryPoints<<','<<stat.movingShadowBoxes<<','<<stat.stationaryBoxPairs<<','
            <<stat.directional<<','<<stat.local<<','<<stat.shadowDirections<<','<<stat.shadowPoints<<','<<stat.shadowSpots
            <<','<<owner.layers<<','<<owner.dirtyMask<<','<<owner.visibility.total.submittedCasters<<','<<owner.resolution
            <<','<<stats.shadowPoolBytes<<','<<stat.profileReceiver<<','<<stat.completeReceiver
            <<','<<usage.live<<','<<usage.peak<<','<<usage.refused<<','<<color.GetWidth()<<','<<color.GetHeight()
            <<','<<color.GetSamples()<<','<<doc.EffectiveAnisotropy()<<','<<resolution<<','<<snapshot.Description().exposureEV
            <<','<<SDL_GL_GetSwapInterval()<<','<<limit;
        if(shot>=0){
            const auto name=std::to_string(shot);
            GLint fb{},pack{};glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&fb);
            glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
            std::vector<unsigned> data(color.GetWidth()*color.GetHeight()*2);
            auto read=[&](RenderTargetSurface surface,const char* suffix,GLenum type,int stride){
                color.Buffer(surface).Bind(FramebufferBinding::Read);
                glReadPixels(0,0,color.GetWidth(),color.GetHeight(),GL_RGBA,type,data.data());
                std::ofstream(name+suffix,std::ios::binary).write((const char*)data.data(),data.size()/2*stride);
            };
            if(shot<10 || shot>=40)read(RenderTargetSurface::Display,".rgba",GL_UNSIGNED_BYTE,4);
            if(shot==0 || shot==1 || shot==3 || shot==5 || (shot>=10 && shot<60))read(RenderTargetSurface::Resolved,".half",GL_HALF_FLOAT,8);
            glBindFramebuffer(GL_READ_FRAMEBUFFER,fb);glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
            std::ofstream file(name+".vp");
            auto vp=snapshot.ViewProjection();
            for(int j=0;j<4;j++)for(int k=0;k<4;k++)file<<std::setprecision(17)<<vp[k][j]<<' ';
        }
        rows<<','<<glGetError()<<'\n';
        if(shot>=0 || frame%20==0)rows.flush();
        prepared=false;
    }
} study;
}
