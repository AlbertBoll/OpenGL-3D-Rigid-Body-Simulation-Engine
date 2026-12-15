// Included inside GEngine::Editor. The view never retains jobs, GL owners
// or worker references across frames.
namespace
{
    const char* TaskStateText(TaskState state)
    {
        switch (state)
        {
        case TaskState::Queued: return "Queued";
        case TaskState::Running: return "Running";
        case TaskState::Completed: return "Completed";
        case TaskState::Failed: return "Failed";
        case TaskState::Canceled: return "Canceled";
        }
        return "";
    }

    void DrawTask(const BackgroundTask& task, bool latest)
    {
        const auto& work = task.progress;
        const bool active = work.state == TaskState::Queued || work.state == TaskState::Running;
        const bool failed = work.state == TaskState::Failed;
        D::Label(TaskStateText(work.state), D::Type::Caption, failed || active ? D::Gold : D::Muted);
        ImGui::SameLine(E::Px(88));
        D::Label(task.label.c_str(), D::Type::Medium);
        if (work.total)
        {
            if (active) ImGui::ProgressBar(float(work.completed) / work.total, {-1, E::Px(5)}, "");
            const auto detail = std::format("{}   {} of {} complete    {} from cache", task.unit, work.completed, work.total, work.reused);
            D::Label(detail.c_str(), D::Type::Caption, D::Muted);
        }
        if (latest || failed) ImGui::TextWrapped("%s", task.detail.c_str());
        if (task.cancel && D::Button(task.cancelLabel.c_str(), D::ButtonKind::Compact)) task.cancel();
        if (!task.diagnostic.empty())
        {
            if (D::Button("Copy error", D::ButtonKind::Compact)) ImGui::SetClipboardText(task.diagnostic.c_str());
            if (task.retry)
            {
                ImGui::SameLine();
                if (D::Button("Retry", D::ButtonKind::Compact)) task.retry();
            }
            ImGui::TextWrapped("%s", task.diagnostic.c_str());
        }
        if (task.steps.empty()) return;
        ImGui::SetNextItemOpen(active, ImGuiCond_Once);
        if (ImGui::TreeNodeEx(task.unit.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth))
        {
            for (const auto& step : task.steps)
            {
                const bool highlight = step.state == TaskState::Failed || step.state == TaskState::Running;
                D::Label(TaskStateText(step.state), D::Type::Caption, highlight ? D::Gold : D::Muted);
                ImGui::SameLine(E::Px(100));
                ImGui::TextWrapped("%s", step.label.c_str());
            }
            ImGui::TreePop();
        }
    }

    void DrawBackgroundTasks(SceneShaderReload& shaders)
    {
        const auto& status = shaders.Read();
        const auto& work = status.progress;
        const bool compact = ImGui::GetContentRegionAvail().x < E::Px(380);
        const auto label = work.total ? std::format("{} {}/{}###Background tasks",
            compact ? "Tasks" : work.completed == work.total ? "Finishing" : "Shaders", work.completed, work.total) :
            status.diagnostic.empty() ? "Tasks###Background tasks" : "Shader error###Background tasks";
        if (!status.diagnostic.empty()) ImGui::PushStyleColor(ImGuiCol_Text, D::Gold);
        if (ImGui::SmallButton(label.c_str())) ImGui::OpenPopup("Background tasks");
        if (!status.diagnostic.empty()) ImGui::PopStyleColor();
        E::Tooltip(status.diagnostic.empty() ? "View background tasks and shader progress." :
            "View the shader diagnostic, copy the error or retry.");
        if (!ImGui::IsPopupOpen("Background tasks")) return;

        const auto* vp = ImGui::GetMainViewport();
        const float margin = E::Px(8);
        const auto button = ImGui::GetItemRectMin();
        const float width = std::max(1.f, std::min(E::Px(464), vp->Size.x - 2 * margin));
        const float height = std::max(1.f, std::min(E::Px(430), button.y - vp->Pos.y - 2 * margin));
        ImGui::SetNextWindowPos({std::min(button.x, vp->Pos.x + vp->Size.x - width - margin), button.y - margin},
                                ImGuiCond_Always, {0, 1});
        ImGui::SetNextWindowSizeConstraints({width, 1}, {width, height});
        if (!ImGui::BeginPopup("Background tasks", ImGuiWindowFlags_NoMove)) return;
        D::Label("Background tasks", D::Type::PanelHeading);
        const auto tasks = shaders.Tasks();
        if (tasks.empty()) ImGui::TextWrapped("%s", status.diagnostic.empty() ? "No recent tasks." : status.diagnostic.c_str());
        for (size_t i = 0; i < tasks.size(); ++i)
        {
            ImGui::Separator();
            ImGui::PushID(int(i));
            DrawTask(tasks[i], i == 0);
            ImGui::PopID();
        }
        ImGui::EndPopup();
    }
}
