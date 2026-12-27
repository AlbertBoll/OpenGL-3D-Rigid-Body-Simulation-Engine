// Exercise the installed legacy mesh-light pair with the ordinary Release loader.
// No texture import, alternate rendering host, edited scene or copied lighting.
#define SDL_MAIN_HANDLED
#include "gepch.h"
#include "Renderer/HighFidelityLighting.h"
#include "Renderer/StaticLightingDevice.h"
#include <iostream>
#include <stdexcept>

using namespace GEngine;
namespace SL=GEngine::StaticLighting;
static void require(bool ok,const char* detail) {
    if(!ok)throw std::runtime_error(detail);
}
template<class T> static T checked(Project::Result<T> result) {
    if(!result)throw std::runtime_error(result.error().detail);
    return std::move(*result);
}
static void account(const char* stage,std::size_t expected) {
    glFinish();
    const auto cap=SL::Device();
    const auto usage=GpuMemoryCharge::Usage();
    std::cout<<stage<<" live "<<usage.live<<" peak "<<usage.peak<<" available "<<cap.available
             <<" reserve "<<cap.Headroom()<<" refused "<<usage.refused<<std::endl;
    require(cap.pressureKnown && cap.automatic && cap.Ceiling()==SL::Maximum &&
            cap.Headroom()>=1024*SL::MiB && cap.available>1260*SL::MiB &&
            usage.live==expected && SL::liveBytes.load()==expected &&
            !usage.refused && glGetError()==GL_NO_ERROR,"memory, driver or reservation");
}
int main(int argc,char** argv) try {
    require(argc==6,"Bistro Night project, map, digest, companion, pin");
    Project::Descriptor project{};
    project.file=argv[1];
    SDL_SetMainReady();
    require(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,6);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
    auto* w=SDL_CreateWindow("Bistro lighting",0,0,16,16,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
    require(w,SDL_GetError());
    auto context=GLContextThread::CreateContext(w);
    require(context,SDL_GetError());
    require(gladLoadGLLoader(SDL_GL_GetProcAddress)!=0,"GL loader");
    std::cout<<glGetString(GL_RENDERER)<<' '<<glGetString(GL_VERSION)<<std::endl;
    account("start",0);
    constexpr size_t legacy=89509000,companion=2073651532;
    auto map=checked(DirectionalLightmap::Load(project,argv[2],argv[3],SL::Device().Ceiling()));
    require(map->inputsCurrent && map->draws.size()==1591 && map->spatial && !map->mixedSurface,"legacy map");
    std::cout<<"draws "<<map->draws.size()<<" indexed "<<map->indexedSides<<" direct "<<map->directSides<<std::endl;
    account("GELM0005",legacy);
    using HF=HighFidelityLighting;
    require(checked(HF::Pin(argv[4]))==argv[5],"companion pin");
    auto field=checked(HF::Load(argv[4],argv[5],argv[3],map,false,{},{},false));
    require(field->layout==LightmapLayout::EmissiveSurfaceReflections && field->base==map &&
            !field->panelsOnly && SL::surfaceBytes.load()==companion,"complete mesh light and reflection stores");
    account("GEHF0001",legacy+companion);
    map.reset();
    account("retained base",legacy+companion);
    field.reset();
    account("released",0);
    GLContextThread::DeleteContext(context);
    SDL_DestroyWindow(w);
    SDL_Quit();
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<std::endl;return 2;}
