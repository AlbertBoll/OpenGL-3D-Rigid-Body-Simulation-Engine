#include "gepch.h"
#include "TextureBackend.h"
#include "Core/GLContextThread.h"
#include "Core/GpuMemoryBudget.h"
#include "stb_image/stb_image.h"
#include <array>
#include <bit>
#include <cstring>
#include <limits>
#include <new>

namespace GEngine::Asset
{
    namespace
    {
        struct Format { GLint internal; GLenum external, type; std::size_t channels, element; };
        std::expected<Format, TextureError> Convert(const TextureDesc& d)
        {
            const bool srgb = d.colorSpace == TextureColorSpace::SRGB;
            if ((d.kind != TextureKind::Image2D && d.kind != TextureKind::Cube)
                || (d.colorSpace != TextureColorSpace::SRGB && d.colorSpace != TextureColorSpace::Linear)
                || (d.mips != TextureMipIntent::None && d.mips != TextureMipIntent::Generate)
                || (d.orientation != ImageOrientation::TopLeft && d.orientation != ImageOrientation::BottomLeft)
                || (d.usage != TextureUsage::Sampled && d.usage != TextureUsage::Attachment))
                return std::unexpected(TextureError{TextureErrorCode::InvalidDescription, {}, "Invalid texture semantics"});
            switch (d.format)
            {
            case TextureFormat::R8: if (!srgb) return Format{GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1, 1}; break;
            case TextureFormat::RGB8: return Format{srgb ? GL_SRGB8 : GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, 3, 1};
            case TextureFormat::RGBA8: return Format{srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 4, 1};
            case TextureFormat::PackedMaterialBG8:
                if (!srgb && d.kind == TextureKind::Image2D && d.usage == TextureUsage::Sampled)
                    return Format{GL_RG8, GL_RG, GL_UNSIGNED_BYTE, 2, 1};
                break;
            case TextureFormat::RGB16Float: if (!srgb) return Format{GL_RGB16F, GL_RGB, GL_FLOAT, 3, 4}; break;
            case TextureFormat::RGBA16Float: if (!srgb) return Format{GL_RGBA16F, GL_RGBA, GL_FLOAT, 4, 4}; break;
            case TextureFormat::Depth32Float: if (!srgb) return Format{GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, 1, 4}; break;
            }
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription, {}, "Unsupported format/color-space combination"});
        }
        GLenum Target(TextureKind kind) { return kind == TextureKind::Cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D; }
        struct ReadbackState
        {
            static constexpr std::array<GLenum,8> settings{GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH,
                GL_PACK_IMAGE_HEIGHT, GL_PACK_SKIP_PIXELS, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_IMAGES,
                GL_PACK_SWAP_BYTES, GL_PACK_LSB_FIRST};
            std::array<GLint,8> saved{};
            GLint buffer{};
            ReadbackState()
            {
                glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&buffer);
                glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
                for (size_t i=0; i<settings.size(); ++i) {
                    glGetIntegerv(settings[i],&saved[i]);
                    glPixelStorei(settings[i],i ? 0 : 1);
                }
            }
            ~ReadbackState()
            {
                for (size_t i=0; i<settings.size(); ++i) glPixelStorei(settings[i],saved[i]);
                glBindBuffer(GL_PIXEL_PACK_BUFFER,buffer);
            }
        };
        struct UploadState
        {
            GLenum target;
            GLint binding = 0, buffer = 0;
            static constexpr std::array<GLenum, 8> settings{GL_UNPACK_ALIGNMENT, GL_UNPACK_ROW_LENGTH,
                GL_UNPACK_IMAGE_HEIGHT, GL_UNPACK_SKIP_PIXELS, GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_IMAGES,
                GL_UNPACK_SWAP_BYTES, GL_UNPACK_LSB_FIRST};
            std::array<GLint, 8> saved{};
            explicit UploadState(GLenum value) : target(value)
            {
                glGetIntegerv(target == GL_TEXTURE_CUBE_MAP ? GL_TEXTURE_BINDING_CUBE_MAP : GL_TEXTURE_BINDING_2D, &binding);
                glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &buffer);
                glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
                for (std::size_t i = 0; i < settings.size(); ++i)
                {
                    glGetIntegerv(settings[i], &saved[i]);
                    glPixelStorei(settings[i], i == 0 ? 1 : 0);
                }
            }
            ~UploadState()
            {
                glBindTexture(target, static_cast<GLuint>(binding));
                glBindBuffer(GL_PIXEL_UNPACK_BUFFER, static_cast<GLuint>(buffer));
                for (std::size_t i = 0; i < settings.size(); ++i) glPixelStorei(settings[i], saved[i]);
            }
        };
    }
    namespace
    {
        std::uint64_t AllocationBytes(const TextureDesc& desc, const Format& format)
        {
            const bool half = desc.format == TextureFormat::RGB16Float || desc.format == TextureFormat::RGBA16Float;
            const auto stride = (desc.kind == TextureKind::Cube ? 6u : 1u) * format.channels * (half ? 2u : format.element);
            std::uint64_t total{};
            int width = desc.width, height = desc.height;
            for (;;) {
                total += std::uint64_t(width) * height * stride;
                if (desc.mips == TextureMipIntent::None || (width == 1 && height == 1)) return total;
                width = (std::max)(1,width/2);
                height = (std::max)(1,height/2);
            }
        }
    }
    struct TextureResource::Storage
    {
        GpuMemoryCharge charge;
        GLuint name = 0;
        GLenum blockFormat{};
        bool greenOnly{};
        struct Hints {
            std::array<unsigned,4> narrow{},glossy{};
            unsigned samples{};
            void Append(const TextureDesc& d,int row,int count,std::span<const std::byte> bytes){
                if(d.colorSpace!=TextureColorSpace::Linear || d.kind!=TextureKind::Image2D)return;
                const bool packed=d.format==TextureFormat::PackedMaterialBG8;
                if(!packed && d.format!=TextureFormat::RGBA8)return;
                if(!row)*this={};
                const auto width=size_t(d.width);
                const unsigned components=packed?2u:4u;
                if(bytes.size()<width*count*components)return;
                // At most 32x32 probes as rows pass the uploader. Independent
                // of driver tiling, partial upload boundaries and mip cache hits.
                const int dx=(d.width+31)/32,dy=(d.height+31)/32;
                for(int y=row+(dy/2+dy-row%dy)%dy;y<row+count;y+=dy){
                    for(int x=dx/2;x<d.width;x+=dx){
                        const auto* p=bytes.data()+(size_t(y-row)*width+x)*components;
                        for(unsigned k=0;k<components;++k){
                            const auto v=std::to_integer<unsigned>(p[k]),slot=packed?2-k:k;
                            narrow[slot]+=v<=16;
                            glossy[slot]+=v<=127;
                        }
                        ++samples;
                    }
                }
            }
        } hints;
        // Keep the actual allocation alive through independent registry changes.
        // The driver can charge host commit per view even for identical storage.
        struct Store {
            GpuMemoryCharge charge;
            GLuint name{};
            ~Store(){if(name)glDeleteTextures(1,&name);}
        };
        std::shared_ptr<Store> shared;
        std::array<std::shared_ptr<Store>,2> sources;
        std::array<TextureHandle,2> planes{};
        GLuint sampled[2]{};
        std::unique_ptr<TextureResource> logical;
        GLint unitLimit = 0;
        Storage() { glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &unitLimit); }
        SDL_GLContext context = SDL_GL_GetCurrentContext();
        ~Storage()
        {
            if (!name) return;
            GLContextThread::RequireCurrent("Texture retirement");
            AssetDetail::RequireInvariant(SDL_GL_GetCurrentContext() == context);
            if(!shared && !sources[0])glDeleteTextures(1, &name);
            if(sampled[0] || sampled[1])glDeleteTextures(2,sampled);
        }
    };
    TextureResource::TextureResource() noexcept = default;
    TextureResource::~TextureResource() = default;
    TextureResource::TextureResource(TextureResource&&) noexcept = default;
    TextureResource& TextureResource::operator=(TextureResource&& other) noexcept
    {
        if (this != &other) { m_Storage = std::move(other.m_Storage); m_Desc = other.m_Desc; }
        return *this;
    }
    TextureResource::operator bool() const noexcept { return m_Storage && m_Storage->name; }

    AssetDetail::TextureBackend::LobeHints AssetDetail::TextureBackend::Lobes(const TextureResource& texture,unsigned channel)
    {
        if(!texture.m_Storage || channel>=4)return {};
        const auto& hint=texture.m_Storage->hints;
        if(!hint.samples)return {};
        return {float(hint.narrow[channel])/float(hint.samples),float(hint.glossy[channel])/float(hint.samples)};
    }

    std::expected<TextureResource, TextureError> TextureResource::Create(const TextureDesc& desc, TexturePixels pixels)
    {
        auto format = Convert(desc);
        if (!format) return std::unexpected(format.error());
        if (desc.width <= 0 || desc.height <= 0 || (desc.kind == TextureKind::Cube && desc.width != desc.height))
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription, {}, "Invalid image dimensions"});
        GLContextThread::RequireCurrent("Texture creation");
        GLint limit = 0;
        glGetIntegerv(desc.kind == TextureKind::Cube ? GL_MAX_CUBE_MAP_TEXTURE_SIZE : GL_MAX_TEXTURE_SIZE, &limit);
        if (desc.width > limit || desc.height > limit)
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription, {}, "Image exceeds context size limit"});
        const auto tight = std::size_t(desc.width) * format->channels * format->element;
        const auto stride = pixels.rowStride ? pixels.rowStride : tight;
        const std::size_t faces = desc.kind == TextureKind::Cube ? 6 : 1;
        const auto rows = std::size_t(desc.height) * faces;
        if (stride < tight || stride > (std::numeric_limits<std::size_t>::max)() / rows
            || (!pixels.bytes.empty() && pixels.bytes.size() < stride * (rows - 1) + tight))
            return std::unexpected(TextureError{TextureErrorCode::InvalidPixels, {}, "Pixel span/row stride does not cover the image"});
        std::vector<std::byte> packed;
        auto bytes = pixels.bytes;
        if (!bytes.empty() && stride != tight)
        {
            packed.resize(tight * rows);
            for (std::size_t row = 0; row < rows; ++row)
                std::memcpy(packed.data() + row * tight, bytes.data() + row * stride, tight);
            bytes = packed;
        }
        TextureResource pending;
        pending.m_Desc = desc;
        pending.m_Storage.reset(new (std::nothrow) Storage);
        if (!pending.m_Storage)
            return std::unexpected(TextureError{TextureErrorCode::Allocation, {}, "Texture owner allocation failed"});
        if (!pending.m_Storage->charge.Resize(desc.kind==TextureKind::Cube?GpuMemoryKind::Environment:GpuMemoryKind::Texture, AllocationBytes(desc,*format)))
            return std::unexpected(TextureError{TextureErrorCode::Allocation, {}, "Image and mip levels exceed the available GPU memory budget."});
        if(!bytes.empty())pending.m_Storage->hints.Append(desc,0,desc.height,bytes);
        const auto target = Target(desc.kind);
        UploadState restore(target);
        glGenTextures(1, &pending.m_Storage->name);
        if (!pending.m_Storage->name)
            return std::unexpected(TextureError{TextureErrorCode::Allocation, {}, "Driver did not allocate a texture name"});
        glBindTexture(target, pending.m_Storage->name);
        if (desc.format == TextureFormat::PackedMaterialBG8) {
            const GLint mapping[]{GL_ZERO, GL_GREEN, GL_RED, GL_ONE};
            glTexParameteriv(target, GL_TEXTURE_SWIZZLE_RGBA, mapping);
        }
        const bool mip = desc.mips == TextureMipIntent::Generate;
        const bool emptyHdrCube = faces == 6 && bytes.empty() && desc.format == TextureFormat::RGB16Float && mip;
        if (emptyHdrCube)
        {
            // Environment processing fills each level before publishing the cube.
            glTexStorage2D(target, std::bit_width(static_cast<unsigned>(desc.width)), format->internal, desc.width, desc.height);
            if (glGetError() != GL_NO_ERROR)
                return std::unexpected(TextureError{TextureErrorCode::Storage, {}, "Could not allocate the HDR cubemap mip chain"});
        }
        else for (std::size_t face = 0; face < faces; ++face)
        {
            const auto imageTarget = faces == 6 ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face) : target;
            const void* data = bytes.empty() ? nullptr : bytes.data() + face * tight * std::size_t(desc.height);
            glTexImage2D(imageTarget, 0, format->internal, desc.width, desc.height, 0, format->external, format->type, data);
            GLint width = 0, height = 0;
            glGetTexLevelParameteriv(imageTarget, 0, GL_TEXTURE_WIDTH, &width);
            glGetTexLevelParameteriv(imageTarget, 0, GL_TEXTURE_HEIGHT, &height);
            if (width != desc.width || height != desc.height)
                return std::unexpected(TextureError{TextureErrorCode::Storage, {}, "Driver failed to allocate complete image storage"});
        }
        if (mip && !emptyHdrCube)
        {
            glGenerateMipmap(target);
            int level = 0, side = (std::max)(desc.width, desc.height);
            while (side > 1) { side /= 2; ++level; }
            for (std::size_t face = 0; face < faces; ++face)
            {
                GLint width = 0, height = 0;
                const auto imageTarget = faces == 6 ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face) : target;
                glGetTexLevelParameteriv(imageTarget, level, GL_TEXTURE_WIDTH, &width);
                glGetTexLevelParameteriv(imageTarget, level, GL_TEXTURE_HEIGHT, &height);
                if (width != 1 || height != 1)
                    return std::unexpected(TextureError{TextureErrorCode::Storage, {}, "Driver failed to allocate the mip chain"});
            }
        }
        // Legacy texture-only callers retain these defaults. Material sampling
        // overrides them with independently cached sampler objects.
        glTexParameteri(target, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_WRAP_S, faces == 6 ? GL_CLAMP_TO_EDGE : GL_REPEAT);
        glTexParameteri(target, GL_TEXTURE_WRAP_T, faces == 6 ? GL_CLAMP_TO_EDGE : GL_REPEAT);
        if (faces == 6) glTexParameteri(target, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        if (GLAD_GL_EXT_texture_filter_anisotropic)
        {
            GLfloat largest = 1;
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &largest);
            glTexParameterf(target, GL_TEXTURE_MAX_ANISOTROPY_EXT, largest);
        }
        return pending;
    }

    int AssetDetail::TextureBackend::StoredImage::Levels() const
    {
        return desc.mips == TextureMipIntent::None ? 1 : std::bit_width(unsigned(std::max(desc.width, desc.height)));
    }
    size_t AssetDetail::TextureBackend::StoredImage::RowBytes(int level) const
    {
        const size_t w=std::max(1,desc.width>>level);
        if (desc.format == TextureFormat::RGB16Float) return w * 6;
        return blocks?(w+3)/4*16:w*(desc.format==TextureFormat::PackedMaterialBG8?2:4);
    }
    size_t AssetDetail::TextureBackend::StoredImage::Bytes() const
    {
        size_t total{};
        for(int level=0;level<Levels();++level){
            const size_t h=std::max(1,desc.height>>level);
            total += RowBytes(level) * (blocks ? (h + 3) / 4 : h) * (desc.kind == TextureKind::Cube ? 6 : 1);
        }
        return total;
    }
    std::optional<AssetDetail::TextureBackend::StoredImage> AssetDetail::TextureBackend::DescribeStoredImage(const TextureView& view)
    {
        if(!view.m_Image || !*view.m_Image)return {};
        const auto& image=*view.m_Image;
        return DescribeStoredImage(image);
    }
    std::optional<AssetDetail::TextureBackend::StoredImage> AssetDetail::TextureBackend::DescribeStoredImage(const TextureResource& image)
    {
        if(!image)return {};
        const auto& d=image.Description();
        const bool sky = d.kind == TextureKind::Cube && d.format == TextureFormat::RGB16Float;
        const bool image2D = d.kind == TextureKind::Image2D &&
            (d.format == TextureFormat::RGBA8 || d.format == TextureFormat::PackedMaterialBG8);
        if ((!sky && !image2D) || d.usage != TextureUsage::Sampled || (sky && d.mips != TextureMipIntent::Generate))
            return {};
        const bool blocks=image.m_Storage->blockFormat!=0;
        if(!glGetTextureSubImage || (blocks && !glGetCompressedTextureSubImage))return {};
        const auto& s=*image.m_Storage;
        return StoredImage{d,blocks,s.greenOnly,s.planes,bool(s.shared)};
    }
    std::expected<void,TextureError> AssetDetail::TextureBackend::ReadStoredRows(const TextureView& view,
        const StoredImage& layout,int level,int row,int count,std::span<std::byte> destination)
    {
        if (!view.m_Image)
            return std::unexpected(TextureError{TextureErrorCode::InvalidView,{},"Missing scene image."});
        return ReadStoredRows(*view.m_Image,layout,level,row,count,destination);
    }
    std::expected<void,TextureError> AssetDetail::TextureBackend::ReadStoredRows(const TextureResource& image,
        const StoredImage& layout,int level,int row,int count,std::span<std::byte> destination)
    {
        GLContextThread::RequireCurrent("Stored image readback");
        const auto actual=DescribeStoredImage(image);
        if(!actual || actual->desc!=layout.desc || actual->blocks!=layout.blocks || actual->greenOnly!=layout.greenOnly ||
           actual->planes!=layout.planes || actual->opaque!=layout.opaque ||
           image.m_Storage->context!=SDL_GL_GetCurrentContext() || level<0 || level>=layout.Levels())
            return std::unexpected(TextureError{TextureErrorCode::InvalidView,{},"Scene switch image version changed."});
        const int h=std::max(1,layout.desc.height>>level),w=std::max(1,layout.desc.width>>level);
        const bool sky = layout.desc.kind == TextureKind::Cube;
        if (row < 0 || count <= 0 || count > h || row / h >= (sky ? 6 : 1) || row % h > h - count ||
           destination.size()>INT_MAX ||
           (layout.blocks && ((row%4)!=0 || (count%4!=0 && row+count!=h))) ||
           destination.size()!=layout.RowBytes(level)*(layout.blocks?(count+3)/4:count))
            return std::unexpected(TextureError{TextureErrorCode::InvalidPixels,{},"Invalid scene switch image rows."});
        ReadbackState pack;
        const auto name=image.m_Storage->name;
        if(layout.planes[0]){
            return TransferPlanes(image,level,row,w,count,destination,{});
        }
        else if(layout.blocks)glGetCompressedTextureSubImage(name,level,0,row,0,w,count,1,GLsizei(destination.size()),destination.data());
        else if (sky) glGetTextureSubImage(name, level, 0, row % h, row / h, w, count, 1, GL_RGB,
            GL_HALF_FLOAT, GLsizei(destination.size()), destination.data());
        else glGetTextureSubImage(name,level,0,row,0,w,count,1,layout.desc.format==TextureFormat::PackedMaterialBG8?GL_RG:GL_RGBA,
            GL_UNSIGNED_BYTE,GLsizei(destination.size()),destination.data());
        if(glGetError()!=GL_NO_ERROR)return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Scene switch image readback failed."});
        // GL_RG reads the raw R8 store as (green,0), ignoring the sample swizzle.
        if(layout.greenOnly)for(size_t i=0;i<destination.size();i+=2)std::swap(destination[i],destination[i+1]);
        if(layout.opaque)for(size_t i=3;i<destination.size();i+=4)destination[i]=std::byte{255};
        return {};
    }
    std::expected<TextureResource,TextureError> AssetDetail::TextureBackend::BeginStoredLevels(const TextureDesc& desc,bool nativeBlocks,bool greenOnly)
    {
        GLContextThread::RequireCurrent("Stored texture mip allocation");
        if(greenOnly && (nativeBlocks || desc.format!=TextureFormat::PackedMaterialBG8 ||
                         desc.mips!=TextureMipIntent::Generate || desc.width>65536))
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription,{},"Invalid single-channel material."});
        if (!nativeBlocks && desc.usage == TextureUsage::Sampled) {
            const bool sky = desc.kind == TextureKind::Cube && desc.format == TextureFormat::RGB16Float &&
                             desc.mips == TextureMipIntent::Generate;
            const bool base = desc.kind == TextureKind::Image2D && desc.mips == TextureMipIntent::None &&
                (desc.format == TextureFormat::PackedMaterialBG8 || desc.format == TextureFormat::RGBA8);
            if (sky || base) return TextureResource::Create(desc);
        }
        if(desc.kind!=TextureKind::Image2D || desc.usage!=TextureUsage::Sampled || desc.mips!=TextureMipIntent::Generate ||
           (desc.format!=TextureFormat::PackedMaterialBG8 && desc.format!=TextureFormat::RGBA8))
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription,{},"Invalid stored mip texture."});
        const auto format=Convert(desc);
        GLint limit{};glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);
        if(!format || desc.width<1 || desc.height<1 || desc.width>limit || desc.height>limit || !glTextureStorage2D)
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription,{},"Stored texture exceeds device capabilities."});
        TextureResource texture;
        texture.m_Desc=desc;
        texture.m_Storage.reset(new(std::nothrow) TextureResource::Storage);
        if(!texture.m_Storage)return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Stored texture owner allocation failed."});
        auto bytes=AllocationBytes(desc,*format);
        const int levels=std::bit_width(unsigned(std::max(desc.width,desc.height)));
        auto internal=static_cast<GLenum>(format->internal);
        if(greenOnly){
            internal=GL_R8;
            bytes/=2;
            texture.m_Storage->greenOnly=true;
        }
        if(nativeBlocks){
            internal=desc.format==TextureFormat::PackedMaterialBG8?GL_COMPRESSED_RG_RGTC2:
                desc.colorSpace==TextureColorSpace::SRGB?GL_COMPRESSED_SRGB_ALPHA_BPTC_UNORM:GL_COMPRESSED_RGBA_BPTC_UNORM;
            texture.m_Storage->blockFormat=internal;
            bytes=0;
            for(int level=0;level<levels;++level){
                const auto w=std::max(1,desc.width>>level),h=std::max(1,desc.height>>level);
                bytes+=std::uint64_t((w+3)/4)*((h+3)/4)*16;
            }
        }
        if(!texture.m_Storage->charge.Resize(GpuMemoryKind::Texture,bytes))
            return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Cached mip chain exceeds the available GPU memory budget."});
        auto& name=texture.m_Storage->name;
        glCreateTextures(GL_TEXTURE_2D,1,&name);
        if(!name)return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Stored texture name allocation failed."});
        glTextureStorage2D(name,levels,internal,desc.width,desc.height);
        if(desc.format==TextureFormat::PackedMaterialBG8){
            const GLint mapping[]{GL_ZERO,greenOnly?GL_RED:GL_GREEN,greenOnly?GL_ZERO:GL_RED,GL_ONE};
            glTextureParameteriv(name,GL_TEXTURE_SWIZZLE_RGBA,mapping);
        }
        glTextureParameteri(name,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(name,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTextureParameteri(name,GL_TEXTURE_WRAP_S,GL_REPEAT);glTextureParameteri(name,GL_TEXTURE_WRAP_T,GL_REPEAT);
        if(GLAD_GL_EXT_texture_filter_anisotropic){
            GLfloat af=1;glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT,&af);
            glTextureParameterf(name,GL_TEXTURE_MAX_ANISOTROPY_EXT,af);
        }
        if(glGetError()!=GL_NO_ERROR)return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Stored mip allocation failed."});
        return texture;
    }
    std::expected<void,TextureError> AssetDetail::TextureBackend::AppendStoredRows(TextureResource& texture,
        int level,int row,int count,std::span<const std::byte> bytes)
    {
        GLContextThread::RequireCurrent("Stored texture mip upload");
        const auto& d=texture.m_Desc;
        if(!texture || texture.m_Storage->context!=SDL_GL_GetCurrentContext() || level<0 ||
           level >= StoredImage{d}.Levels())
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription,{},"Invalid stored mip level."});
        const auto format=Convert(d);
        const int w=std::max(1,d.width>>level),h=std::max(1,d.height>>level);
        const bool sky = d.kind == TextureKind::Cube && d.format == TextureFormat::RGB16Float;
        if (!format || row < 0 || count < 1 || count > h || row / h >= (sky ? 6 : 1) || row % h > h - count)
            return std::unexpected(TextureError{TextureErrorCode::InvalidPixels,{},"Invalid stored mip rows."});
        UploadState unpack(sky ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D);
        const auto name=texture.m_Storage->name;
        if (sky) {
            if (bytes.size() != size_t(w) * count * 6)
                return std::unexpected(TextureError{TextureErrorCode::InvalidPixels,{},"Invalid stored cube rows."});
            glTextureSubImage3D(name, level, 0, row % h, row / h, w, count, 1, GL_RGB, GL_HALF_FLOAT, bytes.data());
        }
        else if(const auto block=texture.m_Storage->blockFormat){
            if(row%4 || (count%4 && row+count!=h) || bytes.size()!=size_t((w+3)/4)*((count+3)/4)*16 || bytes.size()>INT_MAX)
                return std::unexpected(TextureError{TextureErrorCode::InvalidPixels,{},"Invalid native block rows."});
            glCompressedTextureSubImage2D(name,level,0,row,w,count,block,static_cast<GLsizei>(bytes.size()),bytes.data());
            if(row+count==h && SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")){
                GLint native{},size{},compressed{};
                glGetTextureLevelParameteriv(name,level,GL_TEXTURE_INTERNAL_FORMAT,&native);
                glGetTextureLevelParameteriv(name,level,GL_TEXTURE_COMPRESSED_IMAGE_SIZE,&size);
                glGetTextureLevelParameteriv(name,level,GL_TEXTURE_COMPRESSED,&compressed);
                if(!compressed || static_cast<GLenum>(native)!=block || size!=((w+3)/4)*((h+3)/4)*16)
                    return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Native texture mip verification failed."});
            }
        }else{
            if(bytes.size()!=size_t(w)*count*format->channels)
                return std::unexpected(TextureError{TextureErrorCode::InvalidPixels,{},"Invalid stored mip byte count."});
            if(!level)texture.m_Storage->hints.Append(d,row,count,bytes);
            if(Split(texture)){
                ReadbackState pack;
                return TransferPlanes(texture,level,row,w,count,{},bytes);
            }
            if(texture.m_Storage->greenOnly){
                // Bounded stripes work for both cache upload and scene rollback.
                // Recheck every source byte before exposing the replacement.
                std::array<std::byte,65536> stripe;
                const int rows=int(stripe.size()/w);
                for(int first=0;first<count;first+=rows){
                    const int height=std::min(rows,count-first);
                    const auto* source=bytes.data()+2*size_t(first)*w;
                    for(int i=0;i<height*w;++i){
                        if(source[2*i]!=std::byte{})
                            return std::unexpected(TextureError{TextureErrorCode::InvalidPixels,{},"Material blue channel changed."});
                        stripe[i]=source[2*i+1];
                    }
                    glTextureSubImage2D(name,level,0,row+first,w,height,GL_RED,GL_UNSIGNED_BYTE,stripe.data());
                }
            }else glTextureSubImage2D(name,level,0,row,w,count,format->external,GL_UNSIGNED_BYTE,bytes.data());
        }
        if(glGetError()!=GL_NO_ERROR)return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Stored mip upload failed."});
        return {};
    }

