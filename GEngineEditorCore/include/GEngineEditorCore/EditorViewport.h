#pragma once
#include "Component/RenderComponents.h"
#include <glm/mat4x4.hpp>
#include <array>
#include <optional>
#include <span>
#include <vector>
#include <string>
#include <glm/mat3x3.hpp>

struct ImDrawList;
struct ImVec2;
namespace ImGuizmo
{
    int GetTranslationPlane(); // Normal axis 0..2 or 3 for the screen plane, while dragging.
    // Standalone viewport presentation hook in GEngine's private ImGuizmo fork.
    void SetValueLabelRenderer(void (*draw)(ImDrawList&, ImVec2 anchor, const char* text, ImVec2 viewMin, ImVec2 viewMax));
}

struct ImGuiInputEvent;
struct ImGuiContext;
struct ImGuiIO;
namespace GEngine { class _Scene; class _Entity; class MeshAsset; struct LocalBounds; struct EditorTransformEdit; namespace Project { class SceneDocument; } }
namespace GEngine::EditorCore
{
    struct PlacementPreferences {
        bool grid{}, rotation{}, scale{}, surface{}, avoid{}, relative{}, align{};
        int gridStep=4, rotationStep=3, scaleStep=2, targets=0;
        float offset{};
        static constexpr std::array gridSteps{.01f,.05f,.1f,.25f,.5f,1.f,5.f,10.f};
        static constexpr std::array rotationSteps{1.f,5.f,10.f,15.f,30.f,45.f,90.f};
        static constexpr std::array scaleSteps{.01f,.05f,.1f,.25f,.5f,1.f};
    };
    // A line fixes one independent coordinate; a plane fixes two. The correction stays in its span.
    glm::vec3 SnapTranslation(glm::vec3 start, glm::vec3 target, glm::vec3 first,
        std::optional<glm::vec3> second, float step, bool relative);
    struct PlacementBox {
        glm::vec3 center{}, half{};
        glm::mat3 basis{1};
        static PlacementBox From(const LocalBounds&);
        PlacementBox Transformed(const glm::mat4&) const;
        float Radius(glm::vec3 axis) const;
    };
    struct PlacementHit {glm::vec3 point{},normal{};float distance{};size_t target=SIZE_MAX;};
    struct PlacementScene {
        struct Part {
            PlacementBox box;glm::vec3 minimum{},maximum{};
            size_t root{};bool collider{},bound{};
            const MeshAsset* mesh{};unsigned submesh{};glm::mat4 inverseWorld{1};
        };
        std::vector<Part> moving,targets;
        void Collect(Project::SceneDocument&,std::span<const EditorTransformEdit> roots);
        std::optional<PlacementHit> Ray(glm::vec3 origin,glm::vec3 direction,float length,int targetMode,bool* budgetExceeded=nullptr) const;
        bool Supports(const PlacementBox&,const PlacementHit&,float offset) const;
        bool IndependentLandingsClear(std::span<const float> distances) const;
        std::optional<float> DropDistance(size_t root,int targetMode) const;
        bool ClearPath(const PlacementBox& from,const PlacementBox& to,bool translate,bool boundEndpointChecked=false) const;
    };
    glm::mat3 AlignPlacement(glm::mat3 orientation,glm::vec3 normal);
    bool GizmoNumberPrefix(unsigned c);
    char GizmoNumberKey(const ImGuiInputEvent&, const ImGuiIO&);
    void RouteGizmoNumberText(ImGuiContext&, bool newGesture);
    std::optional<glm::mat4> GizmoWorldMatrix(_Scene&, _Entity);
    std::optional<std::array<float,5>> CameraCascadeSplits(std::span<const float> authored,
        double authoredNear, double authoredFar, double viewNear, double viewFar);
    const char* ValidateCamera(const ::GEngine::Component::RenderCameraComponent& camera);
    const char* ValidateLight(const ::GEngine::Component::RenderLightComponent& light, float pointShadowNear=.1f);
}
