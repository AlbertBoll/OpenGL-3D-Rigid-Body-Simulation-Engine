#include "GEngineEditorCore/EditorWidgets.h"
#include "GEngineEditorCore/EditorDesign.h"
#include "GEngineEditorCore/EditorCommands.h"
#include "GEngineEditorCore/EditorLayout.h"
#include "Core/RuntimeAssets.h"
#ifdef GENGINE_PLATFORM_WINDOWS
#define NOMINMAX
#include <Windows.h>
#endif

namespace GEngine::EditorCore
{
    const char* ImpulseParameters::Validate() const
    {
        if (!Math::IsFinite(magnitude) || magnitude < 0) return "Magnitude must be finite and nonnegative.";
        if (!Math::IsFinite(direction) || (magnitude > 0 && direction == Vec3f(0)))
            return "A linear impulse needs a finite, nonzero direction.";
        if (!Math::IsFinite(pointOffset) || !Math::IsFinite(angular)) return "Point and angular vector must be finite.";
        if (mode != PhysicsImpulseMode::Impulse && mode != PhysicsImpulseMode::VelocityChange) return "Unknown impulse mode.";
        if (magnitude == 0 && (!angularEnabled || angular == Vec3f(0))) return "Choose a nonzero linear or angular action.";
        return nullptr;
    }

    PhysicsImpulseCommand ImpulseParameters::Command(PhysicsBodyHandle body, const PhysicsImpulseMotion& motion) const
    {
        const auto rotate = [&](const Vec3f& v) { return local ? motion.orientation * v : v; };
        PhysicsImpulseCommand c;
        c.body = body;
        c.mode = mode;
        if (magnitude > 0) c.linear = rotate(Vec3f(glm::normalize(glm::dvec3(direction)))) * magnitude;
        if (angularEnabled) c.angular = rotate(angular);
        if (customPoint) c.point = motion.center + rotate(pointOffset);
        return c;
    }

    void DrawImpulseInputs(ImpulseParameters& p)
    {
        Number(p.mode == PhysicsImpulseMode::Impulse ? "Linear impulse (N s)" : "Linear delta (m/s)",
               p.magnitude,.1f,"Set to zero for an angular-only action.",Numeric::Nonnegative<float>());
        if (p.magnitude > 0) XYZ("Direction",&p.direction.x,0,.05f,"Normalized in the selected coordinate space.");
        Vec3f angular = p.angularEnabled ? p.angular : Vec3f(0);
        if (XYZ(p.mode == PhysicsImpulseMode::Impulse ? "Angular impulse (N m s)" : "Angular delta (rad/s)", &angular.x,0,.05f)) {
            p.angular = angular;
            p.angularEnabled = angular != Vec3f(0);
        }
        PropertyRow row("Space");
        int local = p.local;
        if (ImGui::Combo("##ImpulseSpace",&local,"World\0Local\0")) p.local = local != 0;
    }

    void DrawImpulseOptions(ImpulseParameters& p)
    {
        {
            PropertyRow row("Mode");
            int mode = int(p.mode);
            if (ImGui::Combo("##ImpulseMode",&mode,"Impulse\0Velocity Change\0")) p.mode = PhysicsImpulseMode(mode);
        }
        {
            PropertyRow row("Application point");
            int point = p.customPoint;
            if (ImGui::Combo("##ImpulsePoint",&point,"Center of Mass\0Custom offset from COM\0")) p.customPoint = point != 0;
        }
        if (p.customPoint) XYZ("COM offset (m)",&p.pointOffset.x,0,.05f,"Relative to each body's center of mass.");
    }

    void InitializePresentation()
    {
        Numeric::Reset();
        ScaleChoice = 0;
        AppliedScale = -1.f;
        auto regular = ::GEngine::RuntimeAssets::TryFile("Fonts/OpenSans-Regular.ttf");
        auto bold = ::GEngine::RuntimeAssets::TryFile("Fonts/OpenSans-Bold.ttf");
        auto& io = ImGui::GetIO();
        for (std::size_t i = 0; i < Scales.size(); ++i)
        {
            Regular[i] = regular ? io.Fonts->AddFontFromFileTTF(regular->c_str(), FontSize * Scales[i]) : io.FontDefault;
            Bold[i] = bold ? io.Fonts->AddFontFromFileTTF(bold->c_str(), FontSize * Scales[i]) : Regular[i];
        }
        io.FontDefault = Regular[0];
    }
    PilotControlsLayout MeasurePilotControls(float availableWidth)
    {
        const auto& style=ImGui::GetStyle();
        const float labelWidth=std::max(ImGui::CalcTextSize("Commit Pilot").x,ImGui::CalcTextSize("Cancel Pilot").x);
        const float buttonWidth=std::ceil(labelWidth+2.f*style.FramePadding.x);
        const float minimum=std::ceil(std::max(buttonWidth,ImGui::CalcTextSize(PilotControlsLayout::Title).x));
        const float rowWidth=2.f*buttonWidth+style.ItemSpacing.x;
        const float preferred=std::max(rowWidth,ImGui::CalcTextSize(PilotControlsLayout::Hint).x);
        PilotControlsLayout layout;
        layout.minimumWidth=minimum;
        layout.size.x=std::floor(std::min(availableWidth,preferred));
        layout.stacked=layout.size.x<rowWidth;
        layout.button={layout.stacked?layout.size.x:std::floor((layout.size.x-style.ItemSpacing.x)*.5f),ImGui::GetFrameHeight()};
        const auto hint=ImGui::CalcTextSize(PilotControlsLayout::Hint,nullptr,false,std::max(1.f,layout.size.x));
        layout.size.y=std::ceil(ImGui::GetTextLineHeight()+hint.y+2.f*style.ItemSpacing.y+
            layout.button.y*(layout.stacked?2.f:1.f)+(layout.stacked?style.ItemSpacing.y:0.f));
        return layout;
    }

