#include "Scene/_Entity.h"
#include <imgui/imgui_internal.h>
#include "GEngineEditorCore/EditorViewport.h"
#include "Camera/CameraSnapshot.h"
#include <cmath>
#include <cstring>
#include <unordered_map>
#include "Project/SceneDocument.h"
#include "Project/ProjectAsset.h"
#include "Physics/PhysicsSystem.h"

namespace GEngine::EditorCore
{
    PlacementBox PlacementBox::From(const LocalBounds& bounds)
    {
        glm::vec3 lo{},hi{};
        for(int i=0;i<3;++i){lo[i]=float(bounds.minimum[i]);hi[i]=float(bounds.maximum[i]);}
        return {(lo+hi)*.5f,(hi-lo)*.5f};
    }
    PlacementBox PlacementBox::Transformed(const glm::mat4& m) const
    {return {glm::vec3(m*glm::vec4(center,1)),half,glm::mat3(m)*basis};}
    float PlacementBox::Radius(glm::vec3 n) const
    {return glm::dot(half,glm::abs(glm::transpose(basis)*n));}

    glm::mat3 AlignPlacement(glm::mat3 orientation,glm::vec3 n)
    {
        const glm::vec3 up=glm::normalize(orientation[1]);
        const glm::vec3 forward=glm::normalize(orientation[2]);
        auto tangent=forward-n*glm::dot(forward,n);
        if(glm::dot(tangent,tangent)<1.e-8f)tangent=glm::cross(glm::normalize(orientation[0]),n);
        tangent=glm::normalize(tangent);
        const glm::mat3 wanted{glm::cross(n,tangent),n,tangent};
        const glm::mat3 original{glm::normalize(glm::cross(up,forward)),up,glm::normalize(glm::cross(glm::cross(up,forward),up))};
        return wanted*glm::transpose(original);
    }

    void PlacementScene::Collect(Project::SceneDocument& doc,std::span<const EditorTransformEdit> roots)
    {
        moving.clear();targets.clear();auto& scene=doc.Scene();
        std::unordered_map<std::uint64_t,size_t> rootIndex;
        std::vector<bool> hasSupport(roots.size());
        for(size_t i=0;i<roots.size();++i)if(auto live=scene.RenderData().Resolve(roots[i].entity))
            rootIndex.emplace(_Entity{*live,&scene}.GetUUID(),i);
        auto add=[&](Part part,size_t root){
            part.root=root;if(root!=SIZE_MAX && (!part.bound || part.collider))hasSupport[root]=true;
            const glm::vec3 r{part.box.Radius({1,0,0}),part.box.Radius({0,1,0}),part.box.Radius({0,0,1})};
            part.minimum=part.box.center-r;part.maximum=part.box.center+r;
            (root==SIZE_MAX?targets:moving).push_back(part);
        };
        for(const auto& record:doc.Entities()){
            if(record.visual)continue;
            auto entity=scene.GetEntityByUUID(record.id);size_t root=SIZE_MAX;
            bool crossesAnchor=false;
            if(!rootIndex.empty())for(auto parent=entity;parent;parent=parent.GetParent()){
                if(auto it=rootIndex.find(parent.GetUUID());it!=rootIndex.end()){root=it->second;break;}
                crossesAnchor|=scene.GetBodyBinding(parent).has_value();
            }
            // World-space Physics anchors do not inherit a parent's motion. A separately
            // anchored descendant is neither a moving hull nor an external placement target.
            if(root!=SIZE_MAX && crossesAnchor)continue;
            const auto pose=scene.ReadBodyTransform(entity);
            auto mesh=[&](_Entity e){
                if(!e.HasAllComponents<Component::MeshRendererComponent>())return;
                const auto& render=std::as_const(e).GetComponent<Component::MeshRendererComponent>();
                const auto source=doc.Resources().GeometrySource(render.mesh);
                const auto world=GizmoWorldMatrix(scene,e);
                if(!world||!source||source->geometry.bounds.empty||std::abs(glm::determinant(*world))<1.e-10f)return;
                Part part;part.box=PlacementBox::From(source->geometry.bounds).Transformed(*world);
                part.mesh=source->source;part.submesh=render.submesh;part.inverseWorld=glm::inverse(*world);
                part.bound=pose.has_value();add(part,root);
            };
            if(root!=SIZE_MAX || (record.visibility.enabled && (record.visibility.layers&doc.ViewSettings().visibleLayers))){
                if(auto model=doc.ModelBinding(record.id))for(auto& draw:model->draws)mesh(scene.GetEntityByUUID(draw.entity));
                else if(record.mesh)mesh(entity);
            }
            if(pose){
                const auto* world=scene.GetPhysicsSystem()->GetPhysicsWorld();
                const auto state=world->ReadBody(pose->body);
                if(state){
                    const auto& bounds=state->localBounds;
                    PlacementBox b{(bounds.mins+bounds.maxs)*.5f,(bounds.maxs-bounds.mins)*.5f};
                    Part part;part.collider=part.bound=true;
                    part.box=b.Transformed(glm::translate(glm::mat4(1),pose->current.translation)*glm::mat4_cast(pose->current.rotation));
                    add(part,root);
                }
            }
        }
        for(size_t i=0;i<roots.size();++i)if(!hasSupport[i]){
            if(auto live=scene.RenderData().Resolve(roots[i].entity))
                if(auto pose=GizmoWorldMatrix(scene,_Entity{*live,&scene})){
                    Part point;point.box.center=glm::vec3((*pose)[3]);add(point,i);
                }
        }
        std::sort(targets.begin(),targets.end(),[](const Part& a,const Part& b){return a.minimum.x<b.minimum.x;});
    }

