#include "gepch.h"
#include "Project/SceneDocument.h"
#include "Scene/_Entity.h"
#include "Physics/PhysicsSystem.h"
#include <algorithm>
#include <format>
#include "Project/ProjectAsset.h"
#ifdef GENGINE_WITH_JOLT
#include <Jolt/Jolt.h>
#include <Jolt/Geometry/ConvexHullBuilder.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#endif
#include "ModelColliderFit.inl"

namespace GEngine::Project
{
    bool SameCollider(const CollisionShapeDesc& left,const CollisionShapeDesc& right)
    {
        if(left.index()!=right.index())return false;
        return std::visit([&](const auto& a){
            using T=std::decay_t<decltype(a)>;const auto& b=std::get<T>(right);
            if constexpr(std::same_as<T,BoxShapeDesc>)return a.halfExtents==b.halfExtents&&a.center==b.center;
            else if constexpr(std::same_as<T,CapsuleShapeDesc>)return a.radius==b.radius&&a.halfLength==b.halfLength;
            else if constexpr(std::same_as<T,SphereShapeDesc>)return a.radius==b.radius;
            else return a.points==b.points;
        },left);
    }
    namespace
    {
        void AddFixture(_Entity entity,const ProjectBody& body)
        {
            auto& rigid=entity.AddComponent<Component::RigidBody3DComponent>();
            rigid.Type=body.properties.type;rigid.CollisionLayer=body.layer;rigid.CollisionMask=body.mask;
            Component::Fixture3DProperty prop;
            prop.m_LinearVelocity=body.linearVelocity;prop.m_AngularVelocity=body.angularVelocity;
            prop.m_InvMass=rigid.Type==Component::BodyType::Dynamic?1.f/body.properties.mass:0.f;
            prop.m_Elasticity=body.properties.material.restitution;prop.m_Friction=body.properties.material.friction;
            std::visit([&](const auto& shape){
                using T=std::decay_t<decltype(shape)>;
                if constexpr(std::same_as<T,BoxShapeDesc>){
                    auto& c=entity.AddComponent<Component::BoxFixture3DComponent>();c.Shape=std::get<T>(body.collider);c.Property=prop;
                }else if constexpr(std::same_as<T,CapsuleShapeDesc>){
                    auto& c=entity.AddComponent<Component::CapsuleFixture3DComponent>();c.Shape=std::get<T>(body.collider);c.Property=prop;
                }else if constexpr(std::same_as<T,SphereShapeDesc>){
                    auto& c=entity.AddComponent<Component::SphereFixture3DComponent>();c.Radius=shape.radius;c.Property=prop;
                }else{
                    auto& c=entity.AddComponent<Component::ConvexFixture3DComponent>();c.Shape=shape;c.Property=prop;
                }
            },EffectiveProjectCollider(body,std::as_const(entity).GetComponent<Component::Transform3DComponent>().Scale));
        }
    }

    CollisionShapeDesc BoxScaledForReplacement(const CollisionShapeDesc& authored, const Vec3f& scale)
    {
        if (const auto* box = std::get_if<BoxShapeDesc>(&authored))
            return BoxShapeDesc{box->halfExtents * glm::abs(scale), box->center * scale};
        return authored;
    }

    Result<void> CheckColliderScale(const CollisionShapeDesc& shape,bool modelFit,Vec3f scale)
    {
        if(modelFit && (!Math::IsFinite(scale) || glm::any(glm::lessThanEqual(scale,Vec3f(0)))))
            return std::unexpected(Error{ErrorCode::InvalidDocument,{},"Fitted colliders require positive, finite scale."});
        if((std::holds_alternative<CapsuleShapeDesc>(shape) || (modelFit && std::holds_alternative<SphereShapeDesc>(shape))) &&
           (!Math::IsFinite(scale) || !(scale.x>0) || scale.x!=scale.y || scale.x!=scale.z))
            return std::unexpected(Error{ErrorCode::InvalidDocument,{},"Use positive uniform scale for the round collider, or choose Box or Convex Hull."});
        return {};
    }