    void BeginFrame()
    {
        Active = true;
        std::size_t index = 0;
        if (!Design::Installed()) {
            float dpi = ImGui::GetMainViewport()->DpiScale;
#ifdef GENGINE_PLATFORM_WINDOWS
            if (auto hwnd = static_cast<HWND>(ImGui::GetMainViewport()->PlatformHandleRaw))
                dpi = std::max(dpi, float(GetDpiForWindow(hwnd)) / 96.f);
#endif
            const float requested = ScaleChoice ? Scales[ScaleChoice - 1] : std::max(1.f,dpi);
            while (index + 1 < Scales.size() && Scales[index] < requested) ++index;
            Scale = Scales[index];
        }
        if (AppliedScale != Scale)
        {
            // Recreate the unscaled baseline; never accumulate rounding/scaling error.
            ImGuiStyle style;
            ImGui::StyleColorsDark(&style);
            style.WindowPadding = {10, 10};
            style.FramePadding = {6, 5};
            style.ItemSpacing = {8, 6};
            style.ItemInnerSpacing = {4, 4};
            style.WindowRounding = 0;
            style.ChildRounding = 3;
            style.FrameRounding = 3;
            style.PopupRounding = 3;
            style.TabRounding = 3;
            style.ScrollbarSize = 12;
            style.IndentSpacing = 14;
            style.WindowMinSize = {180,100};
            style.DisabledAlpha = .5f;
            auto* c = style.Colors;
            c[ImGuiCol_Text] = Color(0xE3E6EB);
            c[ImGuiCol_TextDisabled] = Color(0x737C8A);
            c[ImGuiCol_WindowBg] = Color(0x202329);
            c[ImGuiCol_ChildBg] = Color(0x202329);
            c[ImGuiCol_PopupBg] = Color(0x202329);
            c[ImGuiCol_Border] = Color(0x353B46);
            c[ImGuiCol_FrameBg] = Color(0x14171C);
            c[ImGuiCol_FrameBgHovered] = Color(0x354253);
            c[ImGuiCol_FrameBgActive] = Color(0x345D87);
            c[ImGuiCol_Button] = Color(0x303641);
            c[ImGuiCol_ButtonHovered] = Color(0x43566F);
            c[ImGuiCol_ButtonActive] = Color(0x345D87);
            c[ImGuiCol_Header] = Color(0x2C323C);
            c[ImGuiCol_HeaderHovered] = Color(0x354253);
            c[ImGuiCol_HeaderActive] = Color(0x345D87);
            c[ImGuiCol_Tab] = Color(0x191C22);
            c[ImGuiCol_TabActive] = Color(0x354253);
            c[ImGuiCol_TabUnfocused] = Color(0x191C22);
            c[ImGuiCol_TabUnfocusedActive] = Color(0x2C3543);
            c[ImGuiCol_TabHovered] = Color(0x43566F);
            c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = Color(0x15171C);
            c[ImGuiCol_MenuBarBg] = Color(0x15171C);
            c[ImGuiCol_Separator] = Color(0x353B46);
            c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = ImGui::ColorConvertU32ToFloat4(ControlAccent);
            c[ImGuiCol_DockingPreview] = Color(0x345D87, .7f);
            if (Design::Installed()) Design::ApplyStyle(style);
            style.ScaleAllSizes(Scale);
            ImGui::GetStyle() = style;
            AppliedScale = Scale;
        }
        ImGui::PushFont(Design::Installed() ? Design::Font() : Regular[index]);
    }
    void EndFrame() { ImGui::PopFont(); Active = false; }
    void Tooltip(const char* text)
    {
        if (text && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(Px(360));
            ImGui::TextUnformatted(text);
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    }
    bool Component(const char* label, bool open, const char* stateId)
    {
        if (Design::Installed()) {
            using enum Design::Icon;
            const std::string_view name(label);
            const auto icon=name=="Transform" ? Transform : name=="Camera" ? Camera : name=="Light" ? Lights :
                name=="Geometry" || name=="Entity" ? Geometry : name=="Materials" || name=="Mesh Renderer" ? Materials :
                name=="Texture slots" ? Textures : name=="Physics" || name=="Rigid Body" || name=="Collider" ? Physics : Settings;
            return Design::Section(label,icon,open,stateId);
        }
        std::size_t index = 0;
        while (index + 1 < Scales.size() && Scales[index] < Scale) ++index;
        ImGui::PushFont(Bold[index]);
        const auto flags = open ? ImGuiTreeNodeFlags_DefaultOpen : 0;
        // Presentation renames retain stored header state and do not scope child IDs.
        const bool visible = stateId ? ImGui::TreeNodeEx(stateId,
            flags | ImGuiTreeNodeFlags_CollapsingHeader, "%s", label) : ImGui::CollapsingHeader(label, flags);
        ImGui::PopFont();
        return visible;
    }

        PropertyRow::PropertyRow(const char* label,const char* tip) : PropertyRow(label,tip,0) {}
        PropertyRow::PropertyRow(const char* label, const char* tip, float minimumValueWidth)
        {
            ImGui::PushID(label);
            const float width = ImGui::GetContentRegionAvail().x;
            const float measured=ImGui::CalcTextSize(label,ImGui::FindRenderedTextEnd(label)).x + Px(4);
            const float labelWidth=Design::Installed()?width*Design::LabelFraction:std::min(Px(124),width*.29f);
            const float minValue=std::max(Px(112),minimumValueWidth);
            // Keep ordinary rows on one grid. Reserve a readable control width,
            // then stack the whole panel when that two-column layout no longer fits.
            const float minWidth=Design::Installed()?std::max({Px(250),measured,
                (minValue+4*ImGui::GetStyle().CellPadding.x)/(1.f-Design::LabelFraction)}):Px(360);
            table = width >= minWidth && ImGui::BeginTable("row", 2, ImGuiTableFlags_SizingStretchProp);
            if (table)
            {
                ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed, labelWidth);
                ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableNextRow(0,Design::Installed()?Px(Design::RowHeight):0);
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
            }
            ImGui::TextWrapped("%.*s",int(ImGui::FindRenderedTextEnd(label)-label),label);
            Tooltip(tip);
            if (table) ImGui::TableSetColumnIndex(1);
            ImGui::SetNextItemWidth(-1);
        }
        PropertyRow::~PropertyRow()
        {
            if (table) ImGui::EndTable();
            ImGui::PopID();
        }
    void ReadOnly(const char* label, const char* value, const char* tip)
    {
        PropertyRow row(label, tip);
        ImGui::AlignTextToFramePadding();
        ImGui::TextWrapped("%s", value);
        Tooltip(tip);
    }
}