    namespace {
        constexpr float tolerance=PhysicsPlacementSettings::ContactTolerance;
        bool SurfaceTarget(const PlacementScene::Part& p,int mode){return mode==2 || (mode==1)==p.collider;}
        // Slabs in the box's own basis also work for a flat plane or a sheared parent transform.
        std::optional<PlacementHit> RayBox(const PlacementBox& box,glm::vec3 o,glm::vec3 d,float limit)
        {
            const auto inv=glm::inverse(box.basis);const auto start=inv*(o-box.center),dir=inv*d;
            float entryTime=-FLT_MAX,exitTime=limit;glm::vec3 normal{};
            for(int i=0;i<3;++i){
                if(std::abs(dir[i])<1.e-8f){if(std::abs(start[i])>box.half[i]+tolerance)return {};continue;}
                float a=(-box.half[i]-start[i])/dir[i],b=(box.half[i]-start[i])/dir[i];
                if(a>b)std::swap(a,b);
                if(a>entryTime){entryTime=a;normal={};normal[i]=dir[i]<0?1.f:-1.f;}
                exitTime=std::min(exitTime,b);if(entryTime>exitTime+tolerance)return {};
            }
            if(entryTime<0 || entryTime>limit)return {};
            return PlacementHit{o+entryTime*d,glm::normalize(glm::transpose(inv)*normal),entryTime};
        }
        std::optional<PlacementHit> MeshHit(const PlacementScene::Part& p,glm::vec3 o,glm::vec3 d,float limit)
        {
            const auto& mesh=*p.mesh;const auto layout=mesh.Layout();
            if(p.submesh>=mesh.Submeshes().size())return {};
            const auto range=mesh.Submeshes()[p.submesh];
            auto pos=std::ranges::find(layout.attributes,VertexSemantic::Position,&VertexAttribute::semantic);
            if(pos==layout.attributes.end())return {};
            const auto bytes=mesh.Vertices(),idx=mesh.Indices();
            auto vertex=[&](size_t i){
                if(mesh.IndexFormat()==MeshIndexFormat::UInt16){uint16_t n;std::memcpy(&n,idx.data()+2*i,2);i=n;}
                else if(mesh.IndexFormat()==MeshIndexFormat::UInt32){uint32_t n;std::memcpy(&n,idx.data()+4*i,4);i=n;}
                glm::vec3 v;std::memcpy(&v,bytes.data()+i*layout.strideBytes+pos->offsetBytes,3*sizeof(float));return v;
            };
            const glm::vec3 start=p.inverseWorld*glm::vec4(o,1),dir=p.inverseWorld*glm::vec4(d,0);
            std::optional<PlacementHit> best;
            for(size_t i=range.firstElement;i+2<range.firstElement+range.elementCount;i+=3){
                const auto a=vertex(i),b=vertex(i+1)-a,c=vertex(i+2)-a,h=glm::cross(dir,c);
                const float det=glm::dot(b,h);if(std::abs(det)<1.e-9f)continue;
                const auto s=start-a,q=glm::cross(s,b);const float u=glm::dot(s,h)/det,v=glm::dot(dir,q)/det;
                if(u<0 || v<0 || u+v>1)continue;
                const float t=glm::dot(c,q)/det;if(t<0 || t>=limit)continue;
                auto n=glm::normalize(glm::transpose(glm::mat3(p.inverseWorld))*glm::cross(b,c));
                if(glm::dot(n,d)>0)n=-n;
                best=PlacementHit{o+t*d,n,t};limit=t;
            }
            return best;
        }
    }
    std::optional<PlacementHit> PlacementScene::Ray(glm::vec3 o,glm::vec3 d,float length,int mode,bool* budgetExceeded) const
    {
        if(budgetExceeded)*budgetExceeded=false;
        constexpr size_t trianglesPerPointerQuery=262144;
        size_t remaining=trianglesPerPointerQuery;
        std::optional<PlacementHit> result;
        for(const auto& p:targets){
            const auto end=o+length*d;
            if(p.minimum.x>std::max(o.x,end.x)+tolerance)break;
            if(!SurfaceTarget(p,mode) || glm::any(glm::lessThan(p.maximum,glm::min(o,end)-tolerance)) ||
               glm::any(glm::greaterThan(p.minimum,glm::max(o,end)+tolerance)))continue;
            auto hit=RayBox(p.box,o,d,length);
            // When the ray starts inside a mesh bound, an exit triangle can still be visible.
            if(p.mesh && (hit || glm::all(glm::lessThanEqual(glm::abs(glm::inverse(p.box.basis)*(o-p.box.center)),p.box.half))))
            {
                const auto triangles=p.mesh->Submeshes()[p.submesh].elementCount/3;
                if(triangles>remaining){if(budgetExceeded)*budgetExceeded=true;return {};}
                remaining-=triangles;hit=MeshHit(p,o,d,length);
            }
            if(hit && hit->distance<length){hit->target=size_t(&p-targets.data());result=hit;length=hit->distance;}
        }
        return result;
    }

