#pragma once
#include "Project/SceneDocument.h"
#include "Assets/Textures/Texture.h"
#include <atomic>

namespace GEngine::Project
{
    inline constexpr std::array<const char*,6> CubeAxes{"+X","-X","+Y","-Y","+Z","-Z"};
    inline constexpr std::array<const char*,6> CubeFaceNames{"posx","negx","posy","negy","posz","negz"};
    inline constexpr size_t CubeBytesLimit=32u*1024*1024;
    inline constexpr int FacePreviewSize=192;

    struct EnvironmentFace { std::string uri,original,revision; };
    struct EnvironmentRecord {
        std::uint64_t id{};
        std::string name;
        unsigned edge{};
        std::array<EnvironmentFace,6> faces;
        bool RepeatsSource() const {
            for(size_t i=1;i<faces.size();++i)for(size_t j=0;j<i;++j)
                if(faces[i].revision==faces[j].revision)return true;
            return false;
        }
    };
    struct PreparedEnvironment {
        EnvironmentRecord record;
        Asset::DecodedTextureFile cube;
        std::vector<std::byte> strip; // Six square inspection images, left to right, original top row first.
    };
    Result<EnvironmentRecord> ReadEnvironment(const Descriptor&,std::string_view uri);
    Result<PreparedEnvironment> PrepareEnvironment(const Descriptor&,const SceneAssetRef&,const std::atomic_bool* cancel=nullptr);
    Result<PreparedEnvironment> PrepareEnvironmentFaces(const Descriptor&,EnvironmentRecord,const std::atomic_bool*);
    Result<void> WriteEnvironment(const Descriptor&,std::string_view,const EnvironmentRecord&);
}

