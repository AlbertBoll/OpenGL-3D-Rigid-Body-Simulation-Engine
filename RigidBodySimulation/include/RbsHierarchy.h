#pragma once
#include "GEngineEditorCore/EditorSession.h"
#include "Scene/_Entity.h"
#include "Scene/RenderEcs.h"
#include "Component/RenderComponents.h"
#include <algorithm>
#include <array>
#include <string_view>
#include <vector>

namespace Rbs::Editor
{
    enum class EntityGroup { Cameras, Lighting, Environment, PhysicsBodies, Other, Contacts, Distance, Point, Hinges, CV, Ragdoll, Motors, Movers, Count };
    inline constexpr const char* GroupNames[]{"Cameras", "Lighting", "Environment", "Physics Bodies", "Entities",
        "Rigid Body Contacts", "Distance Constraints", "Ball-and-Socket", "Hinge Constraints",
        "Constant Velocity", "Passive Ragdoll", "Motors", "Movers"};
    struct SandboxGroup { EntityGroup value; };
    using ::GEngine::EditorCore::Fold;
    using ::GEngine::EditorCore::NameContains;
    using ::GEngine::EditorCore::NaturalCompare;
    using ::GEngine::EditorCore::EntityName;
    inline EntityGroup Classify(const GEngine::_Entity& e)
    {
        using namespace GEngine::Component;
        if(e.HasAllComponents<SandboxGroup>())return e.GetComponent<SandboxGroup>().value;
        if(e.HasAnyComponents<RenderCameraComponent,CameraComponent>())return EntityGroup::Cameras;
        if(e.HasAnyComponents<RenderLightComponent,LightComponent,LightComponents,DirectionalLightComponent,PointLightComponent,SpotLightComponent>())return EntityGroup::Lighting;
        if(e.HasAllComponents<RigidBody3DComponent>())return EntityGroup::PhysicsBodies;
        if(e.HasAnyComponents<SkyBoxComponent,FogComponent>() || EntityName(e)=="grid" || EntityName(e)=="axis" || EntityName(e)=="Environment_SkyBox")return EntityGroup::Environment;
        return EntityGroup::Other;
    }

    // A frame-local, read-only projection. Retained capacity, no cached Scene pointers
    // or borrowed names across builds; children are linked only by actual ECS parents.
    struct HierarchyModel
    {
        static constexpr int None=-1;
        struct Node
        {
            entt::entity entity{entt::null};
            GEngine::EntityRenderId identity{};
            std::string_view name;
            int parent=None,firstChild=None,next=None;
            EntityGroup group=EntityGroup::Other;
            bool visible{},activePath{};
        };
        struct Group { int first=None; unsigned total{},visible{}; bool activePath{}; };
        std::vector<Node> nodes;
        std::vector<int> order, tails;
        std::array<Group,int(EntityGroup::Count)> groups{};

        int Find(entt::entity entity) const
        {
            auto found=std::lower_bound(nodes.begin(),nodes.end(),entity,
                [](const auto& n,auto id){return std::uint32_t(n.entity)<std::uint32_t(id);});
            return found!=nodes.end() && found->entity==entity?int(found-nodes.begin()):None;
        }
        void Build(GEngine::_Scene& scene, std::string_view filter, GEngine::EntityRenderId active={})
        {
            using namespace ::GEngine;using namespace ::GEngine::Component;
            nodes.clear();order.clear();groups={};
            for(auto id:scene.GetAllEntitiesWith<IDComponent>())
            {
                const _Entity e{id,&scene};
                if(auto identity=scene.RenderData().Identify(e))
                    nodes.push_back({id,*identity,EntityName(e)});
            }
            std::sort(nodes.begin(),nodes.end(),[](const auto& a,const auto& b){return std::uint32_t(a.entity)<std::uint32_t(b.entity);});
            tails.assign(nodes.size(),None);
            for(int i=0;i<int(nodes.size());++i)
            {
                const _Entity e{nodes[i].entity,&scene};
                const auto parent=e.GetParent();
                nodes[i].parent=parent?Find(parent):None;
                order.push_back(i);
            }
            std::sort(order.begin(),order.end(),[&](int a,int b)
            {
                // The authored chain anchor is a peer, not an invented parent.
                const bool ar=NaturalCompare(nodes[a].name,"Chain root")==0,br=NaturalCompare(nodes[b].name,"Chain root")==0;
                if(ar!=br)return ar;
                const auto c=NaturalCompare(nodes[a].name,nodes[b].name);
                return c?c<0:std::uint32_t(nodes[a].entity)<std::uint32_t(nodes[b].entity);
            });
            std::array<int,int(EntityGroup::Count)> groupTails;groupTails.fill(None);
            for(auto i:order)
            {
                auto& n=nodes[i];int root=i;
                for(std::size_t d=0;nodes[root].parent!=None && d<nodes.size();++d)root=nodes[root].parent;
                n.group=Classify(_Entity{nodes[root].entity,&scene});
                auto& group=groups[int(n.group)];++group.total;
                int& first=n.parent==None?group.first:nodes[n.parent].firstChild;
                int& tail=n.parent==None?groupTails[int(n.group)]:tails[n.parent];
                if(tail==None)first=i;else nodes[tail].next=i;tail=i;
                if(NameContains(n.name,filter))
                    for(int p=i,d=0;p!=None && d++<int(nodes.size());p=nodes[p].parent)nodes[p].visible=true;
                if(n.identity==active)
                {
                    group.activePath=true;
                    for(int p=i,d=0;p!=None && d++<int(nodes.size());p=nodes[p].parent)nodes[p].activePath=true;
                }
            }
            for(const auto& n:nodes)if(n.visible)++groups[int(n.group)].visible;
        }
    };

    enum class SelectionCommand { Focused, Scene, Filtered, SceneVisible, Type, Children, Invert, Clear, SphereCohort };
    enum class SelectionType { Sphere, Box, Capsule, Convex, Rigidbody, Camera, Light, Mesh };
    inline constexpr const char* SelectionTypeNames[]{"Sphere colliders","Box colliders","Capsule colliders","Convex colliders","Rigidbodies","Cameras","Lights","Meshes"};

    using ::GEngine::EditorCore::EntitySelection;
}