    bool PlacementScene::Supports(const PlacementBox& box,const PlacementHit& hit,float offset) const
    {
        if(hit.target>=targets.size())return false;
        const auto n=hit.normal;
        const float plane=glm::dot(hit.point,n)+offset;
        if(std::abs(glm::dot(box.center,n)-box.Radius(n)-plane)>4*tolerance)return false;
        // Closest point on the support feature to the original cursor contact. For a
        // tangentially snapped pose, verify this point still has a finite target below it.
        auto local=glm::clamp(glm::inverse(box.basis)*(hit.point+n*offset-box.center),-box.half,box.half);
        for(int i=0;i<3;++i){
            const float direction=glm::dot(n,box.basis[i]);
            if(std::abs(direction)>1.e-5f*glm::length(box.basis[i]))local[i]=direction>0?-box.half[i]:box.half[i];
        }
        const auto foot=box.center+box.basis*local-n*offset;
        if(glm::distance(foot,hit.point)<4*tolerance)return true;
        const auto& target=targets[hit.target];const float reach=std::max(.002f,8.f*FLT_EPSILON*glm::length(foot));
        const auto o=foot+n*reach;
        auto contact=target.mesh?MeshHit(target,o,-n,2*reach):RayBox(target.box,o,-n,2*reach);
        return contact && std::abs(contact->distance-reach)<=reach*.25f;
    }

