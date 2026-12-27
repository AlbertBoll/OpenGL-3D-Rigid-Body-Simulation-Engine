#pragma once

#include "Assets/AsyncUploadQueue.h"
#include "Assets/Textures/Texture.h"
#include <variant>
#include <array>

namespace GEngine::Asset
{
    // CPU-only preparation on the existing project worker. Source resolution is independent
    // of the derived cube size. The 4K allowance applies exclusively to Radiance sources.
    inline constexpr std::size_t RadianceRequestBytes = 144u * 1024 * 1024;
    struct RadiancePanorama {
        int width{}, height{};
        float maximum{};
        std::size_t encodedBytes{}, peakPreparationBytes{};
        std::string sha256;
        // Uncompressed source texels, normalized to the canonical row/column orientation.
        std::vector<unsigned char> rgbe;
        std::shared_ptr<void> preparationLease;
        // Optional scene-linear channel gains in the authenticated HDR source.
        std::array<float,3> linearGain{1.f,1.f,1.f};
    };
    [[nodiscard]] std::expected<RadiancePanorama,TextureError> DecodeRadiancePanorama(
        const std::filesystem::path&, const std::atomic_bool* cancel = nullptr, bool identityOnly = false);
    using AsyncTextureError = std::variant<TextureError, UploadError>;
    struct AsyncTextureStatus
    {
        AsyncAssetState state = AsyncAssetState::Requested;
        TextureHandle image{}; // Present only when Ready. Keep the caller's fallback otherwise.
        TextureDesc description;
        std::optional<AsyncTextureError> error;
    };
    struct AsyncTextureLimits
    {
        // Covers encoded input, decoder scratch and retained pixels together.
        std::size_t requestBytes = 64 * 1024 * 1024;
        UploadLimits queue{64, 2, 4, 256 * 1024 * 1024, 8, 128 * 1024 * 1024,
            64 * 1024 * 1024, std::chrono::milliseconds(2)};
    };
    struct AsyncTextureStats
    {
        std::size_t fileReads{}, decodes{}, uploads{}, peakRequestBytes{};
    };
    struct AsyncTextureObservation
    {
        bool enabled{};
        std::chrono::nanoseconds read{}, decode{}, upload{}, publication{};
        std::size_t encodedBytes{}, pixelBytes{}, peakRequestBytes{};
    };
    std::string DescribeAsyncTextureError(const AsyncTextureError&);

    // Owner-thread facade over Phase 49's queue. No file access occurs in Request.
    // File canonicalization/open/read/decode happen on workers; ready images are
    // created and published only by the scheduler's UpdateFrameResources drain.
    // This phase selects 2D R8/RGB8/RGBA8 files. Cube/float/depth/attachment paths
    // keep their existing synchronous API. Output is tightly packed, explicitly
    // top- or bottom-left, with the requested color space and mip intent unchanged.
    //
    // Exact lexical requests reuse a ticket. Canonical aliases (including hard
    // links and Windows file-name aliases) coalesce on workers by open-file identity
    // PLUS the complete resource descriptor. Aliases share one decode/upload and
    // its terminal diagnostics. Cancel cancels that shared operation; cancellation
    // of an unresolved spelling cancels only that spelling. Ready/Uploading is Busy.
    //
    // Cache metadata/tickets are bounded by queue.requests for this loader lifetime;
    // exhaustion is a typed Capacity error, never unbounded retention. Registry
    // images remain registry-owned. Shut down the loader before closing its registry
    // or context. Registry and publication domain must be the same caller-owned pair.
    class AsyncTextureLoader final
    {
    public:
        [[nodiscard]] static std::expected<std::unique_ptr<AsyncTextureLoader>, AsyncTextureError> Create(
            AssetPublication&, TextureRegistry&, std::filesystem::path imageRoot, AsyncTextureLimits = {});
        ~AsyncTextureLoader();
        AsyncTextureLoader(const AsyncTextureLoader&) = delete;
        AsyncTextureLoader& operator=(const AsyncTextureLoader&) = delete;
        [[nodiscard]] std::expected<UploadTicket, AsyncTextureError> Request(
            const std::filesystem::path&, const TextureDesc& = {}, const std::string& extension = ".png");
        [[nodiscard]] std::expected<AsyncTextureStatus, UploadError> Status(UploadTicket) const;
        UploadResult Cancel(UploadTicket);
        void Shutdown();
        AsyncUploadQueue& Queue() noexcept;
        AsyncTextureStats Stats() const;
        // Canonical aliases share their leader's texture observations. Queue
        // timestamps remain per ticket. Enabled by limits.queue.observeStages.
        [[nodiscard]] std::expected<AsyncTextureObservation, UploadError> Observation(UploadTicket) const;
    private:
        struct Impl;
        explicit AsyncTextureLoader(std::unique_ptr<Impl>);
        std::unique_ptr<Impl> m_Impl;
    };
}
