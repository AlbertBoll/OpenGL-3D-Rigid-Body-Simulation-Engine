#pragma once
#include "Core/RenderTarget.h"
#include "ToneDisplayReference.h"
#include "Renderer/FrameSubmission.h"
#include "Renderer/RenderExtraction.h"
#include "../../GEngine/src/Core/FramebufferBackend.h"
#include <fstream>

namespace Rbs
{
    // Explicit ordinary-RBS fixture only. The product never reads these images back.
    inline bool CheckBloom(GEngine::SceneRenderResources& resources,GEngine::RenderTarget& nativeView,const std::filesystem::path& directory)
    {
        using namespace GEngine;
        using Native=FramebufferDetail::Backend;
        std::ofstream out(directory/"bloom.tsv");
        if(!out)return false;
        out.precision(9);
        auto fail=[&](const char* reason){out<<"FAIL\t"<<reason<<'\n';return false;};
        auto made=RenderTarget::Create(385,387,4);
        if(!made)return fail(made.error().message);
        auto& t=*made;
        const auto& display=t.Buffer(RenderTargetSurface::Display);
        auto clear=[&](float r,float g,float b){const GLfloat c[]{r,g,b,1};glClearNamedFramebufferfv(Native::Name(t.Buffer()),GL_COLOR,0,c);};
        auto draw=[&](){return bool(t.BindAndBlitToScreen());};
        auto read=[](const FrameBuffer& f){
            const auto& d=f.Description();
            std::vector<glm::vec4> pixels(size_t(d.Width)*d.Height);
            glGetTextureImage(Native::Color(f),0,GL_RGBA,GL_FLOAT,GLsizei(pixels.size()*sizeof(pixels[0])),pixels.data());
            return pixels;
        };
        auto show=[&](BloomSettings setting){return t.SetBloom(setting) && t.RefreshDisplay(display);};
        clear(0,0,0);
        if(!draw() || t.BloomReconstructions() || !t.BloomLevels().empty())return fail("disabled bypass");
        const auto base=GpuMemoryCharge::Usage().live;
        const BloomSettings active{true,.04f,1};
        if(!show({true,0,1}) || t.BloomReconstructions() || t.BloomStorageBytes())return fail("zero strength bypass");
        if(!show(active) || t.BloomLevels().size()!=5)return fail("active pyramid admission");
        if(GpuMemoryCharge::Usage().live-base!=t.BloomStorageBytes())return fail("intermediate allocation charge");
        for(const auto& level:t.BloomLevels()){
            const auto& d=level.Description();
            if(d.Colors[0]!=FramebufferFormat::RGBA16F || d.Depth!=FramebufferFormat::None || d.Samples!=1)return fail("level format");
            for(const auto& other:t.BloomLevels())
                if(&other!=&level && Native::Color(other)==Native::Color(level))return fail("aliased levels");
            if(Native::Color(level)==Native::Color(t.Buffer(RenderTargetSurface::Resolved)))return fail("aliased scene");
            out<<"level\t"<<d.Width<<'\t'<<d.Height<<'\t'<<std::uint64_t(d.Width)*d.Height*8<<'\n';
        }
        for(unsigned side:{1u,3u,7u,15u,385u}){
            if(!t.OnResize(side,side==385?387:side))return fail("odd extent admission");
            for(float radiance:{0.f,.18f,1.f,4.f,16.f,65504.f}){
                const glm::vec3 expected(radiance,radiance*.5f,radiance*.25f);
                clear(expected.r,expected.g,expected.b);
                if(!draw())return fail("uniform resolve");
                float error=0;
                for(const auto& level:t.BloomLevels())for(const auto pixel:read(level))for(int c=0;c<3;++c){
                    if(!std::isfinite(pixel[c]))return fail("non-finite constant");
                    const float delta=std::abs(pixel[c]-expected[c]);
                    error=std::max(error,radiance?delta/expected[c]:delta);
                }
                out<<"constant\t"<<side<<'\t'<<t.BloomLevels().size()<<'\t'<<radiance<<'\t'<<error<<'\n';
                if(error>(radiance?.01f:0.f))return fail("constant field or black level");
                if(side==7 && radiance==4.f){
                    const auto reuses=t.BloomReconstructions();
                    const auto storage=display.StorageIdentity();
                    for(const auto mode:{ToneMapping::RawClipping,ToneMapping::PbrNeutral}){
                        if(!t.SetAuthoredDisplay(-2.f,mode) || !t.RefreshDisplay(display))return fail("cached tone selection");
                        const auto codes=ToneReference::Display(glm::dvec3(expected),-2.,0.,false,mode==ToneMapping::RawClipping);
                        const auto pixel=read(display).front();
                        for(int c=0;c<3;++c)if(std::abs(std::lround(pixel[c]*255)-codes[c])>1)return fail("fused tone selection");
                    }
                    if(t.BloomReconstructions()!=reuses || display.StorageIdentity()!=storage || !t.SetExposureEV(0.f))
                        return fail("tone edit rebuilt Bloom or display storage");
                    out<<"retained-tone-switch\tPASS\n";
                }
            }
        }
        // Area-weighted integral of the complete, guarded reconstruction. Sweep the
        // subpixel position across two successive pixel phases with fixed total incident energy.
        const glm::dvec3 energy(256,128,32);
        const int cx=t.GetWidth()/2,cy=t.GetHeight()/2;
        for(float radius:{.5f,1.f,1.5f}){
            if(!t.SetBloom({true,.04f,radius}))return fail("radius");
            for(int step=0;step<=8;++step){
                const int x=cx+step/4;
                const float fraction=(step%4)*.25f;
                clear(0,0,0);glEnable(GL_SCISSOR_TEST);
                for(int j=0;j<2;++j){
                    glScissor(x+j,cy,1,1);const auto v=energy*double(j?fraction:1.f-fraction);
                    clear(float(v.r),float(v.g),float(v.b));
                }
                glDisable(GL_SCISSOR_TEST);
                if(!draw())return fail("moving impulse resolve");
                const auto& level=t.BloomLevels().front();
                glm::dvec3 total{};double moment=0;
                const auto pixels=read(level);const auto w=level.Description().Width;
                for(size_t i=0;i<pixels.size();++i){
                    const auto rgb=glm::dvec3(pixels[i])*4.;total+=rgb;moment+=rgb.r*(2.*(i%w)+1.);
                }
                const auto relative=glm::abs(total/energy-1.);
                const double offset=moment/total.r-(x+.5+fraction);
                out<<"motion\t"<<radius<<'\t'<<step<<'\t'<<total.r<<'\t'<<total.g<<'\t'<<total.b<<'\t'<<offset<<'\n';
                if(!glm::all(glm::lessThanEqual(relative,glm::dvec3(.02))) || !std::isfinite(offset) || std::abs(offset)>.25)
                    return fail("interior impulse integral or centroid");
            }
        }
        // Recover the real fused output from the production display at overlapping gains.
        // Select the brightest non-compressed RGB triple to bound inverse quantization error.
        const auto count=t.BloomReconstructions();
        if(!show({true,.2f,1.5f}) || t.BloomReconstructions()!=count)return fail("strength-only recomposition");
        std::vector<glm::dvec3> linear(size_t(t.GetWidth())*t.GetHeight(),glm::dvec3(0));
        std::vector<std::byte> bytes(linear.size()*4);
        for(int stop=-12;stop<=12;stop+=2){
            const float ev=float(stop);
            if(!t.SetHdrInspection(HdrInspection::Radiance,ev) || !display.ReadColor(0,bytes))return fail("fused output readback");
            for(size_t i=0;i<linear.size();++i){
                glm::ivec3 code;
                for(int c=0;c<3;++c)code[c]=std::to_integer<int>(bytes[i*4+c]);
                if(std::max({code.r,code.g,code.b})<225)linear[i]=ToneReference::RecoverLowRange(code,std::exp2(ev));
            }
        }
        glm::dvec3 composed{};for(const auto v:linear)composed+=v;
        out<<"fused_energy\t"<<composed.r<<'\t'<<composed.g<<'\t'<<composed.b<<'\n';
        if(!glm::all(glm::lessThanEqual(glm::abs(composed/energy-1.),glm::dvec3(.02))))return fail("fused energy");
        if(!show(active) || t.BloomReconstructions()!=count+1 || !t.SetHdrInspection(HdrInspection::Off,0))return fail("radius invalidation");

        // A directional light reflected by a flat metal and a calibrated emissive
        // plane use different PBR paths and the same silhouette on a black field.
        auto scene=CreateRefPtr<_Scene>();
        auto object=scene->CreateEntity("Bloom surface"),lamp=scene->CreateEntity("Directional"),lens=scene->CreateEntity("Camera");
        if(!object || !lamp || !lens)return fail("fixture scene");
        lens->AddOrReplaceComponent<Component::RenderCameraComponent>();
        auto view=scene->RenderData().Identify(*lens);
        auto mesh=resources.PublishGeometry(GeometryTemplates::Plane{1,1});
        auto pick=MousePickFrameBuffer::Create(t.GetWidth(),t.GetHeight());auto sun=CascadeShadowFrameBuffer::Create(8,8,4);
        auto point=PointShadowFrameBuffer::Create(8,8);auto submission=FrameSubmission::Create();
        if(!view || !mesh || !pick || !sun || !point || !submission)return fail("reference resources");
        const glm::vec3 eye(0,100,0);
        const FrameCamera camera{*view,glm::lookAt(eye,glm::vec3(0),glm::vec3(0,0,-1)),
            glm::ortho(-4.f,4.f,-4.f,4.f,.1f,200.f),eye,0,0,unsigned(t.GetWidth()),unsigned(t.GetHeight())};
        Component::RenderLightComponent light;light.intensity=64;light.castShadows=false;
        lamp->AddOrReplaceComponent<Component::RenderLightComponent>(light);
        lamp->Transform().QuatRotation=glm::rotation(glm::vec3(0,0,-1),glm::vec3(0,-1,0));
        auto surface=[&](bool reflected,float emission){
            MaterialAuthoringDesc m;m.metallic=1;m.roughness=1;m.doubleSided=true;
            const float baseColor=reflected?1.f:0.f;m.baseColor={baseColor,baseColor,baseColor,1};m.emissive.fill(emission);
            auto handle=resources.CreateMaterial(m);if(!handle || !resources.AssignRenderable(*object,{*mesh,*handle}))return false;
            auto access=resources.Publication().BeginFrame();RenderExtractionStats stats;
            auto frame=ExtractRenderFrame(*scene,resources.ForFrame(access),stats,{&camera,1});if(!frame)return false;
            const float splits[]{20,40,80,120,200};const glm::vec4 black(0,0,0,1);EntityPickTable table;
            FrameSubmissionDesc desc{t,*pick,*point,*sun,resources.Pipelines(),splits,glm::radians(45.f),1,.1f,200.f,.1f,200.f};
            desc.pickingEnabled=false;desc.hideSkybox=true;desc.backgroundColor=&black;
            auto submitted=submission->Submit(*frame,desc,table);
            if(!submitted){out<<"submission_error\t"<<DescribeSubmissionError(submitted.error())<<'\n';return false;}
            return draw();
        };
        if(!surface(true,0))return fail("reflected surface");
        const auto center=t.Buffer(RenderTargetSurface::Resolved).ReadLinearPixel(0,cx,cy);
        if(!center || (*center)[0]<=1)return fail("specular radiance");
        auto reflection=read(t.BloomLevels()[0]);
        lamp->RemoveComponent<Component::RenderLightComponent>();
        if(!surface(false,(*center)[0]))return fail("emitting surface");
        auto emission=read(t.BloomLevels()[0]);double delta=0,sum=0;
        for(size_t i=0;i<emission.size();++i){delta+=std::abs(emission[i].r-reflection[i].r);sum+=reflection[i].r;}
        out<<"reflected_emissive\t"<<(*center)[0]<<'\t'<<delta/sum<<'\n';
        if(!(sum>0 && delta/sum<.02))return fail("equal-radiance scatter");

        if(!t.OnResize(0,0) || t || t.BloomStorageBytes() || !t.OnResize(1920,1080))return fail("minimize/restore");
        auto usage=GpuMemoryCharge::Usage();
        out<<"1080p\t"<<t.BloomStorageBytes()<<'\t'<<usage.live<<'\t'<<usage.limit<<'\n';
        const auto levels=t.BloomLevels()[0].StorageIdentity();
        clear(0,0,0);if(!draw() || !draw() || levels!=t.BloomLevels()[0].StorageIdentity() ||
            GpuMemoryCharge::Usage().live!=usage.live)return fail("settled allocations");
        auto held=t.BloomLevels()[0].AcquireColor();if(!held)return fail("generation lease");
        if(!t.OnResize(1919,1079))return fail("replace with pinned generation");
        const auto retiring=GpuMemoryCharge::Usage().live;*held={};
        out<<"replacement_peak_live\t"<<GpuMemoryCharge::Usage().peak<<"\nretiring_level_bytes\t"<<retiring-GpuMemoryCharge::Usage().live<<'\n';
        if(retiring-GpuMemoryCharge::Usage().live!=8ull*960*540)return fail("retired generation charge");
        const auto sceneId=t.Buffer().StorageIdentity(),levelId=t.BloomLevels()[0].StorageIdentity();
        {
            GpuMemoryCharge pressure;
            const auto usage=GpuMemoryCharge::Usage();
            constexpr unsigned w=401,h=399;
            const auto sceneBundle=std::uint64_t(w)*h*(12*4+8+4);
            if(!pressure.Resize(GpuMemoryKind::Transfer,usage.limit-usage.live-sceneBundle-8ull*201*200))
                return fail("fixture reservation");
            const auto live=GpuMemoryCharge::Usage().live;
            auto replaced=t.OnResize(w,h);
            if(replaced || replaced.error().code!=FramebufferErrorCode::Allocation || live!=GpuMemoryCharge::Usage().live ||
               t.Buffer().StorageIdentity()!=sceneId || t.BloomLevels()[0].StorageIdentity()!=levelId)return fail("partial generation published");
            out<<"rollback\t"<<replaced.error().message<<'\n';
        }
        if(!t.SetBloom({}) || t.BloomStorageBytes() || glGetError()!=GL_NO_ERROR)return fail("release or GL error");
        if(!nativeView.SetBloom(active))return fail("maintained native RBS viewport admission");
        out<<"PASS\n";return bool(out);
    }
}
