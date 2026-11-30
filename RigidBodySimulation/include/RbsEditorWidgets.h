#pragma once
#include "GEngineEditorCore/EditorWidgets.h"
#include "RbsNumericInput.h"
#include "RbsEditorState.h"
#include "RbsSnapSettings.h"
#include "Physics/PhysicsBackend.h"

namespace Rbs::Editor
{
    using ::GEngine::EditorCore::FontSize;
    using ::GEngine::EditorCore::Scales;
    using ::GEngine::EditorCore::Regular;
    using ::GEngine::EditorCore::Bold;
    using ::GEngine::EditorCore::Scale;
    using ::GEngine::EditorCore::AppliedScale;
    using ::GEngine::EditorCore::Active;
    using ::GEngine::EditorCore::ControlAccent;
    using ::GEngine::EditorCore::ScaleChoice;
    using ::GEngine::EditorCore::Color;
    using ::GEngine::EditorCore::Px;
    using ::GEngine::EditorCore::PilotControlsLayout;
    using ::GEngine::EditorCore::MeasurePilotControls;
    using ::GEngine::EditorCore::InitializePresentation;
    using ::GEngine::EditorCore::BeginFrame;
    using ::GEngine::EditorCore::EndFrame;
    using ::GEngine::EditorCore::Tooltip;
    using ::GEngine::EditorCore::Component;
    using ::GEngine::EditorCore::PropertyRow;
    using ::GEngine::EditorCore::DecimalText;
    using ::GEngine::EditorCore::DecimalVector;
    using ::GEngine::EditorCore::Number;
    using ::GEngine::EditorCore::XYZ;
    using ::GEngine::EditorCore::Color3;
    using ::GEngine::EditorCore::ReadOnly;
    inline std::optional<GEngine::PhysicsBackend> SavedBackend; // Last successful Editor switch.
    inline std::optional<GEngine::PhysicsBackend> StartupBackend; // Explicit project-local startup preference.
    inline int LayoutVersion = 0;
    // Persisted presentation only; never changes camera, light or shadow state.
    inline int CameraFrustums=1,LightGizmos=1; // Off / Selected / All.
    inline bool SelectThrough=false;
    inline int TransformPivot=0,TransformOrientation=0; // Center / active Pivot / Individual; World / Local.
    inline bool SceneIcons=true,SpotInner=true,SpotOuter=true,SpotRange=true;
    inline int SceneIconPercent=100,SpotArtwork=1;
    inline int ThumbnailWidth = 160; // Preferred logical pixels; actual cells adapt to width.
    inline void Initialize()
    {
        InitializePresentation();SelectThrough=false;TransformPivot=TransformOrientation=0;Snap={};SavedBackend.reset();StartupBackend.reset();InstallEntityPreferences();SceneIconPercent=100;SpotArtwork=1;
        LayoutVersion = 0; CameraFrustums=LightGizmos=1; SceneIcons=SpotInner=SpotOuter=SpotRange=true;
        ImGuiSettingsHandler settings;
        settings.TypeName = "RbsEditor";
        settings.TypeHash = ImHashStr(settings.TypeName);
        settings.ReadOpenFn = [](ImGuiContext*, ImGuiSettingsHandler*, const char* name) -> void*
        {
            const std::string_view section(name);
            if (section == "Startup") return &StartupBackend;
            if (section == "Backend") return &SavedBackend;
            return &ScaleChoice;
        };
        settings.ReadLineFn = [](ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line)
        {
            int choice = 0;
            const std::string_view text(line);
            if (text == "Backend=native" || text == "Backend=jolt")
            {
                const auto backend = text == "Backend=native" ? GEngine::PhysicsBackend::Native : GEngine::PhysicsBackend::Jolt;
                if (entry == &StartupBackend) StartupBackend = backend;
                else if (entry == &SavedBackend) SavedBackend = backend;
                return;
            }
            for(const auto& pref:std::array<std::pair<std::string_view,bool*>,5>{{{"GridVisible=",&Snap.visible},{"GridSnap=",&Snap.grid},{"SurfaceSnap=",&Snap.surface},{"AlignSurface=",&Snap.align},{"ResolvePenetration=",&Snap.resolve}}})
                if(text.starts_with(pref.first)) {
                    const auto parsed=std::from_chars(text.data()+pref.first.size(),text.data()+text.size(),choice);
                    if(parsed.ec==std::errc{} && parsed.ptr==text.data()+text.size() && choice>=0 && choice<=1)*pref.second=choice!=0;
                    return;
                }
            for(const auto& pref:std::array<std::pair<std::string_view,float*>,3>{{{"SnapIncrement=",&Snap.increment},{"SurfaceOffset=",&Snap.offset},{"SnapDistance=",&Snap.distance}}})
                if(text.starts_with(pref.first)) {
                    float value{};const auto parsed=std::from_chars(text.data()+pref.first.size(),text.data()+text.size(),value);
                    if(parsed.ec==std::errc{} && parsed.ptr==text.data()+text.size() && std::isfinite(value) && (pref.second==&Snap.offset || value>0))*pref.second=value;
                    return;
                }

            for(const auto& preference:std::array<std::pair<std::string_view,int*>,2>{{{"CameraFrustums=",&CameraFrustums},{"LightGizmos=",&LightGizmos}}})
                if(text.starts_with(preference.first)) {
                    const auto result=std::from_chars(text.data()+preference.first.size(),text.data()+text.size(),choice);
                    if(result.ec==std::errc{} && result.ptr==text.data()+text.size() && choice>=0 && choice<=2)*preference.second=choice;
                    return;
                }
            for(const auto& preference:std::array<std::pair<std::string_view,bool*>,4>{{{"SceneIcons=",&SceneIcons},{"SpotInner=",&SpotInner},{"SpotOuter=",&SpotOuter},{"SpotRange=",&SpotRange}}})
                if(text.starts_with(preference.first)) {
                    const auto result=std::from_chars(text.data()+preference.first.size(),text.data()+text.size(),choice);
                    if(result.ec==std::errc{} && result.ptr==text.data()+text.size() && choice>=0 && choice<=1)*preference.second=choice!=0;
                    return;
                }
            if(text.starts_with("TransformPivot=") || text.starts_with("TransformOrientation=")) {
                const auto split=text.find('=');const auto value=std::from_chars(text.data()+split+1,text.data()+text.size(),choice);
                const bool pivot=text.starts_with("TransformPivot=");
                if(value.ec==std::errc{} && value.ptr==text.data()+text.size() && choice>=0 && choice<=(pivot?2:1))
                    (pivot?TransformPivot:TransformOrientation)=choice;
                return;
            }
            if(text=="SelectThrough=1"){SelectThrough=true;return;}
            if(text=="SelectThrough=0"){SelectThrough=false;return;}
            if(text.starts_with("SceneIconPercent=") || text.starts_with("SpotArtwork=")) {
                const auto split=text.find('=');const auto result=std::from_chars(text.data()+split+1,text.data()+text.size(),choice);
                if(result.ec==std::errc{} && result.ptr==text.data()+text.size()) {
                    if(text.starts_with("SceneIconPercent=") && choice>=75 && choice<=200)SceneIconPercent=choice;
                    if(text.starts_with("SpotArtwork=") && choice>=0 && choice<=2)SpotArtwork=choice;
                }return;
            }
            if(text.starts_with("LayoutVersion="))
            {
                const auto result=std::from_chars(text.data()+14,text.data()+text.size(),choice);
                if(result.ec==std::errc{} && result.ptr==text.data()+text.size() && choice>=0)LayoutVersion=choice;
                return;
            }
            if(text.starts_with("ThumbnailWidth="))
            {
                const auto result=std::from_chars(text.data()+15,text.data()+text.size(),choice);
                if(result.ec==std::errc{} && result.ptr==text.data()+text.size() && choice>=96 && choice<=320)ThumbnailWidth=choice;
                return;
            }
            if (!text.starts_with("Scale=")) return;
            const auto result = std::from_chars(text.data() + 6, text.data() + text.size(), choice);
            if (result.ec == std::errc{} && result.ptr == text.data() + text.size() && choice >= 0 && choice <= 4)
                ScaleChoice = choice;
        };
        settings.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler*, ImGuiTextBuffer* output)
        { output->appendf("[RbsEditor][Theme]\nSceneIconPercent=%d\nSpotArtwork=%d\nScale=%d\nThumbnailWidth=%d\nLayoutVersion=%d\nCameraFrustums=%d\nLightGizmos=%d\nSceneIcons=%d\nSpotInner=%d\nSpotOuter=%d\nSpotRange=%d\n\n", SceneIconPercent, SpotArtwork, ScaleChoice, ThumbnailWidth, LayoutVersion,CameraFrustums,LightGizmos,SceneIcons,SpotInner,SpotOuter,SpotRange);
          output->appendf("SelectThrough=%d\nTransformPivot=%d\nTransformOrientation=%d\n\n",SelectThrough,TransformPivot,TransformOrientation);
          output->appendf("[RbsEditor][Snap]\nGridVisible=%d\nGridSnap=%d\nSurfaceSnap=%d\nAlignSurface=%d\nResolvePenetration=%d\nSnapIncrement=%.9g\nSurfaceOffset=%.9g\nSnapDistance=%.9g\n\n",Snap.visible,Snap.grid,Snap.surface,Snap.align,Snap.resolve,Snap.increment,Snap.offset,Snap.distance);
          if(SavedBackend)output->appendf("[RbsEditor][Backend]\nBackend=%s\n\n",
              *SavedBackend==GEngine::PhysicsBackend::Jolt?"jolt":"native");
          if(StartupBackend)output->appendf("[RbsEditor][Startup]\nBackend=%s\n\n",
              *StartupBackend==GEngine::PhysicsBackend::Jolt?"jolt":"native"); };
        ImGui::AddSettingsHandler(&settings);
    }

}
