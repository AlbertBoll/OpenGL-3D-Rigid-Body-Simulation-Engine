#include "gepch.h"
#ifdef GENGINE_FRAME_SPIKE_AUDIT
#include "Core/FrameSpikeCapture.h"
#endif
#ifdef GENGINE_FRAME_SPIKE_AUDIT
#include "Scene/_Scene.h"
#include "Physics/PhysicsSystem.h"
#endif
#include "Renderer/FrameScheduler.h"
#include "Core/RenderTarget.h"
#include "Core/GLContextThread.h"
#include "Managers/WindowManager.h"
#include "GLPassState.h"
#include <format>

namespace GEngine
{
    namespace { thread_local const Window* scheduledWindow{}; }
    std::string DescribeScheduleError(const ScheduleError& error)
    {
        return std::format("frame stage={}: ", int(error.stage)) + std::visit([](const auto& cause)->std::string {
            using T = std::decay_t<decltype(cause)>;
            if constexpr (std::same_as<T, ScheduleCode>) return std::format("scheduler code={}", int(cause));
            else if constexpr (std::same_as<T, SubmissionError>) return DescribeSubmissionError(cause);
            else if constexpr (std::same_as<T, SceneResourceError>) return DescribeSceneResourceError(cause);
            else if constexpr (std::same_as<T, Asset::UploadError>) return std::format("upload code={} detail={} system={} registry={}",
                int(cause.code),cause.detail,cause.system.message(),cause.registry?int(*cause.registry):-1);
            else if constexpr (std::same_as<T, PlatformError>) return std::format("platform code={} operation={} message={}", int(cause.code), cause.operation, cause.message);
            else if constexpr (std::same_as<T, SceneError>) {
                auto message = std::format("scene code={} operation={} entity={} message={}", int(cause.code), cause.operation, cause.entity, cause.message);
                if (cause.transform) message += std::format(" transform-code={} transform-entity={} transform-parent={}",
                    int(cause.transform->code), static_cast<std::uint64_t>(cause.transform->entity), static_cast<std::uint64_t>(cause.transform->parent));
                return message;
            }
            else if constexpr (std::same_as<T, ImageError>) return std::format(
                "image code={} operation={} size={}x{} format={} source-size={}x{} expected-elements={} actual-elements={} backend={} message={}",
                int(cause.code), cause.operation, cause.width, cause.height, int(cause.format),
                cause.sourceWidth, cause.sourceHeight, cause.expectedElements, cause.actualElements, cause.backendCode, cause.message);
            else if constexpr (std::same_as<T, FramebufferError>) return std::format("framebuffer code={} size={}x{} samples={} message={}",int(cause.code),cause.width,cause.height,cause.samples,cause.message);
            else return std::format("extraction entity={}/{}/{} cause-domain={} ",cause.entity.index,cause.entity.generation,cause.entity.registry,cause.cause.index()) +
                std::visit([](const auto& detail)->std::string {
                    using D = std::decay_t<decltype(detail)>;
                    if constexpr (std::is_enum_v<D>) return std::format("code={}",int(detail));
                    else if constexpr (std::same_as<D, MaterialBindingError>) return std::format("material code={} binding={} message={} registry={} fallback={}",int(detail.code),detail.binding,detail.message,int(detail.registry),detail.cause?int(*detail.cause):-1);
                    else if constexpr (std::same_as<D, FrameError>) return std::format("frame code={} section={} element={}",int(detail.code),int(detail.section),detail.element);
                    else if constexpr (std::same_as<D, RenderWorkError>) {
                        auto message=std::format("task code={} element={} boundary={} cause-domain={}",int(detail.code),detail.element,detail.boundary,detail.cause.index());
                        if(const auto* system=std::get_if<std::error_code>(&detail.cause)) message+=std::format(" system={} category={} message={}",system->value(),system->category().name(),system->message());
                        return message;
                    }
                    else return std::format("transform code={} entity={} parent={}",int(detail.code),static_cast<std::uint64_t>(detail.entity),static_cast<std::uint64_t>(detail.parent));
                },cause.cause);
        }, error.cause);
    }

