#include "ReflectionVisibility.h"
#include "StaticLightingStorage.h"
#include "StaticLightingDevice.h"
#include <bcrypt.h>

namespace GEngine
{
    ReflectionVisibility::~ReflectionVisibility()
    {
        if(texture)glDeleteTextures(1,&texture);
        if(planes)glDeleteTextures(1,&planes);
        if(panorama)glDeleteTextures(1,&panorama);
    }

    bool ReflectionVisibility::SupportsRadiance()
    {
        GLint fragments{},combined{};
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&fragments);
        glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS,&combined);
        return fragments>=25 && combined>=28;
    }

    Project::Result<std::shared_ptr<const ReflectionVisibility>> ReflectionVisibility::Load(
        const std::filesystem::path& path,std::string_view expected,
        std::shared_ptr<const std::vector<unsigned char>> pinned)
    {
        using Project::ErrorCode;
        const auto fail=[&](ErrorCode code,const char* reason){
            return std::unexpected(Project::Error{code,path,reason});
        };
        struct Header {
            char magic[8];
            std::uint32_t size,layers;
            std::array<float,3> center,halfExtent,capture;
            float reach;
        };
        static_assert(sizeof(Header)==56);
        Header header{};
        std::ifstream input;
        if(!pinned){
            input.open(path,std::ios::binary|std::ios::ate);
            if(!input)return fail(ErrorCode::Io,"Cannot open the reflection visibility asset.");
        }
        const std::streamoff length=pinned?std::streamoff(pinned->size()):std::streamoff(input.tellg());
        const auto ceiling=StaticLighting::Device().Ceiling();
        // The format and the configured payload are independent bounds.
        constexpr size_t largestHeader=sizeof(Header)+sizeof(Digest)+
            std::max(sizeof(projection),MaxPointLayers*sizeof(std::array<float,4>));
        if(length<std::streamoff(sizeof(Header)) || size_t(length)>ceiling+largestHeader)
            return fail(ErrorCode::Limit,"Invalid reflection depth allocation.");
        if(!pinned){
            input.seekg(0);
            auto data=std::make_shared<std::vector<unsigned char>>(static_cast<size_t>(length));
            if(!input.read(reinterpret_cast<char*>(data->data()),length) || input.peek()!=EOF)
                return fail(ErrorCode::Io,"Incomplete reflection depth data.");
            pinned=std::move(data);
        }
        const auto& bytes=*pinned;
        std::memcpy(&header,bytes.data(),sizeof(Header));
        const bool radiance=std::memcmp(header.magic,"GERV0003",8)==0;
        const bool points=std::memcmp(header.magic,"GERV0004",8)==0;
        const bool keyed=points || radiance || std::memcmp(header.magic,"GERV0002",8)==0;
        const size_t offset=sizeof(Header)+(keyed?sizeof(Digest):0);
        constexpr size_t planesBytes=1024*512*3*4;
        constexpr int levels=6;
        constexpr auto mipBytes=[](int level)->size_t{return (256>>level)*(128>>level)*8;};
        if(points && (header.layers<=PointLayerBase || header.layers>PointLayerBase+MaxPointLayers))
            return fail(ErrorCode::InvalidDocument,"Invalid stationary point depth count.");
        const size_t originBytes=points?(header.layers-PointLayerBase)*sizeof(std::array<float,4>):0;
        size_t extra=originBytes;
        if(radiance){
            extra=sizeof(projection)+planesBytes;
            for(int level=0;level<levels;++level)extra+=mipBytes(level);
        }
        if((!keyed && std::memcmp(header.magic,"GERV0001",8)) || header.size<16 || header.size>1024 ||
           (!points && header.layers!=15 && (radiance || header.layers!=14)) ||
           bytes.size()!=offset+2ull*header.layers*header.size*header.size+extra)
            return fail(ErrorCode::InvalidDocument,"Unsupported reflection depth layout.");
        for(size_t i=0;i<3;++i){
            if(!std::isfinite(header.center[i]) || !std::isfinite(header.capture[i]) ||
               !std::isfinite(header.halfExtent[i]) || header.halfExtent[i]<=0.f)
                return fail(ErrorCode::InvalidDocument,"Invalid reflection depth bounds.");
        }
        if(!std::isfinite(header.reach) || header.reach<=0.f)
            return fail(ErrorCode::InvalidDocument,"Invalid local reflection depth range.");
        std::array<UCHAR,32> digest{};
        if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),
                      digest.data(),static_cast<ULONG>(digest.size()))<0)
            return fail(ErrorCode::Io,"Cannot verify reflection depth data.");
        std::string hex;
        for(auto byte:digest)hex+=std::format("{:02x}",byte);
        if(hex!=expected)return fail(ErrorCode::Conflict,"Reflection depth data differs from its scene reference.");
        auto storage = std::make_shared<StaticLighting::Allocation<ReflectionVisibility>>();
        std::shared_ptr<ReflectionVisibility> map(storage, &storage->resource);
        map->center=header.center;map->halfExtent=header.halfExtent;
        map->capture=header.capture;map->reach=header.reach;map->layers=header.layers;
        if(keyed)std::memcpy(map->staticGeometry.emplace().data(),bytes.data()+sizeof(Header),sizeof(Digest));
        const auto* tail=bytes.data()+bytes.size()-extra;
        if(points){
            map->pointOrigins.resize(header.layers-PointLayerBase);
            std::memcpy(map->pointOrigins.data(),tail,originBytes);
            for(auto i=map->pointOrigins.begin();i!=map->pointOrigins.end();++i){
                if(!std::ranges::all_of(*i,[](float v){return std::isfinite(v);}) || (*i)[3]<=0.f ||
                   std::find(map->pointOrigins.begin(),i,*i)!=i)
                    return fail(ErrorCode::InvalidDocument,"Invalid or duplicate stationary point origin and range.");
            }
        }
        if(radiance){
            if(!SupportsRadiance())return fail(ErrorCode::Limit,"Insufficient texture units for reflection radiance.");
            auto& p=map->projection;
            std::memcpy(p.data(),tail,sizeof(p));
            tail+=sizeof(p);
            for(float v:p)if(!std::isfinite(v) || std::abs(v)>1e6f)
                return fail(ErrorCode::InvalidDocument,"Invalid reflection projection.");
            const auto unit=[&](int i){return std::abs(p[i]*p[i]+p[i+1]*p[i+1]+p[i+2]*p[i+2]-1.f)<1e-4f;};
            if(!unit(0) || !unit(8) || p[9]!=0.f || p[7]<.001f || p[12]<=0 || p[13]<=0 ||
               p[14]<=p[13] || p[15]<=0 || p[19]<=0 || p[23]!=0 || p[27]!=0)
                return fail(ErrorCode::InvalidDocument,"Invalid reflection plane or depth.");
            for(int i=0;i<3;++i)if(!(p[20+i]<p[16+i] && p[16+i]<p[24+i]))
                return fail(ErrorCode::InvalidDocument,"Reflection capture is outside its bounds.");
            // Nonnegative finite half-floats, including the radial range in alpha.
            for(auto q=tail+planesBytes;q<bytes.data()+bytes.size();q+=2)
                if(q[1]>=0x7c)return fail(ErrorCode::InvalidDocument,"Invalid reflection radiance or distance.");
        }
        const size_t gpuBytes=bytes.size()-offset-originBytes-(radiance?sizeof(projection):0);
        GLint maxLayers{},maxExtent{};
        glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS,&maxLayers);
        glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxExtent);
        if(maxLayers<GLint(header.layers) || maxExtent<GLint(header.size) || (radiance && maxExtent<1024))
            return fail(ErrorCode::Limit,"Reflection visibility exceeds device texture limits.");
        if (!storage->reservation.Acquire(gpuBytes, StaticLighting::Device(), StaticLighting::Drain))
            return fail(ErrorCode::Limit, "Insufficient static lighting allowance or device headroom for the incoming generation.");
        if(!map->charge.Resize(GpuMemoryKind::Environment,gpuBytes))
            return fail(ErrorCode::Limit,"The reflection depth atlas exceeds the scene GPU budget.");
        glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&map->texture);
        if(!map->texture)return fail(ErrorCode::Limit,"Cannot create the reflection depth atlas.");
        glTextureStorage3D(map->texture,1,GL_R16,header.size,header.size,header.layers);
        GLint layers{};
        glGetTextureLevelParameteriv(map->texture,0,GL_TEXTURE_DEPTH,&layers);
        if(layers!=GLint(header.layers))return fail(ErrorCode::Limit,"Cannot allocate the complete reflection depth atlas.");
        if(radiance){
            glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&map->planes);
            glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&map->panorama);
            if(!map->planes || !map->panorama)return fail(ErrorCode::Limit,"Cannot create reflection radiance textures.");
            glTextureStorage3D(map->planes,1,GL_SRGB8_ALPHA8,1024,512,3);
            glTextureStorage3D(map->panorama,levels,GL_RGBA16F,256,128,1);
            for(auto name:{map->planes,map->panorama}){
                const bool volume=name==map->panorama;
                glTextureParameteri(name,GL_TEXTURE_MIN_FILTER,volume?GL_LINEAR_MIPMAP_LINEAR:GL_LINEAR);
                glTextureParameteri(name,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTextureParameteri(name,GL_TEXTURE_WRAP_S,volume?GL_REPEAT:GL_CLAMP_TO_EDGE);
                glTextureParameteri(name,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            }
            if(glGetError()!=GL_NO_ERROR)return fail(ErrorCode::Limit,"Cannot allocate reflection radiance textures.");
        }
        glTextureParameteri(map->texture,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTextureParameteri(map->texture,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTextureParameteri(map->texture,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTextureParameteri(map->texture,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        GLint unpack{},alignment{},rowLength{},imageHeight{},skipPixels{},skipRows{},skipImages{},swap{};
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        const auto tight=[](GLenum property,GLint& previous,GLint value){
            glGetIntegerv(property,&previous);glPixelStorei(property,value);
        };
        tight(GL_UNPACK_ALIGNMENT,alignment,2);tight(GL_UNPACK_ROW_LENGTH,rowLength,0);
        tight(GL_UNPACK_IMAGE_HEIGHT,imageHeight,0);tight(GL_UNPACK_SKIP_PIXELS,skipPixels,0);
        tight(GL_UNPACK_SKIP_ROWS,skipRows,0);tight(GL_UNPACK_SKIP_IMAGES,skipImages,0);
        tight(GL_UNPACK_SWAP_BYTES,swap,GL_FALSE);
        glTextureSubImage3D(map->texture,0,0,0,0,header.size,header.size,header.layers,
                            GL_RED,GL_UNSIGNED_SHORT,bytes.data()+offset);
        if(radiance){
            glTextureSubImage3D(map->planes,0,0,0,0,1024,512,3,GL_RGBA,GL_UNSIGNED_BYTE,tail);
            tail+=planesBytes;
            for(int level=0;level<levels;++level){
                glTextureSubImage3D(map->panorama,level,0,0,0,256>>level,128>>level,1,GL_RGBA,GL_HALF_FLOAT,tail);
                tail+=mipBytes(level);
            }
        }
        const GLenum error=glGetError();
        glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);glPixelStorei(GL_UNPACK_ROW_LENGTH,rowLength);
        glPixelStorei(GL_UNPACK_IMAGE_HEIGHT,imageHeight);glPixelStorei(GL_UNPACK_SKIP_PIXELS,skipPixels);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,skipRows);glPixelStorei(GL_UNPACK_SKIP_IMAGES,skipImages);
        glPixelStorei(GL_UNPACK_SWAP_BYTES,swap);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);
        if(error!=GL_NO_ERROR)return fail(ErrorCode::Limit,"Cannot upload the reflection depth atlas.");
        return map;
    }
}
