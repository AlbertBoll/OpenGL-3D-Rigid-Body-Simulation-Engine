#pragma once
#include "Core/RenderTarget.h"
#include "ToneDisplayReference.h"
#include "Renderer/FrameSubmission.h"
#include "Renderer/RenderExtraction.h"
#include "../../GEngine/src/Core/FramebufferBackend.h"
#include "../../GEngine/src/Assets/TextureBackend.h"
#include "../../GEngine/src/Renderer/EnvironmentProcessing.h"
#include "Managers/AssetsManager.h"
#include <fstream>

namespace Rbs
{
    // Opt-in, on the ordinary RBS graphics owner. Only this fixture reads pixels.
    inline bool CheckHdrResolve(GEngine::SceneRenderResources& resources,const std::filesystem::path& directory)
    {
        using namespace GEngine;
        using Native=FramebufferDetail::Backend;
        std::ofstream report(directory/"hdr-resolve.tsv",std::ios::out);
        if(!report)return false;
        auto fail=[&](std::string_view message){report<<"FAIL\t"<<message<<'\n';return false;};
        constexpr unsigned w=65,h=63, samples=4;
        const auto before=GpuMemoryCharge::Usage();
        auto target=RenderTarget::Create(w,h,samples);
        if(!target)return fail(target.error().message);
        const auto allocated=GpuMemoryCharge::Usage();
        const auto bytes=std::uint64_t(w)*h*(8*samples+4*samples+8+4);
        report<<"logical_bundle_bytes\t"<<allocated.live-before.live<<"\nlogical_limit\t"<<allocated.limit<<'\n';
        if(allocated.live-before.live!=bytes)return fail("HDR, depth/stencil, resolve or presentation charge");
        const auto surface=RenderTargetSurface::Display;
        const auto storage=target->Buffer(surface).StorageIdentity();
        std::array<std::byte,w*h*4> rampPixels{};
        const glm::vec3 ramp[]{glm::vec3(0),glm::vec3(.004f),glm::vec3(.08f),glm::vec3(.18f),glm::vec3(.8f),
            {4.f,.5f,.125f},{16.f,2.f,.25f},{65504.f,32.f,1.f}};
        for(auto value:ramp){
            const glm::vec4 clear(value,1.f);
            glClearNamedFramebufferfv(Native::Name(target->Buffer()),GL_COLOR,0,&clear.x);
            if(!target->BindAndBlitToScreen())return fail("ramp resolve");
            auto measured=target->Buffer(RenderTargetSurface::Resolved).ReadLinearPixel(0,0,0);
            if(!measured)return fail("linear ramp readback");
            const glm::dvec3 rgb((*measured)[0],(*measured)[1],(*measured)[2]);
            for(float ev:{-8.f,-1.f,0.f,1.f,8.f})for(bool clip:{false,true})for(bool raw:{false,true}){
                if(!target->SetAuthoredDisplay(ev,raw?ToneMapping::RawClipping:ToneMapping::PbrNeutral) || !target->SetHdrInspection(clip?HdrInspection::SimulatedSdr:HdrInspection::Radiance,0) ||
                    !target->RefreshDisplay(target->Buffer(surface)) || !target->Buffer(surface).ReadColor(0,rampPixels))return fail("tone ramp display");
                const auto expected=ToneReference::Display(rgb,ev,0.,clip,raw);
                report<<(raw?"raw-ramp\t":"tone-ramp\t")<<rgb.r<<'\t'<<rgb.g<<'\t'<<rgb.b<<'\t'<<ev<<'\t'<<clip;
                for(int c=0;c<3;++c){
                    const auto actual=std::to_integer<int>(rampPixels[c]);report<<'\t'<<actual<<'/'<<expected[c];
                    if(std::abs(actual-expected[c])>2)return fail("tone operator reference");
                }
                report<<'\n';
            }
        }
        if(target->SetAuthoredDisplay(1.f,static_cast<ToneMapping>(255)) || target->DisplayToneMapping()!=ToneMapping::RawClipping ||
            !target->SetAuthoredDisplay(8.f,ToneMapping::PbrNeutral))return fail("tone operator validation");
        if(target->SetExposureEV(std::numeric_limits<float>::quiet_NaN()) || target->SetExposureEV(8.01f) ||
            target->ExposureEV()!=8.f || target->Buffer(surface).StorageIdentity()!=storage)return fail("exposure validation or storage");
        if(!target->PrepareOverlay(true))return fail("overlay setup");
        const glm::vec4 ink(.25f,.5f,.75f,1.f);
        glClearNamedFramebufferfv(Native::Name(target->OverlayBuffer()),GL_COLOR,0,&ink.x);
        for(float ev:{-8.f,8.f}){
            if(!target->SetExposureEV(ev) || !target->RefreshDisplay(target->Buffer(surface)) ||
                !target->Buffer(surface).ReadColor(0,rampPixels))return fail("overlay readback");
            for(int c=0;c<3;++c)if(std::abs(std::to_integer<int>(rampPixels[c])-std::lround(255*ink[c]))>1)
                return fail("overlay affected by exposure");
        }
        if(!target->PrepareOverlay(false) || !target->SetExposureEV(0.f) || !target->SetHdrInspection(HdrInspection::Off,0))
            return fail("restore after ramp");
        auto scene=CreateRefPtr<_Scene>();
        auto object=scene->CreateEntity("HDR emissive reference");
        auto lens=scene->CreateEntity("HDR probe camera");
        if(!object || !lens)return fail("reference scene creation");
        lens->AddOrReplaceComponent<Component::RenderCameraComponent>();
        auto id=scene->RenderData().Identify(*lens);
        auto mesh=resources.PublishGeometry(GeometryTemplates::Plane{3,3});
        auto picking=MousePickFrameBuffer::Create(w,h);
        auto sun=CascadeShadowFrameBuffer::Create(8,8,4);
        auto point=PointShadowFrameBuffer::Create(8,8);
        auto submit=FrameSubmission::Create();
        if(!id || !mesh || !picking || !sun || !point || !submit)return fail("reference submission resources");
        const glm::vec3 eye(0,3,2);
        const FrameCamera camera{*id,glm::lookAt(eye,glm::vec3(0),glm::vec3(0,1,0)),
            glm::perspective(glm::radians(45.f),float(w)/h,.1f,20.f),eye,0,0,w,h};
        const float splits[]{2,4,8,12,20};
        const glm::vec4 black(0,0,0,1);
        EntityPickTable table;
        const auto& linear=target->Buffer(RenderTargetSurface::Resolved);
        for(float expected:{.18f,1.f,4.f,16.f,2.f}){
            const bool transparent=expected==2.f;
            MaterialAuthoringDesc material;material.doubleSided=true;material.baseColor={0,0,0,1};
            material.emissive.fill(transparent?4.f:expected);
            if(transparent){material.kind=MaterialKind::Transparent;material.opacity=.5f;}
            auto handle=resources.CreateMaterial(material);
            if(!handle || !resources.AssignRenderable(*object,{*mesh,*handle}))return fail("emissive material");
            auto access=resources.Publication().BeginFrame();RenderExtractionStats extraction;
            auto frame=ExtractRenderFrame(*scene,resources.ForFrame(access),extraction,{&camera,1});
            if(!frame)return fail("frame extraction");
            FrameSubmissionDesc desc{*target,*picking,*point,*sun,resources.Pipelines(),splits,glm::radians(45.f),float(w)/h,.1f,20.f,.1f,20.f};
            desc.backgroundColor=&black;desc.pickingEnabled=false;desc.hideSkybox=true;
            if(auto drawn=submit->Submit(*frame,desc,table);!drawn)return fail(DescribeSubmissionError(drawn.error()));
            if(auto displayed=target->BindAndBlitToScreen();!displayed)return fail(displayed.error().message);
            auto pixel=linear.ReadLinearPixel(0,w/2,h/2);
            if(!pixel)return fail(pixel.error().message);
            const float tolerance=2*std::ldexp(1.f,std::ilogb(expected)-10);
            report<<(transparent?"transparent":"emission")<<'\t'<<expected<<'\t'<<(*pixel)[0]<<'\t'<<(*pixel)[1]<<'\t'<<(*pixel)[2]<<'\t'<<tolerance<<'\n';
            for(unsigned i=0;i<3;++i)if(!std::isfinite((*pixel)[i]) || std::abs((*pixel)[i]-expected)>tolerance)return fail("resolved HDR radiance");
            std::array<std::byte,w*h*4> display{};
            if(!target->Buffer(RenderTargetSurface::Display).ReadColor(0,display))return fail("compatibility output read");
            const int encoded=std::to_integer<int>(display[4*((h/2)*w+w/2)]);
            const int reference=ToneReference::Display(glm::dvec3(expected),0.,0.,false).r;
            report<<"display\t"<<encoded<<'\t'<<reference<<'\n';
            if(std::abs(encoded-reference)>1)return fail("compatibility transfer");
            if(!transparent) {
                for(float ev:{0.f,-2.f,-4.f}) for(auto mode:{HdrInspection::Radiance,HdrInspection::SimulatedSdr}) {
                    if(!target->SetHdrInspection(mode,ev))return fail("inspection display");
                    auto embedded=target->DisplayColorView();
                    if(!embedded)return fail("embedded display view");
                    auto image=Asset::AssetDetail::TextureBackend::Name(Asset::TextureView(*embedded));
                    if(!image)return fail("embedded display image");
                    std::array<GLubyte,4> ui{},native{};
                    glGetTextureSubImage(*image,0,w/2,h/2,0,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,4,ui.data());
                    if(!target->Buffer(RenderTargetSurface::Display).Present())return fail("native presentation");
                    GLint readFbo{};glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&readFbo);
                    glBindFramebuffer(GL_READ_FRAMEBUFFER,0);glReadPixels(w/2,h/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,native.data());
                    glBindFramebuffer(GL_READ_FRAMEBUFFER,readFbo);
                    const int wanted=ToneReference::Display(glm::dvec3(expected),0.,ev,mode==HdrInspection::SimulatedSdr).r;
                    report<<"comparison\t"<<expected<<'\t'<<ev<<'\t'<<(mode==HdrInspection::Radiance?"HDR":"simulated-SDR")
                          <<'\t'<<wanted<<'\t'<<int(ui[0])<<'\t'<<int(native[0])<<'\n';
                    for(unsigned i=0;i<3;++i)if(std::abs(int(ui[i])-wanted)>1 || std::abs(int(native[i])-int(ui[i]))>1)
                        return fail("embedded/native comparison pixel");
                }
                if(!target->SetHdrInspection(HdrInspection::Off,0))return fail("restore normal presentation");
            }
            if(expected==16.f){
                std::array<float,w*h> values{};
                glGetTextureImage(Native::Color(linear),0,GL_RED,GL_FLOAT,sizeof(values),values.data());
                std::array<unsigned,5> coverage{};
                for(float v:values){
                    const int count=int(std::lround(v/4.f));
                    if(count<0 || count>4 || std::abs(v-float(count*4))>tolerance)return fail("nonlinear MSAA edge");
                    ++coverage[count];
                }
                report<<"edge_counts";for(auto n:coverage)report<<'\t'<<n;report<<'\n';
                if(!coverage[0] || !coverage[4] || !(coverage[1]+coverage[2]+coverage[3]))return fail("missing sample coverage");
            }
        }
        const auto oldRender=target->Buffer().StorageIdentity(),oldResolved=linear.StorageIdentity();
        const auto oldDisplay=target->Buffer(RenderTargetSurface::Display).StorageIdentity();
        auto held=linear.AcquireColor();
        if(!held)return fail("cannot hold resolved generation");
        {
            GpuMemoryCharge pressure;
            const auto usage=GpuMemoryCharge::Usage();
            // Admit the new scene and depth, then refuse its resolve. No artificial GL allocations.
            const auto candidateScene=std::uint64_t(71)*67*4*(8+4);
            if(usage.limit-usage.live<=candidateScene ||
               !pressure.Resize(GpuMemoryKind::Transfer,usage.limit-usage.live-candidateScene))return fail("fixture reservation");
            const auto live=GpuMemoryCharge::Usage().live;
            auto refused=target->OnResize(71,67);
            if(refused || refused.error().code!=FramebufferErrorCode::Allocation || GpuMemoryCharge::Usage().live!=live ||
               target->Buffer().StorageIdentity()!=oldRender || linear.StorageIdentity()!=oldResolved ||
               target->Buffer(RenderTargetSurface::Display).StorageIdentity()!=oldDisplay)return fail("partial bundle replacement");
            report<<"allocation_refusal\t"<<refused.error().message<<'\n';
        }
        auto unsupported=target->SetSamples(3);
        if(unsupported || unsupported.error().code!=FramebufferErrorCode::Unsupported || target->GetSamples()!=4)return fail("unsupported sample substitution");
        if(!target->OnResize(71,67) || !target->OnResize(0,0) || *target || !target->OnResize(w,h))return fail("odd resize or zero extent restoration");
        const auto used=GpuMemoryCharge::Usage().live;
        auto name=Asset::AssetDetail::TextureBackend::Name(Asset::TextureView(*held));
        if(!name)return fail("retiring generation lost");
        std::array<float,4> oldPixel{};
        glGetTextureSubImage(*name,0,w/2,h/2,0,1,1,1,GL_RGBA,GL_FLOAT,sizeof(oldPixel),oldPixel.data());
        if(std::abs(oldPixel[0]-2.f)>.004f)return fail("retiring generation content");
        *held={};
        const auto retired=used-GpuMemoryCharge::Usage().live;
        report<<"retired_bytes\t"<<retired<<'\n';
        if(retired!=std::uint64_t(w)*h*8 || glGetError()!=GL_NO_ERROR)return fail("retiring generation charge or driver error");
        if(const char* sourcePath=SDL_getenv("GENGINE_HDR_LIGHT_REFERENCE");sourcePath && *sourcePath) {
            auto decoded=Asset::DecodeRadiancePanorama(std::filesystem::path(sourcePath));
            if(!decoded)return fail("constant HDR input");
            auto source=std::make_shared<Project::PreparedEnvironment>();
            auto& record=source->record;record.panorama.uri="constant";record.panorama.revision=decoded->sha256;
            record.width=decoded->width;record.height=decoded->height;record.edge=256;record.irradianceEdge=32;record.specularEdge=128;
            source->radiance=std::make_shared<Asset::RadiancePanorama>(std::move(*decoded));
            auto processing=EnvironmentProcessing::Begin(resources,source);
            if(!processing)return fail("constant environment admission");
            for(;;) {
                auto ready=(*processing)->Advance();if(!ready)return fail(ready.error().detail);
                if(*ready)break;
                glFlush();SDL_Delay(1);
            }
            const auto environment=(*processing)->Completed();
            auto lamp=scene->CreateEntity("Direct-only reference");
            if(!lamp || !environment)return fail("lighting reference setup");
            const auto sample=[&](std::string_view label,bool ibl,bool sky)->std::optional<glm::vec3> {
                auto access=resources.Publication().BeginFrame();RenderExtractionStats extraction;
                auto frame=ExtractRenderFrame(*scene,resources.ForFrame(access),extraction,{&camera,1});
                if(!frame)return {};
                FrameSubmissionDesc desc{*target,*picking,*point,*sun,resources.Pipelines(),splits,glm::radians(45.f),float(w)/h,.1f,20.f,.1f,20.f};
                desc.pickingEnabled=false;desc.hideSkybox=!sky;desc.backgroundColor=&black;
                if(ibl)desc.environmentLighting=environment;
                desc.iblIntensity=1;desc.skyIntensity=environment->RadianceScale();
                if(!submit->Submit(*frame,desc,table) || !target->BindAndBlitToScreen())return {};
                auto pixel=target->Buffer(RenderTargetSurface::Resolved).ReadLinearPixel(0,w/2,h/2);
                if(!pixel)return {};
                report<<label<<'\t'<<(*pixel)[0]<<'\t'<<(*pixel)[1]<<'\t'<<(*pixel)[2]<<'\n';
                return glm::vec3((*pixel)[0],(*pixel)[1],(*pixel)[2]);
            };
            const auto material=[&](float base,float metallic){
                MaterialAuthoringDesc m;m.doubleSided=true;m.roughness=.25f;m.metallic=metallic;m.baseColor={base,base,base,1};
                auto handle=resources.CreateMaterial(m);
                return handle && resources.AssignRenderable(*object,{*mesh,*handle}).has_value();
            };
            if(!material(1,0))return fail("white dielectric");
            auto unlit=sample("unlit_ambient",false,false);
            Component::RenderLightComponent light;light.intensity=16;light.castShadows=false;
            lamp->AddOrReplaceComponent<Component::RenderLightComponent>(light);
            lamp->Transform().QuatRotation=glm::rotation(glm::vec3(0,0,-1),glm::normalize(glm::vec3(0,-1,-1)));
            auto direct=sample("direct_plus_ambient",false,false);
            if(!direct || !unlit || !glm::all(glm::greaterThan(*direct-*unlit,glm::vec3(1))))return fail("isolated direct light");
            const auto isolated=*direct-*unlit;
            report<<"direct_only\t"<<isolated.r<<'\t'<<isolated.g<<'\t'<<isolated.b<<'\n';
            lamp->RemoveComponent<Component::RenderLightComponent>();
            auto white=sample("white_dielectric_ibl",true,false);
            if(!material(0,0))return fail("black dielectric");
            auto dielectric=sample("dielectric_specular_only",true,false);
            if(!white || !dielectric)return fail("diffuse isolation");
            // Identical F0, normal and roughness preserve the specular term across these two draws.
            const auto diffuse=*white-*dielectric;
            report<<"diffuse_only\t"<<diffuse.r<<'\t'<<diffuse.g<<'\t'<<diffuse.b<<'\n';
            if(!material(1,1))return fail("white metal");
            auto specular=sample("metal_specular_only",true,false);
            Asset::SamplerDesc sampler;sampler.wrapU=sampler.wrapV=sampler.wrapW=Asset::SamplerWrap::ClampToEdge;
            auto cube=resources.PublishShape("SkyBox");auto clamp=Manager::AssetsManager::GetSampler(sampler);
            if(!cube || !clamp)return fail("sky mesh or sampler");
            MaterialTextureAssignment map{"u_skyBoxDay",{environment->Sky(),*clamp}};
            SceneMaterialDesc skymat;skymat.kind=SceneMaterialKind::Sky;skymat.doubleSided=true;skymat.textures={&map,1};
            auto sky=resources.PublishMaterial(skymat);
            if(!sky || !resources.AssignRenderable(*object,{*cube,*sky,0,false,false,false}))return fail("sky material");
            auto skyRgb=sample("sky_only",false,true);
            const glm::vec3 radiance(4,2,1);
            if(!specular || !skyRgb || !glm::all(glm::lessThan(glm::abs(*skyRgb-radiance),glm::vec3(.02f))) ||
               diffuse.r<=1 || specular->r<=1 || !glm::all(glm::lessThan(glm::abs(*white-radiance),glm::vec3(.04f))))
                return fail("resolved indirect or sky radiance");
        }
        report<<"PASS\n";return bool(report);
    }
}
