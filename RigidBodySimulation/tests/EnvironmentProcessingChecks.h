#pragma once
#include "../../GEngine/src/Renderer/EnvironmentProcessing.h"
#include "../../GEngine/src/Assets/TextureBackend.h"
#include "Core/GpuMemoryBudget.h"
#include "Core/RuntimeAssets.h"
#include "Core/RenderTarget.h"
#include "Renderer/RenderExtraction.h"
#include "../../GEngine/src/Renderer/SubmissionUploads.h"
#include "TextureFormatChecks.h"
#include <chrono>
#include <fstream>

namespace Rbs
{
    inline bool CheckIndirectFrames(GEngine::SceneRenderResources& owner,
        const std::shared_ptr<GEngine::EnvironmentGeneration>& constant,
        const std::shared_ptr<GEngine::EnvironmentGeneration>& orientation,std::ostream& report)
    {
        using namespace GEngine;
        constexpr unsigned size=64;
        auto scene=CreateRefPtr<_Scene>();
        auto object=scene->CreateEntity("IBL receiver");auto lens=scene->CreateEntity("IBL reference camera");
        auto lamp=scene->CreateEntity("Direct shadow reference");
        if(!object || !lens || !lamp)return false;
        lens->AddOrReplaceComponent<Component::RenderCameraComponent>();
        auto id=scene->RenderData().Identify(*lens);
        auto mesh=owner.PublishGeometry(GeometryTemplates::Plane{4,4});
        MaterialAuthoringDesc surface;surface.baseColor={.55f,.42f,.32f,1};surface.doubleSided=true;
        auto matte=owner.CreateMaterial(surface);surface.metallic=1;surface.roughness=.1f;
        auto metal=owner.CreateMaterial(surface);
        RenderTargetDesc desc;desc.Storage.Width=desc.Storage.Height=size;desc.Storage.Samples=1;
        desc.Storage.ColorCount=1;desc.Storage.Colors[0]=FramebufferFormat::RGBA8;desc.Storage.Depth=FramebufferFormat::Depth24;
        auto color=RenderTarget::Create(desc);auto picks=MousePickFrameBuffer::Create(size,size);
        auto sun=CascadeShadowFrameBuffer::Create(size,size,4);auto point=PointShadowFrameBuffer::Create(size,size);
        auto submission=FrameSubmission::Create();
        if(!id || !mesh || !matte || !metal || !color || !picks || !sun || !point || !submission)return false;
        const glm::vec3 position(0,3,2);
        const FrameCamera camera{*id,glm::lookAt(position,glm::vec3(0),glm::vec3(0,1,0)),
            glm::perspective(glm::radians(45.f),1.f,.1f,20.f),position,0,0,size,size};
        const float splits[]{2,4,8,12,20};
        EntityPickTable table;
        std::array<glm::ivec3,7> samples{};
        for(unsigned i=0;i<samples.size();++i){
            if(i>=5){
                Component::RenderLightComponent light;light.intensity=.3f;light.castShadows=i==6;
                lamp->AddOrReplaceComponent<Component::RenderLightComponent>(light);
                lamp->Transform().QuatRotation=glm::rotation(glm::vec3(0,0,-1),glm::normalize(glm::vec3(0,-1,-1)));
            }
            if(!owner.AssignRenderable(*object,{*mesh,i>=3?*metal:*matte}))return false;
            auto access=owner.Publication().BeginFrame();RenderExtractionStats extraction;
            auto frame=ExtractRenderFrame(*scene,owner.ForFrame(access),extraction,{&camera,1});
            if(!frame)return false;
            FrameSubmissionDesc target{*color,*picks,*point,*sun,owner.Pipelines(),splits,glm::radians(45.f),1,.1f,20,.1f,20};
            target.pickingEnabled=false;target.hideSkybox=true;target.iblIntensity=.16f;
            if(i)target.environmentLighting=i==1?constant:orientation;
            if(i>=4)target.skyDegrees=90;
            auto draw=submission->Submit(*frame,target,table);
            if(!draw){report<<DescribeSubmissionError(draw.error())<<'\n';return false;}
            if(i>=5 && draw->decisions[0].executed!=(i==6))return false;
            std::array<std::byte,size*size*4> pixels{};
            if(!color->Buffer().ReadColor(0,pixels))return false;
            const unsigned index=(size*size/2+size/2)*4;
            for(unsigned channel=0;channel<3;++channel)samples[i][channel]=std::to_integer<int>(pixels[index+channel]);
            const auto v=samples[i];report<<"submitted_frame\t"<<i<<'\t'<<v.x<<'\t'<<v.y<<'\t'<<v.z<<'\n';
        }
        for(unsigned i=1;i<5;++i)
            if(glm::all(glm::lessThanEqual(glm::abs(samples[i]-samples[i-1]),glm::ivec3(2))))return false;
        // This unobstructed receiver retains its indirect radiance across an actual shadow draw.
        return glm::all(glm::lessThanEqual(glm::abs(samples[5]-samples[6]),glm::ivec3(2)));
    }

