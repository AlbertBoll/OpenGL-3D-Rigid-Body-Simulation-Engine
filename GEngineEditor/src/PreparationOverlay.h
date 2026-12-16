#pragma once

#include "Core/BackgroundTask.h"
#include "GEngineEditorCore/EditorDesign.h"
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <format>
#include <span>

namespace GEngine::Editor
{
    inline BackgroundTask PreparationStep(const char* label, TaskState state, std::size_t done = 0,
        std::size_t total = 0, std::size_t reused = 0, std::string detail = {})
    {
        BackgroundTask task;
        task.label = label;
        task.progress = {state, unsigned(done), unsigned(total), unsigned(reused)};
        task.detail = std::move(detail);
        return task;
    }

    // Presentation only. Each provider owns its work, counts and cancellation
    // boundary. A lighting preview can contribute further tasks the same way.
    inline void DrawPreparationOverlay(ImVec2 a, ImVec2 b, const BackgroundTask& operation,
        std::span<const BackgroundTask> tasks, bool& expanded, ImGuiID viewport = 0)
    {
        namespace D = EditorCore::Design;
        const auto px = [](float n) { return n * D::DisplayScale(); };
        const float pad = px(10), height = b.y - a.y - pad * 2;
        const bool compact = !expanded && (b.x-a.x < px(570) || height < px(350));
        const float width = std::min(b.x - a.x - pad * 2, px(expanded ? 312.f : compact ? 228.f : 246.f));
        if (width < px(158) || height < px(48)) return;
        ImGui::SetNextWindowViewport(viewport ? viewport : ImGui::GetWindowViewport()->ID);
        ImGui::SetNextWindowPos({b.x - width - pad, a.y + pad});
        ImGui::SetNextWindowSizeConstraints({width, 0}, {width, height});
        ImGui::SetNextWindowBgAlpha(D::OverlayOpacity);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, D::Window);
        ImGui::PushStyleColor(ImGuiCol_Border, D::Line);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(6));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {pad, px(8)});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {px(6), px(4)});
        constexpr auto flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoNavFocus;
        if (ImGui::Begin("##PreparationOverlay", nullptr, flags)) {
            auto* window = ImGui::GetCurrentWindow();
            if (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
                ImGui::BringWindowToDisplayFront(window);
            const float available = ImGui::GetContentRegionAvail().x;
            const auto action = D::ButtonKind::Compact;
            const bool cancel = operation.progress.cancelable && bool(operation.cancel);
            const float controls = (cancel ? 2.f : 1.f) * px(64);
            const float line = D::ButtonHeight(action);
            if (available > controls + px(72)) {
                const auto pos = ImGui::GetCursorScreenPos();
                D::TextClipped(*ImGui::GetWindowDrawList(), pos, {pos.x + available - controls, pos.y + line},
                    "PREVIEW", D::Font(D::Type::Semibold), D::Gold);
                ImGui::Dummy({available - controls, line});
                ImGui::SameLine();
            }
            if (D::Button(expanded ? "Less" : "Details", action, {px(58), line})) expanded = !expanded;
            bool stop = false;
            if (cancel) {
                ImGui::SameLine();
                stop = D::Button("Cancel", action, {px(58), line});
            }
            if (!compact && !operation.label.empty()) {
                if (expanded) ImGui::TextWrapped("%s", operation.label.c_str());
                else {
                    const auto pos = ImGui::GetCursorScreenPos();
                    D::TextClipped(*ImGui::GetWindowDrawList(), pos, {pos.x + available, pos.y + ImGui::GetTextLineHeight()},
                        operation.label.c_str(), D::Font(D::Type::Medium), D::Ink);
                    ImGui::Dummy({available, ImGui::GetTextLineHeight()});
                }
            }
            if ((!compact || tasks.empty() || operation.progress.state == TaskState::Failed) && !operation.detail.empty())
                ImGui::TextWrapped("%s", operation.detail.c_str());
            if (compact && !tasks.empty()) {
                // A narrow inspector keeps its subject visible. Details always
                // exposes the complete list, including indeterminate stages.
                auto current = std::ranges::find_if(tasks, [](const auto& t) { return t.progress.state == TaskState::Running; });
                if (current == tasks.end()) current = tasks.end() - 1;
                tasks = tasks.subspan(size_t(current - tasks.begin()), 1);
            }
            for (const auto& task : tasks) {
                const auto& work = task.progress;
                const bool complete = work.state == TaskState::Completed;
                const bool active = work.state == TaskState::Running;
                const auto value = work.total ? std::format("{} / {}", work.completed, work.total) :
                    !task.detail.empty() ? task.detail : complete ? "Ready" : active ? "Preparing" :
                    work.state == TaskState::Failed ? "Failed" : work.state == TaskState::Waiting ? "Waiting" : "Queued";
                const auto p = ImGui::GetCursorScreenPos();
                const float h = ImGui::GetTextLineHeight(), right = p.x + available;
                auto& list = *ImGui::GetWindowDrawList();
                auto* font = D::Font(D::Type::Caption);
                const auto textWidth = [&](const char* s) { return font->CalcTextSizeA(font->FontSize, FLT_MAX, 0, s).x; };
                const float cut = std::max(p.x + available * .44f, right - textWidth(value.c_str()) - px(1));
                D::TextClipped(list, p, {cut - px(3), p.y + h}, task.label.c_str(), font, complete ? D::Muted : D::Ink);
                D::TextClipped(list, {cut, p.y}, {right, p.y + h}, value.c_str(), font,
                    complete ? D::palette.running : active ? D::Gold : D::Muted);
                if (work.total && active) {
                    const float left = p.x + std::max(px(86), textWidth(task.label.c_str()) + px(8));
                    const float bar = cut - px(10) - left;
                    if (bar > px(20)) {
                        const float y = p.y + h * .5f;
                        list.AddRectFilled({left, y - px(1.5f)}, {left + bar, y + px(1.5f)}, D::Line);
                        list.AddRectFilled({left, y - px(1.5f)}, {left + bar * work.completed / work.total, y + px(1.5f)}, D::Gold);
                    }
                }
                ImGui::Dummy({available, h});
                if (expanded && work.total && !task.detail.empty()) ImGui::TextWrapped("%s", task.detail.c_str());
                if (expanded && !task.diagnostic.empty()) ImGui::TextWrapped("%s", task.diagnostic.c_str());
            }
            if (expanded || operation.progress.state == TaskState::Failed) {
                ImGui::Separator();
                if (!operation.diagnostic.empty()) ImGui::TextWrapped("%s", operation.diagnostic.c_str());
                if (operation.retry && D::Button("Retry", action)) operation.retry();
            }
            if (stop) operation.cancel();
        }
        ImGui::End();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(2);
    }
}
