#include "GEngineEditorCore/EditorCommands.h"
#include "GEngineEditorCore/TransformSession.h"
#include <imgui/imgui.h>

namespace GEngine::EditorCore
{
PlaybackControls DescribePlayback(EditorMode mode, SimulationState state, bool available)
{
    const bool edit = mode == EditorMode::Edit;
    const bool running = state == SimulationState::Running;
    const bool paused = state == SimulationState::Paused;
    return {
        running ? SimulationState::Paused : SimulationState::Running,
        available && !edit && (running || paused || state == SimulationState::Ready),
        available && !edit && (running || paused),
        edit ? "Switch to Simulation mode to play" : running ? "Pause simulation (P)" :
            paused ? "Resume from the current pose (R)" : "Start simulation (S)"
    };
}

void HistoryShortcuts(TransformSession& session, bool editingAllowed)
{
    if(!editingAllowed || session.number.editing)return;
    if(!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || ImGui::GetIO().WantTextInput || ImGui::IsAnyItemActive())return;
    if(ImGui::GetIO().KeyCtrl) {
        if(ImGui::IsKeyPressed(ImGuiKey_Z,false))session.pending=TransformSession::Action::Undo;
        if(ImGui::IsKeyPressed(ImGuiKey_Y,false))session.pending=TransformSession::Action::Redo;
    }
}

bool StageGroupTransform(TransformSession& session, const Mat4& matrix, float uniformFactor,
    TransformTool tool, int pivot, int orientation, std::size_t selected, std::string& diagnostic, bool alignTranslation)
{
    using Math::Vec3f;
    const auto delta=matrix*glm::inverse(session.origin);
    const int axis=session.number.axis;
    const bool axisScale=tool==TransformTool::Scale && session.number.editing && axis>=0 && axis<3;
    const bool individualLocal=pivot==2 && orientation==1;
    auto& proposal=session.proposal;proposal=session.preview;
    auto desiredWorld=[&](std::size_t i){
        Mat4 world=delta*session.world[i];
        if(pivot==2 && tool!=TransformTool::Translate) {
            if(axisScale && individualLocal) {
                world=session.world[i];
                world[axis]*=uniformFactor;
            } else if(tool==TransformTool::Rotate && orientation) {
                // Individual Local axes rotate each root about its own orientation.
                const glm::mat3 localRotation=glm::mat3(glm::inverse(session.origin)*matrix);
                const auto& w=session.world[i];const Vec3f lengths{glm::length(Vec3f(w[0])),glm::length(Vec3f(w[1])),glm::length(Vec3f(w[2]))};
                glm::mat3 orientation{Vec3f(w[0])/lengths.x,Vec3f(w[1])/lengths.y,Vec3f(w[2])/lengths.z};
                orientation*=localRotation;for(int a=0;a<3;++a)world[a]=glm::vec4(orientation[a]*lengths[a],0);
            }
            world[3]=session.world[i][3];
        }
        return world;
    };
    for(std::size_t i=0;i<proposal.count;++i)
    {
        const auto world=desiredWorld(i);
        auto parent=session.parentWorld[i];
        const bool compensated=pivot==2 && i<session.individualAncestors.size() && session.individualAncestors[i]!=SIZE_MAX;
        if(compensated){
            const auto ancestor=session.individualAncestors[i];
            parent=desiredWorld(ancestor)*glm::inverse(session.world[ancestor])*parent;
        }
        const auto local=glm::inverse(parent)*world;
        auto& v=proposal.edits[i].after;v.translation=Vec3f(local[3]);
        v.scale={glm::length(Vec3f(local[0])),glm::length(Vec3f(local[1])),glm::length(Vec3f(local[2]))};
        if(!Math::IsFinite(v.translation) || !Math::IsFinite(v.scale) || glm::any(glm::lessThanEqual(v.scale,Vec3f(0)))) {
            session.invalid=true;diagnostic="The Transform exceeds the supported range or has singular scale.";return false;
        }
        const glm::mat3 basis{Vec3f(local[0])/v.scale.x,Vec3f(local[1])/v.scale.y,Vec3f(local[2])/v.scale.z};
        if(std::abs(glm::dot(basis[0],basis[1]))>1e-4f || std::abs(glm::dot(basis[0],basis[2]))>1e-4f || std::abs(glm::dot(basis[1],basis[2]))>1e-4f)
        {diagnostic="Transform would introduce shear; previous preview retained.";session.invalid=true;return false;}
        v.rotation=glm::normalize(glm::quat_cast(basis));
        // A world-axis resize can change a different local dimension on a rotated root.
        // The decomposed scale above is usable only after the shear check.
        const auto& before=proposal.edits[i].before;
        if(!compensated && !axisScale)
            v.scale=before.scale*(tool==TransformTool::Scale?uniformFactor:1.f);
        else if(!compensated && (individualLocal || (proposal.count==1 && orientation==1 &&
                                     selected==1))) {
            v.scale=before.scale;
            v.scale[axis]*=uniformFactor;
        }
        if(!compensated && ((tool==TransformTool::Translate && !alignTranslation) || axisScale))v.rotation=before.rotation;
        if(!Math::IsFinite(v.rotation) || !Math::IsFinite(v.scale) || glm::any(glm::lessThanEqual(v.scale,Vec3f(0)))) {
            session.invalid=true;diagnostic="The resulting rotation or scale cannot be represented.";return false;
        }
    }
    session.proposedPivot=matrix;session.queryPending=true;session.dirty=true;return true;
}

}
