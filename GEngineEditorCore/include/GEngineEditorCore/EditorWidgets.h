#pragma once
#include "GEngineEditorCore/NumericInput.h"
#include "GEngineEditorCore/EditorDesign.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <format>

namespace GEngine::EditorCore
{
    inline constexpr float FontSize = 16.f;
    inline constexpr std::array<float, 4> Scales{1.f, 1.25f, 1.5f, 2.f};
    inline std::array<ImFont*, 4> Regular{}, Bold{};
    inline float Scale = 1.f, AppliedScale = -1.f;
    inline bool Active = false;
    inline constexpr ImU32 ControlAccent = IM_COL32(126, 169, 216, 255);
    inline int ScaleChoice = 0; // Auto, then the four supported raster sizes.
    inline ImVec4 Color(unsigned rgb, float alpha = 1.f)
    {
        return {float((rgb >> 16) & 255) / 255.f, float((rgb >> 8) & 255) / 255.f,
                float(rgb & 255) / 255.f, alpha};
    }
    inline float Px(float value) { return value * Scale; }

    // Logical ImGui coordinates: the current font/style already include UI scaling.
    // Framebuffer DPI is applied by the renderer, not a second time by this layout.
    struct PilotControlsLayout
    {
        static constexpr const char* Title="Pilot Camera";
        static constexpr const char* Hint="Navigate in the Viewport";
        ImVec2 size{},button{};
        float minimumWidth{};
        bool stacked{};
    };
    PilotControlsLayout MeasurePilotControls(float availableWidth);
    void InitializePresentation();
    void BeginFrame();
    void EndFrame();
    void Tooltip(const char* text);
    bool Component(const char* label, bool open = true, const char* stateId = nullptr);
    class PropertyRow
    {
        bool table;
    public:
        explicit PropertyRow(const char* label, const char* tip = nullptr);
        PropertyRow(const char* label, const char* tip, float minimumValueWidth);
        ~PropertyRow();
    };
    void ReadOnly(const char* label, const char* value, const char* tip = nullptr);

    inline bool Check(const char* label,bool& value,const char* tip=nullptr)
    {
        PropertyRow row(label,tip);
        return ImGui::Checkbox("##value",&value);
    }
    inline bool ColorSwatch(const char* label,float* rgb)
    {
        PropertyRow row(label);
        const ImVec4 color{rgb[0],rgb[1],rgb[2],1};
        if(ImGui::ColorButton("##color",color,ImGuiColorEditFlags_NoAlpha,
                              {ImGui::GetContentRegionAvail().x,ImGui::GetFrameHeight()}))ImGui::OpenPopup("picker");
        bool changed=false;
        if(ImGui::BeginPopup("picker")){
            changed=ImGui::ColorPicker3("##rgb",rgb,ImGuiColorEditFlags_Float);
            ImGui::EndPopup();
        }
        return changed;
    }

