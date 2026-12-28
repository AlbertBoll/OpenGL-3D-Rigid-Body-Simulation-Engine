#pragma once
#include "Core/Utf8Path.h"
#include <sdl2/SDL.h>
#include <fstream>

// Extend the existing loading CSV. Only the owner thread emits these records.
// SDL performance ticks also identify the real native poll and swap boundaries.
namespace GEngine::OpeningTrace
{
    inline const std::filesystem::path& Path()
    {
        static const auto file=[]() noexcept {
            try {
                if(const auto* p=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE");p && *p)
                    return PathFromUtf8(p);
            } catch (...) {}
            return std::filesystem::path{};
        }();
        return file;
    }
    inline Uint64 Tick() { return Path().empty() ? 0 : SDL_GetPerformanceCounter(); }

    inline void Write(const char* name, Uint64 start, Uint64 end, unsigned detail=0) noexcept
    {
        if (!start) return;
        try {
            std::ofstream(Path(),std::ios::app)<<"clock,"<<name<<','<<start<<','<<end<<','
                <<SDL_GetPerformanceFrequency()<<','<<detail<<'\n';
        } catch (...) {}
    }
    inline void Mark(const char* name,unsigned detail=0)
    {
        const auto now=Tick();
        Write(name,now,now,detail);
    }
    inline void Slow(const char* name,Uint64 start,Uint64 end,unsigned detail=0)
    {
        if(start && end-start>=SDL_GetPerformanceFrequency()/200)
            Write(name,start,end,detail);
    }
    struct Scope {
        const char* name;
        unsigned detail{};
        Uint64 start=Tick();
        ~Scope() { if(start) Slow(name,start,SDL_GetPerformanceCounter(),detail); }
    };
}