    RenderPassDesc FrameScheduler::DescribeBoundary(RenderPass pass,const RenderContext& context)
    {
        RenderPassDesc result;
        result.pass=pass;
        const auto size=context.window.GetFramebufferPixelSize();
        result.viewport={0,0,size.Width,size.Height};
        result.output=PassTarget::Window;
        if(pass==RenderPass::Resolve) {
            result.input=PassTarget::SceneColor; result.output=PassTarget::ResolvedColor;
            if(context.color) result.viewport={0,0,context.color->Description().Storage.Width,context.color->Description().Storage.Height};
        }
        else if(pass==RenderPass::EditorUI) {
            result.input=context.color?PassTarget::ResolvedColor:PassTarget::None;
            result.blend=true; result.boundary=PassBoundary::EstablishBeforeUI;
        }
        else if(pass==RenderPass::Present) {
            result.input=PassTarget::Window; result.colorWrite=false; result.boundary=PassBoundary::Presentation;
        }
        else {
            result.output=context.color?PassTarget::SceneColor:PassTarget::Window;
            result.depthTest=true; result.depthWrite=true; result.blend=true;
            result.materialOverrides=true;
            if(context.color) result.viewport={0,0,context.color->Description().Storage.Width,context.color->Description().Storage.Height};
            result.boundary=PassBoundary::RestoreAfterLegacy;
        }
        return result;
    }
    ScheduleResult FrameScheduler::DrawView(const RenderContext& context,const FrameSceneInput* scene,ScheduledFrameStats& stats,SceneViewBatch* batch)
    {
        if(scheduledWindow!=&context.window || (scene && context.color!=&scene->targets.color))
            return std::unexpected(ScheduleError{FrameStage::FreezeFrameInputs,ScheduleCode::InvalidInput});
        auto& timings=context.window.Timings();
        if (context.visible && scene)
        {
            if(batch && (&batch->resources!=&scene->resources || &batch->scene!=&scene->scene))
                return std::unexpected(ScheduleError{FrameStage::FreezeFrameInputs,ScheduleCode::InvalidInput});
            if (!batch && !scene->resources.Publication().CanPublish())
                return std::unexpected(ScheduleError{FrameStage::FreezeFrameInputs,ScheduleCode::FrameActive});
            stats.trace.Stage(FrameStage::FreezeFrameInputs);
            const auto submit=[&](const Asset::AssetPublication::FrameAccess& access)->ScheduleResult {
            stats.trace.Stage(FrameStage::BuildRenderFrame);
            // This entry prepares and freezes ECS before any builder work; its
            // serial and optional worker paths share the pinned resource domain.
#ifdef GENGINE_FRAME_SPIKE_AUDIT
            const auto auditExtract=FrameSpike::recording?FrameSpike::Now():0;
#endif
            auto frame=batch?batch->Extract(*scene,stats.extraction):ExtractRenderFrame(scene->scene,scene->resources.ForFrame(access),stats.extraction,scene->cameras,scene->debugLines,scene->extraction);
#ifdef GENGINE_FRAME_SPIKE_AUDIT
            if(auditExtract)FrameSpike::Add(FrameSpike::Extraction,FrameSpike::Now()-auditExtract);
            if(FrameSpike::recording&&!scene->cameras.empty()){const auto& c=scene->cameras.front();FrameSpike::Camera(c.worldPosition.x,c.worldPosition.y,c.worldPosition.z,&c.view[0][0]);}
#endif
            if (!frame) return std::unexpected(ScheduleError{FrameStage::BuildRenderFrame,frame.error()});
            auto targets=scene->targets;
            // A synchronous replacement can grow the role table. Borrow its
            // current storage only after publication has completed.
            targets.pipelines=scene->resources.Pipelines();
            if (scene->observeFrame) scene->observeFrame(scene->observationContext,*frame);
            auto submitted=[&] {
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                FrameSpike::Scope auditSubmission(FrameSpike::Submission);
#endif
#ifdef GENGINE_PHASE24_OUTLINE_QUALIFICATION
                PassTiming::Scope measured(timings,RenderPass::QualificationSubmission,TimingCounts::Unavailable,false);
#endif
                auto result=scene->submission.Submit(*frame,targets,scene->picks);
#ifdef GENGINE_PHASE24_OUTLINE_QUALIFICATION
                if(result) measured.Complete();
#endif
                return result;
            }();
            if (!submitted) return std::unexpected(ScheduleError{FrameStage::Pass,submitted.error()});
            stats.submission=std::move(*submitted);
            for (auto event:stats.submission.trace.Events()) stats.trace.Pass(event.contract);
            return {};
            };
            if(auto result=batch?submit(batch->access):submit(scene->resources.Publication().BeginFrame());!result)return result;
        }
        else if (context.visible && context.legacyScene.invoke)
        {
            PassTiming::Scope timing(timings,RenderPass::LegacyScene,TimingCounts::EngineCalls);
            stats.trace.Pass(DescribeBoundary(RenderPass::LegacyScene,context));
            RenderBackend::EstablishWindowState(DescribeBoundary(RenderPass::LegacyScene,context));
            auto legacy=context.legacyScene();
            RenderBackend::EstablishWindowState(DescribeBoundary(RenderPass::Present,context));
            if(!legacy) return std::unexpected(legacy.error());
            timing.Complete();
        }
        if (context.visible && scene && scene->targets.pickingEnabled)
            if (auto picked=scene->pickingReadback(); !picked) return std::unexpected(picked.error());
        if (context.visible && context.color)
        {
            PassTiming::Scope timing(timings,RenderPass::Resolve);
            stats.trace.Pass(DescribeBoundary(RenderPass::Resolve,context));
            // Resolve owns its blit bindings; no cache survives the operation.
            RenderBackend::EstablishWindowState(DescribeBoundary(RenderPass::Resolve,context));
            if(context.color->IsMultiSampled() || context.color->IsLinearHdr())
                if(auto result=context.color->BindAndBlitToScreen(); !result)
                    return std::unexpected(ScheduleError{FrameStage::Pass,result.error()});
            context.color->UnBind();
            timing.Complete();
        }
        return {};
    }
    std::expected<ScheduledFrameStats, ScheduleError> FrameScheduler::Render(
        const RenderContext& context, const FrameSceneInput* scene)
    {
        if (!GLContextThread::IsCurrentOwner() || !context.window.IsCurrent())
            return std::unexpected(ScheduleError{FrameStage::BeginFrame,ScheduleCode::Context});
        if(scheduledWindow) return std::unexpected(ScheduleError{FrameStage::BeginFrame,ScheduleCode::FrameActive});
        if ((scene && context.legacyScene.invoke) || (scene && context.color != &scene->targets.color))
            return std::unexpected(ScheduleError{FrameStage::BeginFrame,ScheduleCode::InvalidInput});
        if(context.authorUIBeforeViews && (scene || context.legacyScene.invoke || !context.sceneViews.invoke ||
            !context.editorUI.invoke || context.windows.GetWindows().size()!=1))
            return std::unexpected(ScheduleError{FrameStage::BeginFrame,ScheduleCode::InvalidInput});
        if(scene && !scene->resources.Publication().CanPublish())
            return std::unexpected(ScheduleError{FrameStage::UpdateFrameResources,ScheduleCode::FrameActive});
        if(context.uploads && scene && &context.uploads->Publication() != &scene->resources.Publication())
            return std::unexpected(ScheduleError{FrameStage::UpdateFrameResources,ScheduleCode::InvalidInput});
        scheduledWindow=&context.window;
        struct EndFrame { ~EndFrame() { scheduledWindow=nullptr; } } end;
        auto& timings=context.window.Timings();
        if(auto begun=timings.BeginFrame();!begun)
            return std::unexpected(ScheduleError{FrameStage::BeginFrame,PlatformError{PlatformErrorCode::Initialization,"pass timing",std::format("timing code={}",int(begun.error()))}});
        // End CPU reporting on every return. Query scopes end on their own
        // creating context before callbacks can switch windows.
        struct EndTimings {
            Manager::WindowManager& windows;
#ifdef GENGINE_FRAME_SPIKE_AUDIT
            Window& primary;
#endif
            ~EndTimings() {for(auto& [id,window]:windows.GetWindows()) {
#ifdef GENGINE_PHASE24_OUTLINE_QUALIFICATION
                Phase24Qualification::CollectTimings(window->Timings());
#endif
#ifdef GENGINE_FRAME_SPIKE_AUDIT
                if(window.get()==&primary)FrameSpike::Timings(window->Timings());
#endif
                window->Timings().EndFrame();
            }}
        } endTimings{context.windows
#ifdef GENGINE_FRAME_SPIKE_AUDIT
            ,context.window
#endif
        };
        PassTiming::Activation timingActivation(timings);
#ifdef GENGINE_PHASE24_OUTLINE_QUALIFICATION
        std::optional<PassTiming::Scope> qualificationGpu;
        qualificationGpu.emplace(timings,RenderPass::QualificationFrame,TimingCounts::Unavailable);
#endif
        ScheduledFrameStats stats;
        stats.trace.Stage(FrameStage::BeginFrame);
        stats.trace.Stage(FrameStage::UpdateFrameResources);
#ifdef GENGINE_FRAME_SPIKE_AUDIT
        const auto auditResources=FrameSpike::recording?FrameSpike::Now():0;
        if(scene && FrameSpike::recording) {
            const auto& physics=scene->scene.GetPhysicsTiming();
            FrameSpike::Scene(unsigned(scene->scene.GetPhysicsBackend()),scene->scene.IsPaused(),
                scene->scene.GetPhysicsSystem()->GetCompletedSteps(),physics.stepsLastUpdate,
                context.color?context.color->GetWidth():0,context.color?context.color->GetHeight():0);
        }
#endif
        if (context.uploads)
            if (auto uploaded=context.uploads->DrainUpdateFrameResources(); !uploaded)
                return std::unexpected(ScheduleError{FrameStage::UpdateFrameResources,uploaded.error()});
        if (auto updated=context.updateResources(); !updated) return std::unexpected(updated.error());
#ifdef GENGINE_FRAME_SPIKE_AUDIT
        if(auditResources)FrameSpike::Add(FrameSpike::Resources,FrameSpike::Now()-auditResources);
#endif
        struct PendingUI {
            Window* window{};
            ~PendingUI(){if(window)(void)window->EndUI(UIFrameDisposition::Discard);}
        } prepared;
        if(context.authorUIBeforeViews){
            PassTiming::Scope timing(timings,RenderPass::EditorUI,TimingCounts::Unavailable,false);
            if(auto begun=context.window.BeginUI();!begun)return std::unexpected(ScheduleError{FrameStage::Pass,begun.error()});
            prepared.window=&context.window;
            if(auto authored=context.editorUI();!authored)return std::unexpected(authored.error());
            timing.Complete();
        }
        if(auto drawn=DrawView(context,scene,stats);!drawn)return std::unexpected(drawn.error());
        if(context.sceneViews.invoke)if(auto extra=context.sceneViews();!extra)return std::unexpected(extra.error());
        // Every scene pass finishes before the UI backend submits its draw data.
        // Window IDs give deterministic traversal of the legacy unordered owner map.
        auto& windows=context.windows.GetWindows();
        auto nextWindow=[&](std::uint32_t previous)->Window* {
            Window* next=nullptr;
            for(auto& [id,window]:windows) if(id>previous && (!next || id<next->GetWindowID())) next=window.get();
            return next;
        };
        if(context.editorUI.invoke)
        {
            stats.trace.Pass(DescribeBoundary(RenderPass::EditorUI,context));
            for(auto* window=nextWindow(0);window;window=nextWindow(window->GetWindowID()))
            {
                if(auto current=window->BeginRender(); !current) return std::unexpected(ScheduleError{FrameStage::Pass,current.error()});
                if(window!=&context.window) if(auto begun=window->Timings().BeginFrame();!begun)
                    return std::unexpected(ScheduleError{FrameStage::Pass,PlatformError{PlatformErrorCode::Initialization,"secondary timing",std::format("timing code={}",int(begun.error()))}});
                // ImGui can switch to its own viewport contexts. This aggregate
                // measures CPU work only; its independent draw loader is not
                // covered by the engine's submission counters.
                PassTiming::Scope timing(window->Timings(),RenderPass::EditorUI,TimingCounts::Unavailable,false);
                const auto size=window->GetFramebufferPixelSize();
                RenderBackend::EstablishUIState(size.Width,size.Height);
                ScheduleResult authored;
                if(prepared.window==window)prepared.window=nullptr;
                else{
                    if(auto ui=window->BeginUI(); !ui) return std::unexpected(ScheduleError{FrameStage::Pass,ui.error()});
                    authored=context.editorUI();
                }
                // Balance authoring on failure without submitting its partial UI frame.
                auto finished=window->EndUI(authored ? UIFrameDisposition::Submit : UIFrameDisposition::Discard);
                if(!finished) return std::unexpected(ScheduleError{FrameStage::Pass,finished.error()});
                if(!authored) return std::unexpected(authored.error());
                auto boundary=DescribeBoundary(RenderPass::Present,context);
                boundary.viewport={0,0,size.Width,size.Height};
                RenderBackend::EstablishWindowState(boundary);
                timing.Complete();
            }
        }
#ifdef GENGINE_PHASE24_OUTLINE_QUALIFICATION
        // UI restores its creating context; include every primary-context command
        // through UI, excluding SwapBuffer's pacing. The probe checks context count.
        if(auto current=context.window.BeginRender(); !current)
            return std::unexpected(ScheduleError{FrameStage::Pass,current.error()});
        qualificationGpu->Complete(); qualificationGpu.reset();
#endif
        stats.trace.Pass(DescribeBoundary(RenderPass::Present,context));
        for(auto* window=nextWindow(0);window;window=nextWindow(window->GetWindowID()))
        {
            if(auto current=window->BeginRender(); !current) return std::unexpected(ScheduleError{FrameStage::Pass,current.error()});
            if(window!=&context.window && !window->Timings().Active())
                if(auto begun=window->Timings().BeginFrame();!begun)
                    return std::unexpected(ScheduleError{FrameStage::Pass,PlatformError{PlatformErrorCode::Initialization,"secondary timing",std::format("timing code={}",int(begun.error()))}});
            PassTiming::Scope timing(window->Timings(),RenderPass::Present,TimingCounts::Explicit,false);
            auto boundary=DescribeBoundary(RenderPass::Present,context);
            const auto size=window->GetFramebufferPixelSize();
            boundary.viewport={0,0,size.Width,size.Height};
            RenderBackend::EstablishWindowState(boundary);
            if(window==&context.window && !context.editorUI.invoke && context.visible && context.color && context.color->IsLinearHdr()){
                if(auto shown=context.color->Buffer(RenderTargetSurface::Display).Present();!shown)
                    return std::unexpected(ScheduleError{FrameStage::Pass,shown.error()});
            }
#ifdef GENGINE_FRAME_SPIKE_AUDIT
            if(window==&context.window)FrameSpike::Probe(FrameSpike::BeforeSwapWindow);
#endif
            window->SwapBuffer();
#ifdef GENGINE_FRAME_SPIKE_AUDIT
            if(window==&context.window)FrameSpike::Probe(FrameSpike::AfterSwapWindow);
#endif
            timing.Complete();
        }
        if(auto current=context.window.BeginRender(); !current) return std::unexpected(ScheduleError{FrameStage::Pass,current.error()});
        return stats;
    }
}
