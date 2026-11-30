#define NOMINMAX
#include "GEngineEditorCore/EditorDesign.h"
#include "Core/Utf8Path.h"
#include "GEngineEditorCore/EditorWidgets.h"
#include "Core/RuntimeAssets.h"
#include <imgui/imgui_internal.h>
#include <imgui/imgui_impl_opengl3.h>
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <vector>

namespace GEngine::EditorCore::Design
{
    namespace
    {
        enum Face { RegularFace, MediumFace, SemiboldFace, ChineseFace };
        struct TextStyle { Face face; int em; };
        // Inter's hhea line box is 2478 units per 2048 em. ImGui 1.88's stb
        // backend accepts a line-box height, whereas the design sizes are em pixels.
        constexpr std::array<TextStyle,size_t(Type::Count)> styles{{
            {RegularFace,15},{MediumFace,15},{SemiboldFace,15},{SemiboldFace,16},{RegularFace,13},
            {SemiboldFace,32},{SemiboldFace,28},{MediumFace,18},{SemiboldFace,20},
            {RegularFace,16},{MediumFace,16},{SemiboldFace,17},{RegularFace,14}
        }};
        constexpr std::array assets{"Inter-Regular.ttf","Inter-Medium.ttf","Inter-SemiBold.ttf","NotoSansSC-Regular.otf"};
        constexpr ImWchar latin[]{0x20,0x2ff,0x370,0x52f,0x1e00,0x1eff,0x2000,0x206f,0x2190,0x2199,0};
        std::array<std::vector<char>,assets.size()> bytes;
        std::array<ImFont*,styles.size()> fonts{};
        ImFontGlyphRangesBuilder extraChinese;
        ImVector<ImWchar> commonRanges,extraRanges;
        float lastDensity{};
        float lastFramebufferScale{1};
        bool installed{}, pendingGlyphs{};
        double glyphDue{};

        bool IsCjk(unsigned c)
        {
            return (c>=0x2e80 && c<=0x9fff) || (c>=0xf900 && c<=0xfaff) || (c>=0xff00 && c<=0xffef);
        }
        void ShareChinese(ImFont& from,ImFont& to)
        {
            // Equal-size Inter faces have the same baseline. Reuse Noto's exact
            // glyph rectangles in the atlas; a weight change needs no extra bitmap.
            for(const auto& g:from.Glyphs) if(IsCjk(g.Codepoint) && !to.FindGlyphNoFallback(ImWchar(g.Codepoint))) {
                to.AddGlyph(nullptr,ImWchar(g.Codepoint),g.X0,g.Y0,g.X1,g.Y1,g.U0,g.V0,g.U1,g.V1,g.AdvanceX);
            }
            to.BuildLookupTable();
        }
        ImFont* AddFace(Face face,int em,float density,const ImWchar* range,bool merge)
        {
            ImFontConfig config;
            config.FontDataOwnedByAtlas=false;
            config.OversampleH=face==ChineseFace?1:2;
            config.OversampleV=1;
            config.MergeMode=merge;
            const float lineBox=face==ChineseFace?1.448f:2478.f/2048.f;
            return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(bytes[face].data(),int(bytes[face].size()),
                std::round(em*density*lineBox),&config,range);
        }
    }

    bool InstallFonts(int percent)
    {
        for(size_t i=0;i<assets.size();++i) {
            auto path=RuntimeAssets::TryFile(std::string("Fonts/Editor/")+assets[i]);
            if(!path)return false;
            std::ifstream file(PathFromUtf8(*path),std::ios::binary|std::ios::ate);
            const auto length=file.tellg();
            if(!file || length<=0 || length>32*1024*1024)return false;
            bytes[i].resize(size_t(length));file.seekg(0);
            if(!file.read(bytes[i].data(),length))return false;
        }
        installed=true;
        lastDensity=0;
        return RefreshFonts(percent);
    }
    bool Installed(){return installed;}
    bool AppearanceMenu()
    {
        if(!BeginMenu("Preferences",Icon::Settings))return false;
        const bool clicked=MenuItem("Appearance",nullptr,false,true,Icon::Display);
        ImGui::EndMenu();return clicked;
    }
    ImFont* Font(Type role){return fonts[size_t(role)];}
    float LineHeight(ImFont* font){return font->FontSize*font->Scale;}

