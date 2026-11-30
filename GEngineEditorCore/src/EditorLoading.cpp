#include "GEngineEditorCore/EditorLoading.h"
#include "GEngineEditorCore/EditorWidgets.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>

namespace GEngine::EditorCore
{
    LoadingProgress::LoadingProgress(LoadingWork initial, const LoadingWeights& weights)
        : m_Work(initial), m_Weights(weights), m_Total(std::accumulate(weights.begin(), weights.end(), 0.0)) {}

    void LoadingProgress::Enter(LoadingWork next)
    {
        if (next <= m_Work || next >= LoadingWork::Count) return;
        for (auto i = static_cast<std::size_t>(m_Work); i < static_cast<std::size_t>(next); ++i)
            m_Completed += m_Weights[i];
        m_Work = next;
        if (m_Total > 0) m_Supported = std::max(m_Supported, m_Completed / m_Total);
    }

    void LoadingProgress::Credit(std::uint64_t completed, std::uint64_t total)
    {
        if (!total || m_Total <= 0) return;
        const double fraction = double(std::min(completed, total)) / double(total);
        m_Supported = std::max(m_Supported, (m_Completed + m_Weights[static_cast<std::size_t>(m_Work)] * fraction) / m_Total);
    }

    int LoadingProgress::Present(bool published, bool hasPreviousFrame, double secondsSincePrevious)
    {
        m_Displayed = published ? 1.0 : (hasPreviousFrame && m_Total > 0
            ? std::min(m_Supported, m_Displayed + secondsSincePrevious * 1000.0 / m_Total) : 0.0);
        return published ? 100 : std::clamp(int(m_Displayed * 100.0), 0, 99);
    }

    void DrawLoadingPresentation(const char* caption, const char* detail, const char* unit,
        std::uint64_t completed, std::uint64_t total, bool published, int percent,
        double displayed, double elapsed)
    {
        auto* view=ImGui::GetMainViewport();auto* draw=ImGui::GetForegroundDrawList(view);
        const auto size=view->Size,origin=view->Pos;
        draw->AddRectFilled(origin,{origin.x+size.x,origin.y+size.y},IM_COL32(20,26,32,255));
        const float width = std::min(Px(690), std::max(Px(80), size.x - Px(56)));
        const float left = origin.x + (size.x - width) * .5f, top = origin.y + size.y * .5f - Px(85);
        draw->AddText(Bold[3], Px(30), {left, top}, IM_COL32(230,237,246,255), "GEngine");
        draw->AddText({left,top+Px(44)}, IM_COL32(154,177,200,255), caption);
        const float y = top + Px(100);
        if (!published) {
            const float radius = Px(5), angle = float(std::fmod(elapsed * 5.0, 6.283185307));
            const ImVec2 center{left + radius, y + ImGui::GetTextLineHeight() * .5f};
            draw->PathArcTo(center, radius, angle, angle + 4.4f, 16);
            draw->PathStroke(IM_COL32(91,166,236,255), 0, Px(1.8f));
        }
        draw->AddText({left + (published ? 0 : Px(19)), y}, IM_COL32(205,216,229,255), detail);
        char value[72]{};
        if (total && !published) {
            std::snprintf(value, sizeof(value), "%llu / %llu %s    %d%%",
                static_cast<unsigned long long>(completed), static_cast<unsigned long long>(total), unit, percent);
        } else std::snprintf(value, sizeof(value), "%d%%", percent);
        draw->AddText({left + width - ImGui::CalcTextSize(value).x, y}, IM_COL32(181,201,221,255), value);
        const ImVec2 bar{left, y + Px(30)}; const float h = Px(9);
        draw->AddRectFilled(bar, {bar.x+width,bar.y+h}, IM_COL32(43,53,66,255), h*.5f);
        if (displayed > 0)
            draw->AddRectFilled(bar, {bar.x+width*float(displayed),bar.y+h}, IM_COL32(70,151,229,255), h*.5f);
    }
}
