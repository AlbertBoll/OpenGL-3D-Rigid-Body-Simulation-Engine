#pragma once

#include <cstdint>

namespace GEngine
{
    struct BloomSettings
    {
        bool enabled = false;
        float strength = .04f;
        float radius = 1.f;

        constexpr bool Active() const { return enabled && strength > 0.f; }
        constexpr bool Valid() const { return strength >= 0.f && strength <= .2f && radius >= .5f && radius <= 1.5f; }
        bool operator==(const BloomSettings&) const = default;
    };

    inline constexpr unsigned MaxBloomLevels = 5;

    // Retain the last row/column of odd-sized inputs. A singleton axis stays one texel wide.
    template<class Visit>
    constexpr void ForEachBloomLevel(unsigned width, unsigned height, Visit visit)
    {
        if (!width || !height) return;
        for (unsigned i = 0; i < MaxBloomLevels; ++i) {
            width = width / 2 + width % 2;
            height = height / 2 + height % 2;
            visit(i, width, height);
            if (width == 1 && height == 1) break;
        }
    }
}