    // Exercise the installed production receiver against the actual published cubemaps and LUT.
    // The maintained reference application runs this observer only when explicitly requested.
    inline bool CheckIndirectReceiver(std::string_view fixture,const GEngine::EnvironmentGeneration& env,std::ostream& report)
    {
        using namespace GEngine;
        const auto file=RuntimeAssets::TryFile("Shaders/pbr_cascade_shadow.frag");
        if(!file)return false;
        std::ifstream input(*file,std::ios::binary);
        const std::string fragment{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
        const auto start=fragment.find("layout(binding = 19) uniform samplerCube geIrradiance;");
        if(start==std::string::npos)return false;
        // The view-light block now contains nested feature guards. Keep them
        // intact so GLSL selects the production environment-only receiver.
        auto end=start;
        unsigned nested=0;
        for(;;){
            end=fragment.find_first_not_of(" \t\r\n",end);
            if(end==std::string::npos)return false;
            const auto line=std::string_view(fragment).substr(end);
            if(line.starts_with("#if"))++nested; // #if, #ifdef, #ifndef
            else if(line.starts_with("#endif")){
                if(!nested)break;
                --nested;
            }
            end=fragment.find('\n',end);
        }
        const std::string source="#version 450 core\n"+fragment.substr(start,end-start)+R"(
layout(local_size_x=1) in;
layout(std430,binding=3) buffer Results { vec4 values[]; };
uniform float radiance, lastMip;
void main(){
    uint i=gl_GlobalInvocationID.x;
    vec3 n=vec3(1,0,0);
    vec3 albedo=i==2u?vec3(1,.65,.25):vec3(1);
    float metal=(i>=1u && i<=4u)?1.:0.;
    float rough=i==4u?1.:0.;
    vec2 yaw=i==3u?vec2(0,1):vec2(1,0);
    values[i]=vec4(indirectPBR(n,n,mix(vec3(.04),albedo,metal),albedo,metal,rough,
        i==5u?.25:1.,yaw,i==6u?2.*radiance:radiance,lastMip),1);
})";
        const char* text=source.c_str();
        const GLuint program=glCreateShaderProgramv(GL_COMPUTE_SHADER,1,&text);
        GLint linked{};glGetProgramiv(program,GL_LINK_STATUS,&linked);
        if(!linked){char log[2048]{};glGetProgramInfoLog(program,sizeof(log),nullptr,log);report<<log<<'\n';glDeleteProgram(program);return false;}
        using Bindings=RenderBackend::UploadBindings;
        const auto indexed=Bindings::Capture(GL_SHADER_STORAGE_BUFFER_BINDING,GL_SHADER_STORAGE_BUFFER_START,GL_SHADER_STORAGE_BUFFER_SIZE,3);
        GLint previous{},generic{};glGetIntegerv(GL_CURRENT_PROGRAM,&previous);glGetIntegerv(GL_SHADER_STORAGE_BUFFER_BINDING,&generic);
        std::array<GLint,3> samplers{};
        for(unsigned i=0;i<3;++i){glGetIntegeri_v(GL_SAMPLER_BINDING,10+i,&samplers[i]);glBindSampler(10+i,0);}
        constexpr const char* names[]{"geIrradiance","gePrefiltered","geBrdfLut"};
        for(int i=0;i<3;++i)glProgramUniform1i(program,glGetUniformLocation(program,names[i]),10+i);
        glProgramUniform1f(program,glGetUniformLocation(program,"radiance"),env.RadianceScale());
        glProgramUniform1f(program,glGetUniformLocation(program,"lastMip"),float(env.MipCount()-1));
        std::array<glm::vec4,7> values{};
        GLuint output{};glCreateBuffers(1,&output);glNamedBufferData(output,sizeof(values),nullptr,GL_STREAM_READ);
        glUseProgram(program);glBindBufferBase(GL_SHADER_STORAGE_BUFFER,3,output);glDispatchCompute(GLuint(values.size()),1,1);
        glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);glGetNamedBufferSubData(output,0,sizeof(values),values.data());
        glUseProgram(previous);Bindings::Restore(GL_SHADER_STORAGE_BUFFER,3,indexed);glBindBuffer(GL_SHADER_STORAGE_BUFFER,generic);
        for(unsigned i=0;i<3;++i)glBindSampler(10+i,samplers[i]);
        glDeleteBuffers(1,&output);glDeleteProgram(program);
        for(std::size_t i=0;i<values.size();++i){
            const auto v=values[i];report<<"receiver\t"<<fixture<<'\t'<<i<<'\t'<<v.x<<'\t'<<v.y<<'\t'<<v.z<<'\n';
            if(!glm::all(glm::greaterThanEqual(glm::vec3(v),glm::vec3(0))) || !glm::all(glm::lessThan(glm::vec3(v),glm::vec3(65505))))return false;
        }
        const auto withinTolerance=[](glm::vec3 a,glm::vec3 b,float tolerance){return glm::all(glm::lessThanEqual(glm::abs(a-b),glm::vec3(tolerance)));};
        if(!withinTolerance(values[5],values[0]*.25f,.002f) || !withinTolerance(values[6],values[0]*2.f,.002f))return false;
        if(fixture=="constant"){
            const glm::vec3 radiance(4,2,1);
            for(unsigned i=0;i<6;++i)if(glm::any(glm::greaterThan(glm::vec3(values[i]),radiance+glm::vec3(.015f))))return false;
            return withinTolerance(values[0],radiance,.015f) && withinTolerance(values[1],radiance,.02f) && withinTolerance(values[2],radiance*glm::vec3(1,.65,.25),.025f);
        }
        return withinTolerance(values[1],glm::vec3(8,1,1),.04f) && withinTolerance(values[3],glm::vec3(4,1,4),.04f) && glm::length(glm::vec3(values[4]-values[1]))>.5f;
    }

    // Opt-in reference capture on the maintained RBS scene resource owner. The
    // ordinary frame loop never issues a diagnostic query or reads a texture.
    inline GEngine::Project::Result<void> CheckEnvironmentProcessing(GEngine::SceneRenderResources& resources,const std::filesystem::path& directory)
    {
        using namespace GEngine;
        using Clock=std::chrono::steady_clock;
        auto error=[&](std::string reason){return std::unexpected(Project::Error{Project::ErrorCode::InvalidDocument,directory,std::move(reason)});};
        std::ofstream report(directory/"processing.tsv",std::ios::trunc);
        if(!report)return error("Cannot write environment reference evidence.");
        report<<"parallel_compile\t"<<(GLAD_GL_ARB_parallel_shader_compile || GLAD_GL_KHR_parallel_shader_compile)<<'\n';
        if(const auto* samples=SDL_getenv("GENGINE_IBL_TEXTURE_SAMPLES");samples && !CheckTextureFormats(samples))
            return error("The isolated texture-format comparison failed.");
        std::shared_ptr<EnvironmentGeneration> active;
        GLint sharedLut{};unsigned sharedEdge{};
        std::vector<std::pair<std::string,std::filesystem::path>> inputs{
            {"constant",directory/"constant.hdr"},{"orientation",directory/"orientation.hdr"}};
        if(const auto* outdoor=SDL_getenv("GENGINE_IBL_REFERENCE_PANORAMA")){
            const std::filesystem::path sourcePath(outdoor);
            inputs.emplace_back("2k",directory/"2k.hdr");inputs.emplace_back("4k",sourcePath);
            if(const auto* qualities=SDL_getenv("GENGINE_IBL_REFERENCE_QUALITIES")){
                if(std::string_view(qualities)=="only")inputs.clear();
                inputs.emplace_back("High",sourcePath);inputs.emplace_back("Ultra",sourcePath);
            }
            std::atomic_bool stop{true};
            if(Asset::DecodeRadiancePanorama(sourcePath,&stop) || Asset::DecodeRadiancePanorama(directory/"truncated.hdr") ||
               Asset::DecodeRadiancePanorama(directory/"unsupported8k.hdr"))return error("Invalid, cancelled or oversized HDR input was admitted.");
            report<<"invalid_inputs\ttruncated,8k,cancelled\trejected\n";
        }
        for(const auto& [name,path]:inputs){
            const auto start=Clock::now();auto decoded=Asset::DecodeRadiancePanorama(path);
            if(!decoded)return error(decoded.error().message);
            report<<"decode\t"<<name<<'\t'<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()<<'\t'<<decoded->maximum<<'\t'<<decoded->peakPreparationBytes<<'\n';
            auto source=std::make_shared<Project::PreparedEnvironment>();
            auto& record=source->record;record.panorama.uri=name;record.panorama.revision=decoded->sha256;
            record.width=decoded->width;record.height=decoded->height;record.edge=256;record.irradianceEdge=32;record.specularEdge=128;
            if(name=="High" || name=="Ultra")record.SetQuality(name=="High"?Project::EnvironmentQuality::High:Project::EnvironmentQuality::Ultra);
            source->radiance=std::make_shared<Asset::RadiancePanorama>(std::move(*decoded));
            if(name=="orientation"){
                const auto previous=active->Sky();const auto usage=GpuMemoryCharge::Usage();
                auto pending=EnvironmentProcessing::Begin(resources,source);if(!pending)return std::unexpected(pending.error());
                GpuMemoryCharge occupied;
                if(!occupied.Resize(GpuMemoryKind::Transfer,usage.limit-usage.live))return error("Reference reservation failed.");
                if((*pending)->Advance() || active->Sky()!=previous || !resources.ProjectImageView(previous))
                    return error("Budget refusal failed to preserve the published sky.");
                report<<"refused\t"<<GpuMemoryCharge::Usage().refused<<'\n';
            }
            auto run=EnvironmentProcessing::Begin(resources,source);if(!run)return std::unexpected(run.error());
            if(name=="orientation"){
                if(auto first=(*run)->Advance();!first)return std::unexpected(first.error());
                run->reset();if(!resources.ProjectImageView(active->Sky()))return error("Cancelled bake displaced the active sky.");
                report<<"cancelled\told generation usable\n";
                run=EnvironmentProcessing::Begin(resources,source);if(!run)return std::unexpected(run.error());
            }
            struct Stamp {const char* stage;GLuint ids[2];double cpu;};
            std::vector<Stamp> stamps;
            const auto beginBytes=GpuMemoryCharge::Usage().live;
            auto maxLive=beginBytes;
            const unsigned sliceLimit=record.edge>256?16384:2048;
            for(unsigned n=0;n<sliceLimit;++n){
                auto phase=(*run)->Stage();GLuint ids[2];glGenQueries(2,ids);glQueryCounter(ids[0],GL_TIMESTAMP);
                const auto previousProgress=(*run)->Progress();
                const auto before=Clock::now();auto advanced=(*run)->Advance();
                const auto cpu=std::chrono::duration<double,std::milli>(Clock::now()-before).count();
                glQueryCounter(ids[1],GL_TIMESTAMP);stamps.push_back({phase,{ids[0],ids[1]},cpu});
                maxLive=std::max(maxLive,GpuMemoryCharge::Usage().live);
                if(!advanced)return std::unexpected(advanced.error());
                if(*advanced)break;
                const std::string_view stage(phase);
                if(stage=="Caching" || stage=="Finishing GPU batch" || ((stage=="Uploading panorama" || stage.starts_with("Preparing ")) &&
                   (*run)->Progress()==previousProgress)){
                    // A normal Editor frame presents between ticks. Give the isolated
                    // collector's non-blocking compiler/upload polls a submission boundary.
                    glFlush();SDL_Delay(1);
                }
            }
            auto candidate=(*run)->Completed();auto bytes=(*run)->CachePayload();
            if(!candidate || !bytes || !resources.ProjectImageView(candidate->Sky()))return error("The reference bake did not publish a complete generation.");
            report<<"overlap\t"<<name<<'\t'<<beginBytes<<'\t'<<maxLive<<'\t'<<candidate->Bytes()<<'\t'<<bytes->size()<<'\n';
            constexpr std::array<GLenum,3> targets{GL_TEXTURE_BINDING_CUBE_MAP,GL_TEXTURE_BINDING_CUBE_MAP,GL_TEXTURE_BINDING_2D};
            std::array<GLint,3> previous{},bound{};GLint activeUnit{};glGetIntegerv(GL_ACTIVE_TEXTURE,&activeUnit);
            for(unsigned i=0;i<3;++i)glGetIntegeri_v(targets[i],10+i,&previous[i]);
            if(auto boundMaps=candidate->BindLighting(10,11,12);!boundMaps)return boundMaps;
            const bool receiverOk=!SDL_getenv("GENGINE_IBL_RECEIVER_CHECKS") || (name!="constant" && name!="orientation") ||
                CheckIndirectReceiver(name,*candidate,report);
            for(unsigned i=0;i<3;++i){
                glGetIntegeri_v(targets[i],10+i,&bound[i]);glActiveTexture(GL_TEXTURE0+10+i);
                glBindTexture(i==2?GL_TEXTURE_2D:GL_TEXTURE_CUBE_MAP,previous[i]);
            }
            glActiveTexture(activeUnit);
            if(!receiverOk)return error("Indirect PBR receiver failed its published-map numerical checks.");
            if(!bound[0] || !bound[1] || !bound[2] || (sharedEdge==record.brdfEdge && sharedLut!=bound[2]))return error("Shared IBL product binding failed.");
            sharedLut=bound[2];sharedEdge=record.brdfEdge;report<<"bindings\t"<<name<<'\t'<<bound[0]<<'\t'<<bound[1]<<'\t'<<bound[2]<<'\n';
            for(const auto& stamp:stamps){
                GLuint64 a{},b{};glGetQueryObjectui64v(stamp.ids[0],GL_QUERY_RESULT,&a);glGetQueryObjectui64v(stamp.ids[1],GL_QUERY_RESULT,&b);
                report<<"slice\t"<<name<<'\t'<<stamp.stage<<'\t'<<stamp.cpu<<'\t'<<double(b-a)/1e6<<'\n';
                glDeleteQueries(2,stamp.ids);
            }
            auto cache=EnvironmentCachePath(directory,record);
            if(!WriteEnvironmentCache(cache,record,source->radiance->maximum,*bytes))return error("Could not publish the derived reference cache.");
            float maximum{};source->cachedProducts=ReadEnvironmentCache(cache,record,maximum);
            if(!source->cachedProducts || *source->cachedProducts!=*bytes || maximum!=source->radiance->maximum)return error("Derived cache round trip failed.");
            auto other=record;other.panorama.revision[0]=other.panorama.revision[0]=='0'?'1':'0';
            if(ReadEnvironmentCache(cache,other,maximum))return error("Cache accepted a different source identity.");
            if(name=="4k" || name=="High" || name=="Ultra"){
                auto restored=EnvironmentProcessing::Begin(resources,source);if(!restored)return std::unexpected(restored.error());
                const auto before=Clock::now();unsigned calls{};
                std::vector<Stamp> restoreStamps;
                for(;calls<sliceLimit;++calls){
                    auto phase=(*restored)->Stage();GLuint ids[2];glGenQueries(2,ids);glQueryCounter(ids[0],GL_TIMESTAMP);
                    const auto progress=(*restored)->Progress();
                    const auto t=Clock::now();auto step=(*restored)->Advance();if(!step)return std::unexpected(step.error());
                    const double ms=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
                    glQueryCounter(ids[1],GL_TIMESTAMP);restoreStamps.push_back({phase,{ids[0],ids[1]},ms});
                    if(*step)break;
                    if((*restored)->Progress()==progress){glFlush();SDL_Delay(1);}
                }
                const auto restoreMs=std::chrono::duration<double,std::milli>(Clock::now()-before).count();
                auto output=(*restored)->Completed();
                if(!output || output->MipCount()!=candidate->MipCount() || output->RadianceScale()!=candidate->RadianceScale() ||
                   !resources.ProjectImageView(output->Sky()))return error("Cached product restoration failed.");
                auto view=resources.ProjectImageView(output->Sky());
                auto native=Asset::AssetDetail::TextureBackend::Name(*view);if(!native)return error("Cannot inspect restored sky.");
                const auto faceBytes=std::size_t(record.edge)*record.edge*6;
                std::vector<std::byte> face(faceBytes);
                for(int side=0;side<6;++side){
                    glGetTextureSubImage(*native,0,0,0,side,record.edge,record.edge,1,GL_RGB,GL_HALF_FLOAT,static_cast<GLsizei>(face.size()),face.data());
                    const auto panorama=std::min(record.width,record.panoramaWidth);
                    const auto from=std::size_t(panorama)*panorama*3+side*faceBytes;
                    if(glGetError()!=GL_NO_ERROR || !std::equal(face.begin(),face.end(),source->cachedProducts->begin()+from))
                        return error("Restored sky differs from verified cache at cube face "+std::to_string(side)+".");
                }
                const auto pano=std::min(record.width,record.panoramaWidth);
                std::size_t offset=std::size_t(pano)*pano*3+6*faceBytes;
                GLint pack{};glGetIntegerv(GL_PACK_ALIGNMENT,&pack);glPixelStorei(GL_PACK_ALIGNMENT,1);
                for(unsigned level=1,side=record.edge/2;side;side/=2,++level){
                    const auto stride=std::size_t(side)*side*6;
                    for(int f=0;f<6;++f){
                        glGetTextureSubImage(*native,level,0,0,f,side,side,1,GL_RGB,GL_HALF_FLOAT,static_cast<GLsizei>(face.size()),face.data());
                        const auto glError=glGetError();
                        if(glError!=GL_NO_ERROR || !std::equal(face.begin(),face.begin()+stride,source->cachedProducts->begin()+offset+f*stride)){
                            glPixelStorei(GL_PACK_ALIGNMENT,pack);
                            return error(std::format("Restored sky mip {}, face {}, GL error {} differs from cache.",level,f,glError));
                        }
                    }
                    offset+=6*stride;
                }
                glPixelStorei(GL_PACK_ALIGNMENT,pack);
                report<<"restored_faces\t"<<name<<"\t6\texact half-float pixels across all mip faces\n";
                report<<"restored\t"<<name<<'\t'<<calls+1<<'\t'<<restoreMs<<'\n';
                for(const auto& stamp:restoreStamps){
                    GLuint64 a{},b{};glGetQueryObjectui64v(stamp.ids[0],GL_QUERY_RESULT,&a);glGetQueryObjectui64v(stamp.ids[1],GL_QUERY_RESULT,&b);
                    report<<"restore_slice\t"<<name<<'\t'<<stamp.stage<<'\t'<<stamp.cpu<<'\t'<<double(b-a)/1e6<<'\n';glDeleteQueries(2,stamp.ids);
                }
            }
            FrameBufferSpecification desc;desc.Width=desc.Height=128;desc.ColorCount=1;desc.Colors[0]=FramebufferFormat::RGBA8;
            auto framebuffer=FrameBuffer::Create(desc);if(!framebuffer)return error(framebuffer.error().message);
            std::shared_ptr<EnvironmentGeneration::Panorama> inspection;
            if(auto drawn=candidate->Preview(*framebuffer,EnvironmentPreview::Brdf,0,0,inspection);!drawn)return drawn;
            if(inspection)return error("The BRDF preview retained an unnecessary panorama upload.");
            std::vector<std::byte> lut(128*128*4);
            if(!framebuffer->ReadColor(0,lut))return error("Could not read the shared BRDF reference.");
            if(auto output=std::ofstream(directory/(record.brdfEdge==128?"brdf.rgba":std::to_string(record.brdfEdge)+"-brdf.rgba"),std::ios::binary);!output.write(reinterpret_cast<const char*>(lut.data()),lut.size()))
                return error("Could not record the BRDF reference.");
            if(name=="orientation" && SDL_getenv("GENGINE_IBL_RECEIVER_CHECKS") &&
               !CheckIndirectFrames(resources,active,candidate,report))return error("RBS indirect lighting frame comparison failed.");
            if(active && active->Sky()==candidate->Sky())return error("Replacement reused a live generation identity.");
            active=std::move(candidate);
            const auto memory=GpuMemoryCharge::Usage();
            report<<"published\t"<<name<<'\t'<<active->Bytes()<<'\t'<<active->MipCount()<<'\t'<<active->RadianceScale()<<'\t'<<memory.live<<'\t'<<memory.peak<<'\t'<<memory.limit<<'\n';
        }
        const auto last=active->Sky();active.reset();
        if(resources.ProjectImageView(last))return error("A retired sky remained acquirable.");
        report<<"retired\t"<<GpuMemoryCharge::Usage().live<<'\n';
        return {};
    }
}
