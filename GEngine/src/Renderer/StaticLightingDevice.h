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
        GLint total{}, available{};
        if (GLAD_GL_NVX_gpu_memory_info) {
            glGetIntegerv(GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX, &total);
            glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &available);
        }
        return { Requested(requested ? requested : ""), size_t(std::max(0, total))*1024,
                 size_t(std::max(0, available))*1024, size_t(GpuMemoryCharge::Usage().live),
                 total > 0 && available >= 0 && available <= total, option.empty() || option == "auto" };
    }

    // No asynchronous page pool. Complete outstanding reads on final release
    // before making room for another generation on this context.
    inline void Drain() noexcept { glFinish(); }
}
