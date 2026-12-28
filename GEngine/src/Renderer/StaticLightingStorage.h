#pragma once
#include <atomic>
#include "StaticLightingPolicy.h"
#include <bit>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>

namespace GEngine::StaticLighting
{
    // Shared across types and simultaneous scene owners. Count one GL payload
    // once, including pending replacements until the last owner releases it.
    inline std::atomic_size_t liveBytes{};
    // Subset of liveBytes, only for applying legacy format limits. Never
    // subtract this from either observation of physical memory pressure.
    inline std::atomic_size_t surfaceBytes{};

    class Reservation final {
        size_t bytes{};
        bool surface{};
        void (*retire)() noexcept = nullptr;
    public:
        Reservation() = default;
        Reservation(const Reservation&) = delete;
        Reservation& operator=(const Reservation&) = delete;
        bool Acquire(size_t count, Capacity capacity, void (*drain)() noexcept, bool highFidelity=false) noexcept {
            if (bytes || !drain) return false;
            auto live = liveBytes.load();
            for (;;) {
                const auto extra = surfaceBytes.load();
                if (extra > live || (!highFidelity && !capacity.Allows(live - extra, count))) return false;
                if ((extra || highFidelity) && !capacity.AllowsSurface(live, count, highFidelity)) return false;
                if (liveBytes.compare_exchange_weak(live, live + count)) {
                    surface = highFidelity;
                    if (surface) surfaceBytes.fetch_add(count);
                    retire = drain;
                    bytes = count;
                    return true;
                }
            }
        }
        ~Reservation() {
            if (retire) {
                retire();
                if (surface) surfaceBytes.fetch_sub(bytes);
                liveBytes.fetch_sub(bytes);
            }
        }
    };

    // An aliasing shared_ptr keeps this charge with the resource without
    // changing the public type or extending its lifetime through weak refs.
    template<class T> struct Allocation {
        Reservation reservation;
        T resource;
    };

    template<class T> concept ManagedStore = requires(T& store) { store.charge.Bytes(); };

    template<ManagedStore T> struct Allocation<T> {
        // Hold the existing ledger entry across both name deletion and the
        // reservation's last-use drain. Moving the charge does not resize it.
        decltype(T::charge) retiring;
        Reservation reservation;
        T resource;
        ~Allocation() { retiring = std::move(resource.charge); }
    };

    // 16 triangles, two sides each. Every pointer is relative to SSBO word
    // zero. The stream is canonical, with no holes or unreferenced entries.
    template<class ReadWord>
    std::optional<unsigned> ReadSparseIndex(unsigned triangles, unsigned charts, ReadWord read,
                                             unsigned width=0, unsigned height=0) {
        const bool runs=width!=0;
        if (!triangles || triangles > 8u*1024u*1024u || (!runs && !charts)) return {};
        const unsigned blocks = (triangles + 15u) / 16u;
        const unsigned first = (runs ? 3u : 2u) * blocks;
        unsigned end = first;
        for (unsigned block = 0; block < blocks; ++block) {
            const unsigned mask = read();
            const unsigned count = triangles - block*16u;
            if (count < 16u && (mask >> (2u*count))) return {};
            // In GELM0005 the first occupied lane must start a run.
            // Empty lanes never inherit the address of their neighbours.
            const unsigned starts=runs ? read() : mask;
            if ((starts & ~mask) || ((mask & (0u-mask)) & ~starts) || read()!=end) return {};
            end += std::popcount(starts);
        }
        if (runs && end==first) return {};
        for (unsigned i = first; i < end; ++i) {
            const unsigned id = read();
            if (runs && (id>>31)) {
                if ((id&0x7f000000u) || (id&4095u)>=width || ((id>>12)&4095u)>=height) return {};
            } else if (!id || id > charts) return {};
        }
        return end;
    }

    // GELM0009 stores one texel per occupied lane in canonical side order.
    // With a 4096-wide atlas, adding a zero-based lane rank to the tagged
    // prefix produces exactly the packed (x,y) word used by GELM0005.
    // Validate the prefix, including empty blocks, before use on the GPU.
    template<class ReadWord>
    std::optional<unsigned> ReadLinearSides(unsigned triangles, unsigned width, unsigned height, ReadWord read) {
        if (!triangles || triangles > 8u*1024u*1024u || width!=4096u ||
            !height || height>4096u || height%4u) return {};
        unsigned next=0;
        for (unsigned i=0;i<triangles;i+=16u) {
            const unsigned mask=read();
            if (triangles-i<16u && (mask>>(2u*(triangles-i)))) return {};
            if (read()!=mask || read()!=(0x80000000u|next)) return {};
            next+=std::popcount(mask);
        }
        // Four-row padding is the only permitted unaddressed space.
        if (next<=width*(height-4u) || next>width*height) return {};
        return next;
    }

    // Optional exterior visibility for resolved sharp receivers. Each bit
    // answers "can this surface sample see the exterior in this direction?".
    // The 64 x 32 bit grid contains no irradiance, colour or reflection data.
    inline constexpr unsigned VisibilityWords = 64;
    inline bool ValidRect(unsigned origin, unsigned size, unsigned w, unsigned h) {
        const unsigned x=origin&65535u, y=origin>>16u, width=size&65535u, height=size>>16u;
        return x<w && y<h && width && height && width<=w-x && height<=h-y;
    }

    template<class ReadWord>
    bool ValidVisibility(ReadWord word, size_t words, unsigned charts, unsigned w, unsigned h) {
        size_t next=4ull*charts;
        if (next>words) return false;
        for(unsigned i=0;i<charts;++i) {
            const unsigned tag=word(4u*i);
            if(tag<=2u || (tag>=16u && tag<=18u)) continue;
            if(!(tag&8u) || (tag&3u)==3u || (tag>>4u)!=next || words-next<3u) return false;
            const auto origin=word(next), size=word(next+1);
            if(!ValidRect(origin,size,w,h)) return false;
            const size_t count=size_t(size&65535u)*(size>>16u);
            const size_t unique=word(next+2);
            next+=3;
            if(!unique || unique>count || count>words-next ||
               unique>(words-next-count)/VisibilityWords) return false;
            const auto first=next+count;
            const auto end=first+unique*VisibilityWords;
            for(size_t j=next;j<first;++j) {
                const auto grid=word(j);
                if(grid<first || grid>=end || (grid-first)%VisibilityWords) return false;
            }
            next=end;
        }
        return next==words;
    }
}