    namespace {
        // Separating axes of two transformed boxes. Static interval intersection gives
        // the complete sweep for a translation, including obstacles beyond the endpoint.
        struct BoxContact {float enter=-FLT_MAX,exit=FLT_MAX,depth=FLT_MAX;glm::vec3 normal{};bool escaping{};};
        std::optional<BoxContact> BoxCast(const PlacementBox& a,const PlacementBox& b,glm::vec3 travel,float margin)
        {
            BoxContact result;const auto separation=a.center-b.center;
            auto test=[&](glm::vec3 n){
                const float len=glm::length(n);if(len<1.e-7f)return true;n/=len;
                const float s=glm::dot(separation,n),v=glm::dot(travel,n);
                const float radius=a.Radius(n)+b.Radius(n)-margin,depth=radius-std::abs(s);
                const bool outward=std::abs(v)>1.e-7f && (s*v>=0.f);
                if(depth<result.depth-tolerance){result.depth=depth;result.escaping=outward;}
                else if(std::abs(depth-result.depth)<=tolerance)result.escaping|=outward;
                if(std::abs(v)<1.e-8f)return depth>=0;
                float entryTime=(-radius-s)/v,exitTime=(radius-s)/v;if(entryTime>exitTime)std::swap(entryTime,exitTime);
                if(entryTime>result.enter){result.enter=entryTime;result.normal=v<0?n:-n;}
                result.exit=std::min(result.exit,exitTime);
                return result.enter<=result.exit && result.exit>=0 && result.enter<=1;
            };
            for(int i=0;i<3;++i){
                if(!test(glm::cross(a.basis[(i+1)%3],a.basis[(i+2)%3])) ||
                   !test(glm::cross(b.basis[(i+1)%3],b.basis[(i+2)%3])))return {};
                for(int j=0;j<3;++j)if(!test(glm::cross(a.basis[i],b.basis[j])))return {};
            }
            return result;
        }
        glm::vec3 Extents(const PlacementBox& b){return {b.Radius({1,0,0}),b.Radius({0,1,0}),b.Radius({0,0,1})};}
    }
    std::optional<float> PlacementScene::DropDistance(size_t root,int mode) const
    {
        float best=FLT_MAX;
        for(const auto& source:moving)if(source.root==root && (!source.collider || source.bound)){
            // Use one support representation per owner, preferring operational colliders.
            if(source.bound && !source.collider)continue;
            for(const auto& target:targets){
                if(target.minimum.x>source.maximum.x+tolerance)break;
                if(!SurfaceTarget(target,mode) || target.maximum.x<source.minimum.x-tolerance ||
                   target.maximum.z<source.minimum.z-tolerance || target.minimum.z>source.maximum.z+tolerance ||
                   target.minimum.y>source.maximum.y+tolerance)continue;
                const float distance=std::max(1.f,source.maximum.y-target.minimum.y+1.f);
                auto hit=BoxCast(source.box,target.box,{0,-distance,0},0);
                if(hit && hit->enter*distance>=-tolerance && hit->normal.y>1.e-5f)
                    best=std::min(best,std::max(0.f,hit->enter*distance));
            }
        }
        return best<FLT_MAX?std::optional<float>(best):std::nullopt;
    }
    bool PlacementScene::ClearPath(const PlacementBox& from,const PlacementBox& to,bool translate,bool boundEndpointChecked) const
    {
        const auto lo=glm::min(from.center-Extents(from),to.center-Extents(to));
        const auto hi=glm::max(from.center+Extents(from),to.center+Extents(to));
        for(const auto& p:targets){
            if(p.minimum.x>hi.x)break;
            if((p.bound && !p.collider) || (!translate && p.collider && boundEndpointChecked) || glm::any(glm::greaterThan(p.minimum,hi)) || glm::any(glm::lessThan(p.maximum,lo)))continue;
            if(translate){
                auto hit=BoxCast(from,p.box,to.center-from.center,tolerance);
                if(hit && (hit->depth<0 || !hit->escaping) && hit->exit>0 && hit->enter<1)return false;
            }else if(auto end=BoxCast(to,p.box,{},tolerance)){
                const auto before=BoxCast(from,p.box,{},tolerance);
                if(!before || end->depth>=before->depth-1.e-6f)return false;
            }
        }
        return true;
    }

    bool PlacementScene::IndependentLandingsClear(std::span<const float> distances) const
    {
        std::vector<const Part*> order;order.reserve(moving.size());
        for(const auto& p:moving)if(!p.bound || p.collider)order.push_back(&p);
        std::sort(order.begin(),order.end(),[](auto a,auto b){return a->minimum.x<b->minimum.x;});
        for(size_t i=0;i<order.size();++i){
            const auto& a=*order[i];auto landed=a.box;landed.center.y-=distances[a.root];
            for(size_t j=i+1;j<order.size() && order[j]->minimum.x<a.maximum.x;++j){
                const auto& b=*order[j];
                if(a.root==b.root || distances[a.root]==distances[b.root] || a.maximum.z<=b.minimum.z || b.maximum.z<=a.minimum.z)continue;
                auto other=b.box;other.center.y-=distances[b.root];
                if(auto end=BoxCast(landed,other,{},tolerance)){
                    const auto initial=BoxCast(a.box,b.box,{},tolerance);
                    if(!initial || end->depth>initial->depth+tolerance)return false;
                }
            }
        }
        return true;
    }

