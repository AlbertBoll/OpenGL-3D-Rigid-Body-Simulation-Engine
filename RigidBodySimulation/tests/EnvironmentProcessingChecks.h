#pragma once
#include "../../GEngine/src/Renderer/EnvironmentProcessing.h"
#include "../../GEngine/src/Assets/TextureBackend.h"
#include "Core/GpuMemoryBudget.h"
#include "TextureFormatChecks.h"
#include <chrono>
#include <fstream>

namespace Rbs
{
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
            for(unsigned i=0;i<3;++i){
                glGetIntegeri_v(targets[i],10+i,&bound[i]);glActiveTexture(GL_TEXTURE0+10+i);
                glBindTexture(i==2?GL_TEXTURE_2D:GL_TEXTURE_CUBE_MAP,previous[i]);
            }
            glActiveTexture(activeUnit);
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
            if(auto drawn=candidate->Preview(*framebuffer,EnvironmentPreview::Brdf,0,0);!drawn)return drawn;
            std::vector<std::byte> lut(128*128*4);
            if(!framebuffer->ReadColor(0,lut))return error("Could not read the shared BRDF reference.");
            if(auto output=std::ofstream(directory/(record.brdfEdge==128?"brdf.rgba":std::to_string(record.brdfEdge)+"-brdf.rgba"),std::ios::binary);!output.write(reinterpret_cast<const char*>(lut.data()),lut.size()))
                return error("Could not record the BRDF reference.");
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