    // Workspace-local preview values update continuously. Authored properties
    // use their document transaction to commit the completed gesture.
    inline bool PreviewNumber(const char* label,float& value,float speed,float low,float high,float reset,const char* format)
    {
        PropertyRow row(label);
        const float before=value;
        const auto start=ImGui::GetID("drag start");
        bool changed=Numeric::Scalar("##value",value,speed,Numeric::Closed(low,high),Numeric::Accept{},false,format);
        auto* storage=ImGui::GetStateStorage();
        if(ImGui::IsItemActivated())storage->SetFloat(start,before);
        if(ImGui::IsItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape,false)){
            value=storage->GetFloat(start,before);ImGui::ClearActiveID();changed=true;
        }
        if(ImGui::BeginPopupContextItem()){
            if(ImGui::MenuItem("Reset to default",nullptr,false,value!=reset)){value=reset;changed=true;}
            ImGui::EndPopup();
        }
        return changed;
    }

    // Compound readbacks keep counts and strings in their original formats.
    template<class... T>
    std::string DecimalText(std::format_string<T...> format,T... values)
    {
        return std::format(format,Numeric::DisplayValue(values)...);
    }

    inline std::string DecimalVector(const glm::vec3& v)
    {
        return DecimalText("({:.2f}, {:.2f}, {:.2f})",v.x,v.y,v.z);
    }

    template<class T,class Validator=Numeric::Accept>
    bool Number(const char* label, T& value, float speed = .01f,
                const char* tip = "Drag to edit; Ctrl+click to type. Enter validates; Esc cancels.",
                Numeric::Bounds<T> bounds={},Validator validate={},const char* format=nullptr)
    {
        PropertyRow row(label, tip);
        return Numeric::Scalar("##value",value,speed,bounds,validate,false,format);
    }

    template<class Validator=Numeric::Accept,class AxisObserver=std::nullptr_t>
    bool XYZ(const char* label, float* values, float reset, float speed = .05f,
             const char* tip = "Drag or Ctrl+click a value to edit. Click an axis to reset only that axis.",
             Numeric::Bounds<float> bounds={},Validator validate={},const char* const* axisLabels=nullptr,
             AxisObserver observeAxis=nullptr,const float* axisDefaults=nullptr)
    {
        const float button = Design::Installed() ? Px(18) : ImGui::GetFrameHeight();
        const float minimumCell = Design::Installed() ? button + ImGui::CalcTextSize("-00.00").x + 2.f*ImGui::GetStyle().FramePadding.x : 0.f;
        PropertyRow row(label,tip,Design::Installed()?3.f*minimumCell+Px(8):0.f);
        bool changed = false;
        const char* error=nullptr;
        const float width = ImGui::GetContentRegionAvail().x;
        const bool stacked = width < (Design::Installed() ? 3.f*minimumCell+Px(8) : Px(225));
        const float cell = stacked ? width : (width - Px(8)) / 3.f;
        constexpr unsigned colors[]{0xB6454B, 0x438653, 0x3D70AD};
        constexpr const char* xyz[]{"X", "Y", "Z"};
        const char* const* axes=axisLabels?axisLabels:xyz;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {Px(4), Px(4)});
        for (int axis = 0; axis < 3; ++axis)
        {
            if (axis && !stacked) ImGui::SameLine();
            ImGui::PushID(axis);
            const auto id=ImGui::GetID("##value");
            const float axisReset=axisDefaults?axisDefaults[axis]:reset;
            const auto semantic=[&](float proposed)->const char*
            {
                std::array<float,3> candidate{values[0],values[1],values[2]};candidate[axis]=proposed;
                return validate(candidate.data());
            };
            ImGui::PushStyleColor(ImGuiCol_Button, Color(colors[axis]));
            auto hover = Color(colors[axis]);
            hover.x = std::min(1.f, hover.x + .12f);
            hover.y = std::min(1.f, hover.y + .12f);
            hover.z = std::min(1.f, hover.z + .12f);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hover);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, Color(colors[axis], .7f));
            const ImVec2 axisSize{button, ImGui::GetFrameHeight()};
            if (Design::Installed() ? Design::AxisButton(axes[axis], axisSize) : ImGui::Button(axes[axis], axisSize))
            {
                const char* invalid=Numeric::Validate(axisReset,bounds);
                if(!invalid)invalid=semantic(axisReset);
                if(invalid)Numeric::Reject(id,invalid);
                else {changed|=values[axis]!=axisReset;values[axis]=axisReset;Numeric::ClearError();}
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("Reset %s to %.2f (only this axis)", axes[axis], Numeric::DisplayValue(axisReset));
            ImGui::PopStyleColor(3);
            ImGui::SameLine(0, 0);
            ImGui::SetNextItemWidth(std::max(Px(Design::Installed()?28.f:38.f), cell - button));
            changed|=Numeric::Scalar("##value",values[axis],speed,bounds,semantic,false,nullptr,false);
            if constexpr (!std::is_same_v<AxisObserver,std::nullptr_t>) observeAxis(axis);
            if(Numeric::Error(id))error=Numeric::Error(id);
            ImGui::PopID();
        }
        ImGui::PopStyleVar();Numeric::Feedback(error);
        return changed;
    }
    template<class AxisObserver=std::nullptr_t>
    bool Color3(const char* label,float* values,AxisObserver observeAxis=nullptr)
    {
        // Keep the picker, but route every numeric channel through the same parser.
        constexpr const char* rgb[]{"R","G","B"};
        bool changed=XYZ(label,values,1.f,.01f,"Linear RGB channels: 0 to 1.",Numeric::Closed(0.f,1.f),Numeric::Accept{},rgb,observeAxis);
        ImGui::PushID(label);
        if(ImGui::ColorButton("Color picker",{values[0],values[1],values[2],1}))ImGui::OpenPopup("picker");
        if(ImGui::BeginPopup("picker"))
        {
            std::array<float,3> proposed{values[0],values[1],values[2]};
            if(ImGui::ColorPicker3("##picker",proposed.data(),ImGuiColorEditFlags_NoInputs|ImGuiColorEditFlags_NoOptions))
            {
                bool valid=true;for(float v:proposed)valid&=!Numeric::Validate(v,Numeric::Closed(0.f,1.f));
                if(valid){std::copy(proposed.begin(),proposed.end(),values);changed=true;Numeric::ClearError();}
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();return changed;
    }
}
