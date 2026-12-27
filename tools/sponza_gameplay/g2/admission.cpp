// Isolated GL storage test. No scene publication, display path or lighting simulation.
#define SDL_MAIN_HANDLED
#include "gepch.h"
#include "Renderer/HighFidelityLighting.h"
#include "Renderer/ReflectionVisibility.h"
#include "Renderer/StaticLightingDevice.h"
#include <iostream>
#include <stdexcept>
#include <span>
using namespace GEngine;
namespace SL=GEngine::StaticLighting;

static void require(bool ok,const char* s) {
    if (!ok) throw std::runtime_error(s);
}
template<typename T> static T unwrap(Project::Result<T> r) {
    if(!r)throw std::runtime_error(r.error().detail);
    return std::move(*r);
}
static void tests() {
    auto accept=[](unsigned n,unsigned w,unsigned h,std::initializer_list<unsigned> words){
        auto it=words.begin();
        return SL::ReadLinearSides(n,w,h,[&](){require(it!=words.end(),"overread");return *it++;});
    };
    require(accept(17,4096,4,{3,3,0x80000000,1,1,0x80000002})==3,"rank");
    require(accept(17,4096,4,{0x80000000,0x80000000,0x80000000,0,0,0x80000001})==1,"empty block");
    require(!accept(1,4096,4,{4,4,0x80000000}),"unused bit");
    require(!accept(2,4096,4,{3,1,0x80000000}),"different starts");
    require(!accept(2,4096,4,{3,3,0x80000001}),"gap");
    require(!accept(1,4096,4,{0,0,0x80000000}),"no valid side");
    require(!accept(1,4096,4,{1,1,0}),"missing tag");
    require(!accept(1,2048,4,{1,1,0x80000000}),"pitch");
    require(!accept(1,4096,8,{1,1,0x80000000}),"padding");
    unsigned k=0;
    require(!SL::ReadLinearSides(8208,4096,4,[&](){unsigned i=k++;return i%3==2?(0x80000000u+32*(i/3)):~0u;}),"overflow");
    SL::Capacity c{SL::Maximum,8192*SL::MiB,8192*SL::MiB,0,true,true};
    require(c.Allows(92274688,164731812) && !c.Allows(92274688,191509276),"combined limit");
    c.pressureKnown=false;
    require(c.Ceiling()==SL::Legacy && !c.Allows(0,92274688) && !c.AllowsSurface(0,400000000,true),"unknown");
    c.pressureKnown=true;
    c.automatic=false;
    c.requested=128*SL::MiB;
    require(!c.Allows(92274688,164731812) && !c.AllowsSurface(0,400000000,true),"fixed tier");
    c.requested=SL::Maximum;
    c.available=c.Headroom()+2*164731812-1;
    require(!c.Allows(92274688,164731812),"physical pressure");
    c.managed=c.dedicated-c.available;
    c.available=c.dedicated;
    require(!c.Allows(92274688,164731812),"managed pressure");
    std::cout<<"Directory and limit checks passed\n";
}
static std::ofstream records;
static void observe(const char* step,size_t expected) {
    glFinish();
    auto cap=SL::Device();
    auto use=GpuMemoryCharge::Usage();
    records<<step<<','<<SDL_GetPerformanceCounter()<<','<<use.live<<','<<use.peak<<','
           <<SL::liveBytes.load()<<','<<SL::surfaceBytes.load()<<','<<cap.available<<','
           <<cap.dedicated<<','<<cap.Ceiling()<<','<<cap.Headroom()<<','<<use.refused<<std::endl;
    require(cap.pressureKnown && cap.automatic && cap.Ceiling()==SL::Maximum &&
        cap.Headroom()>=1024*SL::MiB && cap.available>1260*SL::MiB && use.live==expected &&
        SL::liveBytes.load()==expected && !use.refused && !glGetError(),"charge or GL state");
}
static void test(char** a) {
    using HF=HighFidelityLighting;
    const size_t depth=92274688,base=164731812,high=std::stoull(a[7]);
    Project::Descriptor project{};
    project.file=a[1];
    records.open("charges.csv");
    records<<"event,qpc,managed,peak,lighting,surface,available,dedicated,ceiling,reserve,refused\n";
    observe("empty",0);
    auto visibility=unwrap(ReflectionVisibility::Load(a[2],a[3]));
    require(visibility->layers==44 && visibility->pointOrigins.size()==29,"GERV");
    observe("gerv",depth);
    auto map=unwrap(DirectionalLightmap::Load(project,a[4],a[5],SL::Device().Ceiling()-depth));
    require(map->inputsCurrent && map->directSides==6694366 && map->chartOffset==976617 &&
            map->draws.size()==436 && !map->indexedSides && !map->mixedSurface,"GELM");
    observe("gelm",depth+base);
    // A provisional second base/atlas must fail, retaining all original stores.
    SL::Reservation second;
    require(!second.Acquire(depth,SL::Device(),SL::Drain) &&
            !second.Acquire(base,SL::Device(),SL::Drain),"legacy overlap admitted");
    observe("legacyOverlapRefused",depth+base);
    const auto signature=unwrap(HF::Pin(a[6]));
    const auto load=[&](){
        auto x=unwrap(HF::Load(a[6],signature,a[5],map,false,{},{},true));
        require(x->layout==LightmapLayout::SurfaceOpponent && !x->panelsOnly,"unexpected tier");
        std::cout<<"GEHF bytes "<<x->grid->geometry.charge.Bytes()<<' '<<x->grid->coefficients.charge.Bytes()
                 <<' '<<x->detail.charge.Bytes()<<std::endl;
        return x;
    };
    auto first=load();
    observe("surface",depth+base+high);
    require(SL::surfaceBytes.load()==high,"companion accounting");
    require(std::min(SL::Device().available,SL::Device().dedicated-SL::Device().managed)>
            1260*SL::MiB+high+2*SL::MiB,"second copy headroom");
    // No grid aliasing in this worst-case companion replacement.
    auto replacement=load();
    require(replacement->grid!=first->grid,"unexpected sharing");
    observe("overlap",depth+base+2*high);
    auto held=first;
    first.reset();
    observe("retiringOwner",depth+base+2*high);
    held.reset();
    observe("retired",depth+base+high);
    map.reset();
    observe("baseHeld",depth+base+high);
    replacement.reset();
    observe("released",depth);
    visibility.reset();
    observe("shutdown",0);
    require(GpuMemoryCharge::Usage().peak==depth+base+2*high+SL::MiB,"transfer peak");
    std::cout<<"Complete, zero retained bytes\n";
}
int main(int argc,char** argv) try {
    tests();
    if(argc==1)return 0;
    require(argc==8,"arguments");
    SDL_SetMainReady();
    require(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,6);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
    auto* w=SDL_CreateWindow("Resource admission",0,0,16,16,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
    require(w,SDL_GetError());
    auto context=GLContextThread::CreateContext(w);
    require(context,SDL_GetError());
    require(gladLoadGLLoader(SDL_GL_GetProcAddress)!=0,"OpenGL loader");
    std::cout<<glGetString(GL_RENDERER)<<' '<<glGetString(GL_VERSION)<<std::endl;
    test(argv);
    GLContextThread::DeleteContext(context);
    SDL_DestroyWindow(w);
    SDL_Quit();
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<std::endl; return 2;}
