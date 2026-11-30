#pragma once
#include <array>
#include <cstdint>

namespace GEngine::EditorCore
{
    enum class LoadingWork { Engine, Renderer, Prepare, Assets, Objects, Bodies, Bindings, RestoreBodies, RestoreObjects, Publish, Count };
    using LoadingWeights = std::array<double, static_cast<std::size_t>(LoadingWork::Count)>;

    // Fixed operation weights. Only returned stages and verified counts earn progress.
    class LoadingProgress
    {
    public:
        LoadingProgress(LoadingWork initial, const LoadingWeights& weights);
        void Enter(LoadingWork next);
        void Credit(std::uint64_t completed, std::uint64_t total);
        int Present(bool published, bool hasPreviousFrame, double secondsSincePrevious);
        LoadingWork CurrentWork() const { return m_Work; }
        double Supported() const { return m_Supported; }
        double Displayed() const { return m_Displayed; }
    private:
        LoadingWork m_Work;
        LoadingWeights m_Weights;
        double m_Total{}, m_Completed{}, m_Supported{}, m_Displayed{};
    };

    // Draw during the current ImGui frame, using the shared scale and font atlas.
    void DrawLoadingPresentation(const char* caption, const char* detail, const char* unit,
        std::uint64_t completed, std::uint64_t total, bool published, int percent,
        double displayed, double elapsed);
}
