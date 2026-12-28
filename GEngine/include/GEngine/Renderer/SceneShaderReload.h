#pragma once

#include "Core/BackgroundTask.h"
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace GEngine
{
    struct SceneShaderReloadState;

    // One instance per Editor context. Advance only between presentations, before
    // any scene or preview has acquired its frame resources.
    class SceneShaderReload final
    {
    public:
        explicit SceneShaderReload(const std::filesystem::path& cacheDirectory);
        ~SceneShaderReload();
        SceneShaderReload(const SceneShaderReload&) = delete;
        SceneShaderReload& operator=(const SceneShaderReload&) = delete;

        struct Status
        {
            std::string directory, workingDirectory, driver, message, diagnostic, failedStage, sources;
            std::uint64_t generation{};
            bool busy{};
            TaskProgress progress;
        };
        const Status& Read() const;
        bool automatic = true;
        bool useWorkingDirectory = false;
        void Request();
        void Cancel();
        void CancelReload();
        std::vector<BackgroundTask> Tasks();
        // Opening a new document also pumps required programs. Live generation
        // swaps remain restricted to Update at a safe presentation boundary.
        void PumpRequired(bool interacting);
        bool PreparingDriver() const noexcept;
        std::expected<bool, std::string> PrepareDisplay();
        std::expected<bool, std::string> PrepareView(bool sharedDepth, bool localDiffuseBounce = false);
        using Schedule = std::function<bool(std::function<void()>, std::size_t)>;
        bool Update(const Schedule&);
        // Private child entry point. No application, project or user settings.
        static int RunCompiler(int argc, wchar_t** argv) noexcept;

        // Content key for preview workers. Never expose a candidate's disk bytes.
        static std::uint64_t PreviewRevision() noexcept;
        // Capture this on the graphics owner before scheduling a cache job.
        static std::string EnvironmentRecipe();

    private:
        std::unique_ptr<SceneShaderReloadState> state;
    };
}
