#include "GEngineEditorCore/EditorSession.h"
#include "Scene/_Entity.h"

namespace GEngine::EditorCore
{
    unsigned char Fold(unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a'-'A') : c; }
    bool NameContains(std::string_view name, std::string_view text)
    {
        return std::search(name.begin(), name.end(), text.begin(), text.end(),
            [](auto a, auto b){ return Fold(a)==Fold(b); }) != name.end() || text.empty();
    }
    // Compare digit runs without integer conversion (unbounded names cannot overflow).
    int NaturalCompare(std::string_view a, std::string_view b)
    {
        std::size_t i=0,j=0;
        while(i<a.size() && j<b.size())
        {
            const auto digit=[](char c){return c>='0' && c<='9';};
            if(digit(a[i]) && digit(b[j]))
            {
                auto ae=i,be=j;while(ae<a.size() && digit(a[ae]))++ae;while(be<b.size() && digit(b[be]))++be;
                auto av=i,bv=j;while(av<ae && a[av]=='0')++av;while(bv<be && b[bv]=='0')++bv;
                if(ae-av!=be-bv)return ae-av<be-bv?-1:1;
                const auto comparison=a.substr(av,ae-av).compare(b.substr(bv,be-bv));
                if(comparison)return comparison<0?-1:1;
                if(ae-i!=be-j)return ae-i<be-j?-1:1;
                i=ae;j=be;continue;
            }
            if(Fold(a[i])!=Fold(b[j]))return Fold(a[i])<Fold(b[j])?-1:1;
            ++i;++j;
        }
        return i<a.size()?1:j<b.size()?-1:0;
    }
    std::string_view EntityName(const ::GEngine::_Entity& e)
    {
        using namespace ::GEngine::Component;
        return e.HasAllComponents<TagComponent>()?std::string_view(e.GetComponent<TagComponent>().Name):"Unnamed entity";
    }
        bool EntitySelection::SelectSet(const ::GEngine::RenderEcs& scene,std::span<const ::GEngine::EntityRenderId> input,SetOperation op) {
            try {
                std::vector<::GEngine::EntityRenderId> unique(input.begin(),input.end());
                std::sort(unique.begin(),unique.end(),Less);unique.erase(std::unique(unique.begin(),unique.end()),unique.end());
                for(auto id:unique)if(!scene.Resolve(id))return false;
                auto lookup=unique;std::vector<unsigned char> visited(unique.size(),0);
                EntitySelection next;next.anchor=anchor;
                if(op!=SetOperation::Replace)for(auto id:ids)if(scene.Resolve(id) &&
                    !(op==SetOperation::Toggle && std::binary_search(lookup.begin(),lookup.end(),id,Less)))next.ids.push_back(id);
                // Preserve request order (and the active endpoint), deduplicating via a sorted visited set.
                for(auto id:input) {
                    auto found=std::lower_bound(unique.begin(),unique.end(),id,Less);
                    if(found==unique.end() || *found!=id)continue;
                    const auto slot=std::size_t(found-unique.begin());if(visited[slot])continue;visited[slot]=1;
                    if(op==SetOperation::Replace || !Contains(id))next.ids.push_back(id);
                }
                if(next.ids.size()>Capacity){capacityReached=true;return false;}
                next.sorted=next.ids;std::sort(next.sorted.begin(),next.sorted.end(),Less);next.count=next.ids.size();
                if(op==SetOperation::Replace)next.anchor=next.count?next.ids.back():GEngine::EntityRenderId{};
                *this=std::move(next);return true;
            } catch(const std::bad_alloc&) {return false;}
        }
        bool EntitySelection::Select(const ::GEngine::RenderEcs& scene,::GEngine::EntityRenderId id,bool toggle) {
            if(!SelectSet(scene,{&id,1},toggle?SetOperation::Toggle:SetOperation::Replace))return false;
            anchor=id;return true;
        }
        bool EntitySelection::SelectRange(const ::GEngine::RenderEcs& scene,const std::vector<::GEngine::EntityRenderId>& visible,
            ::GEngine::EntityRenderId clicked,bool additive) {
            const auto last=std::find(visible.begin(),visible.end(),clicked);
            if(last==visible.end() || !scene.Resolve(clicked))return false;
            auto first=std::find(visible.begin(),visible.end(),anchor);
            if(first==visible.end() || !scene.Resolve(anchor))first=last;
            const auto savedAnchor=first==last?clicked:anchor;
            const auto low=std::min(first,last),high=std::max(first,last);
            if(!SelectSet(scene,{&*low,std::size_t(high-low)+1},additive?SetOperation::Add:SetOperation::Replace))return false;
            auto active=std::find(ids.begin(),ids.end(),clicked);std::rotate(active,active+1,ids.end());anchor=savedAnchor;return true;
        }
}

#include <cmath>

namespace GEngine::EditorCore
{
    namespace
    {
        bool ExclusiveGpuPass(RenderPass pass)
        {
            return pass!=RenderPass::QualificationFrame && pass!=RenderPass::QualificationSubmission &&
                pass!=RenderPass::SelectionTotal && pass!=RenderPass::Present && pass!=RenderPass::EditorUI &&
                pass!=RenderPass::PickingReadback && pass!=RenderPass::BloomDownsample &&
                pass!=RenderPass::BloomReconstruct && pass!=RenderPass::BloomCompose && pass!=RenderPass::ToneDisplay;
        }
    }
    void PerformanceMetrics::Start() {if(!Capturing()){++epoch;mode=CaptureMode::Live;selection=0;}}
    void PerformanceMetrics::Pause() {if(Capturing()){mode=CaptureMode::Paused;UpdateP99();}}
    void PerformanceMetrics::Stop() {mode=CaptureMode::Stopped;UpdateP99();}
    void PerformanceMetrics::Clear() {++epoch;head=count=0;selection=0;p99=-1;statElapsed=0;}
    void PerformanceMetrics::ResetQuerySource() {issued.fill({});latestGpu=0;}
    void PerformanceMetrics::BreakInterval() {pending=latestDetail=latestGpu=0;accumulated=0;intervals=0;displayMs=-1;}
    const PerformanceFrame* PerformanceMetrics::LatestDetailed() const
    {
        const auto& f=recent[latestDetail%Recent];return latestDetail && f.serial==latestDetail?&f:nullptr;
    }
    const PerformanceFrame* PerformanceMetrics::LatestTimed() const
    {
        const auto& f=recent[latestGpu%Recent];return latestGpu && f.serial==latestGpu?&f:nullptr;
    }
    void PerformanceMetrics::UpdateP99()
    {
        if(count<100){p99=-1;return;}
        for(size_t i=0;i<count;++i)order[i]=At(i).interval;
        const auto rank=(99*count+99)/100-1;
        std::nth_element(order.begin(),order.begin()+rank,order.begin()+count);
        p99=order[rank];
    }
    void PerformanceMetrics::Submit(PerformanceFrame frame,const PassTiming& timing)
    {
        frame.serial=++serial;
        frame.passes.fill(PerformanceFrame::Missing);
        for(const auto& sample:timing.Current()) {
            if(!frame.detail || !sample.completed)continue;
            frame.queryFrame=sample.frame;
            const auto ms=sample.cpuNanoseconds*1.e-6;
            if(sample.pass==RenderPass::QualificationSubmission)frame.submission=ms;
            if(sample.pass==RenderPass::EditorUI)frame.ui=ms;
            if(sample.pass==RenderPass::Present)frame.present=ms;
            if(!ExclusiveGpuPass(sample.pass))continue;
            if(sample.gpu==GpuTiming::Pending)++frame.expectedGpu;
            else if(sample.gpu!=GpuTiming::NotMeasured)frame.incompleteGpu=true;
        }
        pending=serial;
        auto& slot=recent[serial%Recent];slot=frame;
        if(frame.queryFrame)issued[frame.queryFrame%Recent]={frame.queryFrame,serial,Capacity};
        for(const auto& s:timing.Collected()) {
            if(!s.completed || !s.gpuNanoseconds || !ExclusiveGpuPass(s.pass))continue;
            const auto& key=issued[s.frame%Recent];
            if(key.query!=s.frame)continue;
            auto& original=recent[key.serial%Recent];
            if(original.serial!=key.serial)continue;
            auto& pass=original.passes[size_t(s.pass)];
            pass=std::max(0.,pass)+*s.gpuNanoseconds*1.e-6;
            if(++original.receivedGpu==original.expectedGpu && !original.incompleteGpu) {
                double total=0;
                for(auto value:original.passes)if(value>=0)total+=value;
                original.gpu=total;
                latestGpu=std::max(latestGpu,original.serial);
            }
            if(Capturing() && original.captureEpoch==epoch && key.historySlot<Capacity) {
                auto& retained=history[key.historySlot];
                if(retained.serial==original.serial){retained.passes[size_t(s.pass)]=pass;retained.gpu=original.gpu;}
            }
        }
    }
    void PerformanceMetrics::BeginInterval(double ms,double waitMs,bool limiter,int interval,unsigned cap)
    {
        if(!(ms>0) || !std::isfinite(ms)){BreakInterval();return;}
        accumulated+=ms;++intervals;
        if(accumulated>=200 || displayMs<0){displayMs=accumulated/intervals;accumulated=0;intervals=0;}
        if(!pending)return;
        auto& f=recent[pending%Recent];pending=0;
        f.interval=ms;f.wait=waitMs;f.limiter=limiter;f.swap=interval;f.limit=int(cap);
        if(f.detail)latestDetail=f.serial;
        if(!Capturing() || f.captureEpoch!=epoch)return;
        auto& key=issued[f.queryFrame%Recent];
        if(f.queryFrame && key.serial==f.serial)key.historySlot=head;
        history[head]=f;head=(head+1)%Capacity;count=std::min(Capacity,count+1);
        statElapsed+=ms;
        if(statElapsed>=250){UpdateP99();statElapsed=0;}
    }
}
