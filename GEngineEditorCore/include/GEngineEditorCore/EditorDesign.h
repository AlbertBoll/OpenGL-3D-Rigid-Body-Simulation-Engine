#pragma once
#include <imgui/imgui.h>
#include <string_view>
#include <array>
#include <optional>

namespace GEngine::EditorCore::Design
{
    enum class Icon { Brand, Folder, Open, Recent, Plus, Search, Back, Forward, Up, Grid,
        Geometry, Models, Materials, Textures, Environments, Lights, Physics, Scenes,
        Transform, Camera, Settings, Display, Save, Undo, Redo, Play, Pause, Stop, Reset, Check, Filter, Sort, Rotate, Scale, Sun, Spotlight };
    inline constexpr float PanelInset=12, RowHeight=30, TreeIndent=18, ComponentGap=10;
    inline constexpr ImU32 Window=IM_COL32(24,27,33,255), Panel=IM_COL32(36,40,48,255),
        Control=IM_COL32(48,54,64,255), Accent=IM_COL32(72,127,189,255), Gold=IM_COL32(217,180,91,255),
        Ink=IM_COL32(235,238,244,255), Muted=IM_COL32(166,177,193,255), Line=IM_COL32(57,64,76,255);
    enum class Type { Body, Medium, Semibold, PanelHeading, Caption, BrowserProduct, BrowserPage,
        Medium18, BrowserNavigation=Medium18, BrowserTemplate, BrowserBody, BrowserLabel, BrowserPrimary, BrowserDetail, Count };
    inline constexpr std::array ScalePercentages{100,110,115,125,150,175,200};
    inline constexpr int DefaultScalePercent=115;
    bool InstallFonts(int percent);
    bool RefreshFonts(int percent);
    float DisplayScale();
    bool Installed();
    bool AppearanceMenu();
    // Pair with the native EndMainMenuBar, EndMenu and EndPopup, respectively.
    bool BeginMainMenuBar();
    bool BeginMenu(const char* label, std::optional<Icon> icon={}, bool enabled=true);
    bool BeginMenuPopup(const char* name=nullptr);
    bool MenuItem(const char* label, const char* shortcut=nullptr, bool checked=false, bool enabled=true,
                  std::optional<Icon> icon={});
    bool MenuItem(const char* label, const char* shortcut, bool* checked, bool enabled=true);
    void MenuSeparator();
    bool ContentTab(const char* label,bool selected);
    void ApplyStyle(ImGuiStyle&);
    ImFont* Font(Type=Type::Body);
    float LineHeight(ImFont*);
    void ObserveText(ImFont*,const char*);
    void Label(const char*, Type=Type::Semibold, ImU32 color=Ink);
    void Glyph(ImDrawList&, Icon, ImVec2 center, float size, ImU32 color);
    enum class ButtonKind { Primary, Secondary, Toolbar, Toggle, Transport, Destructive, Compact };
    bool Button(const char* label, ButtonKind kind=ButtonKind::Secondary, ImVec2 size={}, bool selected=false);
    bool Action(const char* label, Icon, ButtonKind kind=ButtonKind::Secondary, bool iconOnly=false, bool selected=false, float minHeight=0);
    bool AxisButton(const char* label, ImVec2 size);
    float ButtonHeight(ButtonKind kind);
    ImVec2 ActionSize(const char* label, ButtonKind kind, bool iconOnly=false, float minHeight=0);
    void CenteredLabel(ImDrawList&, ImVec2 min, ImVec2 max, const char* text, ImFont*, float fontSize, ImU32 color);
    void AxisMarker(ImDrawList&, ImVec2 center, const char* text, ImU32 color);
    void GizmoValueLabel(ImDrawList&, ImVec2 anchor, const char* text, ImVec2 viewMin, ImVec2 viewMax);
    bool Section(const char* title, Icon, bool open=false, const char* stableId=nullptr, bool* remove=nullptr);
    void Header(const char* title, const char* subtitle, Icon);
    void FolderArt(ImDrawList&, ImVec2 min, ImVec2 max, Icon category);
    void SandboxArt(ImDrawList&, ImVec2 min, ImVec2 max);
    void EmptyState(const char* title, const char* detail, Icon);
    void TextClipped(ImDrawList&, ImVec2 min, ImVec2 max, const char*, ImFont*, ImU32);
}
