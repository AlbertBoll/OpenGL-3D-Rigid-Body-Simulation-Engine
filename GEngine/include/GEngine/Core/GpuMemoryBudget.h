#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace GEngine
{
    enum class GpuMemoryKind : unsigned char { Texture, Mesh, Shadow, Viewport, Thumbnail, Submission, Transfer, Environment, Count };
    struct GpuMemoryUsage {
        std::uint64_t limit{}, live{}, peak{}, refused{}, lastRequest{}, lastAvailable{};
        std::array<std::uint64_t, static_cast<std::size_t>(GpuMemoryKind::Count)> byKind{};
        bool dedicatedCapacityKnown{};
    };

    struct GpuGrowthRoom
    {
        std::uint64_t logical{}, device{}, reserve{}, available{};
        bool sampled{};
    };

    // One reservation per physical store. Registry leases, aliases and published handles
    // share the store. Unpublished and still-referenced old generations remain charged.
    class GpuMemoryCharge {
    public:
        GpuMemoryCharge() = default;
        GpuMemoryCharge(const GpuMemoryCharge&) = delete;
        GpuMemoryCharge& operator=(const GpuMemoryCharge&) = delete;
        GpuMemoryCharge(GpuMemoryCharge&& other) noexcept
            : bytes_(std::exchange(other.bytes_,0)), kind_(other.kind_) {}
        GpuMemoryCharge& operator=(GpuMemoryCharge&& other) noexcept;
        ~GpuMemoryCharge();
        [[nodiscard]] bool Resize(GpuMemoryKind, std::uint64_t bytes) noexcept;
        [[nodiscard]] std::uint64_t Bytes() const noexcept { return bytes_; }
        [[nodiscard]] static GpuMemoryUsage Usage() noexcept;
        // Advisory only. Includes device pressure even for a small new store.
        // Resize must still admit each reservation on the owning context.
        [[nodiscard]] static std::uint64_t AvailableForNewStore() noexcept;
        // Sample the same limits for a future transaction, including lighting
        // that has not yet been admitted. Does not grant allocation credit.
        [[nodiscard]] static GpuGrowthRoom Forecast(std::uint64_t incomingLighting = 0) noexcept;
    private:
        void Release() noexcept;
        std::uint64_t bytes_{};
        GpuMemoryKind kind_{};
    };
}
