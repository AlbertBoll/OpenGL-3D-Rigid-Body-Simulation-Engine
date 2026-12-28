#include "gepch.h"
#include "Core/GpuMemoryBudget.h"
#include "../Renderer/StaticLightingStorage.h"
#include "Core/GLContextThread.h"
#include "Core/Utf8Path.h"
#include <algorithm>
#include <fstream>
#include <dxgi1_4.h>
#include <wrl/client.h>
#pragma comment(lib,"dxgi.lib")

namespace GEngine
{
    namespace {
        thread_local GpuMemoryUsage usage;
        struct PeakCapture {
            decltype(usage.byKind) atPeak{};
            decltype(usage.byKind) refusedByKind{};
            ~PeakCapture(){
                if (!usage.peak) return;
                try{
                    // On Windows the next SDL_getenv may reuse the same buffer.
                    std::filesystem::path directory;
                    if (const auto* output = SDL_getenv("GENGINE_PASS_TIMING_OUTPUT"); output && *output)
                        directory = PathFromUtf8(output);
                    else if (const auto* opening = SDL_getenv("GENGINE_REVIEW_LOADING_TRACE"); opening && *opening)
                        directory = PathFromUtf8(opening).parent_path();
                    else return;
                    std::ofstream stream(directory / "gpu-memory.csv");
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

        // The Windows budget is per process and node. Only use a direct
        // match to the active GL device. No driver-name inference, graphics
        // device creation, reservation, or fallback to an arbitrary adapter.
        void ConstrainLocalBudget(GpuGrowthRoom& room) noexcept
        {
            if (!GLAD_GL_EXT_memory_object_win32 || !glGetUnsignedBytevEXT) return;
            LUID id{};
            GLint mask{};
            glGetUnsignedBytevEXT(GL_DEVICE_LUID_EXT, reinterpret_cast<GLubyte*>(&id));
            glGetIntegerv(GL_DEVICE_NODE_MASK_EXT, &mask);
            if ((!id.HighPart && !id.LowPart) || mask != 1) return;
            using Microsoft::WRL::ComPtr;
            thread_local ComPtr<IDXGIAdapter3> adapter;
            thread_local LUID bound{};
            if (!adapter || id.HighPart != bound.HighPart || id.LowPart != bound.LowPart) {
                ComPtr<IDXGIFactory4> factory;
                if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return;
                ComPtr<IDXGIAdapter3> next;
                if (FAILED(factory->EnumAdapterByLuid(id,IID_PPV_ARGS(&next)))) return;
                adapter = std::move(next);
                bound = id;
            }
            DXGI_QUERY_VIDEO_MEMORY_INFO local{};
            if (SUCCEEDED(adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local)))
                room.ConstrainLocal(local.Budget, local.CurrentUsage, usage.live);
            else adapter.Reset();
        }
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
        GpuGrowthRoom GrowthRoom(bool sampleDevice, std::uint64_t incomingLighting = 0,
                                 bool planning = false) noexcept
        {
            if (!usage.limit) InitializeLimit();
            const auto lighting = StaticLighting::liveBytes.load(std::memory_order_relaxed);
            // A switch can retain more storage than a large lightmap even
            // when neither scene has one. Keep the dedicated-device reserve
            // through upload, first use and retirement, independent of mode.
            const bool protect = usage.dedicatedCapacityKnown || lighting > StaticLighting::Legacy ||
                incomingLighting > StaticLighting::Legacy - std::min(lighting, StaticLighting::Legacy);
            GpuGrowthRoom room;
            room.reserve = usage.dedicatedCapacityKnown ? StaticLighting::DeviceReserve(usage.limit) :
                protect ? usage.limit / 8 : 0;
            const auto remaining = usage.limit - std::min(usage.live,usage.limit);
            room.logical = remaining - std::min(remaining, room.reserve);
            room.available = room.logical;
            if (sampleDevice && (protect || planning) && GLAD_GL_NVX_gpu_memory_info)
            {
                GLint current{};
                glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &current);
                room.device = std::uint64_t(std::max(0, current)) * 1024;
                room.sampled = current >= 0 && (!usage.dedicatedCapacityKnown || room.device <= usage.limit);
                if (protect || room.sampled)
                    room.available = std::min(room.logical, room.device - std::min(room.device, room.reserve));
            }
            if (sampleDevice) ConstrainLocalBudget(room);
            return room;
        }
    }
    GpuMemoryUsage GpuMemoryCharge::Usage() noexcept { return usage; }
    std::uint64_t GpuMemoryCharge::AvailableForNewStore() noexcept { return GrowthRoom(true).available; }
    GpuGrowthRoom GpuMemoryCharge::Forecast(std::uint64_t incomingLighting) noexcept
    {
        return GrowthRoom(true, incomingLighting, true);
    }
    bool GpuMemoryCharge::Resize(GpuMemoryKind kind,std::uint64_t bytes) noexcept {
        if (kind >= GpuMemoryKind::Count || (bytes_ && kind != kind_)) return false;
        if (bytes == bytes_) return true;
        const bool large = bytes > bytes_ && bytes - bytes_ >= 4 * StaticLighting::MiB;
        const auto room = bytes > bytes_ ? GrowthRoom(true) : GpuGrowthRoom{};
        const auto available = bytes_ + room.available;
        // Record the actual decision sample. A later device query after rollback
        // cannot distinguish external pressure from a logical limit.
        if (bytes > available || large) {
            if (const auto* path = SDL_getenv("GENGINE_REVIEW_LOADING_TRACE"); path && *path) {
                try {
                    std::ofstream(PathFromUtf8(path),std::ios::app)
                        << "admit," << unsigned(kind) << ',' << bytes_ << ',' << bytes << ',' << usage.live << ','
                        << room.logical << ',' << room.sampled << ',' << room.device << ',' << room.reserve << ','
                        << available << ',' << (bytes <= available) << ',' << SDL_GetPerformanceCounter()
                        << ',' << SDL_GetPerformanceFrequency() << '\n';
                    if (room.localBudget)
                        std::ofstream(PathFromUtf8(path),std::ios::app)
                            << "local-budget," << usage.live << ',' << room.localUsage << ',' << room.localBudget
                            << ',' << room.available << ',' << SDL_GetPerformanceCounter() << '\n';
                } catch (...) { /* Diagnostics never affect admission. */ }
            }
        }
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
