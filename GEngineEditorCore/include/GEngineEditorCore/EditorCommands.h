#pragma once
#include "Physics/PhysicsWorld.h"

namespace GEngine::EditorCore
{
    struct TransformSession;
    enum class SimulationState { Ready, Running, Paused, Switching, Failed };
    enum class EditorMode { Edit, Simulation };

    struct PlaybackControls
    {
        SimulationState nextPlayState;
        bool canPlay;
        bool canStop;
        const char* playTooltip;
    };
    PlaybackControls DescribePlayback(EditorMode mode, SimulationState state, bool available);
    void HistoryShortcuts(TransformSession& session, bool editingAllowed);

    struct ImpulseParameters
    {
        float magnitude = 1;
        Vec3f direction{1,0,0}, pointOffset{}, angular{};
        bool local{}, customPoint{}, angularEnabled{};
        PhysicsImpulseMode mode = PhysicsImpulseMode::Impulse;
        const char* Validate() const;
        PhysicsImpulseCommand Command(PhysicsBodyHandle target, const PhysicsImpulseMotion&) const;
    };
    void DrawImpulseInputs(ImpulseParameters&);
    void DrawImpulseOptions(ImpulseParameters&);
}
