// Exercise the shipping GL reader and ledger in isolation. No second field.
#define SDL_MAIN_HANDLED
#include "gepch.h"
#include "Renderer/HighFidelityLighting.h"
#include "Renderer/ReflectionVisibility.h"
#include "Renderer/StaticLightingDevice.h"
#include <bcrypt.h>
#include <iostream>
using namespace GEngine;
namespace SL=GEngine::StaticLighting;
using RV=ReflectionVisibility;
using Bytes=std::vector<unsigned char>;

static void require(bool ok,const char* reason) {
    if(!ok)throw std::runtime_error(reason);
}
template<typename T> static T value(Project::Result<T> result) {
    if(!result)throw std::runtime_error(result.error().detail);
    return std::move(*result);
}

static std::shared_ptr<Bytes> readFile(const char* file) {
    std::ifstream f(file,std::ios::binary|std::ios::ate);
    auto data=std::make_shared<Bytes>(size_t(f.tellg()));
    f.seekg(0);
    require(bool(f.read((char*)data->data(),data->size())),"fixture file");
    return data;
}

static std::string key(Bytes& bytes) {
    RV::Digest hash{};
    require(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,bytes.data(),ULONG(bytes.size()),hash.data(),32)>=0,"hash");
    std::string result;
    for(auto b:hash)result+=std::format("{:02x}",b);
    return result;
}

static void storage(char** argv) {
    constexpr size_t depth=92274688,base=164731812,high=508346372,cube=8517600,window=2228088;
    constexpr size_t rig=depth+cube+window,combined=rig+base;
    std::ofstream csv("charges.csv");
    csv<<"step,managed,peak,lighting,surface,available,ceiling,reserve,refused\n";
    const auto check=[&](const char* name,size_t live){
        glFinish();
        auto cap=SL::Device();
        auto use=GpuMemoryCharge::Usage();
        csv<<name<<','<<use.live<<','<<use.peak<<','<<SL::liveBytes.load()<<','<<SL::surfaceBytes.load()
           <<','<<cap.available<<','<<cap.Ceiling()<<','<<cap.Headroom()<<','<<use.refused<<std::endl;
        require(!glGetError() && cap.pressureKnown && cap.automatic && cap.Ceiling()==SL::Maximum &&
            cap.Headroom()>=1024*SL::MiB && cap.available>1260*SL::MiB && use.live==live &&
            SL::liveBytes.load()==live && !use.refused,"ledger, reserve or GL error");
    };
    Project::Descriptor project{};
    project.file=argv[1];
    check("empty",0);
    auto old=value(RV::Load(argv[2],argv[3]));
    require(!old->returns && !old->apertures && old->pointOrigins.size()==29,"legacy depth reader");
    check("gervOnly",depth);
    old.reset();
    auto file=readFile(argv[7]),gerv=readFile(argv[2]);
    require(file->size()==1080+cube+window && key(*file)==argv[8] && key(*gerv)==argv[3],"files");
    RV::RadianceFile pin{argv[7],argv[8],file};
    for(auto i:{0u,8u,104u,112u,117u,119u,148u,164u,180u,1081u,903u}){
        auto prior=(*file)[i];
        (*file)[i]=i==119?255:prior^255;
        pin.sha256=key(*file);
        require(!RV::Load(argv[2],argv[3],gerv,&pin),"accepted corrupt structure");
        (*file)[i]=prior;
    }
    require(!RV::Load(argv[2],argv[3],gerv,&pin),"accepted wrong key");
    pin.sha256=argv[8];
    check("rejected",0);
    auto vis=value(RV::Load(argv[2],argv[3],gerv,&pin));
    require(vis->columns==13 && vis->layers==44 && vis->fixtures.size()==58 && vis->patches.size()==4 &&
            vis->paneHalfExtents[0]>.339f && vis->paneHalfExtents[0]<.341f &&
            vis->paneHalfExtents[1]>1.26f && vis->paneHalfExtents[1]<1.261f,"grid");
    check("pinnedPair",rig);
    size_t at=1080;
    for(auto id:{vis->returns,vis->apertures}){
        const bool map=id==vis->returns;
        for(int level=0;level<(map?6:7);++level){
            int edge=(map?32:64)>>level;
            Bytes copy(edge*edge*(map?780*8:102*4));
            glGetTextureImage(id,level,GL_RGBA,map?GL_HALF_FLOAT:GL_UNSIGNED_BYTE,int(copy.size()),copy.data());
            require(!glGetError() && at+copy.size()<=file->size() &&
                    !std::memcmp(copy.data(),file->data()+at,copy.size()),"texture readback");
            at+=copy.size();
        }
    }
    require(at==file->size(),"size");
    vis.reset();
    check("retiredPair",0);
    gerv.reset();file.reset();pin.bytes.reset();
    vis=value(RV::Load(argv[2],argv[3],{},&pin));
    check("filePair",rig);
    auto map=value(DirectionalLightmap::Load(project,argv[4],argv[5],SL::Device().Ceiling()-rig));
    require(map->inputsCurrent && map->directSides==6694366 && map->draws.size()==436,"base");
    check("combined",combined);
    SL::Reservation reject;
    require(!reject.Acquire(window,SL::Device(),SL::Drain) && !reject.Acquire(rig,SL::Device(),SL::Drain) &&
            !reject.Acquire(base,SL::Device(),SL::Drain),"legacy overlap");
    auto body=value(HighFidelityLighting::Pin(argv[6]));
    auto surface=value(HighFidelityLighting::Load(argv[6],body,argv[5],map,false,{},{},true));
    require(surface->baseDigest==vis->baseDigest && surface->companion.digest==vis->surfaceDigest &&
            SL::surfaceBytes.load()==high,"pair identity");
    require(!reject.Acquire(rig,SL::Device(),SL::Drain),"combined bypass");
    check("oneSurface",combined+high);
    auto hold=vis;
    vis.reset();map.reset();
    check("held",combined+high);
    surface.reset();
    check("remainingPair",rig);
    auto cubeId=hold->returns,maskId=hold->apertures;
    hold.reset();
    check("shutdown",0);
    require(!glIsTexture(cubeId) && !glIsTexture(maskId) && !SL::surfaceBytes.load() &&
            GpuMemoryCharge::Usage().peak==combined+high+SL::MiB,"release or transfer peak");
    std::cout<<"Round-trip, ten refusals, overlap, transfer and retirement passed.\n";
}
int main(int argc,char** argv) try {
    if(argc==1){
        static_assert(267752188+683268==SL::Maximum);
        return 0;
    }
    require(argc==9,"arguments");
    SDL_SetMainReady();
    require(SDL_Init(SDL_INIT_VIDEO)==0,"SDL init");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,6);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
    auto w=SDL_CreateWindow("Resource admission",0,0,16,16,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
    require(w,SDL_GetError());
    auto ctx=GLContextThread::CreateContext(w);
    require(ctx && gladLoadGLLoader(SDL_GL_GetProcAddress),"GL startup");
    std::cout<<glGetString(GL_RENDERER)<<' '<<glGetString(GL_VERSION)<<std::endl;
    storage(argv);
    GLContextThread::DeleteContext(ctx);
    SDL_DestroyWindow(w);
    SDL_Quit();
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<std::endl;return 2;}