    glm::vec3 SnapTranslation(glm::vec3 start, glm::vec3 target, glm::vec3 a,
        std::optional<glm::vec3> second, float step, bool relative)
    {
        const auto quantize=[step](float value){return std::round(value/step)*step;};
        a=glm::normalize(a);
        const glm::vec3 delta=target-start;
        auto dominant=[](glm::vec3 v){v=glm::abs(v);return v.x>=v.y && v.x>=v.z?0:v.y>=v.z?1:2;};
        if(!second) {
            const int i=dominant(a);
            const float distance=relative?quantize(glm::dot(delta,a)):(quantize(target[i])-start[i])/a[i];
            return start+a*distance;
        }
        const glm::vec3 b=glm::normalize(*second-a*glm::dot(a,*second));
        if(relative)return start+a*quantize(glm::dot(delta,a))+b*quantize(glm::dot(delta,b));
        const glm::vec3 normal=glm::cross(a,b);
        const int k=dominant(normal), i=(k+1)%3, j=(k+2)%3;
        glm::vec3 aligned{};
        aligned[i]=quantize(target[i])-start[i];aligned[j]=quantize(target[j])-start[j];
        aligned[k]=-(normal[i]*aligned[i]+normal[j]*aligned[j])/normal[k];
        return start+aligned;
    }

