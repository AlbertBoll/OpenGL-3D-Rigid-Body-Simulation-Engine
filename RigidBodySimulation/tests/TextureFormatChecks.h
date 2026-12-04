#pragma once
#include "../../GEngine/src/Assets/ShaderBackend.h"
#include <chrono>
#include <fstream>

namespace Rbs
{
    // Opt-in driver comparison on the maintained RBS context. The cooked samples are private
    // diagnostic inputs. Their formats are independent of the project's texture catalogue.
    inline bool CheckTextureFormats(const std::filesystem::path& directory)
    {
        using namespace GEngine::Asset;
        constexpr std::string_view compute=R"(#version 460 core
layout(local_size_x=8,local_size_y=8) in;
layout(binding=0) uniform sampler2D surface;
layout(std430,binding=5) writeonly buffer Output {vec4 values[];};
void main(){
    uvec2 p=gl_GlobalInvocationID.xy;
    vec2 uv=(vec2(p)+0.5)/256.0;
    vec4 sum=vec4(0);
    for(int i=0;i<32;++i)
        sum+=textureLod(surface,uv+vec2(0.0047,0.0079)*i,float(i%7)+0.3);
    values[p.y*256+p.x]=sum;
})";
        const std::array stages{ShaderSource{COMPUTE,compute,"Phase 38 texture sampling reference"}};
        auto shader=Shader::Create({stages});
        std::ofstream report(directory/"driver.tsv");
        if(!shader || !report)return false;
        struct Restore {
            GLint program{},unit{},image{},unpack{},pbo{},indexed{},generic{},sampler{};
            GLuint buffer{},texture{},stamps[12]{};
            Restore(){
                glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);glActiveTexture(GL_TEXTURE0);
                glGetIntegerv(GL_TEXTURE_BINDING_2D,&image);glGetIntegeri_v(GL_SAMPLER_BINDING,0,&sampler);glBindSampler(0,0);
                glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
                glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpack);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
                glGetIntegerv(GL_SHADER_STORAGE_BUFFER_BINDING,&generic);glGetIntegeri_v(GL_SHADER_STORAGE_BUFFER_BINDING,5,&indexed);
                glCreateBuffers(1,&buffer);glNamedBufferData(buffer,256*256*16,nullptr,GL_STREAM_DRAW);
                glBindBufferBase(GL_SHADER_STORAGE_BUFFER,5,buffer);glGenQueries(12,stamps);
            }
            ~Restore(){
                if(texture)glDeleteTextures(1,&texture);
                glDeleteQueries(12,stamps);glDeleteBuffers(1,&buffer);
                glBindBufferBase(GL_SHADER_STORAGE_BUFFER,5,indexed);glBindBuffer(GL_SHADER_STORAGE_BUFFER,generic);
                glPixelStorei(GL_UNPACK_ALIGNMENT,unpack);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,pbo);
                glBindTexture(GL_TEXTURE_2D,image);glBindSampler(0,sampler);glActiveTexture(unit);glUseProgram(program);
            }
        } state;
        glUseProgram(ShaderBackendAccess::Program(*shader));
        report<<"role\tblocks\tbytes\tread_ms\tupload_ms\tfirst_sample_ms\tsteady_sample_ms\n";
        for(bool normal:{true,false})for(bool blocks:{false,true}){
            const std::string role=normal?"Normal":"Roughness";
            const auto start=std::chrono::steady_clock::now();
            std::ifstream file(directory/(role+(blocks?".blocks":".pixels")),std::ios::binary|std::ios::ate);
            const auto size=file.tellg();if(!file || size<=0 || size>8*1024*1024)return false;
            std::vector<char> bytes(static_cast<std::size_t>(size));file.seekg(0);
            if(!file.read(bytes.data(),size))return false;
            const auto read=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            const GLenum format=normal?(blocks?GL_COMPRESSED_RG_RGTC2:GL_RGBA8):(blocks?GL_COMPRESSED_RED_RGTC1:GL_R8);
            glQueryCounter(state.stamps[0],GL_TIMESTAMP);
            glCreateTextures(GL_TEXTURE_2D,1,&state.texture);glTextureStorage2D(state.texture,11,format,1024,1024);
            glTextureParameteri(state.texture,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
            glTextureParameteri(state.texture,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glBindTexture(GL_TEXTURE_2D,state.texture);
            std::size_t offset=0;
            for(int level=0;level<11;++level){
                const auto n=1024>>level,tiles=(n+3)/4;
                const int length=blocks?tiles*tiles*(normal?16:8):n*n*(normal?4:1);
                if(offset+length>bytes.size())return false;
                if(blocks){
                    glCompressedTextureSubImage2D(state.texture,level,0,0,n,n,format,length,bytes.data()+offset);
                    GLint driver{};glGetTextureLevelParameteriv(state.texture,level,GL_TEXTURE_COMPRESSED_IMAGE_SIZE,&driver);
                    if(driver!=length)return false;
                }else glTextureSubImage2D(state.texture,level,0,0,n,n,normal?GL_RGBA:GL_RED,GL_UNSIGNED_BYTE,bytes.data()+offset);
                offset+=length;
            }
            if(offset!=bytes.size() || glGetError()!=GL_NO_ERROR)return false;
            glQueryCounter(state.stamps[1],GL_TIMESTAMP);
            for(int i=2;i<12;++i){
                glDispatchCompute(32,32,1);glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);glQueryCounter(state.stamps[i],GL_TIMESTAMP);
            }
            std::array<GLuint64,12> times{};
            for(int i=0;i<12;++i)glGetQueryObjectui64v(state.stamps[i],GL_QUERY_RESULT,&times[i]);
            for(int i=3;i<12;++i)report<<role<<'\t'<<blocks<<'\t'<<offset<<'\t'<<read<<'\t'<<double(times[1]-times[0])/1e6
                <<'\t'<<double(times[2]-times[1])/1e6<<'\t'<<double(times[i]-times[i-1])/1e6<<'\n';
            glDeleteTextures(1,&state.texture);state.texture=0;
        }
        return glGetError()==GL_NO_ERROR && bool(report);
    }
}