    void ObserveText(ImFont* font,const char* text)
    {
        for(auto p=text;*p;) {
            if(static_cast<unsigned char>(*p)<0x80){++p;continue;}
            unsigned c{};
            const int count=ImTextCharFromUtf8(&c,p,nullptr);
            if(count<=0)break;
            p+=count;
            if(!IsCjk(c) || font->FindGlyphNoFallback(ImWchar(c)) || extraChinese.GetBit(c))continue;
            extraChinese.AddChar(ImWchar(c));pendingGlyphs=true;
            glyphDue=ImGui::GetTime()+.12;
        }
    }
    float DisplayScale()
    {
        auto* viewport=ImGui::GetMainViewport();
        auto hwnd=static_cast<HWND>(viewport->PlatformHandleRaw);
        const float dpi=hwnd?float(GetDpiForWindow(hwnd))/96.f:viewport->DpiScale;
        return dpi>0?dpi:1.f;
    }
    bool RefreshFonts(int percent)
    {
        auto& io=ImGui::GetIO();
        auto& atlas=*io.Fonts;
        const float density=DisplayScale()*float(percent)/100.f;
        const float framebuffer=io.DisplayFramebufferScale.x>0?io.DisplayFramebufferScale.x:1.f;
        // Win32 per-monitor aware SDL normally reports drawable and client in the
        // same units. A denser drawable scales positions at submission exactly once.
        Scale=density/framebuffer;
        if(density==lastDensity && (!pendingGlyphs || ImGui::GetTime()<glyphDue)) {
            if(lastFramebufferScale!=framebuffer)for(auto* font:fonts)font->Scale=1.f/framebuffer;
            lastFramebufferScale=framebuffer;
            if(atlas.TexID && atlas.TexPixelsRGBA32)atlas.ClearTexData();
            return true;
        }
        const bool hasTexture=atlas.TexID!=nullptr;
        if(hasTexture)ImGui_ImplOpenGL3_DestroyFontsTexture();
        io.FontDefault=nullptr;
        atlas.Clear();
        atlas.Flags|=ImFontAtlasFlags_NoPowerOfTwoHeight;
        ImFontGlyphRangesBuilder common=extraChinese;
        common.AddRanges(atlas.GetGlyphRangesChineseSimplifiedCommon());
        commonRanges.clear();extraRanges.clear();
        common.BuildRanges(&commonRanges);extraChinese.BuildRanges(&extraRanges);
        for(size_t i=0;i<styles.size();++i) {
            const auto [face,em]=styles[i];
            auto* font=AddFace(face,em,density,latin,false);
            if(!font)return false;
            fonts[i]=font; font->Scale=1.f/framebuffer;
            const bool ordinary=i==size_t(Type::Body) || i==size_t(Type::BrowserBody);
            const bool shared=(em==15 || em==16) && !ordinary;
            if(ordinary || (!shared && extraRanges.Size>1))
                if(!AddFace(ChineseFace,em,density,ordinary?commonRanges.Data:extraRanges.Data,true))return false;
        }
        if(!atlas.Build())return false;
        for(size_t i=0;i<styles.size();++i) {
            auto* source=styles[i].em==15?Font(Type::Body):styles[i].em==16?Font(Type::BrowserBody):nullptr;
            if(source && source!=fonts[i])ShareChinese(*source,*fonts[i]);
        }
        io.FontDefault=Font(Type::Body);
        if(hasTexture && !ImGui_ImplOpenGL3_CreateFontsTexture())return false;
        lastDensity=density;lastFramebufferScale=framebuffer;pendingGlyphs=false;
        return true;
    }
    void ApplyStyle(ImGuiStyle& s)
    {
        s.WindowPadding={PanelInset,PanelInset};s.FramePadding={7,5};s.ItemSpacing={7,4};s.ItemInnerSpacing={5,3};
        s.CellPadding={3,2};s.ScrollbarSize=9;s.GrabMinSize=7;s.IndentSpacing=TreeIndent;
        s.WindowRounding=0;s.ChildRounding=4;s.FrameRounding=4;s.PopupRounding=5;s.TabRounding=3;
        s.WindowBorderSize=0;s.ChildBorderSize=0;s.FrameBorderSize=0;s.PopupBorderSize=1;
        s.WindowMinSize={128,72};s.DisabledAlpha=.44f;
        auto& c=s.Colors;
        c[ImGuiCol_WindowBg]=Color(0x20242B);c[ImGuiCol_ChildBg]=Color(0x20242B);c[ImGuiCol_PopupBg]=Color(0x242830);
        c[ImGuiCol_Text]=Color(0xEBEEF4);c[ImGuiCol_TextDisabled]=Color(0xA1ADBD);
        c[ImGuiCol_TitleBg]=c[ImGuiCol_MenuBarBg]=Color(0x181B21);c[ImGuiCol_TitleBgActive]=Color(0x272D36);
        c[ImGuiCol_DockingEmptyBg]=Color(0x181B21);c[ImGuiCol_Border]=c[ImGuiCol_Separator]=Color(0x343B46);
        c[ImGuiCol_FrameBg]=Color(0x171B21);c[ImGuiCol_FrameBgHovered]=Color(0x293341);c[ImGuiCol_FrameBgActive]=Color(0x344659);
        c[ImGuiCol_Button]=c[ImGuiCol_Header]=Color(0x303640);c[ImGuiCol_ButtonHovered]=c[ImGuiCol_HeaderHovered]=Color(0x3B495A);
        c[ImGuiCol_ButtonActive]=c[ImGuiCol_HeaderActive]=Color(0x365C83);
        c[ImGuiCol_Tab]=c[ImGuiCol_TabUnfocused]=Color(0x22272E);
        c[ImGuiCol_TabActive]=c[ImGuiCol_TabUnfocusedActive]=Color(0x363F4D);c[ImGuiCol_TabHovered]=Color(0x405573);
        c[ImGuiCol_ResizeGrip]=Color(0x465061,.25f);c[ImGuiCol_ScrollbarBg]=Color(0x1B1E24);
        c[ImGuiCol_ScrollbarGrab]=Color(0x444D59);c[ImGuiCol_CheckMark]=c[ImGuiCol_SliderGrab]=Color(0x77ABE2);
        c[ImGuiCol_DragDropTarget]=Color(0xD9B45B);c[ImGuiCol_NavHighlight]=Color(0x6498D2);
    }
    void Label(const char* text,Type role,ImU32 color)
    {
        ObserveText(Font(role),text);
        ImGui::PushFont(Font(role));ImGui::PushStyleColor(ImGuiCol_Text,color);ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();ImGui::PopFont();
    }
    void Glyph(ImDrawList& d,Icon icon,ImVec2 center,float size,ImU32 tint)
    {
        const float u=size/20.f,w=std::max(1.f,u*1.55f);
        auto p=[&](float x,float y){return ImVec2(center.x+(x-10)*u,center.y+(y-10)*u);};
        auto line=[&](float x,float y,float X,float Y){d.AddLine(p(x,y),p(X,Y),tint,w);};
        auto rect=[&](float x,float y,float X,float Y){d.AddRect(p(x,y),p(X,Y),tint,u*2,0,w);};
        auto circle=[&](float x,float y,float r){d.AddCircle(p(x,y),r*u,tint,20,w);};
        auto path=[&](std::initializer_list<ImVec2> pts,bool closed=false){
            for(auto v:pts)d.PathLineTo(p(v.x,v.y));d.PathStroke(tint,closed?ImDrawFlags_Closed:0,w);
        };
        switch(icon) {
        case Icon::Brand:case Icon::Geometry:
            path({{10,1.6f},{17.5f,6},{17.5f,14},{10,18.4f},{2.5f,14},{2.5f,6}},true);
            path({{2.8f,6},{10,10.2f},{17.2f,6}});line(10,10,10,18);break;
        case Icon::Folder:case Icon::Open:
            path({{2,15.7f},{2,5},{6.4f,5},{8.4f,7},{17.5f,7},{17.5f,9}});path({{2,16},{4,9},{19,9},{16,16}},true);break;
        case Icon::Recent:circle(10,10,7.3f);path({{10,5},{10,10},{13.8f,12}});break;
        case Icon::Plus:line(4,10,16,10);line(10,4,10,16);break;
        case Icon::Search:circle(8.4f,8.4f,5.3f);line(12,12,17,17);break;
        case Icon::Back:case Icon::Forward:{float m=icon==Icon::Forward?1.f:-1.f;line(10-6*m,10,10+6*m,10);
            path({{10,4},{10+6*m,10},{10,16}});break;}
        case Icon::Up:path({{4,10},{10,4},{16,10}});line(10,4,10,17);break;
        case Icon::Models:rect(2,5,9,12);rect(11,2,18,9);rect(11,11,18,18);break;
        case Icon::Grid:rect(3,3,8,8);rect(12,3,17,8);rect(3,12,8,17);rect(12,12,17,17);break;
        case Icon::Materials:path({{2,7},{10,3},{18,7},{10,11}},true);path({{2,11},{10,15},{18,11}});path({{4,15},{10,18},{16,15}});break;
        case Icon::Textures:rect(2,3,18,17);circle(6.5f,7,1.1f);path({{3,15},{8,10},{11,13},{14,9},{18,14}});break;
        case Icon::Environments:path({{2,16.5f},{7.4f,6},{10,10.5f},{13.3f,3.5f},{18.5f,16.5f}},true);break;
        case Icon::Sun:
            circle(10,10,4);for(int i=0;i<8;++i){const float a=.78539816f*i,x=std::cos(a),y=std::sin(a);
                line(10+6*x,10+6*y,10+9*x,10+9*y);}break;
        case Icon::Spotlight:
            path({{3,8},{8,3},{14,9},{9,14}},true);path({{9,14},{13,16},{17,12},{14,9}});
            line(12,17,14,19);line(16,15,19,17);line(17,11,19,12);break;
        case Icon::Lights:circle(10,8,5.5f);line(7.5f,14,12.5f,14);line(8,17,12,17);break;
        case Icon::Physics:for(int a:{-1,1}){for(int i=0;i<=32;++i){float t=i*6.283185f/32,c=std::cos(t),s=std::sin(t);
            d.PathLineTo(p(10+5*c-2.7f*a*s,10+6*a*c+2.2f*s));}d.PathStroke(tint,ImDrawFlags_Closed,w);}break;
        case Icon::Scenes:rect(2,5,18,17);line(2,9,18,9);line(5,9,8,5);line(11,9,14,5);break;
        case Icon::Transform:line(2,10,18,10);line(10,2,10,18);path({{7,5},{10,2},{13,5}});
            path({{15,7},{18,10},{15,13}});path({{5,7},{2,10},{5,13}});path({{7,15},{10,18},{13,15}});break;
        case Icon::Rotate:
            d.PathArcTo(p(10,10),7*u,-2.7f,2.05f,20);d.PathStroke(tint,0,w);
            path({{2,6},{4,2},{7,6}});break;
        case Icon::Scale:
            rect(2,12,8,18);rect(12,2,18,8);line(7,13,13,7);break;
        case Icon::Camera:rect(2,5,14,15);path({{14,8},{18,5},{18,15},{14,12}});break;
        case Icon::Display:rect(2,3,18,14);line(10,14,10,17);line(6,17,14,17);break;
        case Icon::Save:path({{3,3},{13,3},{17,7},{17,17},{3,17}},true);rect(6,10,14,17);line(6,3,6,7);line(6,7,12,7);break;
        case Icon::Undo:case Icon::Redo:{float f=icon==Icon::Redo?-1.f:1.f;
            path({{10-2*f,3},{10-7*f,8},{10-2*f,12}});d.PathLineTo(p(10-7*f,8));d.PathBezierCubicCurveTo(p(10+4*f,5),p(10+8*f,10),p(10+6*f,16));d.PathStroke(tint,0,w);break;}
        case Icon::Play:d.AddTriangleFilled(p(5,3),p(17,10),p(5,17),tint);break;
        case Icon::Pause:line(7,4,7,16);line(13,4,13,16);break;
        case Icon::Stop:d.AddRectFilled(p(4,4),p(16,16),tint,u);break;
        case Icon::Reset:d.PathArcTo(p(10,10),6.6f*u,-1.f,4.45f,18);d.PathStroke(tint,0,w);path({{10,2},{15,3},{15,7}});break;
        case Icon::Check:path({{3,10},{8,15},{17,5}});break;
        case Icon::Filter:path({{2,4},{18,4},{12,10},{12,15},{8,17},{8,10}},true);break;
        case Icon::Sort:line(3,5,17,5);line(3,10,13,10);line(3,15,9,15);break;
        case Icon::Settings:circle(10,10,5.7f);circle(10,10,2);for(int i=0;i<8;++i){float a=i*.785398f;
            line(10+6*std::cos(a),10+6*std::sin(a),10+8*std::cos(a),10+8*std::sin(a));}break;
        }
    }
    namespace
    {
        // Atlas bounds use the same baseline, glyph advances and scale as ImFont::RenderText.
        ImRect InkBounds(ImFont* font, float size, const char* text, const char* end)
        {
            ImRect ink(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
            const float scale = size / font->FontSize;
            float pen = 0;
            while (text < end) {
                unsigned code = static_cast<unsigned char>(*text);
                if (code < 128) ++text;
                else {
                    const int consumed = ImTextCharFromUtf8(&code, text, end);
                    if (!consumed) break;
                    text += consumed;
                }
                const auto* glyph = font->FindGlyph(ImWchar(code));
                if (!glyph) continue;
                if (glyph->Visible) {
                    ink.Add({pen + glyph->X0 * scale, glyph->Y0 * scale});
                    ink.Add({pen + glyph->X1 * scale, glyph->Y1 * scale});
                }
                pen += glyph->AdvanceX * scale;
            }
            return ink.IsInverted() ? ImRect(0, 0, pen, size) : ink;
        }

        void DrawInk(ImDrawList& draw, const ImRect& box, const ImRect& ink, const char* text,
                     const char* end, ImFont* font, float size, ImU32 color)
        {
            const auto center = box.GetCenter(), inkCenter = ink.GetCenter();
            const ImVec2 pen{std::round(center.x - inkCenter.x), std::round(center.y - inkCenter.y)};
            const ImVec4 clip{box.Min.x, box.Min.y, box.Max.x, box.Max.y};
            draw.AddText(font, size, pen, color, text, end, 0, &clip);
        }

        constexpr float Radius = 4.5f, Edge = 1.f, HorizontalPadding = 11.f;
        struct ButtonPalette { unsigned top, bottom, border; };
        constexpr ButtonPalette neutral{0x414A57,0x303843,0x596470}, tool{0x373E49,0x2E353F,0x4A5563},
            blue{0x487DAC,0x35618A,0x6091BA}, choice{0x3E6D98,0x315575,0x608AB0},
            danger{0x734B51,0x573B42,0x8D626A}, inactive{0x2F343D,0x292E36,0x404650};

        ImU32 Paint(unsigned rgb, float light, float alpha)
        {
            auto color = Color(rgb, alpha);
            color.x = std::clamp(color.x + light, 0.f, 1.f);
            color.y = std::clamp(color.y + light, 0.f, 1.f);
            color.z = std::clamp(color.z + light, 0.f, 1.f);
            return ImGui::ColorConvertFloat4ToU32(color);
        }

        void ButtonFace(ImDrawList& draw, const ImRect& box, ButtonKind kind, bool selected,
                        bool emphasized, bool disabled, bool hovered, bool pressed, float alpha)
        {
            const bool light = kind == ButtonKind::Toolbar || kind == ButtonKind::Compact || kind == ButtonKind::Toggle;
            const auto face = disabled ? inactive : selected ? choice : emphasized ? blue :
                kind == ButtonKind::Destructive ? danger : light ? tool : neutral;
            const float radius = Px(light ? 3.5f : Radius), edge = Px(Edge);
            const float lift = hovered && !disabled ? .045f : 0.f;
            const ImU32 top = Paint(pressed ? face.bottom : face.top, pressed ? -.04f : lift, alpha);
            const ImU32 bottom = Paint(pressed ? face.top : face.bottom, pressed ? -.02f : lift, alpha);
            if (!disabled && !pressed && !light)
                draw.AddRectFilled({box.Min.x, box.Min.y + edge}, {box.Max.x, box.Max.y + edge},
                                   Paint(0x0B0E13, 0, alpha * .48f), radius);
            const int first = draw.VtxBuffer.Size;
            draw.AddRectFilled(box.Min, box.Max, top, radius);
            ImGui::ShadeVertsLinearColorGradientKeepAlpha(&draw, first, draw.VtxBuffer.Size,
                box.Min, {box.Min.x, box.Max.y}, top, bottom);
            draw.AddRect(box.Min, box.Max, Paint(face.border, pressed ? -.045f : lift * 1.6f, alpha), radius, 0, edge);
            if (!disabled && box.GetWidth() > 2 * radius) {
                const float left = box.Min.x + radius, right = box.Max.x - radius;
                draw.AddLine({left, box.Min.y + edge}, {right, box.Min.y + edge},
                    Paint(pressed ? 0x0A0C10 : 0xDBEAFF, 0, alpha * (pressed ? .54f : light ? .10f : .19f)), edge);
                draw.AddLine({left, box.Max.y - edge}, {right, box.Max.y - edge},
                    Paint(pressed ? 0xCCD9EB : 0x10141B, 0, alpha * (pressed ? .13f : .4f)), edge);
            }
        }

        struct ButtonContent
        {
            ImFont* font;
            float fontSize;
            const char* end;
            ImRect ink;
            float glyph, gap, contentWidth;
            ImVec2 size;
        };

        ButtonContent MeasureButton(const char* label, ButtonKind kind, bool withIcon, bool iconOnly, float minHeight)
        {
            auto* font = ImGui::GetFont();
            float fontSize = ImGui::GetFontSize();
            if (Installed() && font == Font(Type::Body)) {
                font = Font(kind == ButtonKind::Primary ? Type::Semibold : Type::Medium);
                fontSize = LineHeight(font);
            }
            const char* end = ImGui::FindRenderedTextEnd(label);
            const ImRect ink = iconOnly ? ImRect(0,0,0,0) : InkBounds(font, fontSize, label, end);
            const bool compact = kind == ButtonKind::Compact;
            const float glyph = withIcon ? Px(minHeight >= 36 ? 18.f : 15.f) : 0.f;
            const float gap = withIcon && !iconOnly ? Px(5) : 0.f;
            const float contentWidth = glyph + gap + ink.GetWidth();
            const float height = std::max({ButtonHeight(kind), Px(minHeight), fontSize + Px(compact ? 2.f : 6.f)});
            const float padding = Px(compact ? 6.f : kind == ButtonKind::Toolbar ? 7.f : HorizontalPadding);
            const float width = iconOnly ? height : std::ceil(contentWidth + 2 * padding);
            return {font,fontSize,end,ink,glyph,gap,contentWidth,{width,height}};
        }

        bool ButtonItem(const char* label, ButtonKind kind, ImVec2 requested, const Icon* icon,
                        bool iconOnly, bool selected, bool axis, float minHeight)
        {
            auto* window = ImGui::GetCurrentWindow();
            if (window->SkipItems) return false;
            auto& ctx = *ImGui::GetCurrentContext();
            const auto [font,fontSize,end,ink,glyph,gap,contentWidth,natural] =
                MeasureButton(label,kind,icon!=nullptr,iconOnly,minHeight);
            const auto size = ImGui::CalcItemSize(requested,natural.x,natural.y);
            const auto pos = window->DC.CursorPos;
            const ImRect box(pos, {pos.x + size.x, pos.y + size.y});
            const ImGuiID id = window->GetID(label);
            ImGui::ItemSize(size, ctx.Style.FramePadding.y);
            if (!ImGui::ItemAdd(box, id)) return false;
            const auto flags = (ctx.LastItemData.InFlags & ImGuiItemFlags_ButtonRepeat) ? ImGuiButtonFlags_Repeat : 0;
            bool hovered{}, held{};
            const bool hit = ImGui::ButtonBehavior(box, id, &hovered, &held, flags);
            const bool disabled = (ctx.LastItemData.InFlags & ImGuiItemFlags_Disabled) != 0;
            const bool pressed = !disabled && held && (hovered || ctx.ActiveIdSource == ImGuiInputSource_Nav);
            auto& draw = *window->DrawList;
            // ImGui has already multiplied Style.Alpha for BeginDisabled. Our disabled palette
            // supplies that contrast itself, while retaining any enclosing window fade.
            const float alpha = disabled && ctx.Style.DisabledAlpha > 0 ?
                std::min(1.f,ctx.Style.Alpha / ctx.Style.DisabledAlpha) : ctx.Style.Alpha;
            if (axis) {
                const auto color = ImGui::GetColorU32(pressed ? ImGuiCol_ButtonActive : hovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button);
                draw.AddRectFilled(box.Min, box.Max, color, Px(3));
            } else {
                const bool emphasized = kind == ButtonKind::Primary || (kind == ButtonKind::Transport && icon && *icon == Icon::Play);
                ButtonFace(draw, box, kind, selected, emphasized, disabled, hovered, pressed, alpha);
            }
            const ImU32 tint = disabled ? Paint(0x909AA8, 0, alpha) : ImGui::GetColorU32(ImGuiCol_Text);
            if (icon) {
                const float x = iconOnly ? box.GetCenter().x : box.GetCenter().x - contentWidth * .5f + glyph * .5f;
                Glyph(draw, *icon, {x, box.GetCenter().y}, glyph, tint);
            }
            if (!iconOnly) {
                ImRect labelBox = box;
                labelBox.Min.x += glyph + gap;
                DrawInk(draw, labelBox, ink, label, end, font, fontSize, tint);
            }
            if (!disabled) {
                ImRect focus = box;
                focus.Expand(Px(1.5f));
                ImGui::RenderNavHighlight(focus, id, ImGuiNavHighlightFlags_TypeThin);
            }
            if (iconOnly) Tooltip(label);
            return hit;
        }
    }