    bool GizmoNumberPrefix(unsigned c)
    {
        return (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.';
    }

    char GizmoNumberKey(const ImGuiInputEvent& event, const ImGuiIO& io)
    {
        if (event.Type != ImGuiInputEventType_Key || !event.Key.Down ||
            io.KeyCtrl || io.KeyAlt || io.KeySuper) return 0;
        const auto key = event.Key.Key;
        if (key >= ImGuiKey_Keypad0 && key <= ImGuiKey_Keypad9)
            return static_cast<char>('0' + key - ImGuiKey_Keypad0);
        if (key == ImGuiKey_KeypadAdd || (io.KeyShift && key == ImGuiKey_Equal)) return '+';
        if (key == ImGuiKey_KeypadSubtract) return '-';
        if (key == ImGuiKey_KeypadDecimal) return '.';
        if (io.KeyShift) return 0;
        if (key >= ImGuiKey_0 && key <= ImGuiKey_9)
            return static_cast<char>('0' + key - ImGuiKey_0);
        if (key == ImGuiKey_Minus) return '-';
        if (key == ImGuiKey_Period) return '.';
        return 0;
    }

    void RouteGizmoNumberText(ImGuiContext& context, bool newGesture)
    {
        // Only the active Gizmo field owns these keystrokes. An IME can use a digit
        // to select a candidate and commit a word instead of the digit.
        // SDL text can arrive in a later ImGui frame. Match each ASCII echo once,
        // without guessing which key produced an unrelated composition result.
        static std::array<unsigned char, 128> pendingEchoes{};
        if (newGesture) pendingEchoes.fill(0);
        auto& chars = context.IO.InputQueueCharacters;
        const bool hasText = !chars.empty();
        chars.resize(0);
        for (const auto& event : context.InputEventsTrail) {
            if (const char key = GizmoNumberKey(event, context.IO)) {
                chars.push_back(static_cast<ImWchar>(key));
                auto& pending = pendingEchoes[static_cast<unsigned char>(key)];
                if (pending < 128) ++pending; // The editable value holds at most 127 characters.
            } else if (hasText && event.Type == ImGuiInputEventType_Text) {
                const auto c = event.Text.Char;
                if (c < pendingEchoes.size() && pendingEchoes[c] != 0)
                    --pendingEchoes[c];
                else if (c <= IM_UNICODE_CODEPOINT_MAX)
                    chars.push_back(static_cast<ImWchar>(c));
            }
        }
    }

    std::optional<Mat4> GizmoWorldMatrix(_Scene& scene, _Entity entity)
    {
        auto local=scene.GetRenderTransform(entity);
        if(!local)return {};
        Mat4 matrix=local->matrix;
        // Scene-only hierarchy composes local presentation matrices. Live bodies
        // are existing world-space anchors. No full scene traversal is needed.
        while(!entity.HasAllComponents<Component::RigidBody3DComponent>())
        {
            entity=entity.GetParent();if(!entity)break;
            auto parent=scene.GetRenderTransform(entity);if(!parent)return {};
            matrix=parent->matrix*matrix;
        }
        return matrix;
    }

    // Retain authored cascade distribution while binding it to the actual view.
    // The default view returns the exact original values, including fixture overrides.
    std::optional<std::array<float,5>> CameraCascadeSplits(std::span<const float> authored,
        double authoredNear,double authoredFar,double viewNear,double viewFar)
    {
        if(authored.size()!=5 || !std::isfinite(viewNear) || !std::isfinite(viewFar) ||
            viewNear<=0 || viewFar<=viewNear || authoredFar<=authoredNear)return {};
        std::array<float,5> result{};double previous=viewNear;
        for(std::size_t i=0;i<result.size();++i) {
            result[i]=(viewNear==authoredNear && viewFar==authoredFar)?authored[i]:
                float(viewNear+(double(authored[i])-authoredNear)/(authoredFar-authoredNear)*(viewFar-viewNear));
            if(i+1==result.size())result[i]=float(viewFar);
            if(!std::isfinite(result[i]) || result[i]<=previous || result[i]>float(viewFar))return {};
            previous=result[i];
        }
        return result;
    }
    const char* ValidateCamera(const ::GEngine::Component::RenderCameraComponent& camera)
    {
        using Projection=::GEngine::Component::CameraProjection;
        if(camera.projection!=Projection::Perspective && camera.projection!=Projection::Orthographic)return "Invalid projection type.";
        if(!std::isfinite(camera.verticalFovRadians)||camera.verticalFovRadians<=.0174533f||camera.verticalFovRadians>=3.124139f)
            return "Vertical FOV must be between 1 and 179 degrees.";
        if(!std::isfinite(camera.orthographicHeight)||camera.orthographicHeight<=0)return "Orthographic height must be positive.";
        if(!std::isfinite(camera.nearPlane)||!std::isfinite(camera.farPlane)||camera.nearPlane<=0||camera.farPlane<=camera.nearPlane)
            return "Clipping planes require 0 < near < far.";
        ::GEngine::CameraSnapshotDesc desc;
        desc.projection=camera.projection;desc.verticalFovRadians=camera.verticalFovRadians;
        desc.orthographicHeight=camera.orthographicHeight;desc.nearPlane=camera.nearPlane;desc.farPlane=camera.farPlane;
        if(!::GEngine::CameraSnapshot::Create(desc))return "Projection is outside the renderer's finite, invertible range.";
        constexpr std::array<float,5> cascades{20,40,100,500,1000};
        if(!CameraCascadeSplits(cascades,double(.1f),1000,camera.nearPlane,camera.farPlane))
            return "Clip interval is too narrow for five distinct renderer shadow slices.";
        return nullptr;
    }
    const char* ValidateLight(const ::GEngine::Component::RenderLightComponent& light,float pointShadowNear)
    {
        using Kind=::GEngine::Component::RenderLightKind;
        if(light.kind!=Kind::Directional && light.kind!=Kind::Point && light.kind!=Kind::Spot)return "Invalid light type.";
        for(float c:light.color)if(!std::isfinite(c)||c<0 || c>1)return "Linear color channels must be between 0 and 1.";
        if(!std::isfinite(light.intensity)||light.intensity<0)return "Intensity must be finite and nonnegative.";
        if(!std::isfinite(light.range)||light.range<=0)return "Light range must be positive.";
        if(light.kind!=Kind::Directional && !light.attenuation.Valid())return "Choose a supported falloff and a fade start from 0% to below 100%.";
        if(light.kind==Kind::Point) {
            if(light.range<=pointShadowNear)return "Point shadow range must exceed the renderer's near clip.";
            if(light.castShadows) {
                ::GEngine::CameraSnapshotDesc projection;projection.verticalFovRadians=glm::radians(90.);
                projection.nearPlane=pointShadowNear;projection.farPlane=light.range;
                if(!::GEngine::CameraSnapshot::Create(projection))return "Point shadow projection must be finite and invertible.";
            }
        }
        if(!std::isfinite(light.innerConeRadians)||!std::isfinite(light.outerConeRadians)||light.innerConeRadians<0 ||
            light.outerConeRadians<=0||light.outerConeRadians>=1.5707963f||light.innerConeRadians>light.outerConeRadians)
            return "Spot angles require 0 <= inner <= outer < 90 degrees.";
        if(light.kind==Kind::Spot)
        {
            if(const auto* error=::GEngine::ValidateSpotShadow(light.spotShadow))return error;
            if(light.castShadows && !::GEngine::SpotShadowMatrix({0,0,0},{0,0,-1},light.range,light.outerConeRadians))
                return "Spot shadow projection must be finite and invertible.";
        }
        return nullptr;
    }
}
