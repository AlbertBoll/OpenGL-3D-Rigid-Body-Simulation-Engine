// Shared by scene primitives and the instance Collision page.
static bool ColliderFields(CollisionShapeDesc& shape)
{
    bool changed=false;int type=int(shape.index());
    {E::PropertyRow row("Shape");if(ImGui::Combo("##shape",&type,"Box\0Sphere\0Capsule\0Convex hull\0")){
        if(type==0)shape=BoxShapeDesc{};else if(type==1)shape=SphereShapeDesc{};
        else if(type==2)shape=CapsuleShapeDesc{};else shape=ConvexHullShapeDesc{};
        changed=true;
    }}
    std::visit([&](auto& v){
        if constexpr(requires{v.halfExtents;}){
            changed|=E::XYZ("Half extents (m)",&v.halfExtents.x,.5f);changed|=E::XYZ("Local center (m)",&v.center.x,0);
        }
        if constexpr(requires{v.radius;})changed|=E::Number("Radius (m)",v.radius,.025f);
        if constexpr(requires{v.halfLength;})changed|=E::Number("Half cylinder length (m)",v.halfLength,.025f);
        if constexpr(requires{v.points;}){
            if(!ImGui::TreeNode("Advanced / raw points"))return;
            ImGui::Text("%zu hull points",v.points.size());ImGui::BeginChild("Hull points",{0,E::Px(140)},true);
            ImGuiListClipper clip;clip.Begin(int(v.points.size()));
            while(clip.Step())for(int i=clip.DisplayStart;i<clip.DisplayEnd;++i){ImGui::PushID(i);changed|=E::XYZ("Point",&v.points[i].x,0);ImGui::PopID();}
            ImGui::EndChild();
            if(v.points.size()<256 && D::Button("Add hull point")){v.points.emplace_back(0.f);changed=true;}
            if(v.points.size()>4 && D::Button("Remove last point")){v.points.pop_back();changed=true;}
            if(changed)v.prepared.reset();
            ImGui::TreePop();
        }
    },shape);return changed;
}