    CollisionShapeDesc EffectiveProjectCollider(const ProjectBody& body,Vec3f scale)
    {
        if(const auto* capsule=std::get_if<CapsuleShapeDesc>(&body.collider))
            return CapsuleShapeDesc{capsule->radius*scale.x,capsule->halfLength*scale.x};
        if(body.fit){
            if(const auto* sphere=std::get_if<SphereShapeDesc>(&body.collider))return SphereShapeDesc{sphere->radius*scale.x};
            if(const auto* hull=std::get_if<ConvexHullShapeDesc>(&body.collider)){
                auto result=*hull;for(auto& p:result.points)p*=scale;return result;
            }
        }
        return BoxScaledForReplacement(body.collider,scale);
    }

    Result<void> SceneDocument::InitializePhysics(_Scene& scene,const SceneContents& contents) const
    {
        auto fail=[&](std::string detail){return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,std::move(detail)});};
        if(auto selected=scene.ConfigurePhysicsBackend(PhysicsBackend::Jolt);!selected)return fail(std::string(selected.error().operation));
        for(const auto& record:contents.entities)if(record.body && record.body->Bound()){
            if(!std::isfinite(record.body->properties.mass)||record.body->properties.mass<=0)
                return fail(record.name+": authored mass must be finite and positive");
            AddFixture(scene.GetEntityByUUID(record.id),*record.body);
        }
        if(auto started=scene.OnRuntimeStart();!started)return fail(std::string(started.error().message));
        scene.SetPaused(true);
        auto& world=*scene.GetPhysicsSystem()->GetPhysicsWorld();
        if(!Math::IsFinite(contents.gravity))return fail("World gravity must be finite.");
        if(auto r=world.UpdateWorldSleepSettings(contents.sleep);!r)return fail(std::string(r.error().operation));
        if(contents.solver){
            auto settings=world.ReadJoltSettings();if(!settings)return fail("These solver defaults require Jolt.");
            contents.solver->ApplyTo(*settings);
            if(auto r=world.UpdateJoltSettings(*settings);!r)return fail(std::string(r.error().operation));
        }
        world.SetGravity(contents.gravity);
        for(const auto& e:contents.entities)if(e.body && e.body->Bound()){
            auto body=scene.GetBodyBinding(scene.GetEntityByUUID(e.id));if(!body)return fail(e.name+": missing provider binding");
            if(auto changed=world.UpdateBodyProperties(*body,e.body->properties);!changed)return fail(e.name+": "+std::string(changed.error().operation));
            auto effective=world.ReadEffectiveBody(*body);
            if(!effective||effective->type!=e.body->properties.type)return fail(e.name+": effective body type mismatch");
        }
        for(const auto& a:contents.assemblies){
            for(const auto& joint:a.joints){
                auto d=joint.parameters;
                auto bodyA=scene.GetBodyBinding(scene.GetEntityByUUID(joint.bodyA));
                auto bodyB=scene.GetBodyBinding(scene.GetEntityByUUID(joint.bodyB));
                if(!bodyA||!bodyB)return fail(a.name+": unresolved joint endpoint");
                d.bodyA=*bodyA;d.bodyB=*bodyB;
                auto created=world.CreateJoint(d);
                if(!created)return fail(a.name+": "+std::string(created.error().operation));
                if(!world.ReadJoint(*created))return fail(a.name+": joint readback failed");
            }
            if(a.mover){
                const auto& m=*a.mover;
                auto platform=scene.GetBodyBinding(scene.GetEntityByUUID(m.platform));
                auto rider=scene.GetBodyBinding(scene.GetEntityByUUID(m.rider));
                if(!platform||!rider)return fail(a.name+": unresolved mover endpoint");
                auto created=world.RegisterMover(*platform,*rider,m.path,scene.GetPhysicsStep().count());
                if(!created)return fail(a.name+": "+std::string(created.error().operation));
                if(!world.ReadMover(*platform))return fail(a.name+": mover readback failed");
            }
        }
        return {};
    }

    Result<void> SceneDocument::Start()
    {
        auto* system=Scene().GetPhysicsSystem();
        if(!system || !system->GetPhysicsWorld())return std::unexpected(Error{ErrorCode::Conflict,{},"The project Physics World is unavailable."});
        if(auto error=system->GetBackendFailure())return std::unexpected(Error{ErrorCode::Conflict,{},std::string(error->operation)});
        for(const auto& entity:contents_.entities)if(entity.body){
            if(!entity.body->Bound())return std::unexpected(Error{ErrorCode::Conflict,{},entity.name+
                (entity.body->rigidAttached?" needs a Collider before simulation.":" needs a Rigid Body before simulation.")});
            if(!Scene().GetBodyBinding(Scene().GetEntityByUUID(entity.id)))
                return std::unexpected(Error{ErrorCode::Conflict,{},entity.name+" has no published Physics binding."});
        }
        Scene().SetPaused(false);return {};
    }
    void SceneDocument::Pause(){Scene().SetPaused(true);}
    Result<std::uint64_t> SceneDocument::FirstWorkingPose() const
    {
        if(!Scene().GetPhysicsTiming().totalSteps)return 0;
        for(const auto& record:contents_.entities)if(record.body && record.body->Bound()){
            auto pose=Scene().ReadBodyTransform(Scene().GetEntityByUUID(record.id));
            if(!pose)return std::unexpected(Error{ErrorCode::Conflict,{},record.name+": the published body pose is unavailable."});
            if(pose->current.translation!=pose->authored.translation ||
                std::abs(glm::dot(glm::normalize(pose->current.rotation),glm::normalize(pose->authored.rotation)))<.9999999f)return record.id;
        }
        return 0;
    }
    bool SceneDocument::WorkingPosesDiffer() const {auto value=FirstWorkingPose();return !value || *value!=0;}
    Result<void> SceneDocument::CommitWorkingPose(std::uint64_t id)
    {
        if(auto ok=EnsureEditable(id);!ok)return ok;
        const auto& record=*Find(id);
        if(!record.body||!record.body->Bound())return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Select a bound body."});
        for(const auto& a:contents_.assemblies)
            if(std::find(a.members.begin(),a.members.end(),id)!=a.members.end())
                return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Connected assemblies require a coordinated pose transaction."});
        auto pose=Scene().ReadBodyTransform(Scene().GetEntityByUUID(id));
        if(!pose)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Body pose is unavailable."});
        auto value=record.transform;
        value.translation=pose->current.translation;value.rotation=pose->current.rotation;
        return SetTransform(id,value);
    }
    Result<void> SceneDocument::ResetWorkingPose()
    {
        if(!Scene().IsPaused())return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Pause before Reset."});
        return BuildScene(contents_);
    }
    Result<void> SceneDocument::SetCollider(std::uint64_t id,const CollisionShapeDesc& collider,
                                           const ColliderReplacementConfirmation* confirmation,const ModelColliderFit* recipe)
    {
        if(auto ok=EnsureEditable(id);!ok)return ok;
        const auto* record=Find(id);
        if(!record->body || !record->body->colliderAttached)return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,"Add a Collider first."});
        auto next=*record->body;
        if(recipe)next.fit=*recipe;
        else if(next.collider.index()!=collider.index())next.fit.reset();
        else if(next.fit && !SameCollider(next.collider,collider)){
            next.fit->sourceVertices=next.fit->sourceTriangles=next.fit->sourceDraws=next.fit->faces=0;
            next.fit->limited=false;
        }
        const auto scale=record->transform.scale;
        if(auto ok=CheckColliderScale(collider,next.fit.has_value(),scale);!ok)return ok;
        if(SameCollider(next.collider,collider) && record->body->fit==next.fit)return {};
        if(WorkingPosesDiffer())return std::unexpected(Error{ErrorCode::Conflict,{},"Commit or reset working poses before replacing a collider."});
        next.collider=collider;
        if(!next.Bound())return SetBody(id,std::move(next));
        EntityRecord after=*record;after.body=std::move(next);
        return ApplyEdit(id,std::move(after),Edit::Collider,confirmation);
    }
    Result<void> ValidateBodyDraft(const ProjectBody& body,Vec3f scale)
    {
            if(body.colliderAttached)if(auto ok=CheckColliderScale(body.collider,body.fit.has_value(),scale);!ok)return ok;
            if(body.colliderAttached && !CreateCollisionShape(EffectiveProjectCollider(body,scale)))
                return std::unexpected(Error{ErrorCode::InvalidDocument,{},"Collider dimensions or scale were rejected."});
            if(body.rigidAttached){
                const auto& p=body.properties;
                auto range=[](float v,float high){return std::isfinite(v) && v>=0 && v<=high;};
                if(!std::isfinite(p.mass)||p.mass<=0||!std::isfinite(1.f/p.mass)||
                   !range(p.gravityFactor,10)||!range(p.linearDamping,1)||!range(p.angularDamping,1)||
                   !Math::IsFinite(body.linearVelocity)||!Math::IsFinite(body.angularVelocity)||
                   !range(p.material.friction,std::numeric_limits<float>::max())||!range(p.material.restitution,1)||
                   !range(p.material.spinResistanceLength,std::numeric_limits<float>::max())||!range(p.material.rollingResistanceLength,std::numeric_limits<float>::max())||
                   p.velocityStepsOverride<0||p.velocityStepsOverride==1||p.velocityStepsOverride>255||p.positionStepsOverride<0||p.positionStepsOverride>255||
                   ((p.positionStepsOverride||p.velocityStepsOverride)&&p.type!=Component::BodyType::Dynamic))
                    return std::unexpected(Error{ErrorCode::InvalidDocument,{},"Invalid body material, mass, velocity or dynamics setting."});
            }
        return {};
    }

    Result<void> SceneDocument::SetBody(std::uint64_t id,std::optional<ProjectBody> next)
    {
        if(auto ok=EnsureEditable(id);!ok)return ok;
        const auto* record=Find(id);
        if(next && !next->rigidAttached && !next->colliderAttached)next.reset();
        const bool wasBound=record->body && record->body->Bound(), willBind=next && next->Bound();
        if(!wasBound && willBind && record->parent){
            for(auto* parent=Find(record->parent);parent;parent=Find(parent->parent))
                if(parent->body && parent->body->Bound() || parent->transform!=EditorTransformValue{})
                    return std::unexpected(Error{ErrorCode::Conflict,{},"Unparent this entity before binding Physics. Bodies use world-space poses."});
        }
        if(!wasBound && !willBind){
            if(next)if(auto ok=ValidateBodyDraft(*next,record->transform.scale);!ok)return ok;
            EntityRecord after=*record;after.body=std::move(next);
            return ApplyEdit(id,std::move(after),Edit::PhysicsDraft);
        }
        if(wasBound && willBind){
            const auto& old=*record->body;
            const bool shape= !SameCollider(old.collider,next->collider);
            const bool props=old.properties!=next->properties;
            const bool fixture=old.layer!=next->layer||old.mask!=next->mask||
                old.linearVelocity!=next->linearVelocity||old.angularVelocity!=next->angularVelocity;
            if(shape){
                if(props||fixture)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Apply the collider separately for overlap assessment."});
                return SetCollider(id,next->collider);
            }
            if(!fixture){
                if(!props)return {};
                EntityRecord after=*record;after.body=std::move(next);
                return ApplyEdit(id,std::move(after),Edit::Body);
            }
        }
        auto data=contents_;
        for(auto& e:data.entities)if(e.id==id){e.body=std::move(next);break;}
        return CommitContents(std::move(data),id);
    }

    Result<void> SceneDocument::PublishBodyEdit(const EntityRecord& before,const EntityRecord& after,Edit op,
                                                const ColliderReplacementConfirmation* confirmation)
    {
        auto entity=Scene().GetEntityByUUID(after.id);
        if(op==Edit::Collider){
            const auto collider=EffectiveProjectCollider(*after.body,after.transform.scale);
            const bool hullChange=std::holds_alternative<ConvexHullShapeDesc>(collider) || std::holds_alternative<ConvexHullShapeDesc>(before.body->collider);
            auto admission=confirmation?Scene().ReplaceBodyColliderConfirmed(entity,collider,*confirmation):
                Scene().ReplaceBodyColliderIfNoAddedOverlap(entity,collider,hullChange);
            if(!admission.committed)return std::unexpected(Error{ErrorCode::Conflict,project_.file,admission.reason});
        }else{
            auto handle=Scene().GetBodyBinding(entity);
            if(!handle)return std::unexpected(Error{ErrorCode::Conflict,project_.file,"Stale body binding."});
            auto& w=*Scene().GetPhysicsSystem()->GetPhysicsWorld();
            if(auto changed=w.UpdateBodyProperties(*handle,after.body->properties);!changed)
                return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,std::string(changed.error().operation)});
        }
        return {};
    }
}
