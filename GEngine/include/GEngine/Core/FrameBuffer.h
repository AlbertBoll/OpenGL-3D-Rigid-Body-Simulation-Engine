#pragma once
#include "Assets/Textures/Texture.h"
#include "Core/GpuMemoryBudget.h"
#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>

namespace GEngine
{
    enum class FramebufferFormat { None, RGBA8, RedInteger, Depth24, Depth24Stencil8, Depth32Float, RGBA16F };
    // Logical GPU storage. The depth owner reserves one 32-bit slot for D24.
    constexpr unsigned FramebufferTexelBytes(FramebufferFormat format) noexcept
    {
        return format == FramebufferFormat::None ? 0u : format == FramebufferFormat::RGBA16F ? 8u : 4u;
    }
    enum class FramebufferKind { Image2D, Cube, Array, CubeArray };
    enum class FramebufferBinding { ReadDraw, Read, Draw };
    enum class FramebufferErrorCode { InvalidDescription, Unsupported, Allocation, Storage, Incomplete,
        InvalidAttachment, InvalidCoordinates, InvalidOperation, InvalidView, ContextUnavailable };
    struct FramebufferError
    {
        FramebufferErrorCode code;
        const char* message;
        std::uint32_t width = 0, height = 0, samples = 0;
    };
    using FramebufferResult = std::expected<void, FramebufferError>;
    struct FrameBufferSpecification
    {
        std::uint32_t Width = 0, Height = 0, Samples = 1, Layers = 1;
        FramebufferKind Kind = FramebufferKind::Image2D;
        std::array<FramebufferFormat, 4> Colors{};
        std::uint32_t ColorCount = 0;
        FramebufferFormat Depth = FramebufferFormat::None;
        bool DepthRenderbuffer = false;
        GpuMemoryKind memoryKind = GpuMemoryKind::Viewport;
        bool operator==(const FrameBufferSpecification&) const = default;
    };
    namespace FramebufferDetail { struct Backend; }
    struct FramebufferStorageTag;
    using FramebufferStorageHandle = Asset::AssetHandle<FramebufferStorageTag>;
    // Owns the framebuffer and storage. Views observe this object's current
    // attachments across resize; this object must outlive all uses of its views.
    class FrameBuffer
    {
    public:
        FrameBuffer() noexcept;
        ~FrameBuffer();
        FrameBuffer(const FrameBuffer&) = delete;
        FrameBuffer& operator=(const FrameBuffer&) = delete;
        FrameBuffer(FrameBuffer&&) noexcept;
        FrameBuffer& operator=(FrameBuffer&&) noexcept;
        static std::expected<FrameBuffer, FramebufferError> Create(const FrameBufferSpecification&);
        explicit operator bool() const noexcept;
        const FrameBufferSpecification& Description() const noexcept;
        // Binding requires a live owner on its creating context thread.
        void Bind(FramebufferBinding = FramebufferBinding::ReadDraw) const;
        static void UnBind(FramebufferBinding = FramebufferBinding::ReadDraw);
        [[nodiscard]] FramebufferResult Resize(std::uint32_t width, std::uint32_t height);
        // Zero extent retains the description, with no allocated storage. Equal
        // descriptions are no-ops; changed attachments are replaced transactionally.
        [[nodiscard]] FramebufferResult Reconfigure(const FrameBufferSpecification&);
        std::uint64_t ReallocationCount() const noexcept { return m_Reallocations; }
        // Identity of this exact allocation; transfers on move, changes on
        // replacement, and is empty while deferred. Never a native name/address.
        FramebufferStorageHandle StorageIdentity() const noexcept;
        [[nodiscard]] FramebufferResult ResolveTo(const FrameBuffer& destination,
            std::uint32_t sourceAttachment = 0, std::uint32_t destinationAttachment = 0) const;
        [[nodiscard]] FramebufferResult Present() const;
        [[nodiscard]] std::expected<int, FramebufferError> ReadInteger(std::uint32_t attachment, int x, int y) const;
        [[nodiscard]] FramebufferResult ClearInteger(std::uint32_t attachment, int value) const;
        [[nodiscard]] FramebufferResult ReadColor(std::uint32_t attachment, std::span<std::byte> rgba) const;
        [[nodiscard]] std::expected<std::array<float,4>,FramebufferError> ReadLinearPixel(
            std::uint32_t attachment, int x, int y) const;
        // Pins this exact storage generation on the graphics owner, independent of later replacements.
        [[nodiscard]] std::expected<Asset::AttachmentView,FramebufferError> AcquireColor(std::uint32_t attachment = 0) const;
        [[nodiscard]] std::expected<Asset::AttachmentView, FramebufferError> ColorView(std::uint32_t attachment = 0) const;
        [[nodiscard]] std::expected<Asset::AttachmentView, FramebufferError> DepthView() const;
    private:
        friend struct FramebufferDetail::Backend;
        friend class RenderTarget;
        static FramebufferResult ValidateDescription(const FrameBufferSpecification&);
        void RequireOwner() const;
        std::expected<FrameBuffer, FramebufferError> Prepare(const FrameBufferSpecification&) const;
        void Commit(FrameBuffer&&) noexcept;
        struct Storage;
        std::shared_ptr<Storage> m_Storage;
        FrameBufferSpecification m_Description{0, 0, 0, 0};
        std::uint64_t m_Reallocations = 0;
        bool m_HasAllocated = false;
    };
    void ReportFramebufferError(const char* operation, const FramebufferError&);
}


