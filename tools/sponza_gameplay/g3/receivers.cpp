// Read-only legacy document and shader compatibility. No scene instantiation.
#define SDL_MAIN_HANDLED
#include "gepch.h"
#include "Core/GEngine.h"
#include "Core/Window.h"
#include "Core/RuntimeAssets.h"
#include "Renderer/HighFidelityLighting.h"
#include "Renderer/StaticLightingDevice.h"
#include "Project/SceneDocument.h"
#include <iostream>

using namespace GEngine;
static void require(bool ok,const char* what){
    if(!ok)throw std::runtime_error(what);
}
template<class T> static T take(std::expected<T,SceneResourceError> result){
    if(!result)throw std::runtime_error(DescribeSceneResourceError(result.error()));
    return std::move(*result);
}
template<class T> static T fromProject(Project::Result<T> result){
    if(!result)throw std::runtime_error(result.error().detail);
    return std::move(*result);
}

int main(int argc,char** argv) try {
    require(argc>=9 && (argc-5)%4==0,"assets, Day field, two projects and scene specifications");
    SDL_SetMainReady();
    Log::Initialize();
    require(SDL_setenv("GENGINE_ASSET_ROOT",argv[1],1)==0,"asset root");
    require(bool(RuntimeAssets::Initialize("GEngineEditor")),"Release assets");
    Project::Descriptor projects[2]{};
    projects[0].file=argv[3];
    projects[1].file=argv[4];
    for(int i=5;i<argc;i+=4){
        const auto& project=projects[std::stoi(argv[i])];
        auto scene=fromProject(Project::SceneDocument::ReadPreview(project,argv[i+1]));
        require(scene.id==std::stoull(argv[i+2],nullptr,16) && scene.entities.size()==std::stoul(argv[i+3]),"document mismatch");
        auto& ref=scene.view.reflectionVisibility;
        bool gameplay=scene.id==0x96dcf5ea39ca73fbULL;
        require((ref && !ref->radianceSha256.empty())==gameplay,"unexpected radiance dependency");
        if(gameplay)require(ref->RadianceUri()=="project://Assets/Reflection Visibility/Sponza Night Gameplay.gerc","companion path");
        std::cout<<"Parsed "<<argv[i+1]<<" "<<scene.entities.size()<<" entities"<<std::endl;
    }
    const auto day=fromProject(HighFidelityLighting::Preview(argv[2],false));
    {
        EngineContext root;
        WindowProperties p;
        p.m_Title="Release lighting receivers";
        p.m_Width=p.m_Height=p.m_MinWidth=p.m_MinHeight=64;
        p.flag={WindowFlags::INVISIBLE};
        p.m_IsVsync=false;
        require(bool(root.Initialize({p})),"hidden context");
        std::cout<<glGetString(GL_RENDERER)<<" "<<glGetString(GL_VERSION)<<std::endl;
        auto resources=take(SceneRenderResources::Create(root));
        MaterialAuthoringDesc material;
        material.response.emplace();
        auto handle=take(resources->CreateMaterial(material));
        auto link=[&](const char* label,LightmapLayout layout,ReflectionReceiver reflection,bool direct){
            auto kind=WithDirectionalLightmap(LightingReceiver(IndirectReceiver::LocalProbe,reflection,direct),layout);
            for(int step=0;!take(resources->PrepareLocalProbeReceivers(kind,false));++step)
                require(step<24,"incomplete shader preparation");
            auto programs=resources->LocalProbeReceivers(kind);
            require(!programs.empty() && programs[0].materialProgram && programs[0].shader.IsLinked(),"opaque receiver");
            auto room=StaticLighting::Device();
            require(room.pressureKnown && room.available>1260*StaticLighting::MiB && !GpuMemoryCharge::Usage().refused &&
                    glGetError()==GL_NO_ERROR,"driver or budget");
            std::cout<<"Linked "<<label<<" layout "<<int(layout)<<" free "<<room.available<<std::endl;
        };
        link("ordinary",LightmapLayout::None,ReflectionReceiver::None,false);
        link("Sponza Day",day,ReflectionReceiver::Depth,false);
        link("Bistro Night",LightmapLayout::EmissiveSurfaceReflections,ReflectionReceiver::None,true);
        link("mixed",LightmapLayout::MixedSurface,ReflectionReceiver::None,false);
        require(resources->PrepareRetirement(),"receiver retirement");
    }
    const auto usage=GpuMemoryCharge::Usage();
    require(!usage.live && !usage.refused,"resource leak");
    std::cout<<"Retired live "<<usage.live<<" peak "<<usage.peak<<std::endl;
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 2;}
