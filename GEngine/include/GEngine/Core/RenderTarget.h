#pragma once
#include "Core/FrameBuffer.h"
#include "Renderer/BloomSettings.h"
#include "Component/RenderComponents.h"
#include "Core/Platform.h"
#include "Assets/Shaders/Shader.h"
#include "Assets/ModelImportError.h"
#include "Managers/ShapeManager.h"
#include "Physics/PhysicsShapeError.h"
#include "Scene/SceneError.h"
#include "Math/Math.h"
#include <initializer_list>
#include <vector>
#include <variant>
#include <string_view>

namespace GEngine
{
    enum class UniformBufferErrorCode { InvalidDescription, SizeOverflow, InvalidBinding, Allocation, Storage, Binding };
    struct UniformBufferError
    {
        UniformBufferErrorCode code;
        std::string_view operation;
        std::string_view message;
        unsigned int elementCount = 0, bindingPoint = 0, elementBytes = 0;
    };
    // Native-free startup error transport; existing platform arguments stay phase-owned.
    using ApplicationInitializationError = std::variant<FramebufferError, Asset::TextureError, PlatformError, Asset::ShaderError, UniformBufferError, ModelImportError, ShapeRegistrationError, PhysicsShapeError, SceneError>;
    using ApplicationInitializationResult = std::expected<void, ApplicationInitializationError>;
    enum class RenderTargetTextureFormat { None, RGBA8, RED_INTEGER, DEPTH24STENCIL8, Depth = DEPTH24STENCIL8, RGBA16F };
    struct RenderTargetTextureSpecification
    {
        RenderTargetTextureSpecification() = default;
        RenderTargetTextureSpecification(RenderTargetTextureFormat f) : TextureFormat(f) {}
        RenderTargetTextureFormat TextureFormat = RenderTargetTextureFormat::None;
    };
    struct RenderTargetAttachmentSpecification
    {
        RenderTargetAttachmentSpecification() = default;
        RenderTargetAttachmentSpecification(std::initializer_list<RenderTargetTextureSpecification> a) : Attachments(a) {}
        std::vector<RenderTargetTextureSpecification> Attachments;
    };
    struct RenderTargetSpecification
    {
        std::uint32_t Width = 0, Height = 0, Samples = 4;
        RenderTargetAttachmentSpecification Attachments{RenderTargetTextureFormat::RGBA16F, RenderTargetTextureFormat::Depth};
        bool SwapChainTarget = false;
    };
    enum class HdrInspection { Off, Radiance, SimulatedSdr };
    enum class RenderTargetUsage : std::uint8_t
    {
        Attachment = 1, Sampled = 2, Readback = 4, Presentation = 8
    };
    constexpr RenderTargetUsage operator|(RenderTargetUsage a, RenderTargetUsage b) noexcept
    { return static_cast<RenderTargetUsage>(static_cast<unsigned>(a) | static_cast<unsigned>(b)); }
    // All described attachments are owned. Storage supplies extent, samples,
    // formats, layers and texture/depth-storage intent. Output usage determines
    // whether multisampled colors need single-sample resolve storage.
    struct RenderTargetDesc
    {
        FrameBufferSpecification Storage;
        RenderTargetUsage Usage = RenderTargetUsage::Attachment | RenderTargetUsage::Sampled
            | RenderTargetUsage::Readback | RenderTargetUsage::Presentation;
        TargetSizeSource SizeSource = TargetSizeSource::Fixed;
        BloomSettings bloom{};
        bool operator==(const RenderTargetDesc&) const = default;
    };
    // Semantic convenience operations over one move-only framebuffer owner.
    class FramebufferTarget
    {
    public:
        void SetSizeSource(TargetSizeSource source) noexcept { m_SizeSource = source; }
        TargetSizeSource SizeSource() const noexcept { return m_SizeSource; }
        [[nodiscard]] FramebufferResult ResizeFrom(NativeFramebufferPixelSize native, EditorViewportPixelSize editor)
        {
            if (m_SizeSource == TargetSizeSource::Fixed) return {};
            if (m_SizeSource != TargetSizeSource::NativeFramebuffer && m_SizeSource != TargetSizeSource::EditorViewport)
                return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidDescription, "Unknown framebuffer size source"});
            return m_SizeSource == TargetSizeSource::NativeFramebuffer
                ? m_Buffer.Resize(native.Width, native.Height) : m_Buffer.Resize(editor.Width, editor.Height);
        }
        void Bind() const { m_Buffer.Bind(); }
        void UnBind() const { FrameBuffer::UnBind(); }
        Math::Vec2f GetResolution() const
        { return {static_cast<float>(m_Buffer.Description().Width), static_cast<float>(m_Buffer.Description().Height)}; }
        [[nodiscard]] FramebufferResult OnResize(std::uint32_t w, std::uint32_t h) { return m_Buffer.Resize(w, h); }
        [[nodiscard]] std::expected<Asset::AttachmentView, FramebufferError> DepthView() const { return m_Buffer.DepthView(); }
        const FrameBuffer& Buffer() const noexcept { return m_Buffer; }
        explicit operator bool() const noexcept { return bool(m_Buffer); }
    protected:
        FramebufferTarget() = default;
        ~FramebufferTarget() = default;
        FramebufferTarget(FramebufferTarget&&) noexcept = default;
        FramebufferTarget& operator=(FramebufferTarget&&) noexcept = default;
        TargetSizeSource m_SizeSource = TargetSizeSource::Fixed;
        FrameBuffer m_Buffer;
    };
    class FinalFrameBuffer final : public FramebufferTarget
    {
    public:
        static std::expected<FinalFrameBuffer, FramebufferError> Create(std::uint32_t width, std::uint32_t height);
        [[nodiscard]] std::expected<int, FramebufferError> ReadPixel(int x, int y) const { return m_Buffer.ReadInteger(1, x, y); }
        [[nodiscard]] FramebufferResult ClearMousePickAttachment(int value) const { return m_Buffer.ClearInteger(1, value); }
        void BindReadFrameBuffer() const { m_Buffer.Bind(FramebufferBinding::Read); }
        void BindDefaultDrawFrameBuffer() const { FrameBuffer::UnBind(FramebufferBinding::Draw); }
        [[nodiscard]] FramebufferResult BlitFrameBuffer() const { return m_Buffer.Present(); }
    };
    class MousePickFrameBuffer final : public FramebufferTarget
    {
    public:
        static std::expected<MousePickFrameBuffer, FramebufferError> Create(std::uint32_t width, std::uint32_t height);
        [[nodiscard]] std::expected<int, FramebufferError> ReadPixel(int x, int y) const { return m_Buffer.ReadInteger(0, x, y); }
        [[nodiscard]] FramebufferResult ClearAttachment(std::uint32_t index, int value) const { return m_Buffer.ClearInteger(index, value); }
    };
    class PointShadowFrameBuffer final : public FramebufferTarget
    {
    public:
        static std::expected<PointShadowFrameBuffer, FramebufferError> Create(std::uint32_t width, std::uint32_t height);
    };
    class CascadeShadowFrameBuffer final : public FramebufferTarget
    {
    public:
        // splitCount boundaries describe splitCount + 1 depth layers.
        static std::expected<CascadeShadowFrameBuffer, FramebufferError> Create(std::uint32_t width, std::uint32_t height, std::uint32_t splitCount);
    };

	enum class UniformType
	{
		VEC2F,
		VEC3F,
		VEC4F,
		MATRIX_2_2,
		MATRIX_3_3,
		MATRIX_4_4
	};

	template<UniformType Type>
	class UniformBufferObject
	{
	public:
		// max_size is a nonzero element count; failures preserve previous bindings.
		[[nodiscard]] static std::expected<UniformBufferObject, UniformBufferError> Create(unsigned int max_size, unsigned int bind_point = 0);
		// Move transfers ownership, not the context/thread that may delete the buffer.
		~UniformBufferObject();
		UniformBufferObject(const UniformBufferObject&) = delete;
		UniformBufferObject& operator=(const UniformBufferObject&) = delete;
		UniformBufferObject(UniformBufferObject&& other) noexcept;
		UniformBufferObject& operator=(UniformBufferObject&& other) noexcept;
		explicit operator bool() const noexcept { return m_UBO != 0; }
		unsigned int GetUniformTypeSize() const { return m_UniformTypeSize; }
		
	private:
		friend class RenderSystem;
		UniformBufferObject() noexcept = default;
		void Swap(UniformBufferObject& other) noexcept;
		unsigned int m_UBO{};
        GpuMemoryCharge m_Charge;
		unsigned int m_MaxSize{};
		unsigned int m_BindingPoint{};
		unsigned int m_UniformTypeSize{};
	};

	// Owns one depth/stencil renderbuffer. Resize allocates before retiring the old
	// name; a failed allocation preserves the owner and the prior GL binding.
	class RenderBufferObject
	{
	public:
		RenderBufferObject() noexcept = default;
		[[nodiscard]] static std::expected<RenderBufferObject, FramebufferError> Create(unsigned int width, unsigned int height, unsigned int samples = 1);
		// Destruction/replacement require the owning current context thread.
		~RenderBufferObject();
		RenderBufferObject(const RenderBufferObject&) = delete;
		RenderBufferObject& operator=(const RenderBufferObject&) = delete;
		RenderBufferObject(RenderBufferObject&& other) noexcept;
		RenderBufferObject& operator=(RenderBufferObject&& other) noexcept;
		[[nodiscard]] FramebufferResult Resize(unsigned int width, unsigned int height, unsigned int samples = 1);
		explicit operator bool() const noexcept { return m_ID != 0; }
		unsigned int GetWidth() const { return m_Width; }
		unsigned int GetHeight() const { return m_Height; }
		unsigned int GetSamples() const { return m_Samples; }
	private:
		void Swap(RenderBufferObject& other) noexcept;
		unsigned int m_ID{}, m_Width{}, m_Height{}, m_Samples{};
        GpuMemoryCharge m_Charge;
	};


    enum class RenderTargetSurface { Scene, Resolved, Display };
    class RenderTarget
    {
    public:
        RenderTarget() = default;
        RenderTarget(const RenderTarget&) = delete;
        RenderTarget& operator=(const RenderTarget&) = delete;
        RenderTarget(RenderTarget&&) noexcept;
        RenderTarget& operator=(RenderTarget&&) noexcept;
        static std::expected<RenderTarget, FramebufferError> Create(const RenderTargetSpecification&);
        static std::expected<RenderTarget, FramebufferError> Create(int width, int height, unsigned samples = 16);
        static std::expected<RenderTarget, FramebufferError> Create(const Math::Vec2f& resolution);
        static std::expected<RenderTarget, FramebufferError> Create(const RenderTargetDesc&);
        const RenderTargetDesc& Description() const noexcept { return m_Description; }
        // Successful storage replacements after initial allocation, once per
        // transaction. Zero-size deferral, no-ops and failures do not increment.
        std::uint64_t ReallocationCount() const noexcept { return m_Reallocations; }
        [[nodiscard]] FramebufferResult Reconfigure(const RenderTargetDesc&);
        [[nodiscard]] FramebufferResult ResizeFrom(NativeFramebufferPixelSize native, EditorViewportPixelSize editor)
        {
            if (m_Description.SizeSource == TargetSizeSource::Fixed) return {};
            return m_Description.SizeSource == TargetSizeSource::NativeFramebuffer
                ? OnResize(native.Width, native.Height) : OnResize(editor.Width, editor.Height);
        }
        int GetWidth() const { return static_cast<int>(m_Description.Storage.Width); }
        int GetHeight() const { return static_cast<int>(m_Description.Storage.Height); }
        unsigned GetSamples() const { return m_Description.Storage.Samples; }
        bool IsMultiSampled() const { return GetSamples() > 1; }
        explicit operator bool() const noexcept { return bool(m_Render); }
        const FrameBuffer& Buffer(RenderTargetSurface surface = RenderTargetSurface::Scene) const
        {
            if (surface == RenderTargetSurface::Display && m_Display) return m_Display;
            return surface != RenderTargetSurface::Scene && m_Resolved ? m_Resolved : m_Render;
        }
        void Bind(FramebufferBinding binding = FramebufferBinding::ReadDraw, RenderTargetSurface surface = RenderTargetSurface::Scene) const
        { Buffer(surface).Bind(binding); }
        void UnBind() const { FrameBuffer::UnBind(); }
        [[nodiscard]] FramebufferResult BindAndBlitToScreen() const;
        [[nodiscard]] FramebufferResult ResolveForDisplay(const FrameBuffer& destination) const;
        // Recompose an already resolved image after a post-only edit. No scene submission or MSAA resolve.
        [[nodiscard]] FramebufferResult RefreshDisplay(const FrameBuffer& destination) const;
        [[nodiscard]] FramebufferResult SetBloom(BloomSettings settings);
        std::span<const FrameBuffer> BloomLevels() const { return std::span(m_BloomLevels).first(m_LevelCount); }
        std::uint64_t BloomStorageBytes() const;
        std::uint64_t BloomReconstructions() const { return m_Reconstructions; }
        [[nodiscard]] FramebufferResult SetHdrInspection(HdrInspection mode, float exposureEV);
        // Stages validated authored EV for the next composition. Cached views explicitly refresh once.
        [[nodiscard]] FramebufferResult SetExposureEV(float ev);
        [[nodiscard]] FramebufferResult SetAuthoredDisplay(float ev, ToneMapping mode);
        ToneMapping DisplayToneMapping() const noexcept { return m_ToneMapping; }
        float ExposureEV() const noexcept { return m_ExposureEV; }
        HdrInspection InspectionMode() const noexcept { return m_Inspection; }
        float InspectionEV() const noexcept { return m_InspectionEV; }
        // An opening preview can keep a compatible attachment for the next
        // Editor frame without composing old or uninitialized ink.
        [[nodiscard]] FramebufferResult PrepareOverlay(bool needed, bool reserve = false);
        const FrameBuffer& OverlayBuffer() const noexcept { return m_Overlay; }
        bool IsLinearHdr() const noexcept { return m_Description.Storage.Colors[0] == FramebufferFormat::RGBA16F; }
        std::uint64_t OverlayBytes() const noexcept;
        [[nodiscard]] std::expected<Asset::AttachmentView, FramebufferError> DisplayColorView() const;
        [[nodiscard]] FramebufferResult ClearAttachment(std::uint32_t index, int value) const { return m_Render.ClearInteger(index, value); }
        [[nodiscard]] std::expected<int, FramebufferError> ReadPixel(std::uint32_t index, int x, int y) const;
        [[nodiscard]] FramebufferResult ReadColor(std::span<std::byte> rgba) const;
        [[nodiscard]] std::expected<Asset::AttachmentView, FramebufferError> ColorView() const;
        [[nodiscard]] FramebufferResult OnResize(std::uint32_t width, std::uint32_t height);
        [[nodiscard]] FramebufferResult RenderSize(const Math::Vec2f& resolution = {512, 512});
        [[nodiscard]] FramebufferResult SetSamples(int samples);
        [[nodiscard]] static FramebufferResult SetViewSamples(std::span<RenderTarget* const> views, unsigned samples,
            std::span<const BloomSettings> bloom = {});
    private:
        struct Replacement;
        struct BloomPrograms;
        struct AgxLut;
        std::expected<FrameBuffer,FramebufferError> OverlayFor(const FrameBuffer& scene) const;
        FramebufferResult PrepareReplacement(const RenderTargetDesc&,Replacement&) const;
        void CommitReplacement(Replacement&&) noexcept;
        bool Allows(RenderTargetUsage usage) const noexcept;
        void ComposeDisplay(const FrameBuffer& destination) const;
        void ReconstructBloom() const;
        std::shared_ptr<const BloomPrograms> m_BloomPrograms;
        std::array<FrameBuffer,MaxBloomLevels> m_BloomLevels;
        unsigned m_LevelCount{};
        mutable bool m_BloomDirty = true, m_ResolvedValid = false;
        mutable std::uint64_t m_Reconstructions{};
        FrameBuffer m_Render, m_Resolved, m_Display, m_Overlay;
        std::shared_ptr<const Asset::Shader> m_DisplayProgram, m_InspectionProgram;
        std::shared_ptr<const AgxLut> m_AgxLut;
        HdrInspection m_Inspection = HdrInspection::Off;
        float m_InspectionEV = 0.f;
        ToneMapping m_ToneMapping = ToneMapping::PbrNeutral;
        float m_ExposureEV = 0.f;
        float m_DisplayGain = 1.f;
        RenderTargetDesc m_Description;
        std::uint64_t m_Reallocations = 0;
        bool m_HasAllocated = false, m_OverlayActive = false;
    };
}
