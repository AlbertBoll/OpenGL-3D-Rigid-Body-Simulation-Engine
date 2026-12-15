#include "gepch.h"
#include "Core/GpuMemoryBudget.h"
#include "../Renderer/StaticLightingStorage.h"
#include "Core/GLContextThread.h"
#include <algorithm>
#include <fstream>

namespace GEngine
{
    namespace {
        thread_local GpuMemoryUsage usage;
        struct PeakCapture {
            decltype(usage.byKind) atPeak{};
            decltype(usage.byKind) refusedByKind{};
            ~PeakCapture(){
                const auto* output=SDL_getenv("GENGINE_PASS_TIMING_OUTPUT");
                if(!output || !*output || !usage.peak)return;
                try{
                    std::ofstream stream(std::filesystem::path(output)/"gpu-memory.csv");
                    stream<<"limit,peak,liveAtExit,refusals,texture,mesh,shadow,viewport,thumbnail,submission,transfer,environment"
                          <<",refusedTexture,refusedMesh,refusedShadow,refusedViewport,refusedThumbnail,refusedSubmission,refusedTransfer,refusedEnvironment,lastRequest,lastAvailable\n"
                          <<usage.limit<<','<<usage.peak<<','<<usage.live<<','<<usage.refused;
                    for(auto bytes:atPeak)stream<<','<<bytes;
                    for(auto count:refusedByKind)stream<<','<<count;
                    stream<<','<<usage.lastRequest<<','<<usage.lastAvailable<<'\n';
                }catch(...){/* Optional profiler output cannot affect shutdown. */}
            }
        };
        thread_local PeakCapture capture;
        // Engine contexts on this adapter use a single graphics owner. A capacity query
        // at the first allocation is sufficient; board-wide occupancy is separate telemetry.
        void InitializeLimit() noexcept {
            constexpr std::uint64_t MiB = 1024 * 1024;
            GLint dedicatedKiB{};
            if (GLAD_GL_NVX_gpu_memory_info)
                glGetIntegerv(GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX,&dedicatedKiB);
            if (dedicatedKiB > 0) {
                usage.dedicatedCapacityKnown = true;
                // Available board memory includes transient desktop and driver allocations.
                // It can recover during scene opening. The stable logical ceiling uses the
                // dedicated capacity; individual storage owners still check driver admission.
                usage.limit = std::uint64_t(dedicatedKiB)*1024;
            } else {
                const int ram = SDL_GetSystemRAM();
                usage.limit = ram > 0 ? std::clamp(std::uint64_t(ram)*MiB/4,512*MiB,8192*MiB) : 3072*MiB;
            }
        }
        std::uint64_t GrowthRoom(bool sampleDevice) noexcept {
            if (!usage.limit) InitializeLimit();
            auto available = usage.limit - usage.live;
            if (StaticLighting::liveBytes.load(std::memory_order_relaxed) <= StaticLighting::Legacy)
                return available;
            const auto headroom = usage.limit / 8;
            available -= std::min(available, headroom);
            if (sampleDevice && GLAD_GL_NVX_gpu_memory_info) {
                GLint current{};
                glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &current);
                const auto free = std::uint64_t(std::max(0, current)) * 1024;
                available = std::min(available, free - std::min(free, headroom));
            }
            return available;
        }
    }
    GpuMemoryUsage GpuMemoryCharge::Usage() noexcept { return usage; }
    std::uint64_t GpuMemoryCharge::AvailableForNewStore() noexcept { return GrowthRoom(true); }
    bool GpuMemoryCharge::Resize(GpuMemoryKind kind,std::uint64_t bytes) noexcept {
        if (kind >= GpuMemoryKind::Count || (bytes_ && kind != kind_)) return false;
        if (bytes == bytes_) return true;
        const auto available = bytes_ + (bytes > bytes_ ? GrowthRoom(bytes - bytes_ >= 4 * StaticLighting::MiB) : 0);
        if (bytes > available) {
            ++usage.refused;
            ++capture.refusedByKind[static_cast<std::size_t>(kind)];
            usage.lastRequest = bytes;
            usage.lastAvailable = available;
            return false;
        }
        auto& category = usage.byKind[static_cast<std::size_t>(kind)];
        category = category - bytes_ + bytes;
        usage.live = usage.live - bytes_ + bytes;
        if(usage.live>usage.peak){usage.peak=usage.live;capture.atPeak=usage.byKind;}
        kind_ = kind;
        bytes_ = bytes;
        return true;
    }
    void GpuMemoryCharge::Release() noexcept {
        if (bytes_) {
            usage.byKind[static_cast<std::size_t>(kind_)] -= bytes_;
            usage.live -= std::exchange(bytes_,0);
        }
    }
    GpuMemoryCharge::~GpuMemoryCharge() { Release(); }
    GpuMemoryCharge& GpuMemoryCharge::operator=(GpuMemoryCharge&& other) noexcept {
        if (this != &other) {
            Release();
            bytes_ = std::exchange(other.bytes_,0);
            kind_ = other.kind_;
        }
        return *this;
    }
}
