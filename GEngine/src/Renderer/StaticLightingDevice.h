#pragma once
#include "StaticLightingPolicy.h"
#include "Core/GpuMemoryBudget.h"
#include "Core/GLContextThread.h"

namespace GEngine::StaticLighting
{
    // Query only at resource admission on the owning GL thread.
    inline Capacity Device() noexcept {
        const char* requested = SDL_getenv("GENGINE_STATIC_LIGHTING_MIB");
        const std::string_view option = requested ? requested : "";
        const auto limit = Requested(option);
        const bool automatic = option.empty() || option == "auto";
        GLint total{};
        if (GLAD_GL_NVX_gpu_memory_info)
            glGetIntegerv(GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX, &total);
        const auto dedicated = size_t(std::max(0, total))*1024;
        const auto room = GpuMemoryCharge::Forecast();
        return { limit, dedicated, size_t(room.device), size_t(GpuMemoryCharge::Usage().live),
                 dedicated && room.sampled && room.device <= dedicated, automatic, size_t(room.available) };
    }

    // No asynchronous page pool. Complete outstanding reads on final release
    // before making room for another generation on this context.
    inline void Drain() noexcept { glFinish(); }
}
