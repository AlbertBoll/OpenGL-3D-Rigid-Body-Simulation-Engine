#pragma once
#include <imgui/imgui.h>
#include <string_view>
#include <array>
#include <optional>

namespace GEngine::EditorCore::Design
{
    enum class Icon { Brand, Folder, Open, Recent, Plus, Search, Back, Forward, Up, Grid,
        Geometry, Models, Materials, Textures, Environments, Lights, Physics, Scenes,
        Transform, Camera, Settings, Display, Save, Undo, Redo, Play, Pause, Stop, Reset, Check, Filter, Sort, Rotate, Scale, Sun, Spotlight, Select, Maximize, Visibility, Hidden, Snapping, Gizmos };
    inline constexpr float PanelInset=7, RowHeight=25, TreeIndent=14, ComponentGap=4;
    inline constexpr float WorldSectionPadding=8, WorldSubgroupGap=11;
    inline constexpr float HeaderHeight=27, ToolHeight=27, IconSize=17, LabelFraction=.41f;
    inline constexpr float OverlayInset=8, OverlayPadding=3, OverlayGap=2, OverlayRounding=3;
    inline constexpr float OverlayOpacity=.88f;
    struct Palette {
        ImU32 window, panel, input, header, hover, line, ink, muted, disabled, selection, active, running, folder;
    };
    constexpr ImU32 PackedColor(unsigned rgb) {
        return IM_COL32((rgb>>16)&255,(rgb>>8)&255,rgb&255,255);
    }
    inline constexpr Palette Neutral{PackedColor(0x1B1B1D),PackedColor(0x242426),PackedColor(0x171719),PackedColor(0x303032),
        PackedColor(0x3A3A3D),PackedColor(0x38383B),PackedColor(0xE2E2E2),PackedColor(0xA0A0A0),PackedColor(0x666669),PackedColor(0xD5AE77),
        PackedColor(0xB99258),PackedColor(0x79BE89),PackedColor(0xB6A68D)};
    inline constexpr Palette Legacy{PackedColor(0x181B21),PackedColor(0x242830),PackedColor(0x171B21),PackedColor(0x303640),
        PackedColor(0x3B495A),PackedColor(0x39404C),PackedColor(0xEBEEF4),PackedColor(0xA6B1C1),PackedColor(0x737C8A),PackedColor(0xD9B45B),
        PackedColor(0x487FBD),PackedColor(0x79BE89),PackedColor(0xD9AB60)};
    inline Palette palette=Legacy;
    inline const ImU32 &Window=palette.window, &Panel=palette.panel, &Control=palette.header,
        &Accent=palette.active, &Gold=palette.selection, &Ink=palette.ink, &Muted=palette.muted, &Line=palette.line;
    void SetLegacyTheme(bool legacy);
    void Subheading(const char* text);
    void WorldSubheading(const char* text);
    enum class Type { Body, Medium, Semibold, PanelHeading, Caption, BrowserProduct, BrowserPage,
        Medium18, BrowserNavigation=Medium18, BrowserTemplate, BrowserBody, BrowserLabel, BrowserPrimary, BrowserDetail, Count };
    inline constexpr std::array ScalePercentages{75,80,85,90,100,110,115,125,150,175,200};
    inline constexpr int DefaultScalePercent=100;
    bool InstallFonts(int percent);
    bool RefreshFonts(int percent);
    float DisplayScale();
    bool Installed();
    bool AppearanceMenu();
    // Pair with the native EndMainMenuBar, EndMenu and EndPopup, respectively.
    bool BeginMainMenuBar();
    bool BeginMenu(const char* label, std::optional<Icon> icon={}, bool enabled=true);
    bool BeginToolPopup(const char* name);
    void EndToolPopup();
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
    enum class ButtonKind { Primary, Secondary, Toolbar, Toggle, Transport, Destructive, Compact, Overlay };
    bool Button(const char* label, ButtonKind kind=ButtonKind::Secondary, ImVec2 size={}, bool selected=false);
    bool Action(const char* label, Icon, ButtonKind kind=ButtonKind::Secondary, bool iconOnly=false, bool selected=false, float minHeight=0);
    bool AxisButton(const char* label, ImVec2 size);
    float ButtonHeight(ButtonKind kind);
    ImVec2 ActionSize(const char* label, ButtonKind kind, bool iconOnly=false, float minHeight=0);
    void CenteredLabel(ImDrawList&, ImVec2 min, ImVec2 max, const char* text, ImFont*, float fontSize, ImU32 color);
    void AxisMarker(ImDrawList&, ImVec2 center, const char* text, ImU32 color);
    void GizmoValueLabel(ImDrawList&, ImVec2 anchor, const char* text, ImVec2 viewMin, ImVec2 viewMax);
    bool Section(const char* title, Icon, bool open=false, const char* stableId=nullptr, bool* remove=nullptr);
    bool WorldSection(const char* title, Icon icon, bool open=false);
    void Header(const char* title, const char* subtitle, Icon);
    void FolderArt(ImDrawList&, ImVec2 min, ImVec2 max, Icon category);
    void SandboxArt(ImDrawList&, ImVec2 min, ImVec2 max);
    void EmptyState(const char* title, const char* detail, Icon);
    void TextClipped(ImDrawList&, ImVec2 min, ImVec2 max, const char*, ImFont*, ImU32);
}
