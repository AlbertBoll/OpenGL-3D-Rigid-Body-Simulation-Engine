#pragma once
// Backend implementation/probe only. Normal consumers include Texture.h instead.
#include "Assets/Textures/Texture.h"
#include <glad/glad.h>
#include <sdl2/SDL.h>
#include <functional>
#include <array>

namespace GEngine::Asset::AssetDetail
{
    struct AttachmentState
    {
        std::function<GLuint()> currentName;
        GLenum target;
        SDL_GLContext context;
        GLint unitLimit;
    };
    struct TextureBackend
    {
        // A scheduling hint only. The fragment's actual filtered roughness
        // always decides whether a local reflected hit may contribute.
        struct LobeHints { float narrow{},glossy{}; };
        static LobeHints Lobes(const TextureResource&,unsigned channel);
        struct StoredImage {
            TextureDesc desc;
            bool blocks{},greenOnly{};
            std::array<TextureHandle,2> planes{};
            bool opaque{};
            // Backing and transfer bytes use logical BG even for one channel
            // or a pair of already charged RGBA allocations.
            size_t ResidentBytes() const { return planes[0] ? 0 : greenOnly ? Bytes()/2 : Bytes(); }
            int Levels() const;
            size_t RowBytes(int level) const;
            size_t Bytes() const;
        };
        static std::optional<StoredImage> DescribeStoredImage(const TextureView&);
        // Only fresh, exclusively owned images in an opening or its rollback.
        struct PlanePacker {
            GLuint program{};
            PlanePacker() = default;
            PlanePacker(const PlanePacker&) = delete;
            ~PlanePacker();
            std::expected<bool,TextureError> Share(TextureResource& packed, const TextureView& blue,
                                                   const TextureView& green,bool restoring=false);
        };
        static bool Split(const TextureResource&);
        static std::expected<TextureResource,TextureError> JoinPlanes(const StoredImage&,const TextureView&,const TextureView&);
        static std::expected<void,TextureError> TransferPlanes(const TextureResource&,int level,int row,int width,int count,
            std::span<std::byte> destination,std::span<const std::byte> source);
        static bool HoldsPlane(const TextureView&);
        static bool MatchesPlanes(const TextureView&,const TextureView&,const TextureView&);
        static GLuint PlaneName(const TextureResource&,unsigned lane);
        // Caller binds temporary read FBO and RGBA8 preview draw FBO.
        static bool BlitSharedPreview(const TextureView&,int width,int height);
        static std::expected<GLuint,TextureError> ScalarName(const TextureView&,unsigned channel);
        static std::expected<TextureResource,TextureError> LogicalCopy(const TextureResource&);
        static std::expected<void,TextureError> ReadStoredRows(const TextureView&,const StoredImage&,
            int level,int row,int count,std::span<std::byte>);
        // The same layout and transfer checks apply before registry publication.
        static std::optional<StoredImage> DescribeStoredImage(const TextureResource&);
        static std::expected<void,TextureError> ReadStoredRows(const TextureResource&,const StoredImage&,
            int level,int row,int count,std::span<std::byte>);
        static std::expected<TextureResource,TextureError> BeginStoredLevels(const TextureDesc&,bool nativeBlocks=false,bool greenOnly=false);
        static std::expected<void,TextureError> AppendStoredRows(TextureResource&,int level,int row,int count,std::span<const std::byte>);
        static AttachmentView Borrow(std::function<GLuint()> currentName, GLenum target);
        static std::expected<GLuint, TextureError> Name(const TextureView&);
        // Only for a private, not-yet-published render target.
        static GLuint Name(const TextureResource&);
        static GLenum Target(const TextureView&);
        static std::expected<void, TextureError> Bind(const TextureView&, std::uint32_t unit);
    };
}
