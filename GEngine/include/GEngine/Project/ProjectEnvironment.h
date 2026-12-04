#pragma once
#include "Project/SceneDocument.h"
#include "Assets/Textures/Texture.h"
#include "Assets/Textures/AsyncTexture.h"
#include <atomic>

namespace GEngine::Project
{
    inline constexpr std::array<const char*,6> CubeAxes{"+X","-X","+Y","-Y","+Z","-Z"};
    inline constexpr std::array<const char*,6> CubeFaceNames{"posx","negx","posy","negy","posz","negz"};
    inline constexpr size_t CubeBytesLimit=32u*1024*1024;
    inline constexpr int FacePreviewSize=192;

    struct EnvironmentFace { std::string uri,original,revision;bool operator==(const EnvironmentFace&) const=default; };
    enum class EnvironmentQuality { Low, Medium, High, Ultra, Custom };
    struct EnvironmentSizes {
        unsigned sky,irradiance,specular,brdf,panorama;
        bool operator==(const EnvironmentSizes&) const=default;
    };
    inline constexpr std::array<EnvironmentSizes,4> EnvironmentPresets{{
        {256,32,128,128,512},{512,32,256,256,1024},
        {1024,64,256,256,2048},{2048,64,512,512,4096}
    }};
    inline constexpr std::array EnvironmentQualityNames{"Low","Medium","High","Ultra","Custom"};
    struct EnvironmentRecord {
        std::uint64_t id{};
        std::string name;
        unsigned edge{};
        // Empty panorama retains the original six-face sRGB wire format.
        EnvironmentFace panorama;
        unsigned width{},height{},irradianceEdge=32,specularEdge=128;
        unsigned brdfEdge=128,panoramaWidth=512;
        EnvironmentQuality quality=EnvironmentQuality::Custom;
        EnvironmentSizes Sizes() const {return {edge,irradianceEdge,specularEdge,brdfEdge,panoramaWidth};}
        void SetQuality(EnvironmentQuality value){
            quality=value;
            if(value==EnvironmentQuality::Custom)return;
            const auto sizes=EnvironmentPresets[static_cast<unsigned>(value)];
            edge=sizes.sky;irradianceEdge=sizes.irradiance;specularEdge=sizes.specular;
            brdfEdge=sizes.brdf;panoramaWidth=sizes.panorama;
        }
        bool IsHdr() const {return !panorama.uri.empty();}
        std::array<EnvironmentFace,6> faces;
        bool operator==(const EnvironmentRecord&) const=default;
        bool RepeatsSource() const {
            if(IsHdr())return false;
            for(size_t i=1;i<faces.size();++i)for(size_t j=0;j<i;++j)
                if(faces[i].revision==faces[j].revision)return true;
            return false;
        }
    };
    struct PreparedEnvironment {
        EnvironmentRecord record;
        Asset::DecodedTextureFile cube;
        std::shared_ptr<Asset::RadiancePanorama> radiance;
        std::shared_ptr<std::vector<std::byte>> cachedProducts;
        std::vector<std::byte> strip; // Six square inspection images, left to right, original top row first.
    };
    Result<EnvironmentRecord> ReadEnvironment(const Descriptor&,std::string_view uri);
    Result<PreparedEnvironment> PrepareEnvironment(const Descriptor&,const SceneAssetRef&,const std::atomic_bool* cancel=nullptr);
    Result<PreparedEnvironment> PrepareEnvironmentFaces(const Descriptor&,EnvironmentRecord,const std::atomic_bool*);
    Result<void> WriteEnvironment(const Descriptor&,std::string_view,const EnvironmentRecord&);
    Result<void> WritePanoramaCard(const std::filesystem::path&,const Asset::RadiancePanorama&);
}

