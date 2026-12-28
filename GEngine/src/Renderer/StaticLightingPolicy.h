#pragma once
#include <algorithm>
#include <cstddef>
#include <string_view>

namespace GEngine::StaticLighting
{
    inline constexpr size_t MiB = 1024u * 1024u;
    inline constexpr size_t Legacy = 32 * MiB;
    inline constexpr size_t Maximum = 256 * MiB;

    // A process budget is a separate upper bound. Protect the desktop
    // against both measured and managed growth on verified adapters.
    constexpr size_t DeviceReserve(size_t dedicated) noexcept {
        return std::max(1024 * MiB, dedicated / 8);
    }

    // Surface uploads stage one page, finish the GPU copy and validate the
    // destination before reuse. Reserve the page and a transient upload copy.
    constexpr size_t SurfacePage(size_t count) noexcept { return std::min(count, MiB); }
    constexpr size_t SurfaceTransfer(size_t count) noexcept { return 2 * SurfacePage(count); }

    // The selected value limits allocations. It never preallocates the allowance.
    // Explicit smaller tiers are ceilings. Do not round a typo up to Auto.
    constexpr size_t Requested(std::string_view text) noexcept {
        if (text.empty() || text == "auto") return Maximum;
        if (text == "32") return Legacy;
        if (text == "64") return 64 * MiB;
        if (text == "128") return 128 * MiB;
        if (text == "256") return Maximum;
        return 0;
    }

    struct Capacity {
        size_t requested{}, dedicated{}, available{}, managed{};
        bool pressureKnown{};
        // Keep the old file-reader limits for legacy formats. Automatic
        // surface residency is limited by pressure and the actual device.
        bool automatic{};
        // The common ledger has already subtracted the board reserve and
        // intersected it with any adapter-matched process budget. Count
        // temporary copies against that same growth limit at admission.
        size_t growth{size_t(-1)};

        constexpr bool AllowsSurface(size_t live, size_t incoming, bool paged=false) const noexcept {
            if (!incoming || !pressureKnown || !dedicated || managed > dedicated || live > managed ||
                (!automatic && (live > requested || incoming > requested - live))) return false;
            const auto room = std::min(available, dedicated - managed);
            if (room < Headroom()) return false;
            const auto usable = std::min(room - Headroom(), growth);
            const size_t transfer = paged ? SurfaceTransfer(incoming) : incoming;
            return incoming <= usable && transfer <= usable - incoming;
        }

        constexpr size_t Ceiling() const noexcept {
            // Unverified adapters retain the legacy path. The next tier needs
            // 2, 4 or 8 GiB of known dedicated memory and a pressure reading.
            if (!pressureKnown || dedicated < 2048 * MiB)
                return std::min(requested, Legacy);
            const auto tier = dedicated >= 8192 * MiB ? Maximum :
                              dedicated >= 4096 * MiB ? 128 * MiB : 64 * MiB;
            return std::min(requested, tier);
        }
        constexpr size_t Headroom() const noexcept { return dedicated ? DeviceReserve(dedicated) : 0; }

        constexpr bool Allows(size_t live, size_t incoming) const noexcept {
            const auto budget = Ceiling();
            if (!incoming || live > budget || incoming > budget - live || incoming > growth) return false;
            if (live + incoming <= Legacy) return true;
            // Count live stores once against both independent observations.
            // No PBO is allocated. Leave space for one transient upload copy
            // above the long-lived desktop/driver reserve at each admission.
            const auto reserve = Headroom() + incoming + incoming;
            return incoming <= growth - incoming && available >= reserve &&
                   managed <= dedicated && dedicated - managed >= reserve;
        }
    };
}
