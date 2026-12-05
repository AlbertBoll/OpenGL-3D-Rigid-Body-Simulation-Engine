#pragma once
#include "Project/ProjectAsset.h"
#include <atomic>

namespace GEngine::Project::DerivedTexture
{
    bool SamePixels(const TextureRecord&,const TextureRecord&);
    struct Request
    {
        std::filesystem::path directory;
        std::string driver, baseKey, mipKey, revision;
        const std::atomic_bool* cancelled{};
        int width{}, height{}, channels{};
        bool baseHit{}, baseStored{}, capture{}, nativeBlocks{};
        MaterialCache::Digest mipDigest{};
        std::vector<std::byte> mips;
        bool Stopped() const { return cancelled && cancelled->load(std::memory_order_relaxed); }
    };
    inline size_t MipBytes(int width,int height,int channels)
    {
        size_t count=0;
        while(width>1 || height>1){
            width=std::max(1,width/2);height=std::max(1,height/2);
            count+=size_t(width)*size_t(height)*size_t(channels);
        }
        return count;
    }
    bool StoreMips(const Request&,std::span<const std::byte>);
    bool MatchesStoredMips(const Request&,std::span<const std::byte>);
    void Trace(const char* action,const Request&,size_t bytes);
    Result<OpeningImage> Prepare(const Descriptor&,const TextureRecord&,const MaterialCache&,ModelRecord*,
        bool,const MaterialCache::Image*,size_t,Request*);
}