    namespace
    {
        constexpr float MenuBarHeight = 35, MenuTabHeight = 31, MenuRowHeight = 34;
        constexpr float MenuInset = 7, MenuPadding = 12, MenuIcon = 17, MenuIconGap = 10;
        constexpr float MenuColumnGap = 10, MenuTabPadding = 15;
        constexpr ButtonPalette menuNormal{0x39424D,0x2B323C,0x515C69},
            menuHover{0x52687F,0x3F5165,0x8195AA}, menuOpen{0x314457,0x3E5369,0x657C93},
            menuPressed{0x25374A,0x34495D,0x526B83}, menuDisabled{0x2D333B,0x282D34,0x414951};

        float MenuRowSpacing(float logicalHeight)
        {
            return std::max(0.f, std::round(Px(logicalHeight)) - ImGui::GetFontSize());
        }

        ImVec2 MenuBarPadding()
        {
            return {ImGui::GetStyle().FramePadding.x, std::ceil(MenuRowSpacing(MenuBarHeight) * .5f)};
        }

        struct MenuPopupStyle
        {
            MenuPopupStyle()
            {
                // Selectable extends its hit box by half the item spacing. Leave a
                // real gutter around that entire box, including the first and last rows.
                const float inset = Px(MenuInset);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {inset + std::floor(Px(MenuColumnGap) * .5f),
                    inset + std::floor(MenuRowSpacing(MenuRowHeight) * .5f)});
                ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, Px(Radius));
                ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, Px(Edge));
                ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, Px(Edge));
                ImGui::PushStyleColor(ImGuiCol_PopupBg, Color(0x252C34));
                ImGui::PushStyleColor(ImGuiCol_Border, Color(0x4A5663));
            }
            ~MenuPopupStyle() { ImGui::PopStyleColor(2); ImGui::PopStyleVar(4); }
        };

        void MenuFace(ImDrawList& draw, const ImRect& box, bool tab, bool disabled,
                      bool hover, bool held, bool opened, bool focus, float alpha)
        {
            if(tab){
                if(disabled || !(hover || held || opened || focus))return;
                draw.AddRectFilled(box.Min,box.Max,Paint(held?0x354656:opened?0x344557:0x303C49,0,alpha),Px(Radius));
                if(focus)draw.AddRect(box.Min,box.Max,Paint(0x819DB9,0,alpha),Px(Radius),0,Px(Edge));
                return;
            }
            if(disabled || !(hover || held || opened || focus))return;
            const auto& palette = disabled ? menuDisabled : held ? menuPressed : opened ? menuOpen :
                (hover || focus) ? menuHover : menuNormal;
            const bool inset = held || opened;
            const float radius = Px(Radius), edge = Px(Edge);
            const ImU32 top = Paint(palette.top,0,alpha), bottom = Paint(palette.bottom,0,alpha);
            const int first = draw.VtxBuffer.Size;
            draw.AddRectFilled(box.Min,box.Max,top,radius);
            ImGui::ShadeVertsLinearColorGradientKeepAlpha(&draw,first,draw.VtxBuffer.Size,
                box.Min,{box.Min.x,box.Max.y},top,bottom);
            draw.AddRect(box.Min,box.Max,Paint(focus ? 0xA4C2DF : palette.border,0,alpha),radius,0,edge);
            if (disabled) return;
            if (focus) {
                ImRect inner = box;
                inner.Expand(-2.f*edge);
                draw.AddRect(inner.Min,inner.Max,Paint(0xD2E3F5,0,alpha*.69f),radius-2.f*edge,0,edge);
            }
            const float left = box.Min.x + radius, right = box.Max.x - radius;
            draw.AddLine({left,box.Min.y+edge},{right,box.Min.y+edge},
                Paint(inset ? 0x101B28 : 0xD2E2F2,0,alpha*(inset ? .75f : hover || focus ? .32f : .16f)),edge);
            draw.AddLine({left,box.Max.y-edge},{right,box.Max.y-edge},
                Paint(inset ? 0xA9BBCB : 0x10171E,0,alpha*(inset ? .22f : .60f)),edge);
        }

        void MenuContents(ImDrawList& draw, const ImRect& box, const char* label, const char* shortcut,
                          std::optional<Icon> icon, bool tab, bool submenu, bool checked,
                          bool disabled, float alpha)
        {
            ImFont* font = Font(tab ? Type::Medium : Type::Body);
            const float size = LineHeight(font);
            const ImU32 ink = Paint(disabled ? 0x939DA9 : 0xEEF2F7,0,alpha);
            const ImU32 secondary = Paint(disabled ? 0x8994A0 : 0xB7C5D4,0,alpha);
            const char* end = ImGui::FindRenderedTextEnd(label);
            if (tab) {
                DrawInk(draw,box,InkBounds(font,size,label,end),label,end,font,size,ink);
                return;
            }
            const float padding = Px(MenuPadding), glyph = Px(MenuIcon);
            const float center = box.GetCenter().y, right = box.Max.x - padding;
            if (checked || icon) Glyph(draw,checked ? Icon::Check : *icon,{box.Min.x+padding+glyph*.5f,center},glyph,ink);
            const float baselineTop = std::round(center-size*.5f);
            const float left = box.Min.x+padding+glyph+Px(MenuIconGap);
            float labelEnd = right;
            if (submenu) {
                const float tip = right-Px(1), arm = Px(4);
                const ImVec2 chevron[] = {{tip-arm,center-arm},{tip,center},{tip-arm,center+arm}};
                draw.AddPolyline(chevron,3,secondary,0,Px(1.5f));
                labelEnd -= glyph;
            } else if (shortcut && *shortcut) {
                const float x = std::floor(right-font->CalcTextSizeA(size,FLT_MAX,0,shortcut).x);
                draw.AddText(font,size,{x,baselineTop},secondary,shortcut);
                labelEnd = x-Px(MenuColumnGap);
            }
            const ImVec4 clip{box.Min.x,box.Min.y,labelEnd,box.Max.y};
            draw.AddText(font,size,{std::round(left),baselineTop},ink,label,end,0,&clip);
        }

        // Let ImGui submit the real menu, including its selectable, popup stack,
        // navigation, check state and close-on-release. Only substitute its paint.
        bool SubmitMenu(const char* label, const char* shortcut, std::optional<Icon> icon,
                        bool submenu, bool checked, bool* toggle, bool enabled)
        {
            auto native = [&] {
                if (submenu) return ImGui::BeginMenu(label,enabled);
                if (toggle) return ImGui::MenuItem(label,shortcut,toggle,enabled);
                return ImGui::MenuItem(label,shortcut,checked,enabled);
            };
            auto* owner = ImGui::GetCurrentWindow();
            if (!Installed() || owner->SkipItems) return native();
            auto& g = *ImGui::GetCurrentContext();
            const ImGuiID id = owner->GetID(label);
            const int depth = g.BeginPopupStack.Size;
            const bool tab = owner->DC.LayoutType == ImGuiLayoutType_Horizontal;
            const bool inheritedDisabled = (g.CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
            const float alpha = inheritedDisabled && g.Style.DisabledAlpha > 0 ?
                std::min(1.f,g.Style.Alpha/g.Style.DisabledAlpha) : g.Style.Alpha;
            const float spacingX = Px(tab ? MenuTabPadding : MenuColumnGap);
            if (tab) ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,MenuBarPadding());
            else owner->DC.MenuColumns.DeclColumns(Px(MenuPadding+MenuIcon+MenuIconGap)-spacingX*.5f,0,0,0);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{spacingX,MenuRowSpacing(tab ? MenuTabHeight : MenuRowHeight)});
            constexpr ImGuiCol paint[] = {ImGuiCol_Text,ImGuiCol_TextDisabled,ImGuiCol_Header,
                ImGuiCol_HeaderHovered,ImGuiCol_HeaderActive,ImGuiCol_NavHighlight};
            for (auto color : paint) ImGui::PushStyleColor(color,ImU32(0));
            bool result;
            if (submenu) {
                MenuPopupStyle popup;
                result = native();
            } else result = native();
            ImGui::PopStyleColor(IM_ARRAYSIZE(paint));
            ImGui::PopStyleVar(tab ? 2 : 1);

            // BeginMenu switches to its popup. Paint the item registered in the
            // parent, whose LastItemData ImGui saves across that window switch.
            const auto& item = submenu && result ? g.CurrentWindowStack.back().ParentLastItemDataBackup : g.LastItemData;
            if (item.ID != id || !item.Rect.Overlaps(owner->ClipRect)) return result;
            const bool disabled = !enabled || inheritedDisabled;
            const bool hover = !disabled && !g.NavDisableMouseHover && g.HoveredId == id;
            const bool focus = !disabled && !g.NavDisableHighlight && g.NavWindow == owner && g.NavId == id;
            const bool held = (hover && g.IO.MouseDown[ImGuiMouseButton_Left]) || (focus && g.NavActivateDownId == id);
            const bool open = submenu && g.OpenPopupStack.Size > depth && g.OpenPopupStack[depth].PopupId == id;
            ImRect box = item.Rect;
            if (tab) { box.Min.x += Px(2); box.Max.x -= Px(2); }
            MenuFace(*owner->DrawList,box,tab,disabled,hover,held,open,focus,alpha);
            MenuContents(*owner->DrawList,box,label,shortcut,icon,tab,submenu,toggle ? *toggle : checked,disabled,alpha);
            return result;
        }
    }

    bool BeginMainMenuBar()
    {
        if (!Installed()) return ImGui::BeginMainMenuBar();
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,MenuBarPadding());
        const bool visible = ImGui::BeginMainMenuBar();
        ImGui::PopStyleVar();
        return visible;
    }

    bool ContentTab(const char* label,bool selected)
    {
        ImGui::PushStyleColor(ImGuiCol_Button,selected?Color(0x2E3742):Color(0x242930));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,Color(0x354250));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,Color(0x394C5D));
        const bool pressed=ImGui::Button(label);
        ImGui::PopStyleColor(3);
        if(selected){const auto lo=ImGui::GetItemRectMin(),hi=ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddLine({lo.x,hi.y-1},{hi.x,hi.y-1},Accent,Px(2));}
        return pressed;
    }

    bool BeginMenuPopup(const char* name)
    {
        auto native = [&] { return name ? ImGui::BeginPopup(name) : ImGui::BeginPopupContextItem(); };
        auto& g = *ImGui::GetCurrentContext();
        // Asset cards can be numerous. Style just the open or opening popup.
        const ImGuiID id = name ? ImGui::GetID(name) : g.LastItemData.ID;
        if (!Installed() || (!ImGui::IsPopupOpen(id,ImGuiPopupFlags_None) &&
            (name || !ImGui::IsMouseReleased(ImGuiMouseButton_Right)))) return native();
        MenuPopupStyle popup;
        return native();
    }

    bool BeginMenu(const char* label, std::optional<Icon> icon, bool enabled)
    {
        return SubmitMenu(label,nullptr,icon,true,false,nullptr,enabled);
    }

    bool MenuItem(const char* label, const char* shortcut, bool checked, bool enabled, std::optional<Icon> icon)
    {
        return SubmitMenu(label,shortcut,icon,false,checked,nullptr,enabled);
    }

    bool MenuItem(const char* label, const char* shortcut, bool* checked, bool enabled)
    {
        return SubmitMenu(label,shortcut,{},false,false,checked,enabled);
    }

    void MenuSeparator()
    {
        const float gap = Px(6);
        auto* owner = ImGui::GetCurrentWindow();
        const auto p = ImGui::GetCursorScreenPos();
        const float y = p.y-std::floor(MenuRowSpacing(MenuRowHeight)*.5f)+gap;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{ImGui::GetStyle().ItemSpacing.x,0});
        ImGui::Dummy({0,std::round(gap*2)});
        ImGui::PopStyleVar();
        owner->DrawList->AddLine({p.x,y},{owner->WorkRect.Max.x,y},ImGui::GetColorU32(ImGuiCol_Separator),Px(1));
    }

    float ButtonHeight(ButtonKind kind)
    {
        return Px(kind == ButtonKind::Compact ? 23.f : kind == ButtonKind::Toolbar ||
                  kind == ButtonKind::Toggle || kind == ButtonKind::Transport ? 30.f : 32.f);
    }

    ImVec2 ActionSize(const char* label, ButtonKind kind, bool iconOnly, float minHeight)
    {
        return MeasureButton(label,kind,true,iconOnly,minHeight).size;
    }

    bool Button(const char* label, ButtonKind kind, ImVec2 size, bool selected)
    {
        return ButtonItem(label, kind, size, nullptr, false, selected, false, 0);
    }

    bool Action(const char* label, Icon icon, ButtonKind kind, bool iconOnly, bool selected, float minHeight)
    {
        return ButtonItem(label, kind, {}, &icon, iconOnly, selected, false, minHeight);
    }

    bool AxisButton(const char* label, ImVec2 size)
    {
        return ButtonItem(label, ButtonKind::Compact, size, nullptr, false, false, true, 0);
    }

    void CenteredLabel(ImDrawList& draw, ImVec2 min, ImVec2 max, const char* text, ImFont* font, float size, ImU32 color)
    {
        const char* end = text + std::char_traits<char>::length(text);
        DrawInk(draw, ImRect(min, max), InkBounds(font, size, text, end), text, end, font, size, color);
    }

    void AxisMarker(ImDrawList& draw, ImVec2 center, const char* text, ImU32 color)
    {
        auto* font = Font(Type::Semibold);
        const float size = LineHeight(font);
        const auto* end = text + 1;
        const auto ink = InkBounds(font, size, text, end);
        // Use one cap-height circle diameter for all three axes and all camera orientations.
        const auto* cap = font->FindGlyph('X');
        const float capHeight = (cap->Y1 - cap->Y0) * size / font->FontSize;
        const float radius = std::max(Px(7.f), capHeight * .5f + Px(2.f));
        const ImVec2 min{center.x - radius, center.y - radius}, max{center.x + radius, center.y + radius};
        const auto fill = ImLerp(ImGui::ColorConvertU32ToFloat4(color), ImGui::ColorConvertU32ToFloat4(Window), .38f);
        draw.AddCircleFilled(center, radius, ImGui::GetColorU32(fill), 20);
        DrawInk(draw, ImRect(min,max), ink, text, end, font, size, Ink);
    }

    void GizmoValueLabel(ImDrawList& draw, ImVec2 anchor, const char* text, ImVec2 viewMin, ImVec2 viewMax)
    {
        auto* font = Font(Type::Medium);
        const float size = LineHeight(font), gap = Px(4);
        const char* end = text + std::char_traits<char>::length(text);
        const auto ink = InkBounds(font, size, text, end);
        const float width = std::min(viewMax.x-viewMin.x, ink.GetWidth() + 2*Px(8));
        const float height = std::min(viewMax.y-viewMin.y, size + 2*Px(2));
        if (width <= 0 || height <= 0) return;
        const float x = std::clamp(anchor.x - width * .5f, viewMin.x, viewMax.x - width);
        const float below = anchor.y + gap;
        const float y = std::clamp(below + height <= viewMax.y ? below : anchor.y-gap-height, viewMin.y, viewMax.y-height);
        const ImRect box({x,y},{x+width,y+height});
        draw.AddRectFilled(box.Min, box.Max, IM_COL32(25,30,37,246), Px(4));
        draw.AddRect(box.Min, box.Max, Line, Px(4));
        DrawInk(draw, box, ink, text, end, font, size, Ink);
    }
    bool Section(const char* title,Icon icon,bool open,const char* stableId,bool* remove)
    {
        ImGui::Dummy({0,std::max(0.f,Px(ComponentGap)-2*ImGui::GetStyle().ItemSpacing.y)});
        const float h=std::max(Px(RowHeight),ImGui::GetFrameHeight());
        ImGui::PushID(stableId?stableId:title);auto id=ImGui::GetID("expanded");
        auto* store=ImGui::GetStateStorage();bool expanded=store->GetBool(id,open);
        const float menuWidth=remove?h:0;
        if(ImGui::InvisibleButton("section",{std::max(1.f,ImGui::GetContentRegionAvail().x-menuWidth),h})){
            expanded=!expanded;store->SetBool(id,expanded);
        }
        auto a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();auto& d=*ImGui::GetWindowDrawList();
        d.AddRectFilled(a,b,ImGui::IsItemHovered()?Control:IM_COL32(40,45,54,255),Px(3));
        float mid=(a.y+b.y)*.5f;
        if(expanded)d.AddTriangleFilled({a.x+Px(5),mid-Px(2)},{a.x+Px(12),mid-Px(2)},{a.x+Px(8.5f),mid+Px(2.5f)},Muted);
        else d.AddTriangleFilled({a.x+Px(7),mid-Px(4)},{a.x+Px(7),mid+Px(4)},{a.x+Px(11),mid},Muted);
        Glyph(d,icon,{a.x+Px(25),mid},Px(15),Muted);
        auto* font=Font(Type::Semibold);d.AddText(font,LineHeight(font),{a.x+Px(39),mid-LineHeight(font)*.5f},Ink,title);
        if(remove){
            ImGui::SameLine(0,0);
            if(Button("...##Component actions",ButtonKind::Compact,{h,h}))ImGui::OpenPopup("Actions");
            Tooltip("Component actions");
            if(BeginMenuPopup("Actions")){
                if(MenuItem("Remove component"))*remove=true;
                ImGui::EndPopup();
            }
        }
        ImGui::PopID();return expanded;
    }
    void Header(const char* title,const char* sub,Icon icon)
    {
        auto p=ImGui::GetCursorScreenPos();
        const float width=ImGui::GetContentRegionAvail().x;
        const float iconSize=width<Px(175)?Px(24):Px(34);
        const float textWidth=std::max(1.f,width-iconSize-Px(8));
        auto* heading=Font(Type::PanelHeading);auto* caption=Font(Type::Caption);
        ObserveText(heading,title);ObserveText(caption,sub);
        const float titleHeight=heading->CalcTextSizeA(LineHeight(heading),FLT_MAX,textWidth,title).y;
        const float subtitleHeight=caption->CalcTextSizeA(LineHeight(caption),FLT_MAX,textWidth,sub).y;
        auto& d=*ImGui::GetWindowDrawList();
        d.AddRectFilled(p,{p.x+iconSize,p.y+iconSize},Control,Px(5));
        Glyph(d,icon,{p.x+iconSize*.5f,p.y+iconSize*.5f},iconSize*.54f,IM_COL32(150,185,223,255));
        const float x=p.x+iconSize+Px(8);
        d.AddText(heading,LineHeight(heading),{x,p.y},Ink,title,nullptr,textWidth);
        d.AddText(caption,LineHeight(caption),{x,p.y+titleHeight+Px(3)},Muted,sub,nullptr,textWidth);
        ImGui::Dummy({0,std::max(iconSize,titleHeight+Px(3)+subtitleHeight)});ImGui::Spacing();
    }
    void EmptyState(const char* title,const char* detail,Icon icon)
    {
        const auto p=ImGui::GetCursorScreenPos();
        const float square=Px(32),gap=Px(9);
        auto& draw=*ImGui::GetWindowDrawList();
        draw.AddRectFilled(p,{p.x+square,p.y+square},Control,Px(5));
        Glyph(draw,icon,{p.x+square*.5f,p.y+square*.5f},Px(18),Muted);
        ImGui::Dummy({square,square});ImGui::SameLine(0,gap);
        ImGui::BeginGroup();ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+std::max(1.f,ImGui::GetContentRegionAvail().x));
        Label(title,Type::PanelHeading);Label(detail,Type::Caption,Muted);
        ImGui::PopTextWrapPos();ImGui::EndGroup();
    }
    void TextClipped(ImDrawList& d,ImVec2 a,ImVec2 b,const char* text,ImFont* font,ImU32 tint)
    {
        ObserveText(font,text);
        ImGui::PushFont(font);ImGui::PushStyleColor(ImGuiCol_Text,tint);
        ImGui::RenderTextEllipsis(&d,a,b,b.x,b.x,text,nullptr,nullptr);
        ImGui::PopStyleColor();ImGui::PopFont();
    }
    void FolderArt(ImDrawList& d,ImVec2 a,ImVec2 b,Icon category)
    {
        float s=std::min((b.x-a.x)*.68f,(b.y-a.y)*1.05f);
        ImVec2 o{(a.x+b.x-s)*.5f,(a.y+b.y-s*.72f)*.5f};
        auto pt=[&](float x,float y){return ImVec2(o.x+x*s,o.y+y*s);};
        auto poly=[&](std::initializer_list<ImVec2> v,ImU32 col){for(auto p:v)d.PathLineTo(pt(p.x,p.y));d.PathFillConvex(col);};
        poly({{.02f,.63f},{.02f,.075f},{.06f,.035f},{.32f,.035f},{.40f,.125f},{.90f,.125f},{.94f,.16f},{.94f,.64f},{.90f,.68f},{.06f,.68f}},IM_COL32(155,111,54,255));
        d.AddRectFilled(pt(.08f,.17f),pt(.90f,.54f),IM_COL32(245,215,163,255),s*.022f);
        // Fold, top lip and beveled face retain their silhouette at every card size.
        poly({{.04f,.24f},{.09f,.205f},{.95f,.205f},{.98f,.24f},{.91f,.665f},{.87f,.70f},{.09f,.70f},{.045f,.66f}},IM_COL32(217,171,96,255));
        d.AddLine(pt(.095f,.235f),pt(.933f,.235f),IM_COL32(248,209,143,255),std::max(1.f,s*.014f));
        d.AddLine(pt(.10f,.673f),pt(.865f,.673f),IM_COL32(189,142,77,255),std::max(1.f,s*.014f));
        Glyph(d,category,pt(.51f,.46f),s*.245f,IM_COL32(114,78,39,245));
    }
    void SandboxArt(ImDrawList& d,ImVec2 a,ImVec2 b)
    {
        d.PushClipRect(a,b,true);
        d.AddRectFilledMultiColor(a,b,IM_COL32(35,52,72,255),IM_COL32(26,42,59,255),IM_COL32(34,53,65,255),IM_COL32(42,63,78,255));
        float w=b.x-a.x,h=b.y-a.y;
        // Perspective construction sheet, with a single three-plane origin marker.
        ImVec2 horizon{a.x+w*.62f,a.y+h*.22f};
        for(int i=-22;i<=22;++i) {
            float x=a.x+w*.5f+i*w*.09f;
            d.AddLine(horizon,{x,b.y+h*.3f},IM_COL32(111,147,171,83),1);
        }
        for(int i=1;i<14;++i){float t=i/13.f;float y=horizon.y+(b.y-horizon.y)*t*t;
            d.AddLine({a.x,y},{b.x,y},IM_COL32(125,159,180,67),1);}
        float scale=std::min(w*.115f,h*.27f);ImVec2 c{a.x+w*.52f,a.y+h*.66f};
        auto proj=[&](float x,float y,float z){return ImVec2(c.x+(x-z)*scale*.92f,c.y+(x+z)*scale*.39f-y*scale);};
        for(int i=0;i<=2;++i){float t=i*.5f;
            d.AddLine(proj(t,0,0),proj(t,0,1),IM_COL32(99,157,192,180),1);
            d.AddLine(proj(0,0,t),proj(1,0,t),IM_COL32(99,157,192,180),1);}
        auto cube=[&](float y,ImU32 tint){ImVec2 v[]={proj(0,y,0),proj(1,y,0),proj(1,y,1),proj(0,y,1)};d.AddPolyline(v,4,tint,ImDrawFlags_Closed,1.6f);};
        cube(0,IM_COL32(107,167,199,255));cube(1,IM_COL32(200,225,231,255));
        for(float z:{0.f,1.f}) for(float x:{0.f,1.f})
            d.AddLine(proj(x,0,z),proj(x,1,z),IM_COL32(154,197,216,230),1.4f);
        d.AddLine(proj(0,0,0),proj(-1.25f,0,0),IM_COL32(207,128,111,255),2);
        d.AddLine(proj(0,0,0),proj(0,1.65f,0),IM_COL32(129,194,164,255),2);
        d.AddLine(proj(0,0,0),proj(0,0,-1.5f),IM_COL32(107,166,223,255),2);
        for(auto p:{proj(1,1,1),proj(0,1,1),proj(1,1,0),proj(0,1,0)}) d.AddCircleFilled(p,2,IM_COL32(220,235,237,255));
        d.PopClipRect();
    }
}