namespace GEngine::EditorCore
{
    // Recognize only the shipped pre-contract default, not merely an Inspector
    // on the right. IDs, topology, role bindings AND split ratios must agree.
    bool IsRecognizedLegacyDefault(ImGuiID dock)
    {
        const auto* root=ImGui::DockBuilderGetNode(dock);
        const auto* top=ImGui::DockBuilderGetNode(1);
        const auto* bottom=ImGui::DockBuilderGetNode(2);
        const auto* left=ImGui::DockBuilderGetNode(3);
        const auto* rest=ImGui::DockBuilderGetNode(4);
        const auto* view=ImGui::DockBuilderGetNode(5);
        const auto* right=ImGui::DockBuilderGetNode(6);
        if(!root || !top || !bottom || !left || !rest || !view || !right)return false;
        if(root->SplitAxis!=ImGuiAxis_Y || top->SplitAxis!=ImGuiAxis_X || rest->SplitAxis!=ImGuiAxis_X ||
            root->ChildNodes[0]!=top || root->ChildNodes[1]!=bottom || top->ChildNodes[0]!=left ||
            top->ChildNodes[1]!=rest || rest->ChildNodes[0]!=view || rest->ChildNodes[1]!=right ||
            !left->IsLeafNode() || !view->IsLeafNode() || !right->IsLeafNode() || !bottom->IsLeafNode())return false;
        const auto bound=[](const char* name,ImGuiID node)
        {const auto* s=ImGui::FindWindowSettings(ImHashStr(name));return s && s->DockId==node;};
        if(!bound("Hierarchy",3) || !bound("Viewport",5) ||
            !(bound("Inspector",6)||bound("Properties",6)) ||
            !(bound("Console / Diagnostics",2)||bound("Content Browser / Diagnostics",2)))return false;
        // Original 18% left / 22% right / 23% bottom at 1280x720.
        // Use SizeRef: actual node sizes may already reflect a resized monitor.
        const auto close=[](float n,float d,float expected)
        {return d>0 && std::abs(n/d-expected)<.002f;};
        return close(left->SizeRef.x,top->SizeRef.x,.18f) &&
            close(right->SizeRef.x,top->SizeRef.x,.22f) &&
            close(bottom->SizeRef.y,top->SizeRef.y+bottom->SizeRef.y+2.f,.23f);
    }

namespace
{
    // Copy compatible saved docking preferences once. Never rewrite the old record.
    bool MigrateDock(const char* from,const char* to)
    {
        if(ImGui::FindWindowSettings(ImHashStr(to)))return true;
        const auto* old=ImGui::FindWindowSettings(ImHashStr(from));
        if(!old)return false;
        const auto saved=*old; // Creating a settings entry may relocate the buffer.
        auto* next=ImGui::CreateNewWindowSettings(to);
        const auto id=next->ID;
        *next=saved;next->ID=id;next->WantApply=true;
        return true;
    }
}

bool PrepareLayout(bool& prepared,bool& reset,int& version)
{
    return PrepareLayout(prepared,reset,version,false);
}

bool PrepareLayout(bool& prepared, bool& reset, int& version,bool projectTools)
{
    if(prepared && !reset)return false;
    bool migrated = false;
    // Run before the existing host submits its DockSpace, never during its traversal.
    const auto dock=ImHashStr("MyDockSpace",0,ImHashStr("DockSpace Demo"));
    if(version<CurrentLayoutVersion)
    {
        if(!projectTools && IsRecognizedLegacyDefault(dock))
        {
            reset=true;
            migrated=true;
        }
        version=CurrentLayoutVersion;
        ImGui::MarkIniSettingsDirty();
    }
    auto dockTools=[&](ImGuiID node,bool fresh) {
        for(const char* title:{"Content Browser","Performance Profiler","Diagnostics"})
            if(fresh || !ImGui::FindWindowSettings(ImHashStr(title)))ImGui::DockBuilderDockWindow(title,node);
        if(fresh)if(auto* bottom=ImGui::DockBuilderGetNode(node))
            bottom->SelectedTabId=ImHashStr("#TAB",0,ImHashStr("Content Browser"));
    };
    if(!reset)
    {
        const bool hierarchy = MigrateDock("Scene Control", "Hierarchy");
        const bool properties = MigrateDock("Inspector", "Properties") ||
            MigrateDock("Body Transform", "Properties");
        const bool content = MigrateDock("Console / Diagnostics", "Content Browser / Diagnostics") ||
            MigrateDock("Custom shader reload", "Content Browser / Diagnostics");
        if (ImGui::DockBuilderGetNode(dock) && (hierarchy || properties || content || ImGui::FindWindowSettings(ImHashStr("Viewport"))))
        {
            // Existing layouts (including deliberately floating panes) remain authoritative.
            if (!hierarchy) ImGui::DockBuilderDockWindow("Hierarchy", dock);
            if (!properties) ImGui::DockBuilderDockWindow("Properties", dock);
            if (!content && !projectTools) ImGui::DockBuilderDockWindow("Content Browser / Diagnostics", dock);
            if (!ImGui::FindWindowSettings(ImHashStr("World Settings")))
            {
                const auto* saved=ImGui::FindWindowSettings(ImHashStr("Properties"));
                auto node=saved && saved->DockId?saved->DockId:dock;
                if(projectTools){
                    auto* root=ImGui::DockBuilderGetNode(dock);
                    auto* body=root->SplitAxis==ImGuiAxis_X?root->ChildNodes[1]:nullptr;
                    // A saved full-height side can outlive the window's own settings.
                    if(body && body->SplitAxis==ImGuiAxis_X && body->ChildNodes[1]->IsLeafNode())
                        node=body->ChildNodes[1]->ID;
                }
                ImGui::DockBuilderDockWindow("World Settings",node);
            }
            if(projectTools) {
                const auto* old=ImGui::FindWindowSettings(ImHashStr("Content Browser / Diagnostics"));
                const auto* assets=ImGui::FindWindowSettings(ImHashStr("Content Browser"));
                const auto node=assets && assets->DockId?assets->DockId:old && old->DockId?old->DockId:dock;
                const bool first=assets==nullptr;
                if(first)MigrateDock("Content Browser / Diagnostics","Content Browser");
                dockTools(node,false);
                if(first)if(auto* bottom=ImGui::DockBuilderGetNode(node))
                    bottom->SelectedTabId=ImHashStr("#TAB",0,ImHashStr("Content Browser"));
            }
            prepared = true;
            return migrated;
        }
    }
    const auto* viewport=ImGui::GetMainViewport();
    const float bar=ImGui::GetFrameHeight();
    ImGui::DockBuilderRemoveNode(dock);
    ImGui::DockBuilderAddNode(dock,ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodePos(dock,{viewport->WorkPos.x,viewport->WorkPos.y+bar});
    ImGui::DockBuilderSetNodeSize(dock,{viewport->WorkSize.x,std::max(100.f,viewport->WorkSize.y-bar)});
    auto center=dock;
    ImGuiID left{},right{},bottom{},properties{};
    if(projectTools){
        // Split the full-height sides first. An empty side leaf then yields its
        // space to both center panes through ImGui's normal node visibility.
        left=ImGui::DockBuilderSplitNode(center,ImGuiDir_Left,.18f,nullptr,&center);
        right=ImGui::DockBuilderSplitNode(center,ImGuiDir_Right,.22f/.82f,nullptr,&center);
        bottom=ImGui::DockBuilderSplitNode(center,ImGuiDir_Down,.24f,nullptr,&center);
        properties=ImGui::DockBuilderSplitNode(left,ImGuiDir_Down,.60f,nullptr,&left);
    }else{
        // The left column reaches the bottom edge: Properties remains bottom-left.
        // Bottom diagnostics belong to the remaining center/right area.
        const float workWidth=viewport->WorkSize.x;
        const float panelMin=std::min(Px(180),std::max(1.f,(workWidth-4.f)/3.f));
        const float leftWidth=std::clamp(workWidth*.24f,panelMin,workWidth-2*panelMin-4.f);
        left=ImGui::DockBuilderSplitNode(center,ImGuiDir_Left,leftWidth/workWidth,nullptr,&center);
        const float bottomRatio = std::clamp(Px(260) / viewport->WorkSize.y, .25f, .45f);
        bottom=ImGui::DockBuilderSplitNode(center,ImGuiDir_Down,bottomRatio,nullptr,&center);
        const float remainingWidth=ImGui::DockBuilderGetNode(center)->Size.x;
        const float rightWidth=std::clamp(workWidth*.20f,panelMin,std::max(panelMin,remainingWidth-panelMin-2.f));
        right=ImGui::DockBuilderSplitNode(center,ImGuiDir_Right,rightWidth/remainingWidth,nullptr,&center);
        // Keep entity rows visible below the search field at larger UI scales.
        // This runs only for a new layout or the owner's explicit Reset Layout.
        const float leftHeight = ImGui::DockBuilderGetNode(left)->Size.y;
        const float hierarchyRatio = std::clamp(Px(200) / std::max(1.f, leftHeight), .34f, .55f);
        properties=ImGui::DockBuilderSplitNode(left,ImGuiDir_Down,1.f-hierarchyRatio,nullptr,&left);
    }
    ImGui::DockBuilderDockWindow("Hierarchy",left);
    ImGui::DockBuilderDockWindow("Viewport",center);
    ImGui::DockBuilderDockWindow("Properties",properties);
    ImGui::DockBuilderDockWindow("World Settings",right);
    if(projectTools)dockTools(bottom,true);
    else ImGui::DockBuilderDockWindow("Content Browser / Diagnostics",bottom);
    ImGui::DockBuilderFinish(dock);
    reset=false;prepared=true;
    return migrated;
}
}

#include "GEngineEditorCore/EditorSession.h"
#include <cmath>
#include <cstdio>

namespace GEngine::EditorCore
{
    namespace
    {
        namespace D=Design;
        constexpr ImU32 FrameInk=IM_COL32(128,181,235,255), GpuInk=IM_COL32(132,204,165,255), CpuInk=IM_COL32(192,158,216,255);
        struct Value {
            char text[48]{};
            explicit Value(double n,const char* format="%.2f ms"){
                if(n>=0 && std::isfinite(n))std::snprintf(text,sizeof(text),format,n);
                else std::snprintf(text,sizeof(text),"Unavailable");
            }
        };
        const char* StateName(const PerformanceFrame& f){return f.running?"Running":f.paused?"Paused":"Stopped";}
        void Metric(const char* label,const char* value)
        {
            ImGui::TableNextColumn();ImGui::TextUnformatted(label);ImGui::TableNextColumn();
            float spare=ImGui::GetContentRegionAvail().x-ImGui::CalcTextSize(value).x;
            if(spare>0)ImGui::SetCursorPosX(ImGui::GetCursorPosX()+spare);
            ImGui::TextUnformatted(value);
        }
        void Metric(const char* label,double value,const char* format="%.2f ms"){Metric(label,Value(value,format).text);}
        void Rows(const char* id,auto draw)
        {
            if(ImGui::BeginTable(id,2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Metric",ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthFixed,Px(110));
                draw();ImGui::EndTable();
            }
        }
        void DetailRows(const PerformanceFrame& f,int view)
        {
            if(view==0){
                Rows("cpu",[&]{
                    Metric("Scene preparation and extraction",f.extraction);
                    Metric("Renderer submission",f.submission);
                    Metric("Editor UI",f.ui);Metric("Physics update and pose sync",f.running?Value(f.physics).text:StateName(f));
                    Metric("Present",f.present);Metric("Manual pacing wait",f.wait);
                });
            }else if(view==1){
                using P=RenderPass;
                constexpr std::pair<P,const char*> passes[]={{P::Opaque,"Opaque"},{P::Masked,"Masked"},{P::Transparent,"Transparent"},
                    {P::Skybox,"Skybox"},{P::DirectionalShadow,"Directional shadow"},{P::PointShadow,"Point shadow"},
                    {P::SpotShadow,"Spot shadow"},{P::Resolve,"Resolve"},{P::Picking,"Picking"},{P::Debug,"Debug"},
                    {P::SelectionDepth,"Selection depth"},{P::SelectionMask,"Selection mask"},{P::SelectionResolve,"Selection resolve"},
                    {P::SelectionComposite,"Selection composite"},{P::RectangleSelection,"Rectangle selection"}};
                double peak=.001;for(auto p:f.passes)peak=std::max(peak,p);
                const bool bars=ImGui::GetContentRegionAvail().x>Px(360);
                if(ImGui::BeginTable("GPU passes",bars?3:2,ImGuiTableFlags_RowBg)){
                    ImGui::TableSetupColumn("Pass",ImGuiTableColumnFlags_WidthStretch);
                    if(bars)ImGui::TableSetupColumn("Duration",ImGuiTableColumnFlags_WidthStretch);
                    ImGui::TableSetupColumn("GPU",ImGuiTableColumnFlags_WidthFixed,Px(101));
                    for(auto [pass,name]:passes){
                        const auto ms=f.passes[size_t(pass)];
                        ImGui::TableNextColumn();ImGui::TextUnformatted(name);
                        if(bars){ImGui::TableNextColumn();auto pos=ImGui::GetCursorScreenPos();float w=ImGui::GetContentRegionAvail().x;
                            const float mid=pos.y+ImGui::GetTextLineHeight()*.5f;
                            if(ms>=0)ImGui::GetWindowDrawList()->AddRectFilled({pos.x,mid-Px(3)},{pos.x+w*float(ms/peak),mid+Px(3)},GpuInk,Px(2));}
                        ImGui::TableNextColumn();if(ms>=0)ImGui::Text("%.3f ms",ms);else ImGui::TextDisabled("No sample");
                    }
                    ImGui::EndTable();
                }
            }else if(view==2){
                Rows("physics performance",[&]{
                    Metric("Backend",f.jolt?"Jolt":"Native");Metric("Simulation",StateName(f));
                    Metric("Fixed-step frequency",f.frequency,"%.0f Hz");
                    Metric("Last backend step",f.running?Value(f.step,"%.3f ms").text:StateName(f));
                    Metric("Physics processing",f.running?Value(f.physics,"%.3f ms").text:StateName(f));
                    Metric("Completed ticks",double(f.ticks),"%.0f");Metric("Total bodies",f.bodies,"%.0f");
                    Metric("Active non-static bodies",f.activeBodies,"%.0f");Metric("Sleeping non-static bodies",f.sleepingBodies,"%.0f");
                });
            }else{
                Rows("resources",[&]{
                    Metric("Scene draw calls",double(f.draws),"%.0f");Metric("Submitted instances",double(f.instances),"%.0f");
                    Metric("Submitted triangles",double(f.triangles),"%.0f");Metric("Visible draw items",double(f.visible),"%.0f");
                    Metric("Authored lights",double(f.authoredLights),"%.0f");Metric("Contributing lights",double(f.lights),"%.0f");
                    Metric("Dirty shadow passes",double(f.dirtyShadows),"%.0f");Metric("Cached shadow passes",double(f.reusedShadows),"%.0f");
                    Metric("Submitted shadow items",double(f.shadowDraws),"%.0f");Metric("Project texture uploads",double(f.textureUploads),"%.0f");
                    Metric("Authored mesh uploads",double(f.meshUploads),"%.0f");Metric("Cached thumbnails",double(f.thumbs),"%.0f");
                    Metric("Generated thumbnails",double(f.thumbGenerations),"%.0f");Metric("Preview resources adopted",double(f.adoptions),"%.0f");
                    Metric("Process working set",f.processBytes/1048576.,"%.1f MiB");
                    Metric("Logical viewport attachments",f.viewportBytes/1048576.,"%.1f MiB");
                    Metric("Logical selection scratch",f.selectionBytes/1048576.,"%.1f MiB");
                    Metric("Logical shadow depth storage",f.shadowBytes/1048576.,"%.1f MiB");
                    Metric("Available GPU memory",f.availableVram/1048576.,"%.1f MiB");
                    Metric("Per-process physical GPU residency","Unavailable");
                });
            }
        }
        void History(PerformanceMetrics& m,float height,const PerformanceFrame* selected)
        {
            const auto pos=ImGui::GetCursorScreenPos();
            const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
            ImGui::InvisibleButton("Frame history",{width,height});
            auto& d=*ImGui::GetWindowDrawList();ImVec2 end{pos.x+width,pos.y+height};
            d.AddRectFilled(pos,end,IM_COL32(22,27,34,255),Px(4));
            auto* cap=D::Font(D::Type::Caption);
            const float text=D::LineHeight(cap),x=pos.x+Px(51),y=pos.y+Px(8);
            const float w=std::max(1.f,width-Px(60)),h=std::max(1.f,height-Px(17));
            const auto count=m.Count();
            const double budget=m.showBudget && selected && selected->limiter && selected->limit>0?1000./selected->limit:0.;
            double maxMs=std::max(1.,budget);
            for(size_t i=0;i<count;++i){const auto& f=m.At(i);maxMs=std::max({maxMs,f.interval,f.gpu,f.RendererCpu()});}
            const double top=std::ceil(maxMs*1.08);
            const auto py=[&](double ms){return y+h-float(ms/top)*h;};
            for(int k=0;k<3;++k){
                const double ms=top*k*.5;const float line=py(ms);
                d.AddLine({x,line},{x+w,line},IM_COL32(48,56,67,255));
                if(h>2.5f*text || k!=1){char t[32];std::snprintf(t,sizeof(t),"%.0f ms",ms);
                    d.AddText(cap,text,{pos.x+Px(5),std::clamp(line-text*.5f,pos.y,end.y-text)},D::Muted,t);}
            }
            if(budget>0){
                d.AddLine({x,py(budget)},{x+w,py(budget)},IM_COL32(165,145,89,170));
                char label[32];std::snprintf(label,sizeof(label),"%d FPS budget",selected->limit);
                const float tw=cap->CalcTextSizeA(text,FLT_MAX,0,label).x;
                d.AddText(cap,text,{x+w-tw-Px(3),std::max(y,py(budget)-text)},IM_COL32(206,187,139,245),label);
            }
            constexpr ImU32 colors[]{FrameInk,CpuInk,GpuInk};
            for(int series=0;series<3;++series){
                ImVec2 previous{};bool valid=false;std::uint64_t previousEpoch{};
                for(size_t i=0;i<count;++i){
                    const auto& f=m.At(i);const auto val=series==0?f.interval:series==1?f.RendererCpu():f.gpu;
                    ImVec2 point{x+w*float(i)/std::max<size_t>(1,count-1),val>=0?py(val):y};
                    if(val>=0 && valid && previousEpoch==f.captureEpoch)d.AddLine(previous,point,colors[series],Px(1.1f));
                    previous=point;valid=val>=0;previousEpoch=f.captureEpoch;
                }
            }
            if(count && (ImGui::IsItemHovered() || m.selection)){
                size_t at=0;
                if(ImGui::IsItemHovered()){
                    at=size_t(std::round(std::clamp((ImGui::GetIO().MousePos.x-x)/w,0.f,1.f)*(count-1)));
                    auto& f=m.At(at);ImGui::SetTooltip("Frame %llu   %.2f ms   Click to inspect",static_cast<unsigned long long>(f.serial),f.interval);
                    if(ImGui::IsItemClicked())m.selection=f.serial;
                }else{
                    while(at<count && m.At(at).serial!=m.selection)++at;
                }
                if(at<count){float cursor=x+w*float(at)/std::max<size_t>(1,count-1);d.AddLine({cursor,y},{cursor,y+h},D::Gold);}
            }
            if(ImGui::BeginPopupContextItem("History options")){
                ImGui::Checkbox("Frame budget line",&m.showBudget);ImGui::EndPopup();
            }
        }
    }
    void DrawPerformanceOverlay(const PerformanceMetrics& m,OverlayMode mode,ImVec2 origin,ImVec2 area,bool axes)
    {
        if(mode==OverlayMode::Off || m.BasicMs()<=0)return;
        const bool details=mode==OverlayMode::Detailed;
        const auto* f=m.LatestTimed();if(!f)f=m.LatestDetailed();
        auto* cap=D::Font(D::Type::Caption);auto* head=D::Font(D::Type::PanelHeading);
        const float line=D::LineHeight(cap)+Px(2),title=D::LineHeight(head);
        const float labelWidth=cap->CalcTextSizeA(D::LineHeight(cap),FLT_MAX,0,details?"Renderer CPU":"Frame time").x;
        const float valueWidth=cap->CalcTextSizeA(D::LineHeight(cap),FLT_MAX,0,"0000.00 ms").x;
        const float width=labelWidth+valueWidth+Px(29),height=title+line*(details?7:1)+Px(13);
        // The signed endpoints and caption use a 24 or 30 px radius and 8 px targets.
        const bool compactAxes=area.x<Px(350);
        const float reserved=axes?Px(compactAxes?71.f:83.f):0,margin=Px(7);
        const bool below=area.x<width+reserved+2*margin;
        const float right=origin.x+area.x-margin-(below?0:reserved);
        const float top=origin.y+margin+(below && axes?Px(compactAxes?82.f:94.f):0);
        if(right-width<origin.x || top+title+line+Px(10)>origin.y+area.y)return;
        auto& d=*ImGui::GetWindowDrawList();d.PushClipRect(origin,{origin.x+area.x,origin.y+area.y},true);
        d.AddRectFilled({right-width,top},{right,std::min(top+height,origin.y+area.y)},IM_COL32(20,26,34,220),Px(5));
        char fps[48];std::snprintf(fps,sizeof(fps),"%.0f FPS",1000./m.BasicMs());
        float left=right-width+Px(8),at=top+Px(4);
        d.AddText(head,title,{left,at},GpuInk,fps);at+=title+Px(2);
        auto row=[&](const char* label,const char* val){
            if(at+line>origin.y+area.y)return;
            d.AddText(cap,D::LineHeight(cap),{left,at},D::Muted,label);
            const float w=cap->CalcTextSizeA(D::LineHeight(cap),FLT_MAX,0,val).x;
            d.AddText(cap,D::LineHeight(cap),{right-Px(8)-w,at},D::Ink,val);at+=line;
        };
        row("Frame time",Value(m.BasicMs()).text);
        if(details){
            row("Renderer CPU",f?Value(f->RendererCpu()).text:"Pending");
            row("Timed GPU",f && f->gpu>=0?Value(f->gpu).text:"No sample");
            row("Physics",!f?"Pending":!f->running?StateName(*f):f->step>=0?Value(f->step,"%.3f ms").text:"No step");
            row("Draw calls",f?Value(double(f->draws),"%.0f").text:"Pending");
            row("Triangles",f?Value(double(f->triangles),"%.0f").text:"Pending");
            row("MSAA",f?Value(f->msaa,"%.0fx").text:"Pending");
        }
        d.PopClipRect();
    }
    void DrawPerformanceDiagnostics(const PerformanceMetrics& m)
    {
        auto* f=m.LatestTimed();if(!f)f=m.LatestDetailed();
        if(!f){ImGui::TextDisabled("Waiting for a frame sample…");return;}
        D::Label("Frame diagnostics",D::Type::PanelHeading);
        Rows("diagnostics",[&]{Metric("FPS",m.BasicMs()>0?1000./m.BasicMs():-1,"%.1f");Metric("Frame interval",f->interval);
            Metric("Renderer CPU",f->RendererCpu());Metric("Timed GPU",f->gpu);Metric("Editor UI",f->ui);
            Metric("Draw calls",double(f->draws),"%.0f");Metric("Submitted triangles",double(f->triangles),"%.0f");
            Metric("Cached thumbnails",double(f->thumbs),"%.0f");Metric("Available GPU memory",f->availableVram/1048576.,"%.1f MiB");});
    }
    bool DrawPerformanceProfiler(PerformanceMetrics& m,bool expanded)
    {
        const auto size=ImGui::GetContentRegionAvail();
        const bool compact=size.y<Px(300),narrow=size.x<Px(620);
        const auto ordinary = compact ? D::ButtonKind::Compact : D::ButtonKind::Secondary;
        auto button=[&](const char* title,bool enabled,D::ButtonKind kind,auto action){
            ImGui::BeginDisabled(!enabled);
            if(D::Button(title,kind,{0,compact?D::ButtonHeight(D::ButtonKind::Compact):0.f}))action();
            ImGui::EndDisabled();
        };
        ImGui::PushFont(D::Font(D::Type::Medium));
        button(m.Mode()==CaptureMode::Paused?"Resume":"Start",!m.Capturing(),D::ButtonKind::Primary,[&]{m.Start();});
        ImGui::SameLine();button("Pause",m.Capturing(),ordinary,[&]{m.Pause();});
        ImGui::SameLine();button("Stop",m.Mode()!=CaptureMode::Stopped,ordinary,[&]{m.Stop();});
        ImGui::SameLine();button("Clear",m.Count()>0,ordinary,[&]{m.Clear();});
        if(size.x>Px(520))ImGui::SameLine(std::max(ImGui::GetItemRectMax().x-ImGui::GetWindowPos().x+Px(12),size.x-Px(228)));
        else if(size.x>Px(390))ImGui::SameLine();
        if(!compact)ImGui::AlignTextToFramePadding();
        ImGui::TextColored(m.Capturing()?Color(0x85CFA4):Color(0xA6ADBC),"%s  %zu / %zu",m.Capturing()?"Live":m.Mode()==CaptureMode::Paused?"Paused":"Stopped",m.Count(),m.Capacity);
        ImGui::SameLine();
        const bool toggle=D::Button(expanded?"Restore":"Expand",ordinary);
        ImGui::PopFont();
        const PerformanceFrame* f=m.Count()?&m.At(m.Count()-1):nullptr;
        if(m.selection){
            size_t i=0;while(i<m.Count() && m.At(i).serial!=m.selection)++i;
            if(i<m.Count())f=&m.At(i);
            else m.selection=0;
        }
        // Live inspection follows one completed GPU frame when possible; locked frames never borrow other frames' timings.
        if(f && !m.selection && f->gpu<0) {
            for(size_t i=m.Count(),n=0;i && n<PassTiming::PoolCapacity;--i,++n){
                const auto& item=m.At(i-1);
                if(item.captureEpoch!=f->captureEpoch)break;
                if(item.gpu>=0){f=&item;break;}
            }
        }
        const char* labels[]={"FPS","Frame time","Timed GPU","Renderer CPU","Editor UI","Rolling P99"};
        double values[]={f && f->interval>0?1000./f->interval:-1,f?f->interval:-1,f?f->gpu:-1,f?f->RendererCpu():-1,f?f->ui:-1,m.P99()};
        if(ImGui::BeginTable("Summary",narrow?3:6,ImGuiTableFlags_SizingStretchSame)){
            for(int i=0;i<6;++i){
                ImGui::TableNextColumn();
                const auto at=ImGui::GetCursorScreenPos();
                const auto wide=ImGui::GetContentRegionAvail().x;
                const auto height=D::LineHeight(D::Font(D::Type::Caption))+D::LineHeight(D::Font(D::Type::PanelHeading))+Px(compact?5.f:12.f);
                ImGui::GetWindowDrawList()->AddRectFilled(at,{at.x+wide,at.y+height},IM_COL32(43,50,61,255),Px(4));
                ImGui::SetCursorScreenPos({at.x+Px(7),at.y+Px(compact?1.f:4.f)});
                D::Label(labels[i],D::Type::Caption,D::Muted);
                ImGui::SetCursorScreenPos({at.x+Px(7),at.y+D::LineHeight(D::Font(D::Type::Caption))+Px(compact?2.f:6.f)});
                D::Label(values[i]>=0?Value(values[i],i?"%.2f ms":"%.0f").text:"\xE2\x80\x94",
                    D::Type::PanelHeading,i==0||i==2?GpuInk:i==3?CpuInk:D::Ink);
                ImGui::Dummy({0,Px(compact?0.f:2.f)});
            }
            ImGui::EndTable();
        }
        ImGui::Separator();
        D::Label("Frame history",D::Type::Semibold);
        if(size.x>=Px(380))ImGui::SameLine();
        D::Label("Frame interval",D::Type::Caption,FrameInk);ImGui::SameLine();
        D::Label("Renderer CPU",D::Type::Caption,CpuInk);ImGui::SameLine();D::Label("Timed GPU",D::Type::Caption,GpuInk);
        Tooltip("Sum of individually timed GPU passes. Aggregate timings are excluded.");
        History(m,compact?Px(68):std::clamp(size.y*.28f,Px(92),Px(188)),f);
        const char* views[]={"CPU","GPU","Physics Performance","Resources"};
        for(int i=0;i<4;++i){
            if(i && (i!=2 || size.x>Px(335)))ImGui::SameLine();
            if(D::ContentTab(views[i],i==m.view))m.view=i;
        }
        if(f){
            ImGui::TextDisabled("Frame %llu",static_cast<unsigned long long>(f->serial));
            if(m.selection){ImGui::SameLine();if(D::Button("Latest",D::ButtonKind::Compact))m.selection=0;}
            const bool split=!compact && size.x>Px(840) && ImGui::BeginTable("Inspector and context",2,ImGuiTableFlags_SizingStretchProp);
            if(split){
                ImGui::TableSetupColumn("Sample",ImGuiTableColumnFlags_WidthStretch,1.8f);
                ImGui::TableSetupColumn("Capture context",ImGuiTableColumnFlags_WidthStretch,1.f);
                ImGui::TableNextColumn();D::Label(views[m.view],D::Type::PanelHeading);
            }
            DetailRows(*f,m.view);
            if(split){
                ImGui::TableNextColumn();D::Label("Capture context",D::Type::PanelHeading);
                Rows("Frame context",[&]{
                    Metric("Frame",double(f->serial),"%.0f");Metric("Effective MSAA",f->msaa,"%.0fx");
                    Metric("Swap interval",std::to_string(f->swap).c_str());
                    Metric("Frame limit",f->limit?Value(f->limit,"%.0f FPS").text:"Unlimited");
                    Metric("Manual limiter",ManualLimiterStatus(f->limit,f->swap,f->limiter,f->wait));
                    Metric("GPU sample frame",f->queryFrame?Value(double(f->queryFrame),"%.0f").text:"Unavailable");
                });
                ImGui::EndTable();
            }
        }else ImGui::TextWrapped("Start a capture to inspect frames.");
        return toggle;
    }
}
