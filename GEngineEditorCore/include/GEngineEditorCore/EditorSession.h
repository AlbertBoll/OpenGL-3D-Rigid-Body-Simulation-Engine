#pragma once
#include "Scene/RenderEcs.h"
#include <span>
#include <string_view>

namespace GEngine { class _Entity; }
namespace GEngine::EditorCore
{
    unsigned char Fold(unsigned char c);
    bool NameContains(std::string_view name, std::string_view text);
    int NaturalCompare(std::string_view a, std::string_view b);
    std::string_view EntityName(const ::GEngine::_Entity& e);
    // Shared Hierarchy/Viewport selection identities, including scene-only objects.
    // Physics outlines remain a derived body-handle view; editing targets the last ID.
    struct EntitySelection
    {
        // Presentation bound follows the existing renderer ID/highlight budget;
        // storage grows only for selected entities. Physics admits its own budget.
        static constexpr std::size_t Capacity=4096;
        std::vector<::GEngine::EntityRenderId> ids=std::vector<::GEngine::EntityRenderId>(std::size_t(0)),sorted=std::vector<::GEngine::EntityRenderId>(std::size_t(0));
        std::size_t count{};
        bool capacityReached{};
        ::GEngine::EntityRenderId anchor{};
        static bool Less(::GEngine::EntityRenderId a,::GEngine::EntityRenderId b) {
            if(a.registry!=b.registry)return a.registry<b.registry;
            if(a.index!=b.index)return a.index<b.index;
            return a.generation<b.generation;
        }
        void Clear(){ids.clear();sorted.clear();count=0;capacityReached=false;}
        bool Contains(::GEngine::EntityRenderId id) const {return std::binary_search(sorted.begin(),sorted.end(),id,Less);}
        void Prune(const ::GEngine::RenderEcs& scene) {
            std::erase_if(ids,[&](auto id){return !scene.Resolve(id);});
            std::erase_if(sorted,[&](auto id){return !scene.Resolve(id);});count=ids.size();
        }
        enum class SetOperation {Replace, Add, Toggle};
        bool SelectSet(const ::GEngine::RenderEcs& scene,std::span<const ::GEngine::EntityRenderId> input,SetOperation op);
        bool Select(const ::GEngine::RenderEcs& scene,::GEngine::EntityRenderId id,bool toggle);
        bool SelectRange(const ::GEngine::RenderEcs& scene,const std::vector<::GEngine::EntityRenderId>& visible,
            ::GEngine::EntityRenderId clicked,bool additive);
    };
}

struct ImVec2;
#include "Renderer/PassTiming.h"
#include "Renderer/FrameSubmission.h"

namespace GEngine::EditorCore
{
    enum class OverlayMode { Off, Basic, Detailed };
    enum class CaptureMode { Stopped, Live, Paused };
    // Report the effective swap interval, including adaptive VSync. A zero
    // wait means the cap was enabled but this frame needed no extra delay.
    inline const char* ManualLimiterStatus(unsigned limit, int swap, bool enabled, double waitMs)
    {
        if(!limit)return "Off (Unlimited)";
        if(swap!=0)return "Paused by VSync";
        if(!enabled || waitMs<0.)return "Updating";
        return waitMs>0. ? "Active (waiting)" : "Active (no wait)";
    }
    struct PerformanceFrame
    {
        static constexpr size_t PassCount=size_t(RenderPass::RectangleSelection)+1;
        static constexpr double Missing=-1.;
        std::uint64_t serial{},queryFrame{},captureEpoch{},ticks{};
        double interval=Missing,extraction=Missing,submission=Missing,ui=Missing,present=Missing,wait=Missing;
        double physics=Missing,step=Missing,frequency{},gpu=Missing;
        std::array<double,PassCount> passes{};
        unsigned expectedGpu{},receivedGpu{};
        bool incompleteGpu{},running{},detail{},limiter{},jolt{},paused{};
        int swap{},limit{},msaa{};
        std::size_t draws{},instances{},visible{},authoredLights{},lights{},dirtyShadows{},reusedShadows{},shadowDraws{};
        std::uint64_t triangles{},shadowBytes{},selectionBytes{};
        std::int64_t viewportBytes=-1;
        int bodies=-1,activeBodies=-1,sleepingBodies=-1;
        std::size_t textureUploads{},meshUploads{},thumbs{},thumbGenerations{},adoptions{};
        std::int64_t processBytes=-1,availableVram=-1;
        double RendererCpu() const {return submission>=0 && extraction>=0 ? submission+extraction : Missing;}
    };
    // One history for all docked tools. GPU queries carry their issuing frame and
    // may finish after another capture starts or a ring slot has been recycled.
    class PerformanceMetrics
    {
    public:
        static constexpr size_t Capacity=600;
        void Start(); void Pause(); void Stop(); void Clear();
        CaptureMode Mode() const {return mode;}
        bool Capturing() const {return mode==CaptureMode::Live;}
        std::uint64_t CaptureEpoch() const {return Capturing()?epoch:0;}
        size_t Count() const {return count;}
        const PerformanceFrame& At(size_t chronological) const {return history[(head+Capacity-count+chronological)%Capacity];}
        void ResetQuerySource();
        void Submit(PerformanceFrame frame,const PassTiming&);
        void BeginInterval(double ms,double waitMs,bool limiter,int interval,unsigned cap);
        void BreakInterval();
        double BasicMs() const {return displayMs;}
        double P99() const {return p99;}
        const PerformanceFrame* LatestDetailed() const;
        const PerformanceFrame* LatestTimed() const;
        int view{};
        bool showBudget=true;
        std::uint64_t selection{};
    private:
        struct Issued {std::uint64_t query{},serial{};size_t historySlot=Capacity;};
        static constexpr size_t Recent=PassTiming::PoolCapacity;
        std::array<PerformanceFrame,Capacity> history;
        std::array<PerformanceFrame,Recent> recent;
        std::array<Issued,Recent> issued{};
        std::array<double,Capacity> order{};
        size_t head{},count{};
        std::uint64_t serial{},epoch=1,pending{},latestDetail{},latestGpu{};
        double accumulated{},displayMs=-1,p99=-1,statElapsed{};
        unsigned intervals{};
        CaptureMode mode=CaptureMode::Stopped;
        void UpdateP99();
    };
    void DrawPerformanceOverlay(const PerformanceMetrics&,OverlayMode,ImVec2 origin,ImVec2 size,bool hasAxes);
    bool DrawPerformanceProfiler(PerformanceMetrics&,bool expanded);
    void DrawPerformanceDiagnostics(const PerformanceMetrics&);
}
