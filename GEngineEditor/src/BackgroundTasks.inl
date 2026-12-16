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
        case TaskState::Waiting: return "Review";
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
        ImGui::TextWrapped("%s",task.label.c_str());
        if (work.total)
        {
            if (active) ImGui::ProgressBar(float(work.completed) / work.total, {-1, E::Px(5)}, "");
            const auto detail = std::format("{}   {} of {} complete    {} from cache", task.unit, work.completed, work.total, work.reused);
            D::Label(detail.c_str(), D::Type::Caption, D::Muted);
        }
        if (latest || failed || active || task.retry || work.state==TaskState::Waiting) ImGui::TextWrapped("%s", task.detail.c_str());
        if (task.cancel && D::Button(task.cancelLabel.c_str(), D::ButtonKind::Compact)) task.cancel();
        if (task.retry && task.diagnostic.empty() && D::Button("Retry", D::ButtonKind::Compact)) task.retry();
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

    void DrawBackgroundTasks(SceneShaderReload& shaders, ProjectContent* content, const std::optional<BackgroundTask>& openingFailure,
        const BackgroundTask* opening=nullptr)
    {
        const auto& status = shaders.Read();
        const auto& work = status.progress;
        const bool compact = ImGui::GetContentRegionAvail().x < E::Px(380);
        auto tasks = content ? content->AssetTasks() : std::vector<BackgroundTask>{};
        if (opening) {
            // Timings and cache counts are informational. Only failures should
            // use the error controls and error styling in this popup.
            auto& scene=tasks.emplace_back(*opening);
            if (!scene.diagnostic.empty()) {
                scene.detail+="\n"+scene.diagnostic;
                scene.diagnostic.clear();
            }
        }
        if (openingFailure) tasks.insert(tasks.begin(), *openingFailure);
        const auto active = std::ranges::find_if(tasks,[](const auto& task) {
            return task.progress.state == TaskState::Running || task.progress.state == TaskState::Queued;
        });
        const bool assetError = std::ranges::any_of(tasks,[](const auto& task) { return task.progress.state == TaskState::Failed || !task.diagnostic.empty(); });
        const bool error = assetError || !status.diagnostic.empty();
        std::string label = "Tasks";
        if (opening) label = "Tasks (1)";
        else if (work.total) label = std::format("{} {}/{}",compact ? "Tasks" :
            work.completed == work.total ? "Finishing" : "Shaders", work.completed, work.total);
        else if (active != tasks.end()) {
            const auto& progress = active->progress;
            label = progress.total ? std::format("Assets {}/{}",progress.completed,progress.total) : "Assets...";
        } else if (error) label = assetError ? "Asset error" : "Shader error";
        else if (std::ranges::any_of(tasks,[](const auto& task){ return task.progress.state == TaskState::Waiting; }))
            label = "Review import";
        if (error) ImGui::PushStyleColor(ImGuiCol_Text, D::Gold);
        if (ImGui::SmallButton((label+"###Background tasks").c_str())) ImGui::OpenPopup("Background tasks");
        if (error) ImGui::PopStyleColor();
        E::Tooltip("View import, asset reload and shader tasks. Inspect errors, cancel or retry.");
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
        auto programs = opening ? std::vector<BackgroundTask>{} : shaders.Tasks();
        tasks.insert(work.total ? tasks.begin() : tasks.end(), programs.begin(), programs.end());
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
