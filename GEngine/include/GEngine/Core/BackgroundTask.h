#pragma once

#include <functional>
#include <string>
#include <vector>

namespace GEngine
{
    // A presentation snapshot of work owned by a subsystem. The producer
    // retains its own scheduling, lifetime, cancellation and publication rules.
    enum class TaskState { Queued, Running, Completed, Failed, Canceled, Waiting };

    struct TaskProgress
    {
        TaskState state = TaskState::Queued;
        unsigned completed{}, total{}, reused{};
        bool cancelable{};
    };

    struct BackgroundTask
    {
        struct Step { std::string label; TaskState state; };
        std::string label, detail, diagnostic;
        TaskProgress progress;
        std::vector<Step> steps;
        // Optional commands are attached only to the current UI snapshot.
        // Views consume them immediately, while the provider still exists.
        std::string unit, cancelLabel;
        std::function<void()> cancel, retry;
    };
}
