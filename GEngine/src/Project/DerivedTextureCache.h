#pragma once
#include "Project/ProjectAsset.h"
#include <atomic>
#include <functional>

namespace GEngine::Project::DerivedTexture
{
    std::optional<MaterialCache::Digest> DigestBytes(std::span<const std::byte>);
    bool SamePixels(const TextureRecord&,const TextureRecord&);
    std::optional<MaterialCache::Digest> SourceDigest(const std::filesystem::path&, size_t budget,
                                                      const std::function<bool()>& cancelled);
    struct Request
    {
        std::filesystem::path directory;
        std::string driver, baseKey, mipKey, revision;
        const std::atomic_bool* cancelled{};
        int width{}, height{}, channels{};
        bool baseHit{}, baseStored{}, capture{}, nativeBlocks{};
        MaterialCache::Digest mipDigest{};
        std::shared_ptr<Backing> backing;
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
    // Returns the exact contiguous prefix (base alone or the entire chain).
    // The returned pin is owned by the published image and any rollback ticket.
    size_t VerifiedBytes(const MaterialCache::Image&, std::uint64_t revision,
                         const Asset::TextureDesc&, std::string_view driver);
    Result<std::vector<std::byte>> Reconstruct(const Backing&, size_t bytes);
    bool StoreMips(const Request&,std::span<const std::byte>);
    bool MatchesStoredMips(const Request&,std::span<const std::byte>);
    void Trace(const char* action,const Request&,size_t bytes);
    Result<OpeningImage> Prepare(const Descriptor&,const TextureRecord&,const MaterialCache&,ModelRecord*,
        bool,const MaterialCache::Image*,size_t,Request*);
}