#include "MaterialPlanes.inl"

    std::expected<TextureResource,TextureError> TextureResource::ExpandPackedMaterial() const
    {
        if (*this && (m_Storage->sources[0] || m_Storage->shared))
            return AssetDetail::TextureBackend::LogicalCopy(*this);
        if (!*this || m_Desc.format != TextureFormat::PackedMaterialBG8)
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription, {}, "Expected a packed material image."});
        GLContextThread::RequireCurrent("Packed material border conversion");
        AssetDetail::RequireInvariant(m_Storage->context == SDL_GL_GetCurrentContext());
        auto desc=m_Desc;
        desc.format=TextureFormat::RGBA8;
        desc.mips=TextureMipIntent::None;
        auto full=Create(desc);
        if(!full)return full;
        auto finalDesc=desc;
        finalDesc.mips=m_Desc.mips;
        if(!full->m_Storage->charge.Resize(GpuMemoryKind::Texture,AllocationBytes(finalDesc,*Convert(finalDesc))))
            return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Expanded material mip chain exceeds the available GPU memory budget."});
        UploadState unpack(GL_TEXTURE_2D);
        struct PackTransfer {
            GLint previous{};
            GLuint buffer{};
            static constexpr std::array<GLenum,8> Keys() {return {GL_PACK_ALIGNMENT,GL_PACK_ROW_LENGTH,GL_PACK_SKIP_ROWS,GL_PACK_SKIP_PIXELS,
                GL_PACK_IMAGE_HEIGHT,GL_PACK_SKIP_IMAGES,GL_PACK_SWAP_BYTES,GL_PACK_LSB_FIRST};}
            std::array<GLint,8> saved{};
            PackTransfer() {
                glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&previous);
                auto keys=Keys();
                for(size_t i=0;i<keys.size();++i){glGetIntegerv(keys[i],&saved[i]);glPixelStorei(keys[i],i==0?1:0);}
                glCreateBuffers(1,&buffer);
            }
            ~PackTransfer() {
                glBindBuffer(GL_PIXEL_PACK_BUFFER,previous);
                auto keys=Keys();for(size_t i=0;i<keys.size();++i)glPixelStorei(keys[i],saved[i]);
                if(buffer)glDeleteBuffers(1,&buffer);
            }
        } transfer;
        const int rowBytes=desc.width*4;
        const int stripe=std::max(1,(4*1024*1024)/rowBytes);
        const int bytes=rowBytes*std::min(stripe,desc.height);
        GpuMemoryCharge transferCharge;
        if(!transferCharge.Resize(GpuMemoryKind::Transfer,bytes))
            return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Material transfer exceeds the available GPU memory budget."});
        if(!transfer.buffer)return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Material border transfer unavailable."});
        glNamedBufferData(transfer.buffer,bytes,nullptr,GL_STREAM_COPY);
        GLint allocated{};glGetNamedBufferParameteriv(transfer.buffer,GL_BUFFER_SIZE,&allocated);
        if(allocated!=bytes)return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Material border transfer allocation failed."});
        glBindBuffer(GL_PIXEL_PACK_BUFFER,transfer.buffer);
        glBindTexture(GL_TEXTURE_2D,full->m_Storage->name);
        for(int level=0,w=desc.width,h=desc.height;;++level,w=std::max(1,w/2),h=std::max(1,h/2)){
            if(level){
                glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
                glTexImage2D(GL_TEXTURE_2D,level,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
                GLint actual{};glGetTexLevelParameteriv(GL_TEXTURE_2D,level,GL_TEXTURE_WIDTH,&actual);
                if(actual!=w)return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Material border mip allocation failed."});
            }
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER,transfer.buffer);
            for(int y=0;y<h;y+=stripe){
                const int rows=std::min(stripe,h-y);
                // Raw RG stores logical blue/green. BGRA transfer reconstructs (0,G,B,255).
                // Both ends use the same GPU buffer. No mapping, CPU readback or fence wait.
                // A green-only page needs no CPU expansion either. GREEN supplies (0,G,0,1).
                glGetTextureSubImage(m_Storage->name,level,0,y,0,w,rows,1,m_Storage->greenOnly?GL_RED:GL_BGRA,GL_UNSIGNED_BYTE,bytes,nullptr);
                glTexSubImage2D(GL_TEXTURE_2D,level,0,y,w,rows,m_Storage->greenOnly?GL_GREEN:GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
            }
            if(m_Desc.mips==TextureMipIntent::None || (w==1 && h==1))break;
        }
        if(glGetError()!=GL_NO_ERROR)
            return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Material border conversion failed."});
        full->m_Desc.mips=m_Desc.mips;
        if(m_Desc.mips==TextureMipIntent::Generate)glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        return full;
    }

    std::expected<StagedRgbaUpload,TextureError> StagedRgbaUpload::Begin(TextureDesc desc)
    {
        if((desc.kind!=TextureKind::Image2D && !(desc.kind==TextureKind::Cube && desc.mips==TextureMipIntent::None)) ||
            (desc.format!=TextureFormat::RGBA8 && desc.format!=TextureFormat::PackedMaterialBG8) || desc.usage!=TextureUsage::Sampled ||
            (desc.mips!=TextureMipIntent::None && desc.mips!=TextureMipIntent::Generate))
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription,{},"Staging requires a sampled RGBA8 image."});
        StagedRgbaUpload upload;upload.m_Mips=desc.mips;desc.mips=TextureMipIntent::None;
        const bool immutable = desc.kind==TextureKind::Image2D && desc.format==TextureFormat::RGBA8 &&
            upload.m_Mips==TextureMipIntent::Generate && glTextureStorage2D && glTextureView;
        if(immutable)desc.mips=upload.m_Mips;
        auto image=immutable ? AssetDetail::TextureBackend::BeginStoredLevels(desc) : TextureResource::Create(desc);
        if(!image)return std::unexpected(image.error());
        desc.mips=upload.m_Mips;
        if(!image->m_Storage->charge.Resize(desc.kind==TextureKind::Cube?GpuMemoryKind::Environment:GpuMemoryKind::Texture,AllocationBytes(desc,*Convert(desc))))
            return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Staged image and mip levels exceed the available GPU memory budget."});
        upload.m_Image=std::move(*image);return upload;
    }
    std::expected<void,TextureError> StagedRgbaUpload::Append(std::span<const std::byte> rows)
    {
        GLContextThread::RequireCurrent("Staged RGBA upload");
        if(!m_Image)return std::unexpected(TextureError{TextureErrorCode::InvalidPixels,{},"Missing staged image."});
        AssetDetail::RequireInvariant(m_Image.m_Storage->context==SDL_GL_GetCurrentContext());
        const auto& d=m_Image.m_Desc;const bool packed=d.format==TextureFormat::PackedMaterialBG8;
        const size_t stride=size_t(d.width)*(packed?2u:4u);
        const bool cube=d.kind==TextureKind::Cube;
        const int face=cube?m_Rows/d.height:0, row=cube?m_Rows%d.height:m_Rows;
        if(face>=6 || rows.empty() || rows.size()%stride || rows.size()/stride>size_t(d.height-row))
            return std::unexpected(TextureError{TextureErrorCode::InvalidPixels,{},"Invalid RGBA row range."});
        const GLenum target=Target(d.kind);
        UploadState state(target);glBindTexture(target,m_Image.m_Storage->name);
        const int count=int(rows.size()/stride);
        m_Image.m_Storage->hints.Append(d,row,count,rows);
        glTexSubImage2D(cube?GL_TEXTURE_CUBE_MAP_POSITIVE_X+face:target,0,0,row,d.width,count,packed?GL_RG:GL_RGBA,GL_UNSIGNED_BYTE,rows.data());
        m_Rows+=count;return {};
    }
    std::expected<TextureResource,TextureError> StagedRgbaUpload::Finish()
    {
        GLContextThread::RequireCurrent("Staged RGBA completion");
        if(!m_Image||m_Rows!=m_Image.m_Desc.height*(m_Image.m_Desc.kind==TextureKind::Cube?6:1))
            return std::unexpected(TextureError{TextureErrorCode::InvalidPixels,{},"Incomplete staged image."});
        AssetDetail::RequireInvariant(m_Image.m_Storage->context==SDL_GL_GetCurrentContext());
        if(m_Mips==TextureMipIntent::Generate){
            UploadState state(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,m_Image.m_Storage->name);
            glGenerateMipmap(GL_TEXTURE_2D);
            int level=0;for(int side=(std::max)(m_Image.m_Desc.width,m_Image.m_Desc.height);side>1;side/=2)++level;
            GLint w=0,h=0;glGetTexLevelParameteriv(GL_TEXTURE_2D,level,GL_TEXTURE_WIDTH,&w);
            glGetTexLevelParameteriv(GL_TEXTURE_2D,level,GL_TEXTURE_HEIGHT,&h);
            if(w!=1||h!=1)return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Driver failed to allocate the mip chain."});
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
            m_Image.m_Desc.mips=m_Mips;
        }
        return std::move(m_Image);
    }

    std::expected<DecodedTextureFile,TextureError> DecodeTextureFile(const std::filesystem::path& path,
        const TextureDesc& requested,const std::string& extension,std::size_t byteLimit)
    {
        if (requested.width || requested.height)
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription, path.string(), "File loads use decoded dimensions"});
        auto format = Convert(requested);
        if (!format) return std::unexpected(format.error());
        if (requested.format == TextureFormat::Depth32Float || requested.format == TextureFormat::PackedMaterialBG8)
            return std::unexpected(TextureError{TextureErrorCode::InvalidDescription, path.string(), "Depth images cannot be decoded as color files"});
        static constexpr std::array<const char*, 6> suffixes{"posx", "negx", "posy", "negy", "posz", "negz"};
        const std::size_t faces = requested.kind == TextureKind::Cube ? 6 : 1;
        TextureDesc desc = requested;
        std::vector<std::byte> decoded;
        stbi_set_flip_vertically_on_load_thread(requested.orientation == ImageOrientation::BottomLeft);
        for (std::size_t face = 0; face < faces; ++face)
        {
            const auto source = faces == 6 ? path / (std::string(suffixes[face]) + extension) : path;
            int width = 0, height = 0, channels = 0;
            if(byteLimit!=SIZE_MAX && (!stbi_info(source.string().c_str(),&width,&height,&channels) || width<=0 || height<=0 ||
                std::uint64_t(width)*height>byteLimit/(faces*format->channels*format->element)))
                return std::unexpected(TextureError{TextureErrorCode::InvalidPixels,source.string(),"Cubemap exceeds the available preview preparation budget"});
            std::unique_ptr<void, decltype(&stbi_image_free)> data(format->element == 4
                ? static_cast<void*>(stbi_loadf(source.string().c_str(), &width, &height, &channels, static_cast<int>(format->channels)))
                : static_cast<void*>(stbi_load(source.string().c_str(), &width, &height, &channels, static_cast<int>(format->channels))), stbi_image_free);
            if (!data)
                return std::unexpected(TextureError{TextureErrorCode::Decode, source.string(),
                    stbi_failure_reason() ? stbi_failure_reason() : "Image decoding failed"});
            if (width <= 0 || height <= 0 || (face && (width != desc.width || height != desc.height)))
                return std::unexpected(TextureError{TextureErrorCode::Decode, source.string(), "Cube faces must have identical positive dimensions"});
            desc.width = width; desc.height = height;
            const auto size = std::size_t(width) * std::size_t(height) * format->channels * format->element;
            const auto* first = static_cast<const std::byte*>(data.get());
            decoded.insert(decoded.end(), first, first + size);
        }
        return DecodedTextureFile{desc,std::move(decoded)};
    }

    std::expected<TextureResource,TextureError> TextureResource::Load(const std::filesystem::path& path,
        const TextureDesc& requested,const std::string& extension)
    {
        auto decoded=DecodeTextureFile(path,requested,extension);
        if(!decoded)return std::unexpected(decoded.error());
        auto result=Create(decoded->description,{decoded->pixels,0});
        if (!result) result.error().source = path.string();
        return result;
    }

    AttachmentView AssetDetail::TextureBackend::Borrow(std::function<GLuint()> currentName, GLenum target)
    {
        GLContextThread::RequireCurrent("Attachment view creation");
        AttachmentView result;
        GLint units = 0; glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &units);
        result.m_State = std::make_shared<AttachmentState>(AttachmentState{std::move(currentName), target, SDL_GL_GetCurrentContext(), units});
        return result;
    }
    GLuint AssetDetail::TextureBackend::Name(const TextureResource& image)
    {
        GLContextThread::RequireCurrent("Private texture access");
        AssetDetail::RequireInvariant(image.m_Storage && image.m_Storage->context == SDL_GL_GetCurrentContext());
        return image.m_Storage->name;
    }
    std::expected<GLuint, TextureError> AssetDetail::TextureBackend::Name(const TextureView& view)
    {
        GLContextThread::RequireCurrent("Texture view access");
        if (view.m_Image && view.m_Image->m_Storage)
        {
            AssetDetail::RequireInvariant(view.m_Image->m_Storage->context == SDL_GL_GetCurrentContext());
            auto& s=*view.m_Image->m_Storage;
            if(s.shared){
                if(!s.sampled[0]){
                    const auto& d=view.m_Image->Description();
                    GLuint sample{};
                    glGenTextures(1,&sample);
                    glTextureView(sample,GL_TEXTURE_2D,s.name,Convert(d)->internal,0,StoredImage{d}.Levels(),0,1);
                    glTextureParameteri(sample,GL_TEXTURE_SWIZZLE_A,GL_ONE);
                    glTextureParameteri(sample,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
                    if(GLAD_GL_EXT_texture_filter_anisotropic){
                        GLfloat af=1;glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT,&af);
                        glTextureParameterf(sample,GL_TEXTURE_MAX_ANISOTROPY_EXT,af);
                    }
                    if(glGetError()!=GL_NO_ERROR){
                        glDeleteTextures(1,&sample);
                        return std::unexpected(TextureError{TextureErrorCode::Storage,{},"Opaque material view failed."});
                    }
                    s.sampled[0]=sample;
                }
                return s.sampled[0];
            }
            if(!s.sources[0])return s.name;
            // A non-scalar consumer needs all four logical channels at once.
            if(!s.logical){
                auto copy=LogicalCopy(*view.m_Image);
                if(!copy)return std::unexpected(copy.error());
                s.logical.reset(new(std::nothrow) TextureResource(std::move(*copy)));
                if(!s.logical)return std::unexpected(TextureError{TextureErrorCode::Allocation,{},"Material copy failed."});
            }
            return Name(*s.logical);
        }
        if (view.m_Attachment)
        {
            const auto& state = *view.m_Attachment.m_State;
            AssetDetail::RequireInvariant(state.context == SDL_GL_GetCurrentContext());
            if (const auto name = state.currentName()) return name;
        }
        return std::unexpected(TextureError{TextureErrorCode::InvalidView, {}, "Texture view has no live image"});
    }
    GLenum AssetDetail::TextureBackend::Target(const TextureView& view)
    {
        return view.m_Image ? ::GEngine::Asset::Target(view.m_Image->Description().kind)
            : view.m_Attachment ? view.m_Attachment.m_State->target : GL_TEXTURE_2D;
    }
    std::expected<void, TextureError> AssetDetail::TextureBackend::Bind(const TextureView& view, std::uint32_t unit)
    {
        auto name = Name(view);
        if (!name) return std::unexpected(name.error());
        const auto count = view.m_Image ? view.m_Image->m_Storage->unitLimit : view.m_Attachment.m_State->unitLimit;
        if (unit >= static_cast<std::uint32_t>(count))
            return std::unexpected(TextureError{TextureErrorCode::InvalidUnit, {}, "Texture unit exceeds the context limit"});
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(Target(view), *name);
        // A texture-only caller explicitly selects its authored defaults; never
        // inherit a sampler left on this unit by a preceding material.
        glBindSampler(unit, 0);
        return {};
    }
    std::expected<void, TextureError> TextureView::Bind(std::uint32_t unit) const
    { return AssetDetail::TextureBackend::Bind(*this, unit); }
}
