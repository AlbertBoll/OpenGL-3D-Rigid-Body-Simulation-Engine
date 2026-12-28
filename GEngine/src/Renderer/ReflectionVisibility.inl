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
        if(returns)glDeleteTextures(1,&returns);
        if(apertures)glDeleteTextures(1,&apertures);
    }

    bool ReflectionVisibility::SupportsRadiance()
    {
        GLint fragments{},combined{};
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&fragments);
        glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS,&combined);
        return fragments>=25 && combined>=28;
    }

    struct PreparedReflectionVisibility
    {
        static constexpr size_t planesBytes=1024*512*3*4;
        static constexpr int levels=6;
        static constexpr size_t MipBytes(int level) {return (256>>level)*(128>>level)*8;}
        std::filesystem::path path, companionPath;
        std::string pin, companionPin;
        std::shared_ptr<StaticLighting::Allocation<ReflectionVisibility>> storage;
        std::shared_ptr<const std::vector<unsigned char>> depth, captures;
        size_t gpuBytes{},offset{},tailOffset{},captureOffset{};
        unsigned extent{},faces{},windows{};
        bool radiance{};
    };

    Project::Result<std::shared_ptr<PreparedReflectionVisibility>> ReflectionVisibility::Prepare(
        const std::filesystem::path& path,std::string_view expected,size_t ceiling,
        std::shared_ptr<const std::vector<unsigned char>> pinned,const RadianceFile* companion)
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
        using Image=PreparedReflectionVisibility;
        constexpr auto planesBytes=Image::planesBytes;
        constexpr auto levels=Image::levels;
        if(points && (header.layers<=PointLayerBase || header.layers>PointLayerBase+MaxPointLayers))
            return fail(ErrorCode::InvalidDocument,"Invalid stationary point depth count.");
        const size_t originBytes=points?(header.layers-PointLayerBase)*sizeof(std::array<float,4>):0;
        size_t extra=originBytes;
        if(radiance){
            extra=sizeof(projection)+planesBytes;
            for(int level=0;level<levels;++level)extra+=Image::MipBytes(level);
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
        size_t gpuBytes=bytes.size()-offset-originBytes-(radiance?sizeof(projection):0);
        // A companion is one allocation with its visibility owner. Validate the
        // exact GERV order before any GL call. The frame checks the two other
        // file identities against the selected high fidelity generation.
        unsigned faces=0,windows=0;
        std::shared_ptr<const std::vector<unsigned char>> captures;
        const unsigned char* payload=nullptr;
        if(companion){
            const auto invalid=[&](ErrorCode code,const char* why){
                return std::unexpected(Project::Error{code,companion->path,why});
            };
            struct Grid {
                char magic[8];
                Digest depth,base,surface;
                std::uint32_t columns,styles,count;
                std::uint16_t paneWidth,paneHeight; // Half-extents in 1/16384 of the octagon radius.
                std::array<float,4> spacing,strips;
            };
            static_assert(sizeof(Grid)==152);
            if(!points || gpuBytes>=ceiling)
                return invalid(ErrorCode::InvalidDocument,"Local radiance requires stationary point depth.");
            const size_t meta=sizeof(Grid)+2*originBytes;
            const size_t limit=ceiling-gpuBytes+meta;
            captures=companion->bytes;
            if(!captures){
                std::ifstream file(companion->path,std::ios::binary|std::ios::ate);
                const std::streamoff n=file.tellg();
                if(!file)return invalid(ErrorCode::Io,"Missing local radiance companion.");
                if(n<=std::streamoff(meta) || size_t(n)>limit)
                    return invalid(ErrorCode::Limit,"Invalid local radiance allocation.");
                auto data=std::make_shared<std::vector<unsigned char>>(size_t(n));
                file.seekg(0);
                if(!file.read(reinterpret_cast<char*>(data->data()),n) || file.peek()!=EOF)
                    return invalid(ErrorCode::Io,"Incomplete local radiance companion.");
                captures=std::move(data);
            }
            if(captures->size()<=meta || captures->size()>limit)
                return invalid(ErrorCode::Limit,"Invalid local radiance file size.");
            Digest actual{};
            if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(captures->data()),
               ULONG(captures->size()),actual.data(),ULONG(actual.size()))<0)
                return invalid(ErrorCode::Io,"Cannot verify local radiance.");
            std::string pin;
            for(auto v:actual)pin+=std::format("{:02x}",v);
            if(pin!=companion->sha256)
                return invalid(ErrorCode::Conflict,"Local radiance differs from its scene reference.");
            Grid grid{};
            std::memcpy(&grid,captures->data(),sizeof(Grid));
            const auto bounded=[](float v){return std::isfinite(v) && std::abs(v)<1.e6f;};
            const auto& s=grid.spacing;
            const auto& z=grid.strips;
            if(std::memcmp(grid.magic,"GERC0001",8) || grid.depth!=digest || grid.count!=map->pointOrigins.size() ||
               grid.columns<2 || grid.columns>32 || !grid.styles || grid.styles>8 ||
               !std::ranges::all_of(s,bounded) || !std::ranges::all_of(z,bounded) ||
               s[1]<.001f || s[3]<.001f || z[1]<.001f || z[2]-z[1]<.001f || z[3]!=0.f)
                return invalid(ErrorCode::InvalidDocument,"Incompatible local radiance grid.");
            faces=grid.columns*5*2*6;
            windows=grid.styles*17*3;
            // All levels of 32-square RGBA16F cubes and 64-square RGBA8 masks.
            const size_t rgbdBytes=faces*1365u*8u;
            const size_t maskBytes=windows*5461u*4u;
            if(captures->size()!=meta+rgbdBytes+maskBytes)
                return invalid(ErrorCode::InvalidDocument,"Incomplete radiance mip chain.");
            payload=captures->data()+meta;
            for(auto p=payload;p!=payload+rgbdBytes;p+=2)
                if(p[1]>=0x7c)return invalid(ErrorCode::InvalidDocument,"Invalid captured radiance or inverse depth.");
            map->fixtures.resize(2*grid.count);
            std::memcpy(map->fixtures.data(),captures->data()+sizeof(Grid),2*originBytes);
            for(unsigned i=0;i<grid.count;++i){
                const auto& shape=map->fixtures[2*i];
                const auto& power=map->fixtures[2*i+1];
                if(!std::ranges::all_of(shape,bounded) || shape[0]<.0001f || shape[0]>=map->pointOrigins[i][3] ||
                   shape[2]<0 || shape[2]>=float(windows) || std::fmod(shape[2],51.f)!=0.f ||
                   !std::ranges::all_of(std::span(power).first<3>(),[](float v){return v>=0.f && v<=65504.f;}) ||
                   !bounded(power[3]))
                    return invalid(ErrorCode::InvalidDocument,"Invalid emitter aperture or radiance.");
                if(shape[3]==0.f && power[3]==0.f)continue;
                const auto& o=map->pointOrigins[i];
                if(map->patches.size()>=8 || shape[3]<shape[0] || std::abs(power[3])<shape[0] || o[1]<=z[3])
                    return invalid(ErrorCode::InvalidDocument,"Invalid planar aperture support.");
                for(const auto& p:map->patches){
                    const auto k=2u*unsigned(p[3]);
                    const auto otherZ=p[2]+map->fixtures[k+1][3],endZ=o[2]+power[3];
                    if(std::abs(p[0]-o[0])<map->fixtures[k][3]+shape[3] &&
                       std::max(p[2],otherZ)>std::min(o[2],endZ) && std::min(p[2],otherZ)<std::max(o[2],endZ))
                        return invalid(ErrorCode::InvalidDocument,"Overlapping planar aperture owners.");
                }
                map->patches.push_back({o[0],o[1],o[2],float(i)});
            }
            map->paneHalfExtents={grid.paneWidth/16384.f,grid.paneHeight/16384.f};
            const auto [width,height]=map->paneHalfExtents;
            if(map->patches.empty() ? width!=0.f || height!=0.f :
               !(width>0.f && width<=.382684f && height>0.f && height<=3.f))
                return invalid(ErrorCode::InvalidDocument,"Incompatible projected glass dimensions.");
            map->columns=grid.columns;map->spacing=s;map->strips=z;
            map->baseDigest=grid.base;map->surfaceDigest=grid.surface;
            gpuBytes+=rgbdBytes+maskBytes;
        }
        auto result=std::make_shared<PreparedReflectionVisibility>();
        result->path=path;
        result->pin=expected;
        if(companion){
            result->companionPath=companion->path;
            result->companionPin=companion->sha256;
            result->captureOffset=size_t(payload-captures->data());
        }
        result->offset=offset;
        result->tailOffset=size_t(tail-bytes.data());
        result->storage=std::move(storage);
        result->depth=std::move(pinned);
        result->captures=std::move(captures);
        result->extent=header.size;
        result->gpuBytes=gpuBytes;
        result->faces=faces;
        result->windows=windows;
        result->radiance=radiance;
        return result;
    }

    Project::Result<std::shared_ptr<const ReflectionVisibility>> ReflectionVisibility::Load(
        const std::filesystem::path& path,std::string_view expected,
        std::shared_ptr<const std::vector<unsigned char>> pinned,const RadianceFile* companion,
        std::shared_ptr<PreparedReflectionVisibility> prepared)
    {
        using Project::ErrorCode;
        const auto fail=[&](ErrorCode code,const char* reason){
            return std::unexpected(Project::Error{code,path,reason});
        };
        if(!prepared){
            auto ready=Prepare(path,expected,StaticLighting::Device().Ceiling(),std::move(pinned),companion);
            if(!ready)return std::unexpected(ready.error());
            prepared=std::move(*ready);
        }
        const auto& image=*prepared;
        if(!image.storage || image.path!=path || image.pin!=expected || (pinned && image.depth!=pinned) ||
           bool(companion)!=bool(image.captures) || (companion && (companion->path!=image.companionPath ||
               companion->sha256!=image.companionPin || (companion->bytes && image.captures!=companion->bytes))))
            return fail(ErrorCode::Conflict,"Prepared reflection data does not match this scene.");
        auto storage=std::move(prepared->storage);
        std::shared_ptr<ReflectionVisibility> map(storage,&storage->resource);
        const auto& bytes=*image.depth;
        const auto offset=image.offset,gpuBytes=image.gpuBytes;
        const auto* tail=bytes.data()+image.tailOffset;
        const bool radiance=image.radiance;
        const auto& captures=image.captures;
        const auto* payload=captures ? captures->data()+image.captureOffset : nullptr;
        const auto faces=image.faces,windows=image.windows;
        if(radiance && !SupportsRadiance())return fail(ErrorCode::Limit,"Insufficient texture units for reflection radiance.");
        GLint maxLayers{},maxExtent{};
        glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS,&maxLayers);
        glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxExtent);
        if(maxLayers<GLint(map->layers) || maxExtent<GLint(image.extent) || (radiance && maxExtent<1024))
            return fail(ErrorCode::Limit,"Reflection visibility exceeds device texture limits.");
        if(captures && (!SupportsRadiance() || maxLayers<GLint(std::max(faces,windows)) || maxExtent<64))
            return fail(ErrorCode::Limit,"Local radiance exceeds device texture limits.");
        if (!storage->reservation.Acquire(gpuBytes, StaticLighting::Device(), StaticLighting::Drain))
            return fail(ErrorCode::Limit, "Insufficient static lighting allowance or device headroom for the incoming generation.");
        if(!map->charge.Resize(GpuMemoryKind::Environment,gpuBytes))
            return fail(ErrorCode::Limit,"The reflection depth atlas exceeds the scene GPU budget.");
        glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&map->texture);
        if(!map->texture)return fail(ErrorCode::Limit,"Cannot create the reflection depth atlas.");
        glTextureStorage3D(map->texture,1,GL_R16,image.extent,image.extent,map->layers);
        GLint layers{};
        glGetTextureLevelParameteriv(map->texture,0,GL_TEXTURE_DEPTH,&layers);
        if(layers!=GLint(map->layers))return fail(ErrorCode::Limit,"Cannot allocate the complete reflection depth atlas.");
        if(radiance){
            glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&map->planes);
            glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&map->panorama);
            if(!map->planes || !map->panorama)return fail(ErrorCode::Limit,"Cannot create reflection radiance textures.");
            glTextureStorage3D(map->planes,1,GL_SRGB8_ALPHA8,1024,512,3);
            glTextureStorage3D(map->panorama,image.levels,GL_RGBA16F,256,128,1);
            for(auto name:{map->planes,map->panorama}){
                const bool volume=name==map->panorama;
                glTextureParameteri(name,GL_TEXTURE_MIN_FILTER,volume?GL_LINEAR_MIPMAP_LINEAR:GL_LINEAR);
                glTextureParameteri(name,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTextureParameteri(name,GL_TEXTURE_WRAP_S,volume?GL_REPEAT:GL_CLAMP_TO_EDGE);
                glTextureParameteri(name,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            }
            if(glGetError()!=GL_NO_ERROR)return fail(ErrorCode::Limit,"Cannot allocate reflection radiance textures.");
        }
        if(captures){
            glCreateTextures(GL_TEXTURE_CUBE_MAP_ARRAY,1,&map->returns);
            glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&map->apertures);
            if(!map->returns || !map->apertures)return fail(ErrorCode::Limit,"Cannot create local radiance textures.");
            glTextureStorage3D(map->returns,6,GL_RGBA16F,32,32,faces);
            glTextureStorage3D(map->apertures,7,GL_RGBA8,64,64,windows);
            for(auto name:{map->returns,map->apertures}){
                GLint depth{};
                glGetTextureLevelParameteriv(name,0,GL_TEXTURE_DEPTH,&depth);
                if(depth!=GLint(name==map->returns?faces:windows))
                    return fail(ErrorCode::Limit,"Incomplete local radiance storage.");
                glTextureParameteri(name,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
                glTextureParameteri(name,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTextureParameteri(name,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
                glTextureParameteri(name,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
                glTextureParameteri(name,GL_TEXTURE_WRAP_R,GL_CLAMP_TO_EDGE);
            }
            if(glGetError()!=GL_NO_ERROR)return fail(ErrorCode::Limit,"Cannot allocate local radiance textures.");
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
        glTextureSubImage3D(map->texture,0,0,0,0,image.extent,image.extent,map->layers,
                            GL_RED,GL_UNSIGNED_SHORT,bytes.data()+offset);
        if(radiance){
            glTextureSubImage3D(map->planes,0,0,0,0,1024,512,3,GL_RGBA,GL_UNSIGNED_BYTE,tail);
            tail+=image.planesBytes;
            for(int level=0;level<image.levels;++level){
                glTextureSubImage3D(map->panorama,level,0,0,0,256>>level,128>>level,1,GL_RGBA,GL_HALF_FLOAT,tail);
                tail+=image.MipBytes(level);
            }
        }
        if(captures){
            for(int i=0;i<6;++i){
                int n=32>>i;
                glTextureSubImage3D(map->returns,i,0,0,0,n,n,faces,GL_RGBA,GL_HALF_FLOAT,payload);
                payload+=n*n*faces*8;
            }
            for(int i=0;i<7;++i){
                int n=64>>i;
                glTextureSubImage3D(map->apertures,i,0,0,0,n,n,windows,GL_RGBA,GL_UNSIGNED_BYTE,payload);
                payload+=n*n*windows*4;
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
