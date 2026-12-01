// The shared studio owns only display helpers. The document and its instances retain authoring ownership.
bool ThumbnailService::State::PrepareStudioFloor(SceneRenderResources& resources,Vec3f lo,Vec3f hi,std::string& error)
{
    if(!studioFloor){
        auto entity=studio.CreateEntity("Preview floor");if(!entity){error="Could not create the preview floor.";return false;}
        auto id=studio.RenderData().Identify(static_cast<entt::entity>(*entity));
        auto mesh=resources.PublishGeometry(GeometryProvider(1));
        MaterialAuthoringDesc surface;surface.baseColor={.24f,.255f,.275f,1};surface.roughness=1.f;surface.doubleSided=false;
        if(!floorMaterial){auto published=resources.CreateMaterial(surface);if(published)floorMaterial=*published;}
        if(!id || !mesh || !floorMaterial || !resources.AssignRenderable(*entity,{*mesh,floorMaterial,0,false,false,false})){
            (void)studio.DestroyEntity(*entity);error="Preview floor resources are unavailable.";return false;
        }
        const Component::VisibilityComponent layer{true,4};
        auto& data=studio.RenderData();
        if(!(data.Get<Component::VisibilityComponent>(*id)?data.Replace(*id,layer):data.Add(*id,layer))){
            (void)studio.DestroyEntity(*entity);error="Could not isolate the preview floor.";return false;
        }
        studioFloor=*entity;
    }
    const auto center=(lo+hi)*.5f;const auto diameter=std::max(.001f,glm::length(hi-lo));
    const Vec3f position{center.x,lo.y-diameter*.001f,center.z},scale{16.f*diameter,1.f,16.f*diameter};
    if((position!=floorPosition && !studio.SetLocalPose(studioFloor,position,Quat(1,0,0,0))) ||
        (scale!=floorScale && !studio.SetLocalScale(studioFloor,scale))){error="Could not position the preview floor.";return false;}
    floorPosition=position;floorScale=scale;return true;
}

bool ThumbnailService::State::PrepareInstalledSky(InstalledVisual sky,std::string& status)
{
    const auto* directory=InstalledSkyDirectory(sky);if(!directory){status="Unsupported preview environment.";return false;}
    Asset::TextureDesc format;format.kind=Asset::TextureKind::Cube;format.colorSpace=Asset::TextureColorSpace::Linear;
    format.mips=Asset::TextureMipIntent::None;format.orientation=Asset::ImageOrientation::TopLeft;
    if(preparingSky!=sky){skyResult={};preparingSky.reset();}
    if(skyResult.valid()){
        if(skyResult.wait_for(std::chrono::seconds(0))!=std::future_status::ready){
            preparingEnvironment=true;status="Preparing skybox…";return false;
        }
        auto result=skyResult.get();preparingSky.reset();
        if(!result){status=result.error().message;return false;}
        auto publish=Manager::AssetsManager::PreparedFileTexture(directory,format,".png",&*result);
        if(!publish){status=publish.error().message;return false;}
    }else{
        auto resident=Manager::AssetsManager::PreparedFileTexture(directory,format,".png");
        if(!resident){status=resident.error().message;return false;}
        if(!*resident){
            auto face=RuntimeAssets::TryFile(std::string("Images/")+directory+"posx.png");
            if(!face){status="The installed skybox is unavailable.";return false;}
            constexpr size_t budget=32*1024*1024;
            auto task=std::make_shared<std::packaged_task<SkyPixels()>>([path=PathFromUtf8(*face).parent_path(),format]{
                return Asset::DecodeTextureFile(path,format,".png",budget);
            });
            if(Poll(authorTicket) && Start([task](const Asset::UploadCancellation& stop){
                if(!stop.StopRequested())(*task)();
                return std::unique_ptr<ThumbnailPreparation::Prepared>{};
            },nullptr,authorTicket,budget)){
                skyResult=task->get_future();preparingSky=sky;
            }
            preparingEnvironment=true;status="Preparing skybox…";return false;
        }
    }
    return true;
}

bool ThumbnailService::State::PrepareSky(const StudioEnvironment& env,std::string& status)
{
    const auto sky=env.sky;
    if(env.projectSky.id){
        if(activeProjectSky==env.projectSky && studioSkyLease)return true;
        auto ready=LoadSky(env.projectSky);
        if(!ready){status=ready.error().detail;return false;}
        if(!*ready){preparingEnvironment=true;status="Preparing project skybox...";return false;}
    }else{
        if(activeSky==sky && !activeProjectSky.id)return true;
        if(!PrepareInstalledSky(sky,status))return false;
    }
    if(!studioSky){
        auto entity=studio.CreateEntity("Preview background");if(!entity){status="Could not create skybox.";return false;}
        auto id=studio.RenderData().Identify(static_cast<entt::entity>(*entity));const Component::VisibilityComponent layer{true,8};
        auto& data=studio.RenderData();
        if(!id || !(data.Get<Component::VisibilityComponent>(*id)?data.Replace(*id,layer):data.Add(*id,layer))){
            (void)studio.DestroyEntity(*entity);status="Could not isolate skybox.";return false;
        }
        studioSky=*entity;
    }
    auto bound=env.projectSky.id?doc.BindProjectSky(studio,studioSky.GetUUID(),env.projectSky):doc.BindPreviewSky(studio,studioSky.GetUUID(),sky);
    if(!bound){status=bound.error().detail;return false;}
    activeSky=sky;activeProjectSky=env.projectSky;studioSkyLease=doc.SkyLease(activeProjectSky);return true;
}
