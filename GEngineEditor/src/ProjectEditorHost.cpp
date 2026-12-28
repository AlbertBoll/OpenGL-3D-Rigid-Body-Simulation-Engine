#include <future>
#include "Core/Utf8Path.h"
#include "../../GEngine/src/Core/OpeningTrace.h"
#include "SceneOpeningResidency.h"
#include "ProjectEditorHost.h"
#include "PreparationOverlay.h"
#include <deque>
#include "../../GEngine/src/Assets/TextureBackend.h"
#include "../../GEngine/src/Renderer/EnvironmentProcessing.h"
#include "../../GEngine/src/Renderer/ReflectionVisibility.h"
#include "DerivedMipTransfer.h"
#include "ThumbnailService.h"
#include "ThumbnailPreparation.h"
#include "ThumbnailTransfers.h"
#include "UI/UICore.h"
#include "ProjectAssetWatch.h"
#include "GEngineEditorCore/EditorDesign.h"
#include "Project/SceneDocument.h"
#include "Project/ProjectAsset.h"
#include "Physics/PhysicsSystem.h"
#include "Managers/InputManager.h"
#include "Renderer/SceneRenderResources.h"
#include "Core/RuntimeAssets.h"
#include "Core/Log.h"
#include "Core/InitializationProgress.h"
#include "Core/Window.h"
#include "GEngineEditorCore/EditorCommands.h"
#include "GEngineEditorCore/EditorLayout.h"
#include "GEngineEditorCore/EditorSession.h"
#include "GEngineEditorCore/EditorWidgets.h"
#include "GEngineEditorCore/EditorViewport.h"
#include "GEngineEditorCore/TransformSession.h"
#include "Renderer/FrameScheduler.h"
#include "Scene/_Entity.h"
#include "UI/FramebufferImage.h"
#include <glm/gtc/type_ptr.hpp>
#include <glad/glad.h>
#include <sdl2/SDL.h>
#include <sdl2/SDL_syswm.h>
#include <glm/gtx/quaternion.hpp>
#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>
#include <imgui/imgui_internal.h>
#include <imgui/imgui_impl_sdl.h>
#include <imguizmo/ImGuizmo.h>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <cstdio>
#include <Windows.h>
#include <psapi.h>
#include <unordered_map>
#include <unordered_set>
#include <bit>
#include <atomic>
#include <variant>

namespace GEngine::Editor
{
    namespace fs = std::filesystem;
    using Clock = std::chrono::steady_clock;
    using namespace Project;
    namespace E = EditorCore;
    namespace D = EditorCore::Design;
    namespace
    {
        constexpr std::array VisualNames{"Day sky","Night sky","World axes","World grid","Point light marker","Courtyard daylight","Courtyard night"};
        static_assert(VisualNames.size()==static_cast<unsigned>(InstalledVisual::Count));
        constexpr std::array ShadowFilterNames{"Profile","PCF","Contact Hardening","Hard"};
        constexpr int FilterChoice(const Component::ShadowAppearance& shadow)
        {
            return shadow.filterOverride ? 1+int(*shadow.filterOverride) : 0;
        }
        void SetFilterChoice(Component::ShadowAppearance& shadow,int choice)
        {
            if(choice==0)shadow.filterOverride.reset();
            else shadow.filterOverride=Component::LightShadowFilter(choice-1);
        }
        bool FilterSelector(int& choice)
        {
            constexpr std::array options{"Use World","Force Profile","Force PCF","Force Contact Hardening","Force Hard"};
            E::PropertyRow row("Shadow Filter","Use World follows Rendering. Force overrides it for this light only. Per Light uses the original authored filter.");
            bool changed=false;
            if(ImGui::BeginCombo("##shadowFilter",choice<0?"Mixed":options[choice])){
                for(int i=0;i<int(options.size());++i)
                    if(ImGui::Selectable(options[i],i==choice)){choice=i;changed=true;}
                ImGui::EndCombo();
            }
            return changed;
        }
        std::string SceneLabel(std::string_view uri)
        {
            if(uri.empty())return "Untitled Sandbox";
            const auto name=PathFromUtf8(uri).stem().u8string();
            return {name.begin(),name.end()};
        }
        using namespace GeometryTemplates;
        template<class T> void Choice(const char* label,T& value,const char* names)
        {
            E::PropertyRow row(label);
            int index=static_cast<int>(value);
            if (ImGui::Combo("##value",&index,names)) value=static_cast<T>(index);
        }
        constexpr std::array ToneNames{"Khronos PBR Neutral", "None (Raw Clipping)", "AgX", "Filmic"};

        bool DrawToneMapping(ToneMapping& mode,bool mixed=false)
        {
            E::PropertyRow row("Tone Mapping","Highlight rendering after exposure and Bloom.");
            bool selected=false;
            if(ImGui::BeginCombo("##tone",mixed?"Mixed":ToneNames[static_cast<size_t>(mode)])){
                for(const auto option:{ToneMapping::RawClipping,ToneMapping::PbrNeutral,ToneMapping::AgX,ToneMapping::Filmic}){
                    if(ImGui::Selectable(ToneNames[static_cast<size_t>(option)],!mixed && mode==option)){
                        selected=mixed || mode!=option;mode=option;
                    }
                }
                ImGui::EndCombo();
            }
            return selected;
        }

        // Numeric's drag delta is measured in stops. Its precise entry edits the
        // absolute gain percentage. Only a committed edit converts back to float EV.
        struct ExposureGesture { bool changed,active,finished; };
        ExposureGesture DrawExposure(float& ev,bool mixed=false)
        {
            E::PropertyRow row("Exposure","Authored brightness before tone mapping. 100% is neutral.");
            constexpr auto id="##exposure";
            const auto widget=ImGui::GetID(id);
            const bool typing=E::Numeric::state.editing==widget;
            const double percent=100.*std::exp2(double(ev));
            double value=percent;
            const auto bounds=typing?E::Numeric::Closed(100./256.,25600.):E::Numeric::Bounds<double>{};
            const float startEV=ev;
            bool changed=E::Numeric::Scalar(id,value,.025f,bounds,E::Numeric::Accept{},false,mixed?"Mixed":"%.7g%%",false);
            if(changed){
                const double stops=typing?std::log2(value/100.):double(ev)+(value-percent);
                ev=static_cast<float>(std::clamp(stops,-8.,8.));
            }
            auto* storage=ImGui::GetStateStorage();
            const auto start=ImGui::GetID("Exposure drag start");
            if(ImGui::IsItemActivated())storage->SetFloat(start,startEV);
            if(ImGui::IsItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape,false)){
                ev=storage->GetFloat(start,startEV);ImGui::ClearActiveID();changed=true;
            }
            const bool active=ImGui::IsItemActive() || E::Numeric::state.editing==widget;
            bool finished=!active && (changed || ImGui::IsItemDeactivatedAfterEdit());
            if(!E::Numeric::Error(widget) && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%.6g EV. Alt-drag for fine control. Ctrl-click to type a percentage. Right-click to reset.",double(ev));
            if(ImGui::BeginPopupContextItem()){
                if(ImGui::MenuItem("Reset to default",nullptr,false,mixed || ev!=0.f)){ev=0.f;changed=finished=true;}
                ImGui::EndPopup();
            }
            return {changed,active,finished};
        }

        int DrawDynamicRange(const RenderTarget& target)
        {
            constexpr const char* rangeTip = "HDR retains scene highlights through tone mapping. Simulated SDR clips linear highlights at 1 before exposure. The selected tone mapping applies to both previews.";
            constexpr std::array names{"HDR", "SDR (Simulated)"};
            int choice = target.InspectionMode() == HdrInspection::SimulatedSdr ? 1 : 0;
            E::PropertyRow row("Dynamic Range",rangeTip);
            if (ImGui::BeginCombo("##dynamicRange", names[choice])) {
                for (int i = 0; i < int(names.size()); ++i)
                    if (ImGui::Selectable(names[i], choice == i)) choice = i;
                ImGui::EndCombo();
            }
            E::Tooltip(rangeTip);
            return choice;
        }
        void DrawPreviewBrightness(RenderTarget& target,int choice,float& dragStartEV,std::string& feedback)
        {
            constexpr const char* brightnessTip = "Temporary display gain for this viewport. The saved exposure is independent. Drag to adjust, Ctrl-click to type, or right-click to reset.";
            E::PropertyRow row("Preview Brightness",brightnessTip);
            const float previousEV = target.InspectionEV();
            float ev = previousEV;
            float percent = 100.f * std::exp2(ev);
            if (E::Numeric::Scalar("##previewBrightness", percent, .25f, E::Numeric::Closed(100.f / 4096.f, 409600.f),
                                   E::Numeric::Accept{}, false, "%.2f%%", false))
                ev = std::log2(percent / 100.f);
            if (ImGui::IsItemActivated()) dragStartEV = previousEV;
            if ((ImGui::IsItemActive() || ImGui::IsItemDeactivated()) && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                ev = dragStartEV;
                if (ImGui::IsItemActive()) ImGui::ClearActiveID();
            }
            if (!E::Numeric::Error(ImGui::GetID("##previewBrightness"))) E::Tooltip(brightnessTip);
            if (ImGui::BeginPopupContextItem()) {
                if (ImGui::MenuItem("Reset to default", nullptr, false, ev != 0.f)) ev = 0.f;
                ImGui::EndPopup();
            }

            auto mode = HdrInspection::Off;
            if (choice == 1) mode = HdrInspection::SimulatedSdr;
            else if (ev != 0.f) mode = HdrInspection::Radiance;
            if (mode != target.InspectionMode() || ev != previousEV) {
                if (auto result = target.SetHdrInspection(mode, ev); !result)
                    feedback = result.error().message;
            }
        }
        bool DrawPostNumber(const char* id,float& draft,float authored,float speed,float low,float high,float reset,const char* format="%.3f")
        {
            const auto widget=ImGui::GetID(id);
            if(ImGui::GetActiveID()!=widget && E::Numeric::state.editing!=widget)draft=authored;
            const bool changed=E::Numeric::Scalar(id,draft,speed,E::Numeric::Closed(low,high),E::Numeric::Accept{},false,format,false);
            const bool active=ImGui::IsItemActive() || E::Numeric::state.editing==widget;
            if((active || ImGui::IsItemDeactivated()) && ImGui::IsKeyPressed(ImGuiKey_Escape,false)){
                draft=authored;
                if(ImGui::GetActiveID()==widget)ImGui::ClearActiveID();
                return false;
            }
            const bool commit=!active && (changed || ImGui::IsItemDeactivatedAfterEdit());
            if(!E::Numeric::Error(widget))E::Tooltip("Drag to adjust. Alt-drag for fine control. Ctrl-click to type. Right-click to reset.");
            if(ImGui::BeginPopupContextItem()){
                const bool restore=ImGui::MenuItem("Reset to default",nullptr,false,authored!=reset);
                ImGui::EndPopup();
                if(restore){draft=reset;return true;}
            }
            return commit && draft!=authored;
        }

        constexpr const char* DistanceCurveNames[]{"Default (Current)", "Smooth", "Linear", "Quadratic"};
        constexpr const char* AngularCurveNames[]{"Default (Current)", "Linear", "Quadratic"};

        float FalloffChoiceWidth()
        {
            const auto& style=ImGui::GetStyle();
            return ImGui::CalcTextSize(DistanceCurveNames[0]).x+ImGui::GetFrameHeight()
                +2.f*style.FramePadding.x+style.ItemInnerSpacing.x;
        }
        template<class Curve, size_t N>
        bool FalloffChoice(const char* label, Curve& curve, const char* const (&names)[N])
        {
            E::PropertyRow row(label,nullptr,FalloffChoiceWidth());
            int index=static_cast<int>(curve);
            if(!ImGui::Combo("##curve",&index,names,int(N)))return false;
            curve=static_cast<Curve>(index);
            return true;
        }

        enum class FalloffPlot { Window, Response, Cone };

        // The two distance plots use separate axes. The window is a unitless multiplier;
        // the response compares the light's actual pre-BRDF gain with and without that window.
        void DrawFalloffPlot(const Component::RenderLightComponent& lamp,FalloffPlot plot)
        {
            using Distance=Component::DistanceFalloff;
            using Angular=Component::AngularFalloff;
            const bool cone=plot==FalloffPlot::Cone, response=plot==FalloffPlot::Response;
            const bool spot=lamp.kind==Component::RenderLightKind::Spot;
            if(!lamp.attenuation.Valid() || !std::isfinite(lamp.range) || lamp.range<=0)return;
            const double limit=cone?glm::degrees(double(lamp.outerConeRadians))*1.08:double(lamp.range);
            if(!(limit>0) || !std::isfinite(limit))return;
            const double ci=std::cos(lamp.innerConeRadians),co=std::cos(lamp.outerConeRadians);
            auto sample=[&](double u){
                const double x=u*limit;
                if(cone){
                    const double c=std::cos(glm::radians(x));
                    const double t=ci==co?double(c>=co):std::clamp((c-co)/(ci-co),0.,1.);
                    const double value=lamp.attenuation.angular==Angular::Linear?t:
                        lamp.attenuation.angular==Angular::Quadratic?t*t:t*t*(3.-2.*t);
                    return std::pair{value,1.};
                }
                const double t=std::clamp((1.-u)*lamp.attenuation.InverseFadeWidth(),0.,1.);
                const double window=lamp.attenuation.distance==Distance::Linear?t:
                    lamp.attenuation.distance==Distance::Quadratic?t*t:t*t*(3.-2.*t);
                const double base=spot?(x<=.0001 || x>=lamp.range?0.:80./x*(1.-u)*(1.-u)):(x>0?80./x:0.);
                return std::pair{response?base*window:window,base};
            };
            char legend[96];
            if(cone)ImFormatString(legend,sizeof(legend),"Cone weight   ·   0–%.2f°",limit);
            else if(response)ImFormatString(legend,sizeof(legend),"Base (gray) and effective gain   ·   0–%.3g×",320./lamp.range);
            else ImFormatString(legend,sizeof(legend),"Range multiplier   ·   0–%.2f m",limit);
            ImGui::PushTextWrapPos(0);
            D::Label(legend,D::Type::Caption,D::Muted);
            ImGui::PopTextWrapPos();
            const ImVec2 p=ImGui::GetCursorScreenPos();
            const ImVec2 size{std::max(E::Px(20),ImGui::GetContentRegionAvail().x),E::Px(51)};
            ImGui::Dummy(size);
            if(!ImGui::IsItemVisible())return;
            auto& draw=*ImGui::GetWindowDrawList();
            const ImVec2 end{p.x+size.x,p.y+size.y};
            draw.AddRectFilled(p,end,D::Window,E::Px(4));
            const float left=p.x+E::Px(5),right=end.x-E::Px(5),top=p.y+E::Px(4),bottom=end.y-E::Px(4);
            auto grid=[&](double u){const float x=left+float(u)*(right-left);draw.AddLine({x,top},{x,bottom},D::Line);};
            if(cone){grid(glm::degrees(double(lamp.innerConeRadians))/limit);grid(glm::degrees(double(lamp.outerConeRadians))/limit);}
            else grid(lamp.attenuation.distance==Distance::Current?Component::LightAttenuation::CurrentFadeStart:lamp.attenuation.fadeStart);
            draw.AddLine({left,(top+bottom)*.5f},{right,(top+bottom)*.5f},D::Line);
            std::array<ImVec2,65> curve{},baseCurve{};
            const double peak=response?320./lamp.range:1.;
            // Sampling includes the change of slope, even for a very narrow cone or range shoulder.
            // Store only normalized coordinates so docking and DPI changes reuse the same samples.
            struct Sample {double u{},value{},base{};};
            struct Samples {
                Component::LightAttenuation settings;
                float range{},inner{},outer{};bool spot{};
                std::array<Sample,65> points;
            };
            static std::array<Samples,3> retained{};
            auto& cached=retained[static_cast<size_t>(plot)];
            if(cached.range!=lamp.range || cached.spot!=spot || cached.settings!=lamp.attenuation ||
               cached.inner!=lamp.innerConeRadians || cached.outer!=lamp.outerConeRadians){
                cached.range=lamp.range;cached.spot=spot;cached.settings=lamp.attenuation;
                cached.inner=lamp.innerConeRadians;cached.outer=lamp.outerConeRadians;
                const double start=lamp.attenuation.distance==Distance::Current?Component::LightAttenuation::CurrentFadeStart:lamp.attenuation.fadeStart;
                for(size_t i=0;i<cached.points.size();++i){
                    double u;
                    if(cone){
                        const double inner=glm::degrees(double(lamp.innerConeRadians))/limit,outer=glm::degrees(double(lamp.outerConeRadians))/limit;
                        u=i==0?0.:i==64?1.:std::lerp(inner,outer,double(i-1)/62.);
                    }else u=i<=32?start*double(i)/32.:std::lerp(start,1.,double(i-32)/32.);
                    auto [value,base]=sample(u);
                    if(cone && ci==co && i>0 && i<64)value=i==1?1.:0.;
                    cached.points[i]={u,value,base};
                }
            }
            for(size_t i=0;i<curve.size();++i){
                const auto [u,value,base]=cached.points[i];
                const float x=left+float(u)*(right-left);
                const auto y=[&](double v){return bottom-float(std::clamp(v/peak,0.,1.))*(bottom-top);};
                curve[i]={x,y(value)};baseCurve[i]={x,y(base)};
            }
            if(response)draw.AddPolyline(baseCurve.data(),int(baseCurve.size()),D::Muted,0,E::Px(1));
            draw.AddPolyline(curve.data(),int(curve.size()),D::Gold,0,E::Px(1.8f));
            if(ImGui::IsItemHovered()){
                const double u=std::clamp(double((ImGui::GetIO().MousePos.x-left)/(right-left)),0.,1.);
                const auto [value,base]=sample(u);
                if(cone)ImGui::SetTooltip("%.2f°   ·   %.4g× cone weight",u*limit,value);
                else ImGui::SetTooltip("%.2f m   ·   Base %.4g×   ·   With fade %.4g×",u*limit,base,response?value:base*value);
            }
        }

        struct LayerManager {
            std::optional<bool> request;
            bool open{},visibility{};
            int selected{};
            struct Draft {int selected{};std::string name,error;};
            std::array<std::optional<Draft>,2> drafts;
            std::string name, error;
        };

        std::uint32_t NamedLayerMask(const Descriptor& project,bool visibility)
        {
            // The provider supplies the built-in name Default for the first slot.
            std::uint32_t named=1;
            const auto& names=project.LayerNames(visibility);
            for(unsigned i=1;i<names.size();++i)if(!names[i].empty())named|=1u<<i;
            return named;
        }

        std::string LayerSummary(std::uint32_t value,std::uint32_t mixed,const Descriptor& project,bool visibility)
        {
            if(mixed)return "Mixed";
            if(!value)return "Nothing";
            if(value==~0u)return "Everything";
            auto list=[&](std::uint32_t bits){
                std::string result;
                while(bits){
                    if(!result.empty())result+=", ";
                    result+=project.LayerName(std::countr_zero(bits),visibility);
                    bits&=bits-1;
                }
                return result;
            };
            if(std::popcount(~value)<=2)return "Everything except "+list(~value);
            if(std::popcount(value)<=2)return list(value);
            const int named=std::popcount(value&NamedLayerMask(project,visibility));
            const int unnamed=std::popcount(value)-named;
            if(named && unnamed)return std::format("{} named + {} unnamed",named,unnamed);
            return std::format("{} {} selected",named+unnamed,unnamed?"unnamed":"layers");
        }

        // Each return bit represents an explicit edit, including decisions on mixed values.
        std::uint32_t NamedBits(const char* label,std::uint32_t& value,const Descriptor& project,bool visibility,
                                LayerManager& manager,std::uint32_t mixed=0,const char* help=nullptr)
        {
            const auto summary=LayerSummary(value,mixed,project,visibility);
            E::PropertyRow row(label,help,std::min(E::Px(245),ImGui::CalcTextSize(summary.c_str()).x)+ImGui::GetFrameHeight());
            ImGui::SetNextWindowSizeConstraints({E::Px(268),0},{E::Px(410),E::Px(435)});
            if(!ImGui::BeginCombo("##bits",summary.c_str(),ImGuiComboFlags_HeightLarge)){
                if(ImGui::IsItemHovered())ImGui::SetTooltip("%s%s%s",summary.c_str(),help?"\n":"",help?help:"");
                return 0;
            }
            static std::array<char,97> search{};
            if(ImGui::IsWindowAppearing())search.fill(0);
            ImGui::SetNextItemWidth(-1);ImGui::InputTextWithHint("##filter","Search layers...",search.data(),search.size());
            std::uint32_t touched{};
            if(D::Button("Everything",D::ButtonKind::Compact)){value=~0u;touched=~0u;}
            ImGui::SameLine();if(D::Button("Nothing",D::ButtonKind::Compact)){value=0;touched=~0u;}
            if(mixed)ImGui::TextDisabled("%d shared, %d mixed",std::popcount(value&~mixed),std::popcount(mixed));
            else ImGui::TextDisabled("%d of 32 selected",std::popcount(value));
            const auto named=NamedLayerMask(project,visibility);
            auto rows=[&](std::uint32_t bits){
                while(bits){
                    const int i=std::countr_zero(bits);const auto bit=1u<<i;bits&=bits-1;
                    const auto name=project.LayerName(i,visibility);
                    if(search[0] && !ImStristr(name.c_str(),nullptr,search.data(),nullptr))continue;
                    bool on=(value&bit)!=0;
                    ImGui::PushID(i);ImGui::PushItemFlag(ImGuiItemFlags_MixedValue,(mixed&bit)!=0);
                    if(ImGui::Checkbox(name.c_str(),&on)){touched|=bit;if(on || (mixed&bit))value|=bit;else value&=~bit;}
                    ImGui::PopItemFlag();ImGui::PopID();
                }
            };
            // Keep search, summary and management reachable when all 32 choices are expanded.
            const bool expanded=ImGui::GetStateStorage()->GetBool(ImGui::GetID("##unnamed-open"));
            const int rowsShown=std::popcount(named)+(expanded || search[0]?std::popcount(~named):0)+2*(named!=~0u);
            ImGui::BeginChild("##layer-list",{0,std::min(E::Px(175),rowsShown*ImGui::GetFrameHeightWithSpacing()+E::Px(6))});
            rows(named);
            bool toggle=false;
            if(named!=~0u){
                const int unknownMixed=std::popcount(~named&mixed);
                const auto caption=std::format("Unnamed layers ({})",std::popcount(~named));
                ImGui::SetNextItemOpen(expanded || search[0],ImGuiCond_Always);
                const bool open=ImGui::TreeNodeEx("unnamed",ImGuiTreeNodeFlags_NoTreePushOnOpen,"%s",caption.c_str());
                toggle=ImGui::IsItemToggledOpen() && !search[0];
                if(unknownMixed)ImGui::TextDisabled("%d enabled  ·  %d mixed",std::popcount(~named&value&~mixed),unknownMixed);
                else ImGui::TextDisabled("%d enabled",std::popcount(~named&value));
                if(open || search[0])rows(~named);
            }
            ImGui::EndChild();
            if(toggle)ImGui::GetStateStorage()->SetBool(ImGui::GetID("##unnamed-open"),!expanded);
            ImGui::Separator();
            if(D::Button(visibility?"Manage Visibility Layers...":"Manage Collision Layers...",D::ButtonKind::Compact)){
                manager.request=visibility;ImGui::CloseCurrentPopup();
            }
            ImGui::EndCombo();return touched;
        }

        std::string Describe(const Project::Error& error)
        {
            const auto path = error.path.u8string();
            return path.empty() ? error.detail : error.detail + " (" + std::string(path.begin(),path.end()) + ")";
        }
        template<class T> bool Accepted(const Project::Result<T>& result, std::string& message)
        {
            if (!result) message = Describe(result.error());else message.clear();
            return result.has_value();
        }
        void DrawCascadeDistribution(std::array<float,5>& draft,int& boundary,int& dragged)
        {
            constexpr double nearClip=.1,farClip=1000.;
            constexpr std::array<const char*,4> names{"Near detail","Near–mid detail","Mid-distance detail","Long-distance detail"};
            constexpr ImU32 colors[]{IM_COL32(59,119,158,255),IM_COL32(56,122,130,255),IM_COL32(82,123,102,255),
                IM_COL32(145,122,74,255),IM_COL32(137,99,76,255)};
            ImGui::TextWrapped("Reference coverage  ·  0.1 to 1000 m");
            ImGui::TextDisabled("Logarithmic distance (m)");
            const ImVec2 origin=ImGui::GetCursorScreenPos();
            const float width=std::max(1.f,ImGui::GetContentRegionAvail().x),height=E::Px(32);
            ImGui::InvisibleButton("Reference boundaries",{width,height+E::Px(7)});
            auto x=[&](double distance){return origin.x+float(std::log(std::clamp(distance,nearClip,farClip)/nearClip)/std::log(farClip/nearClip))*width;};
            const auto mouse=ImGui::GetIO().MousePos.x;
            if(ImGui::IsItemActivated()){
                dragged=-1;float nearest=E::Px(10);
                for(int i=0;i<4;++i)if(float dx=std::abs(mouse-x(draft[i]));dx<nearest){nearest=dx;dragged=boundary=i;}
            }
            if(ImGui::IsItemActive() && dragged>=0 && ImGui::IsMouseDragging(0)){
                const float low=std::nextafter(dragged?draft[dragged-1]:float(nearClip),float(farClip));
                const float high=std::nextafter(dragged<3?draft[dragged+1]:float(farClip),float(nearClip));
                if(low<high)draft[dragged]=std::clamp(float(nearClip*std::pow(farClip/nearClip,std::clamp((mouse-origin.x)/width,0.f,1.f))),low,high);
            }
            if(!ImGui::IsItemActive())dragged=-1;
            auto* draw=ImGui::GetWindowDrawList();float left=origin.x;
            for(int i=0;i<5;++i){
                const float end=i==4?origin.x+width:std::max(left,x(draft[i]));
                draw->AddRectFilled({left,origin.y+E::Px(6)},{end,origin.y+height},colors[i]);
                char label[]{'C',char('1'+i),0};const auto size=ImGui::CalcTextSize(label);
                if(end-left>size.x+E::Px(3))draw->AddText({(left+end-size.x)*.5f,origin.y+(height+E::Px(6)-size.y)*.5f},IM_COL32_WHITE,label);
                if(i<4){const auto c=i==boundary?IM_COL32_WHITE:IM_COL32(182,196,211,255);
                    draw->AddLine({end,origin.y+E::Px(5)},{end,origin.y+height},c);
                    draw->AddTriangleFilled({end-E::Px(4),origin.y},{end+E::Px(4),origin.y},{end,origin.y+E::Px(6)},c);}
                left=end;
            }
            E::Tooltip("Drag a boundary or select it below and enter a precise distance.");
            ImGui::TextDisabled("Reference ends (m)");
            const float right=ImGui::GetCursorScreenPos().x+ImGui::GetContentRegionAvail().x;
            for(int i=0;i<5;++i){
                char text[32];ImFormatString(text,IM_ARRAYSIZE(text),"C%d  %.2f",i+1,i<4?draft[i]:float(farClip));
                if(i && ImGui::GetItemRectMax().x+ImGui::GetStyle().ItemSpacing.x+ImGui::CalcTextSize(text).x<=right)
                    ImGui::SameLine();
                ImGui::TextUnformatted(text);
            }
            if(!E::CameraCascadeSplits(draft,.1,1000,.1,1000))ImGui::TextWrapped("Draft boundaries must increase from near to far.");
            ImGui::SetNextItemWidth(-1);
            ImGui::Combo("##boundary",&boundary,names.data(),int(names.size()));
            E::Number("Ends at (m)",draft[boundary],.1f,"Distance from the reference camera. All four boundaries publish together.");
            ImGui::TextWrapped("C5 ends at the active camera far clip.");
        }

        void DrawLayerManager(LayerManager& editor,SceneDocument& doc,bool editing)
        {
            const auto requestedTab=editor.request;
            const bool requested=requestedTab.has_value();
            auto select=[&](int slot){
                editor.selected=slot;editor.name=doc.Project().LayerNames(editor.visibility)[slot];editor.error.clear();
            };
            auto enter=[&](bool visibility){
                if(editor.open && editor.visibility==visibility)return;
                if(editor.open)editor.drafts[editor.visibility]=LayerManager::Draft{editor.selected,editor.name,editor.error};
                editor.visibility=visibility;
                if(const auto& saved=editor.drafts[visibility]){
                    editor.selected=saved->selected;editor.name=saved->name;editor.error=saved->error;
                }else select(0);
                editor.open=true;
            };
            if(requested){enter(*requestedTab);editor.request.reset();}
            const bool visibility=editor.visibility;
            D::Subheading(visibility?"Visibility Layers":"Collision Layers");
            const auto named=NamedLayerMask(doc.Project(),visibility);
            ImGui::TextDisabled("%d of 32 layers named",std::popcount(named));
            E::Tooltip(visibility?"Layers control which objects a view shows.":"Layers control which bodies can collide.");
            ImGui::BeginChild("Slots",{0,std::clamp(ImGui::GetContentRegionAvail().y-E::Px(120),E::Px(55),E::Px(280))},true);
            auto slots=[&](std::uint32_t mask){
                while(mask){
                    int i=std::countr_zero(mask);mask&=mask-1;
                    ImGui::PushID(i);auto name=doc.Project().LayerName(i,visibility);
                    if(ImGui::Selectable(name.c_str(),editor.selected==i))select(i);
                    ImGui::PopID();
                }
            };
            slots(named);
            if(named!=~0u && ImGui::TreeNode("Remaining","Unnamed layers (%d)",std::popcount(~named))){slots(~named);ImGui::TreePop();}
            ImGui::EndChild();
            ImGui::BeginDisabled(!editing);
            ImGui::SetNextItemWidth(-1);
            bool save=ImGui::InputTextWithHint("##new-name",doc.Project().LayerName(editor.selected,visibility).c_str(),
                &editor.name,ImGuiInputTextFlags_EnterReturnsTrue);
            E::Tooltip("Renaming a layer preserves its assignments.");
            if(D::Button("Save name",D::ButtonKind::Primary) || save){
                auto result=doc.RenameLayer(editor.selected,editor.name,visibility);
                editor.error=result?std::string{}:result.error().detail;
            }
            ImGui::EndDisabled();ImGui::SameLine();
            if(D::Button("Cancel",D::ButtonKind::Secondary)){
                select(editor.selected);editor.drafts[visibility].reset();
            }
            if(!editor.error.empty())ImGui::TextWrapped("%s",editor.error.c_str());
        }

        std::optional<Vec3f> SurfaceUnderCursor(const MousePickFrameBuffer& target,const CameraSnapshot& camera,glm::uvec2 pixel)
        {
            // One depth sample on a delivered placement, using the picking image that identified the mesh.
            GLint framebuffer{},pack{};glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&framebuffer);
            glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
            constexpr std::array<GLenum,3> fields{GL_PACK_SKIP_PIXELS,GL_PACK_SKIP_ROWS,GL_PACK_SWAP_BYTES};
            std::array<GLint,fields.size()> before{};
            for(size_t i=0;i<fields.size();++i){glGetIntegerv(fields[i],&before[i]);glPixelStorei(fields[i],0);}
            glBindBuffer(GL_PIXEL_PACK_BUFFER,0);target.Buffer().Bind(FramebufferBinding::Read);
            float depth=1.f;glReadPixels(pixel.x,pixel.y,1,1,GL_DEPTH_COMPONENT,GL_FLOAT,&depth);
            glBindFramebuffer(GL_READ_FRAMEBUFFER,framebuffer);glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
            for(size_t i=0;i<fields.size();++i)glPixelStorei(fields[i],before[i]);
            if(!(depth>=0 && depth<1))return {};
            const auto extent=camera.Description().viewport.pixelSize;
            auto p=camera.NdcToWorld({2.*(pixel.x+.5)/extent.x-1,2.*(pixel.y+.5)/extent.y-1,2.*depth-1});
            return p?std::optional<Vec3f>(Vec3f(*p)):std::nullopt;
        }
        using SelectionOp=E::EntitySelection::SetOperation;

        struct MarqueeGesture {
            struct Icon { ImVec2 center; float radius; double depth; std::uint64_t id; bool eligible; };
            ImGuiID owner{};
            ImRect viewport;
            ImVec2 start{};
            std::uint64_t revision{};
            std::uint64_t pressedGuide{};
            SelectionOp operation=SelectionOp::Replace;
            bool dragged{},iconOverflow{};
            std::vector<int> pixels;
            std::vector<Icon> icons;

            void Cancel()
            {
                if(owner && ImGui::GetActiveID()==owner) ImGui::ClearActiveID();
                owner=0;dragged=false;iconOverflow=false;icons.clear();
            }
            ImRect Bounds(ImVec2 mouse) const
            {
                mouse=ImClamp(mouse,viewport.Min,viewport.Max);
                return {ImMin(start,mouse),ImMax(start,mouse)};
            }
            bool Collect(const MousePickFrameBuffer& target,const EntityPickTable& picks,SceneDocument& doc,
                         const std::unordered_map<std::uint64_t,std::uint64_t>& modelRoots,
                         ImRect bounds,std::vector<EntityRenderId>& result)
            {
                const auto& image=target.Buffer().Description();
                const auto size=viewport.GetSize();
                if(iconOverflow || !target || !image.Width || !image.Height || size.x<=0 || size.y<=0) return false;
                const double sx=image.Width/double(size.x),sy=image.Height/double(size.y);
                const auto x=[&](float v){return (v-viewport.Min.x)*sx;};
                const auto y=[&](float v){return (viewport.Max.y-v)*sy;};
                const int x0=std::clamp(int(std::floor(x(bounds.Min.x))),0,int(image.Width)-1);
                const int y0=std::clamp(int(std::floor(y(bounds.Max.y))),0,int(image.Height)-1);
                const int width=std::clamp(int(std::ceil(x(bounds.Max.x))),x0+1,int(image.Width))-x0;
                const int top=std::clamp(int(std::ceil(y(bounds.Min.y))),y0+1,int(image.Height));
                constexpr int maxPixels=1024*1024/sizeof(int);
                if(width>maxPixels)return false;
                const int rows=std::min(top-y0,maxPixels/width);
                pixels.resize(size_t(width)*rows);
                // The frontmost icon wins, using the same tie break as single picking.
                std::ranges::sort(icons,[](const Icon& a,const Icon& b){return a.depth!=b.depth?a.depth>b.depth:a.id>b.id;});
                std::unordered_set<std::uint64_t> roots;
                struct PackState {
                    GLint framebuffer{},pbo{},readBuffer{};
                    const std::array<GLenum,5> fields{GL_PACK_ALIGNMENT,GL_PACK_ROW_LENGTH,GL_PACK_SKIP_ROWS,GL_PACK_SKIP_PIXELS,GL_PACK_SWAP_BYTES};
                    std::array<GLint,5> saved{};
                    PackState(const MousePickFrameBuffer& target) {
                        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&framebuffer);glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pbo);
                        glBindBuffer(GL_PIXEL_PACK_BUFFER,0);target.Buffer().Bind(FramebufferBinding::Read);
                        glGetIntegerv(GL_READ_BUFFER,&readBuffer);glReadBuffer(GL_COLOR_ATTACHMENT0);
                        for(size_t i=0;i<fields.size();++i){glGetIntegerv(fields[i],&saved[i]);glPixelStorei(fields[i],i==0?4:0);}
                    }
                    ~PackState() {
                        for(size_t i=0;i<fields.size();++i)glPixelStorei(fields[i],saved[i]);
                        glReadBuffer(readBuffer);glBindFramebuffer(GL_READ_FRAMEBUFFER,framebuffer);glBindBuffer(GL_PIXEL_PACK_BUFFER,pbo);
                    }
                } restore(target);
                std::array<int,256> seen;seen.fill(EntityPickTable::InvalidPixel);
                for(int bottom=y0;bottom<top;bottom+=rows) {
                    const int height=std::min(rows,top-bottom);
                    glReadnPixels(x0,bottom,width,height,GL_RED_INTEGER,GL_INT,width*height*int(sizeof(int)),pixels.data());
                    if(glGetError()!=GL_NO_ERROR)return false;
                    // Composite only the intersecting icon discs over the released ID rectangle.
                    for(size_t n=0;n<icons.size();++n) {
                        const auto& icon=icons[n];const double cy=y(icon.center.y),cx=x(icon.center.x);
                        const int begin=std::max(bottom,int(std::ceil(cy-icon.radius*sy-.5)));
                        const int end=std::min(bottom+height,int(std::floor(cy+icon.radius*sy-.5))+1);
                        for(int py=begin;py<end;++py){
                            const double dy=(py+.5-cy)/sy;
                            const double half=sx*std::sqrt(std::max(0.,icon.radius*icon.radius-dy*dy));
                            const auto left=std::clamp(int(std::ceil(cx-half-.5))-x0,0,width);
                            const auto right=std::clamp(int(std::floor(cx+half-.5))+1-x0,left,width);
                            auto row=pixels.begin()+size_t(py-bottom)*width;
                            std::fill(row+left,row+right,icon.eligible?-2-int(n):EntityPickTable::InvalidPixel);
                        }
                    }
                    for(int code:std::span(pixels.data(),size_t(width)*height)){
                        auto& last=seen[static_cast<unsigned>(code)%seen.size()];
                        if(code==EntityPickTable::InvalidPixel || code==last)continue;
                        last=code;
                        if(code < -1)roots.insert(icons[size_t(-2-code)].id);
                        else if(auto picked=picks.Decode(code)){
                            if(auto live=doc.Scene().RenderData().Resolve(*picked)){
                                const std::uint64_t uuid=_Entity{*live,&doc.Scene()}.GetUUID();
                                auto root=modelRoots.find(uuid);roots.insert(root!=modelRoots.end()?root->second:uuid);
                            }
                        }
                        if(roots.size()>E::EntitySelection::Capacity)return false;
                    }
                }
                result.reserve(roots.size());
                for(const auto& entity:doc.Entities())
                    if(roots.contains(entity.id))if(auto id=doc.Resolve(entity.id))result.push_back(*id);
                return true;
            }
        };
        Quat SetNavigationPose(Camera::_EditorCamera& nav,const CameraSnapshotDesc& view)
        {
            const Quat orientation(view.orientation);
            const auto forward=orientation*Vec3f(0,0,-1);
            nav.m_Pitch=-std::asin(std::clamp(forward.y,-1.f,1.f));
            nav.m_Yaw=std::atan2(forward.x,-forward.z);
            nav.m_Position=Vec3f(view.position);nav.m_PositionDelta={};nav.m_PitchDelta=nav.m_YawDelta=0;
            nav.m_FocalPoint=nav.m_Position+nav.GetForwardDirection()*std::max(1.f,nav.GetDistance());
            nav.m_CameraMode=Camera::CameraMode::FLYCAM;nav.UpdateView();
            return glm::inverse(nav.GetOrientation())*orientation;
        }
    }

    #include "SceneViewport.inl"
    #include "BackgroundTasks.inl"

    struct ProjectEditorHost::PopupInput {
        ImGuiID clickedHeader{};
        bool watching{};
        Uint32 windowId{};
        HWND nativeWindow{};
        Uint8 previousSyswmState{};
        std::atomic_bool nativeDismiss{};

        static bool HasTransientPopup() {
            const auto& stack=ImGui::GetCurrentContext()->OpenPopupStack;
            return !stack.empty() && stack.back().Window && !(stack.back().Window->Flags & ImGuiWindowFlags_Modal);
        }
        static int SDLCALL ObserveWindow(void* data,SDL_Event* event) {
            auto& self=*static_cast<PopupInput*>(data);
            if(event->type==SDL_WINDOWEVENT && event->window.windowID==self.windowId &&
               event->window.event==SDL_WINDOWEVENT_FOCUS_LOST)
                self.nativeDismiss.store(true,std::memory_order_relaxed);
            if(event->type!=SDL_SYSWMEVENT)return 0;
            const auto* msg=event->syswm.msg;
            if(msg && msg->subsystem==SDL_SYSWM_WINDOWS && msg->msg.win.hwnd==self.nativeWindow){
                switch(msg->msg.win.msg){
                case WM_NCLBUTTONDOWN: case WM_NCLBUTTONDBLCLK:
                case WM_NCRBUTTONDOWN: case WM_NCMBUTTONDOWN:
                    self.nativeDismiss.store(true,std::memory_order_relaxed);
                }
            }
            return 0; // SDL event watches never consume native window actions.
        }
        void UpdateWatch(bool open,Uint32 ownerId) {
            if(watching==open)return;
            watching=open;
            if(open){
                windowId=ownerId;
                SDL_SysWMinfo info{};
                SDL_VERSION(&info.version);
                if(auto* window=SDL_GetWindowFromID(windowId);window && SDL_GetWindowWMInfo(window,&info) && info.subsystem==SDL_SYSWM_WINDOWS){
                    nativeWindow=info.info.win.window;
                    previousSyswmState=SDL_EventState(SDL_SYSWMEVENT,SDL_QUERY);
                    if(previousSyswmState!=SDL_ENABLE)SDL_EventState(SDL_SYSWMEVENT,SDL_ENABLE);
                }
                SDL_AddEventWatch(ObserveWindow,this);
            }else{
                SDL_DelEventWatch(ObserveWindow,this);
                if(nativeWindow && previousSyswmState!=SDL_ENABLE)SDL_EventState(SDL_SYSWMEVENT,previousSyswmState);
                nativeWindow=nullptr;
                nativeDismiss.store(false,std::memory_order_relaxed);
            }
        }
        ~PopupInput(){UpdateWatch(false,0);}
        bool TakeDismissal(Manager::InputManager& input) {
            if(!watching)return false;
            const bool escape=input.TakePopupDismissal();
            return nativeDismiss.exchange(false,std::memory_order_relaxed) || escape;
        }
        bool BeginHeader(const char* label) {
            if(!ImGui::IsMouseClicked(0))return D::BeginMenu(label);
            auto& context=*ImGui::GetCurrentContext();
            auto* bar=context.CurrentWindow;
            const ImGuiID id=bar->GetID(label);
            const bool wasOpen=ImGui::IsPopupOpen(id,ImGuiPopupFlags_None);
            const bool opened=D::BeginMenu(label);
            if(context.HoveredWindow==bar){
                const auto& item=opened?context.CurrentWindowStack.back().ParentLastItemDataBackup:context.LastItemData;
                if(item.ID==id && item.Rect.Contains(context.IO.MousePos)){
                    const bool switched=clickedHeader && clickedHeader!=id;
                    clickedHeader=id;
                    // Hover can switch siblings before their mouse-down. Adopt this header
                    // on its first click, retaining the native second-click toggle.
                    if(switched && wasOpen && !opened){
                        ImGui::OpenPopup(id);
                        return D::BeginMenu(label);
                    }
                }
            }
            return opened;
        }
    };

    // A project can be opened before a Session exists. The same window IDs,
    // layout and hierarchy widgets work with plain records during that interval.
    struct SceneWorkspace
    {
        unsigned openViews=1,activeView{};
        int dockNewSlot=-1;
        ImGuiID dockBeside{};
        int layout{},requestedLayout=-1,maximized=-1,focusAfterResize=-1;
        bool rebuildDocks{};
        ImVec2 dockExtent{};
        struct DockReference{ImGuiID node;ImVec2 host,size,applied;};
        std::vector<DockReference> dockReferences;
        ImGuiID sceneDock{};
        const char* DockedPanelName(unsigned slot)const {return layout || openViews!=1?viewTitles[slot]:"Viewport";}
        const char* PanelName(unsigned slot)const {
            return maximized==int(slot)?"Scene View###MaximizedSceneView":DockedPanelName(slot);
        }
        struct TreeRow {
            std::uint64_t id; unsigned depth; std::string name; D::Icon icon;
            bool branch=false,modelNode=false,expanded=false;
            EntityRenderId identity{};
            bool canHide{},visible{};
        };
        std::vector<TreeRow> hierarchyRows;
        std::array<char,96> hierarchySearch{};
    };

    static D::Icon HierarchyIcon(const EntityRecord& entity)
    {
        if (entity.model) return D::Icon::Models;
        if (entity.mesh) return D::Icon::Geometry;
        if (entity.light) return entity.light->kind==Component::RenderLightKind::Directional ? D::Icon::Sun :
            entity.light->kind==Component::RenderLightKind::Spot ? D::Icon::Spotlight : D::Icon::Lights;
        return entity.camera ? D::Icon::Camera : D::Icon::Folder;
    }

    static void DrawWorkspaceDock(SceneWorkspace& layout,const ImRect& sceneWork,bool selectInitialContentTab)
    {
        ImGui::SetNextWindowPos(sceneWork.Min);
        ImGui::SetNextWindowSize(sceneWork.GetSize());
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
        ImGui::PushFont(D::Font(D::Type::PanelHeading));
        ImGui::Begin("DockSpace Demo",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
            ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoBringToFrontOnFocus|ImGuiWindowFlags_NoNavFocus);
        const auto dock=ImGui::GetID("MyDockSpace");layout.sceneDock=dock;
        const auto extent=ImGui::GetContentRegionAvail();
        if(auto* root=ImGui::DockBuilderGetNode(dock);root && extent.x>0 && extent.y>0){
            const auto prior=selectInitialContentTab && !layout.dockExtent.x?root->Size:layout.dockExtent;
            if(selectInitialContentTab)layout.dockReferences.clear();
            if(prior.x>0 && prior.y>0 && (extent.x!=prior.x || extent.y!=prior.y)){
                // Keep the user's original split sizes as the resize basis. Scaling
                // rounded intermediate values cumulatively moves the divider on restore.
                std::erase_if(layout.dockReferences,[](const auto& ref){return !ImGui::DockBuilderGetNode(ref.node);});
                auto resize=[&](auto&& self,ImGuiDockNode* node)->void{
                    if(!node->IsSplitNode())return;
                    for(auto* child:node->ChildNodes){
                        auto ref=std::ranges::find(layout.dockReferences,child->ID,&SceneWorkspace::DockReference::node);
                        if(ref==layout.dockReferences.end()){
                            layout.dockReferences.push_back({child->ID,prior,child->SizeRef,child->SizeRef});
                            ref=std::prev(layout.dockReferences.end());
                        }
                        for(int axis=0;axis<2;++axis){
                            if(child->SizeRef[axis]!=ref->applied[axis]){
                                ref->host[axis]=prior[axis];ref->size[axis]=child->SizeRef[axis];
                            }
                            if(ref->size[axis]>0)
                                child->SizeRef[axis]=float(double(ref->size[axis])*extent[axis]/ref->host[axis]);
                        }
                        ref->applied=child->SizeRef;
                        self(self,child);
                    }
                };
                resize(resize,root);
            }
        }
        layout.dockExtent=extent;ImGui::DockSpace(dock);
        ImGui::End(); ImGui::PopFont(); ImGui::PopStyleVar();
    }

    struct ProjectEditorHost::Session : SceneViewport, SceneWorkspace
    {
        std::unique_ptr<SceneDocument> document;
        std::string sceneName;
        std::string saveName;
        bool saveAsRequested{};
        ProjectContent content;
        std::array<bool,VisualNames.size()> installedVisuals{};
        FrameSubmission submission;
        std::array<std::unique_ptr<SceneViewport>,3> auxiliary;
        unsigned pendingClose{},routeView{},nextAux{},renderedViews{},cachedViews{};
        std::string openingViewError;
        bool awaitingOpeningView{}, openingLayoutMeasured{}, openingViewPresented{};
        std::uint64_t tracedLightingRevision{}, tracedSelection{};
        bool tracedLightmap{}, tracedReflection{};
        int measuredMaximized=-1;
        NativeFramebufferPixelSize measuredWindow{};
        bool drawMeasuredLayout{};
        int resolutionTarget=-1; // Follow the active view until World Settings targets a specific one.
        float previewDragStartEV{};
        float exposureDraft{};
        int exposureDraftFrame=-1;
        unsigned exposureDraftSlot{};
        float DisplayExposure(unsigned slot) const
        {
            if(exposureDraftFrame==ImGui::GetFrameCount() && slot==exposureDraftSlot)return exposureDraft;
            if(pilot && slot==activeView)return pilot->view.exposureEV;
            return document->ViewSettings().exposureEV[slot];
        }
        ToneMapping DisplayToneMapping(unsigned slot) const
        {
            return pilot && slot==activeView?pilot->view.toneMapping:document->ViewSettings().toneMapping[slot];
        }
        static FramebufferResult ConfigureViews(ProjectEditorHost&, unsigned, const SceneViewSettings* = nullptr,
                                                bool primaryOnly = false);
        unsigned SettingsViewport() const { return resolutionTarget < 0 ? activeView : unsigned(resolutionTarget); }
        unsigned scenePreparations{},simulationUpdates{};
        bool preferencesDirty{};
        ViewUpdates updates=ViewUpdates::Adaptive;
        std::optional<E::PerformanceFrame> multiMetrics;
        std::uint64_t liveRevision{};
        std::uint64_t transformPreviewRevision{};
        bool hasTransformPreview{},previewChangesLightmap{};
        bool lightmapFallback{}, baseColorPreview{};
        bool UsesEmissiveSurfaces() const
        {
            const auto layout=LayoutOf(document->ActiveIndirectReceiver());
            return layout==LightmapLayout::EmissiveSurface || layout==LightmapLayout::EmissiveSurfaceReflections;
        }
        bool NeedsUnlitPreview() const
        {
            if(!lightmapFallback)return false;
            if(UsesEmissiveSurfaces())return true;
            // Saving a placement change requires Standard. It drops the
            // companion, but the stale map still has no incident light to
            // show. Never put the generic fallback under the camera EV.
            const auto& view=document->ViewSettings();
            return view.lightingQuality==LightingQuality::Standard && view.directionalLightmap &&
                view.directionalLightmap->fallbackSkyScale==0.f && !view.iblEnabled && !view.localProbe &&
                !view.UsesIrradianceField() && !view.reflectionVisibility &&
                std::ranges::none_of(document->Entities(),[](const auto& e){
                    return e.light && e.lightEnabled && e.light->intensity>0;
                });
        }
        std::string lightingError;
        SceneViewport& Pane(unsigned slot){return slot?*auxiliary[slot-1]:static_cast<SceneViewport&>(*this);}
        bool Captured()const {return dragging || marquee.owner || rightPending || GetInputManager()->PointerCapture()==Manager::InputLayer::View;}
        E::EntitySelection selection;
        MarqueeGesture marquee;
        struct GroupInspector {
            float exposureDraft{};
            int exposureFrame=-1;
            std::vector<EntityRenderId> members;
            std::array<std::array<char,48>,9> text{};
            std::array<bool,9> mixed{};
            std::uint64_t revision{};
            unsigned common{},any{};
            std::vector<size_t> indices;
            std::vector<std::uint64_t> uuids;
            struct Field { double value{};std::uint32_t differingBits{};bool mixed{};std::array<char,48> text{}; };
            std::unordered_map<ImGuiID,Field> fields;
            SceneAssetRef material;
            bool sameMaterial{},sameModel{};
            size_t modelSlot{},readSlot=SIZE_MAX;
            std::string slotLabel;
        } group;
        void SyncSelection(std::uint64_t preferred=0)
        {
            if(preferred)if(auto id=document->Resolve(preferred);id && selection.Contains(*id)){selected=preferred;return;}
            selected=0;
            if(!selection.ids.empty())if(auto live=document->Scene().RenderData().Resolve(selection.ids.back()))
                selected=_Entity{*live,&document->Scene()}.GetUUID();
        }
        std::vector<std::uint64_t> SelectedIds() const {
            std::vector<std::uint64_t> ids;ids.reserve(selection.ids.size());
            for(auto id:selection.ids)if(auto live=document->Scene().RenderData().Resolve(id))
                ids.push_back(_Entity{*live,&document->Scene()}.GetUUID());
            return ids;
        }
        void RestoreGroup(std::span<const std::uint64_t> saved) {
            std::vector<EntityRenderId> live;live.reserve(saved.size());
            for(auto uuid:saved)if(auto id=document->Resolve(uuid))live.push_back(*id);
            selection.SelectSet(document->Scene().RenderData(),live,SelectionOp::Replace);SyncSelection(selected);
        }
        void SelectGroup(std::span<const EntityRenderId> ids,SelectionOp op)
        {
            if(pilot || content.Dirty())return;
            if(!selection.SelectSet(document->Scene().RenderData(),ids,op)){
                message="The selection changed or exceeds the 4,096-entity limit.";return;
            }
            HideGizmo();content.ClearSelection();SyncSelection();
        }
        std::vector<EntityRenderId> lastOutlined,outline;
        std::vector<std::pair<EntityRenderId,std::uint16_t>> outlineParts;
        std::vector<std::uint16_t> outlineOwners;
        std::uint64_t outlineOwnersRevision{};
        std::uint64_t outlineRevision{};
        std::unordered_map<std::uint64_t,std::uint64_t> modelDrawRoots;
        std::vector<EntityRenderId> hierarchyOrder;
        std::unordered_set<std::uint64_t> openModels;
        std::uint64_t hierarchyRevision{};
        std::uint64_t selected{};
        bool showGrid=true, inspection=true;
        std::vector<FrameDebugLine> grid;
        std::array<char,96> indexedSearch{};
        std::unordered_set<std::uint64_t> folded;
        std::optional<SceneContents> clipboard;
        enum class Command{None,Empty,Child,Cut,Copy,Paste,Duplicate,Delete,Rename,Unparent,Focus,All,DropGroup,DropEach};
        Command viewportCommand{};
        bool rightPending{},rightMenu{},rightNavigated{};
        ImVec2 rightStart{},rightMotion{};
        std::uint64_t contextEntity{},renameEntity{};
        std::string renameText,componentSearch;
        LayerManager layerManager;
        std::vector<std::pair<size_t,std::uint64_t>> overlayEntities;
        ImGuiID bottomTabBeforeWorkspace{},workspaceReturnPanel{},lastScenePanel{};
        bool viewportActive{},focusOpenedScene{};
        std::optional<ImGuizmo::OPERATION> deferredDropTool;
        void MarkViewportActive() {
            if(!viewportActive)borderActivated=ImGui::GetTime();
            viewportActive=true;
        }
        bool scenePanelFocused{};
        double borderActivated=-1;

        E::EditorMode mode = E::EditorMode::Edit;
        E::SimulationState playback = E::SimulationState::Ready;
        EntityRecord propertyDraft;
        EntityRenderId propertyIdentity{};
        std::uint64_t propertyRevision{}, propertySubject{};
        Vec3f propertyRotation{}, lightDirection{0,0,-1};
        bool lightPending{},aimPending{},coneDirty{};
        std::array<float,2> coneDegrees{};
        std::array<double,3> dimensions{};
        bool dimensionAvailable{}, transformPending{};
        std::vector<SceneAssembly> assemblyDrafts;
        ModelColliderFit hullSettings;
        struct FitJob {
            std::uint64_t subject,revision;
            std::future<Result<FittedCollider>> result;
            std::shared_ptr<std::packaged_task<Result<FittedCollider>()>> queued;
            size_t reservation{};
            bool cancelled{};
        };
        std::optional<FitJob> fitJob;
        double lastFitMs{};
        std::uint64_t fitTimingSubject{},fitTimingRevision{},localPreview{},previewSubject{},previewRevision{};
        std::optional<CollisionShapeDesc> previewSource;
        std::uint64_t previewGeneration{},previewJobGeneration{};
        bool previewAttempted{};
        using PreviewTask=std::packaged_task<std::shared_ptr<const PhysicalShape>()>;
        std::shared_ptr<PreviewTask> pendingPreview;
        std::shared_ptr<const PhysicalShape> authoredPreview;
        std::future<std::shared_ptr<const PhysicalShape>> previewJob;
        struct ColliderGuides {
            struct Key {
                const SceneDocument* owner;
                std::uint64_t document, selection, local;
                const PhysicalShape* draft;
                int mode;
                bool grid;
                bool operator==(const Key&) const = default;
            };
            struct Instance {
                std::uint64_t id;
                std::size_t first, end;
                bool draft;
                float alpha;
                bool visible{};
                SceneBodyPose pose{};
            };
            std::optional<Key> key;
            std::vector<Instance> instances;
            std::vector<Vec3f> localVertices;
            std::vector<RetainedDepthLines::Vertex> vertices;
            std::size_t gridEnd{},ordinaryEnd{};
            std::uint64_t live{},preview{};
            E::SimulationState playback{};
        };
        std::optional<ColliderGuides> colliderGuides;
        bool colliderBufferActive{};
        std::uint64_t colliderRevision{};
        RetainedDepthLines PrepareColliderGuides(int mode,bool includeGrid,float pixelsPerDip);
        E::ImpulseParameters impulse;
        struct PendingImpulse {
            std::uint64_t revision{};
            E::ImpulseParameters parameters;
            std::vector<std::pair<EntityRenderId,PhysicsBodyHandle>> targets;
        };
        std::optional<PendingImpulse> pendingImpulse;
        bool viewportFocused{}, viewportHovered{};
        struct Pilot {
            std::uint64_t target, revision;
            Camera::_EditorCamera navigator;
            CameraSnapshotDesc view;
            Mat4 parent;
            Quat parentRotation, orientationOffset;
        };
        std::optional<Pilot> pilot;
        std::optional<Project::SceneViewSettings> pendingView;
        std::optional<LightingQuality> lightingEdit;
        std::uint64_t qualityRevision{};
        std::array<std::array<EntityRenderId,4>,4> shadowOwners{};
        std::uint64_t appliedViewRevision=~std::uint64_t{};
        bool authoredProjectSky{};
        float authoredSkyScale=1.f;
        std::weak_ptr<const EnvironmentGeneration> authoredLighting;
        void RefreshSceneEnvironment(){
            std::shared_ptr<const EnvironmentGeneration> lighting;
            authoredProjectSky=document->UsesProjectSky(&authoredSkyScale,&lighting);
            authoredLighting=lighting;
        }
        std::uint64_t appliedSkyGeneration=~std::uint64_t{};
        E::PerformanceMetrics performance;
        bool profilerExpanded{},moveProfiler{};
        ImGuiID restoreDock{};
        ImVec2 restorePos{},restoreSize{};
        bool diagnosticsVisible{},measuring{},ownsStepObserver{};
        double physicsMs=-1,stepMs=-1;
        std::uint64_t observedWorld{};
        std::optional<unsigned> sampleEdit;
        std::optional<bool> replay;
        std::array<bool,SceneViewSettings::SampleLevels.size()> admittedSamples{};
        unsigned shadowMapLimit{};
        float anisotropyLimit{1.f};
        std::array<unsigned,3> sampledShadowSizes{};
        struct ShadowReadback {
            EntityRenderId light;
            unsigned resolution{},projections{},updated{};
            Component::LightShadowFilter filter{};
        };
        std::array<ShadowReadback,4+MaxViewSpotShadows> shadowReadback{};
        std::uint64_t shadowPayload{};
        FrameSubmissionStats::Lighting viewLighting{};
        std::string lightCapacityMessage;
        int cascadeBoundary{},draggedBoundary=-1;
        std::uint64_t worldRevision{};
        Vec3f gravityDraft{};
        PhysicsWorldSleepSettings sleepDraft{};
        ProjectSolverDefaults solverDraft{};
        std::uint64_t solverRevision{};
        SceneViewSettings viewDraft{};
        double nextMemorySample{};
        std::int64_t availableVram=-1,workingSet=-1;
        int activeBodies=-1,sleepingBodies=-1;
        std::string message,sampleError,displayedMessage;
        std::array<std::string,4> hdrProbes;
        std::uint64_t feedbackRevision{};
        ImGuizmo::OPERATION tool = ImGuizmo::TRANSLATE;
        E::GroupPivot pivotMode=E::GroupPivot::Median;
        struct SelectionExtent {
            std::vector<EntityRenderId> members;
            std::uint64_t revision{};
            Vec3f mean{}, center{}, frameCenter{};
            float radius{};
        } extent;
        void MeasureSelection()
        {
            if(extent.revision==document->Revision() && extent.members==selection.sorted)return;
            extent.members=selection.sorted;extent.revision=document->Revision();
            auto& scene=document->Scene();
            glm::dvec3 sum{},lo(DBL_MAX),hi(-DBL_MAX),originLo(DBL_MAX),originHi(-DBL_MAX);
            size_t origins=0;bool bounded=false;
            auto includeMesh=[&](_Entity entity){
                auto dim=document->Resources().Dimensions(entity);
                if(!dim || dim->status!=BoundsStatus::Valid)return;
                if(auto world=E::GizmoWorldMatrix(scene,entity)){
                    auto bounds=TransformBounds(dim->geometry.bounds,*world);
                    if(bounds.CanCull()){for(int i=0;i<3;++i){lo[i]=std::min(lo[i],bounds.minimum[i]);hi[i]=std::max(hi[i],bounds.maximum[i]);}bounded=true;}
                }
            };
            for(auto id:selection.ids)if(auto live=scene.RenderData().Resolve(id)){
                _Entity entity{*live,&scene};
                if(auto world=E::GizmoWorldMatrix(scene,entity)){
                    const glm::dvec3 p((*world)[3]);sum+=p;originLo=glm::min(originLo,p);originHi=glm::max(originHi,p);++origins;
                }
                if(auto model=document->ModelBinding(entity.GetUUID()))for(const auto& draw:model->draws)
                    includeMesh(scene.GetEntityByUUID(draw.entity));
                else if(entity.HasAllComponents<Component::MeshRendererComponent>())includeMesh(entity);
            }
            extent.mean=origins?Vec3f(sum/double(origins)):Vec3f(0);
            extent.center=bounded?Vec3f((lo+hi)*.5):extent.mean;
            if(origins){lo=glm::min(lo,originLo);hi=glm::max(hi,originHi);}
            extent.frameCenter=origins||bounded?Vec3f((lo+hi)*.5):extent.mean;
            extent.radius=origins||bounded?float(glm::length(hi-lo)*.5):0.f;
        }
        bool localAxes{}, dragging{};
        E::TransformSession gesture;
        Mat4 rawHandle{1};
        int movePlane=-1;
        std::string placementIssue;
        void ClearPlacementIssue(){
            if(!placementIssue.empty() && message==placementIssue)message.clear();
            placementIssue.clear();
        }
        E::PlacementScene space;
        std::uint64_t spaceRevision=UINT64_MAX;
        bool spaceHasSelection{};
        std::vector<EditorTransformEdit> lastValid;
        std::vector<Mat4> candidateWorld,rootDelta;
        std::vector<unsigned char> resolvedWorld;
        Mat3 placementHeading{1};
        const E::PlacementPreferences* snapping{};
        void PrepareSpace(bool selectedSet){
            if(spaceRevision==document->Revision() && spaceHasSelection==selectedSet)return;
            space.Collect(*document,selectedSet?gesture.preview.Span():std::span<const EditorTransformEdit>{});
            spaceRevision=document->Revision();spaceHasSelection=selectedSet;
        }
        int gizmoAxis{};
        bool gizmoActive{};
        bool independentEscapeOwner{};
        void ActivateGizmo(ImGuizmo::OPERATION selectedTool)
        {
            if (dragging) EndGesture();
            tool=selectedTool;
            gizmoAxis=tool==ImGuizmo::SCALE ? 3 : 0;
            gizmoActive=true;
        }
        void HideGizmo()
        {
            if (!gizmoActive) return;
            EndGesture();
            gizmoActive=false;
        }
        void ClearTransformPreview()
        {
            if (hasTransformPreview && document->Scene().PreviewEditorTransforms({})) {
                hasTransformPreview=false;
                ++transformPreviewRevision;
            }
        }
        void EndGesture(bool commit=false)
        {
            const auto& number=gesture.number;
            if (number.fieldId && ImGui::GetActiveID()==number.fieldId) ImGui::ClearActiveID();
            if (ImGuizmo::IsUsing()) ImGuizmo::Enable(false);
            if (dragging) {
                ClearTransformPreview();
                if (commit && gesture.dirty && !gesture.invalid)
                    Accepted(document->SetTransforms(gesture.proposal.Span(),gesture.individualAncestors.empty()?
                        EditorTransformHierarchy::Roots:EditorTransformHierarchy::AuthoredLocal),message);
            }
            dragging=false;lastValid.clear();if(spaceHasSelection)spaceRevision=UINT64_MAX;
            gesture.Reset(document->Revision());
        }
        bool BeginGesture(const Mat4& pivot,bool rootTranslation=false)
        {
            if (dragging) return gesture.generation==document->Revision();
            ClearPlacementIssue();
            if(snapping && (snapping->surface || snapping->avoid) && document->WorkingPosesDiffer()){
                message="Commit or reset the working poses before constrained placement.";return false;
            }
            gesture.Reset(document->Revision());
            auto& scene=document->Scene();
            auto& g=gesture;
            g.world.clear();g.parentWorld.clear();g.individualAncestors.clear();
            const bool individual=!rootTranslation && pivotMode==E::GroupPivot::Individual && tool!=ImGuizmo::TRANSLATE;
            std::unordered_map<std::uint64_t,size_t> roots;
            std::vector<std::uint64_t> ancestors;
            try {
                for (const auto id:selection.ids) {
                    const auto live=scene.RenderData().Resolve(id);
                    if (!live) return false;
                    const _Entity entity{*live,&scene};
                    std::uint64_t ancestor{};
                    if (!scene.GetBodyBinding(entity)) for (auto parent=entity.GetParent();parent;parent=parent.GetParent())
                        if (selection.Contains(scene.RenderData().Identify(parent).value_or(EntityRenderId{}))) {ancestor=parent.GetUUID();break;}
                    if (ancestor && !individual) continue;
                    if(individual){roots.emplace(entity.GetUUID(),g.world.size());ancestors.push_back(ancestor);}
                    const auto value=scene.ReadEditorTransform(id);
                    const auto world=E::GizmoWorldMatrix(scene,entity);
                    const auto parent=entity.GetParent();
                    const auto parentWorld=parent ? E::GizmoWorldMatrix(scene,parent) : std::optional<Mat4>(Mat4(1));
                    if (!value || !world || !parentWorld || std::abs(glm::determinant(*parentWorld))<=1.e-7f) return false;
                    const auto body=scene.GetBodyBinding(entity).value_or(PhysicsBodyHandle{});
                    g.preview.edits.push_back({id,parent ? scene.RenderData().Identify(parent).value_or(EntityRenderId{}) : EntityRenderId{},
                        body,*value,*value});
                    g.world.push_back(*world);g.parentWorld.push_back(body ? Mat4(1) : *parentWorld);
                }
                if (g.world.empty()) return false;
                if(individual)for(auto ancestor:ancestors)g.individualAncestors.push_back(ancestor?roots.at(ancestor):SIZE_MAX);
                g.preview.count=g.world.size();g.preview.parentWorld=g.parentWorld;g.proposal=g.preview;
            } catch (const std::bad_alloc&) {message="Insufficient memory for this selection.";return false;}
            rawHandle=g.gizmo=g.pivot=g.dragOrigin=g.origin=pivot;
            lastValid.clear();spaceRevision=UINT64_MAX;
            if(auto live=document->Find(selected))if(auto w=E::GizmoWorldMatrix(scene,scene.GetEntityByUUID(live->id)))placementHeading=Mat3(*w);
            if(snapping && (snapping->surface || snapping->avoid))PrepareSpace(true);
            dragging=true;
            return true;
        }

        bool SurfaceMove(Mat4& next,int axis,const std::optional<CameraRay>& ray,bool exact)
        {
            const auto& p=*snapping;auto& g=gesture;const Vec3f start(g.origin[3]),raw(next[3]);
            if(!ray){message="No eligible surface under the cursor.";return false;}
            bool exceeded=false;
            auto hit=space.Ray(Vec3f(ray->origin+ray->direction*ray->tNear),Vec3f(ray->direction),float(ray->tFar-ray->tNear),p.targets,&exceeded);
            if(exceeded){message="Surface triangle query budget reached. Use Collider bounds or shorten the view range.";return false;}
            if(!hit){message="No eligible surface. Previous placement retained.";return false;}
            const auto n=hit->normal;
            const Mat3 align=p.align?E::AlignPlacement(placementHeading,n):Mat3(1);
            const Mat4 around=glm::translate(Mat4(1),start)*Mat4(align)*glm::translate(Mat4(1),-start);
            float support=FLT_MAX;
            for(const auto& part:space.moving)if(!part.bound || part.collider){
                const auto b=part.box.Transformed(around);
                support=std::min(support,glm::dot(b.center,n)-b.Radius(n));
            }
            if(support==FLT_MAX)support=glm::dot(start,n);
            const float distance=glm::dot(hit->point,n)+p.offset-support;
            const bool line=axis>=0 && axis<3,plane=movePlane>=0 && movePlane<3 && !line;
            Vec3f projection=n,delta=raw-start;
            if(line){
                const auto a=glm::normalize(Vec3f(g.origin[axis]));projection=a*glm::dot(a,n);
            }else if(plane){
                const auto a=glm::normalize(Vec3f(g.origin[movePlane]));projection-=a*glm::dot(a,n);
            }else if(!exact)delta=hit->point-start;
            const float error=distance-glm::dot(delta,n);
            if(exact){
                if(std::abs(error)>PhysicsPlacementSettings::ContactTolerance ||
                    (p.align && glm::dot(glm::normalize(placementHeading[1]),n)<.99999f)){
                    message="Exact value misses surface contact or alignment. Adjust the value or disable Surface snapping.";return false;
                }
                if(!space.moving.empty() && !std::ranges::any_of(space.moving,[&](const auto& part){
                    return (!part.bound || part.collider) && space.Supports(part.box.Transformed(glm::translate(Mat4(1),delta)),*hit,p.offset);
                })){message="Exact value has no supporting surface beneath the footprint.";return false;}
                return true;
            }
            const float denom=glm::dot(projection,n);
            if(denom>1.e-7f)delta+=projection*(error/denom);
            else if(std::abs(error)>PhysicsPlacementSettings::ContactTolerance){
                message="Surface contact is outside this handle's axis or plane.";return false;
            }
            if(p.grid){
                glm::vec3 a;std::optional<Vec3f> b;
                if(line && denom<1.e-7f)a=Vec3f(g.origin[axis]);
                else if(plane && denom>1.e-7f)a=glm::cross(Vec3f(g.origin[movePlane]),n);
                else if(!line){
                    a=glm::normalize(glm::cross(std::abs(n.y)<.9f?Vec3f(0,1,0):Vec3f(0,0,1),n));b=glm::cross(n,a);
                }else a={};
                if(glm::dot(a,a)>1.e-6f){
                    const auto anchor=start+(denom>1.e-7f?projection*(distance/denom):Vec3f(0));
                    delta=E::SnapTranslation(anchor,start+delta,a,b,p.gridSteps[p.gridStep],p.relative)-start;
                }
            }
            const Mat4 change=glm::translate(Mat4(1),delta)*around;
            bool supported=space.moving.empty();
            for(const auto& part:space.moving)if((!part.bound || part.collider) && space.Supports(part.box.Transformed(change),*hit,p.offset)){supported=true;break;}
            if(!supported){message="The snapped support falls outside the hit surface.";return false;}
            next=change*g.origin;return true;
        }

        bool CheckPlacement(bool translation,bool alignedMove=false)
        {
            auto& g=gesture;
            const auto count=g.proposal.count;candidateWorld.resize(count);rootDelta.resize(count);resolvedWorld.assign(count,0);
            // The selected order need not be parent-first for Individual Origins.
            auto resolve=[&](auto&& self,size_t i)->void{
                if(resolvedWorld[i])return;
                auto parent=g.parentWorld[i];
                if(i<g.individualAncestors.size() && g.individualAncestors[i]!=SIZE_MAX){
                    const auto a=g.individualAncestors[i];self(self,a);parent=rootDelta[a]*parent;
                }
                const auto& pose=g.proposal.edits[i].after;
                candidateWorld[i]=parent*glm::translate(Mat4(1),pose.translation)*glm::mat4_cast(pose.rotation)*glm::scale(Mat4(1),pose.scale);
                rootDelta[i]=candidateWorld[i]*glm::inverse(g.world[i]);resolvedWorld[i]=1;
            };
            for(size_t i=0;i<count;++i)resolve(resolve,i);
            g.poses.clear();
            for(const auto& edit:g.proposal.Span())if(edit.body){
                PhysicsPlacementPose pose{edit.body,edit.after.translation,edit.after.rotation};
                if(edit.before.scale!=edit.after.scale){pose.scale=edit.after.scale;pose.referenceScale=edit.before.scale;}
                g.poses.push_back(pose);
            }
            if(!g.poses.empty()){
                auto* physics=document->Scene().GetPhysicsSystem();auto* world=physics?physics->GetPhysicsWorld():nullptr;
                if(!world){message="Operational collider query unavailable.";return false;}
                PhysicsPlacementSettings options;options.preserveExistingContacts=true;
                auto check=world->QueryEditorPlacement(g.poses,options);
                if(!check){
                    message=check.error().code==PhysicsBodyErrorCode::Penetration?
                        "Placement intersects a published collider. Move to a clear position.":std::string(check.error().operation);
                    return false;
                }
            }
            for(const auto& part:space.moving){
                if(part.bound && !part.collider)continue;
                const auto destination=part.box.Transformed(rootDelta[part.root]);
                if(alignedMove){
                    auto swept=part.box;swept.center=destination.center;
                    if(!space.ClearPath(part.box,swept,true)){message="The surface move crosses an obstacle.";return false;}
                }
                if(!space.ClearPath(part.box,destination,translation,part.collider)){
                    message=translation?"Blocked along the translation path. Previous valid placement retained.":"Resulting bounds overlap. Previous valid placement retained.";
                    return false;
                }
            }
            return true;
        }

        void DropSelection(bool each,const E::PlacementPreferences& prefs)
        {
            HideGizmo();
            if(document->WorkingPosesDiffer()){message="Commit or reset the working poses before dropping the selection.";return;}
            if(!BeginGesture(Mat4(1),true)){message="The selection has no editable root.";return;}
            PrepareSpace(true);auto& g=gesture;
            std::vector<float> distances(g.preview.count);float common=FLT_MAX;
            for(size_t i=0;i<distances.size();++i){
                const auto value=space.DropDistance(i,prefs.targets);
                if(!value && each){EndGesture();message="A selected root has no support below it. The selection was retained.";return;}
                distances[i]=value.value_or(FLT_MAX);common=std::min(common,distances[i]);
            }
            if(common==FLT_MAX){EndGesture();message="No eligible support below the selection.";return;}
            if(each && !space.IndependentLandingsClear(distances)){EndGesture();message="Independent landings would overlap. Use Drop to Ground to keep their spacing.";return;}
            for(size_t i=0;i<distances.size();++i){
                const float distance=each?distances[i]:common;
                auto& edit=g.proposal.edits[i];
                const Vec3f shift{0,-distance,0};
                edit.after.translation=edit.before.translation+Vec3f(glm::inverse(g.parentWorld[i])*glm::vec4(shift,0));
            }
            if(prefs.avoid && !CheckPlacement(true)){EndGesture();return;}
            g.dirty=true;EndGesture(true);
        }

        void PreviewTransform(E::TransformTool operation,Mat4 matrix,float factor,int axis,const std::optional<CameraRay>& ray={})
        {
            auto& g=gesture;
            auto& n=g.number;
            const bool numeric=n.editing;
            n.axis=axis;
            const bool constrained=snapping && (snapping->avoid || (snapping->surface && operation==E::TransformTool::Translate));
            auto reject=[&]{
                placementIssue=message;
                g.invalid=numeric;
                g.dirty=!lastValid.empty();
                if(g.dirty)g.proposal.edits=lastValid;
            };
            if(constrained && snapping->surface && operation==E::TransformTool::Translate && !SurfaceMove(matrix,axis,ray,numeric)){reject();return;}
            // The shared provider distinguishes axis scale from uniform scaling.
            n.editing=numeric || (operation==E::TransformTool::Scale && axis>=0 && axis<3);
            const bool staged=E::StageGroupTransform(g,matrix,factor,operation,pivotMode==E::GroupPivot::Individual ? 2:1,localAxes ? 1:0,selection.count,message,constrained && snapping->surface && snapping->align && !numeric);
            n.editing=numeric;
            if (!staged){if(constrained)reject();return;}
            if(constrained && snapping->avoid){
                const bool translated=operation==E::TransformTool::Translate;
                bool rotated=false;
                if(translated && snapping->surface && snapping->align){
                    for(int i=0;i<3;++i)rotated|=glm::length(Vec3f(matrix[i]-g.origin[i]))>1.e-5f;
                }
                if(!CheckPlacement(translated && !rotated,translated && rotated)){reject();return;}
            }
            if (!document->Scene().PreviewEditorTransforms(g.proposal.Span())) {
                message="The selected transform could not be previewed.";g.invalid=true;return;
            }
            previewChangesLightmap=document->ViewSettings().directionalLightmap &&
                document->PreviewChangesLightmap(g.proposal.Span());
            hasTransformPreview=true;
            ++transformPreviewRevision;
            ClearPlacementIssue();
            g.gizmo=matrix;g.invalid=false;if(constrained)lastValid=g.proposal.edits;
        }

        void PreviewNumber(E::TransformTool operation,float value)
        {
            auto& g=gesture;
            const int axis=g.number.axis;
            const bool scale=operation==E::TransformTool::Scale;
            g.number.staged=value;
            if (value==(scale ? 1.f : 0.f)) {
                ClearTransformPreview();
                g.gizmo=g.origin;g.dirty=g.invalid=false;lastValid.clear();ClearPlacementIssue();
                return;
            }
            Mat4 next=g.origin;
            if (scale) {
                for (int i=0;i<3;++i) if (axis==3 || i==axis) next[i]*=value;
            } else {
                const auto direction=glm::normalize(Vec3f(next[axis]));
                if (operation==E::TransformTool::Translate) next[3]+=glm::vec4(direction*value,0);
                else {
                    const auto q=glm::angleAxis(glm::radians(std::remainder(value,360.f)),direction);
                    for (int i=0;i<3;++i) next[i]=glm::vec4(q*Vec3f(next[i]),0);
                }
            }
            std::optional<CameraRay> ray;
            if(snapping && snapping->surface && operation==E::TransformTool::Translate){
                const auto up=snapping->align && !g.world.empty()?glm::normalize(Vec3f(g.world.front()[1])):Vec3f(0,1,0);
                float extent=1.f;
                for(const auto& part:space.moving)extent=std::max(extent,glm::length(part.box.center-Vec3f(g.origin[3]))+part.box.Radius(up)+std::abs(snapping->offset)+1.f);
                ray.emplace();ray->origin=glm::dvec3(Vec3f(next[3])+extent*up);ray->direction=-glm::dvec3(up);ray->tNear=0;ray->tFar=2.*extent;
            }
            PreviewTransform(operation,next,value,axis,ray);
        }

        Session(std::unique_ptr<SceneDocument> doc, FrameSubmission submit, EntityRenderId identity,ThumbnailService&& worker,
            ProjectContent::LibraryResult library)
            : document(std::move(doc)), content(*document,std::move(worker),std::move(library)), submission(std::move(submit))
        {
            sceneName=SceneLabel(document->Project().startupScene);
            view=identity;
            for (std::size_t i=0;i<installedVisuals.size();++i) installedVisuals[i]=InstalledVisualAvailable(static_cast<InstalledVisual>(i));
            for(int i=-24;i<=24;++i){
                const float p=float(i);
                const Vec4f neutral=i%5?Vec4f(.17f,.19f,.22f,1):Vec4f(.26f,.28f,.32f,1);
                grid.push_back({{p,0,-24},{p,0,24},i?neutral:Vec4f(.22f,.32f,.55f,1)});
                grid.push_back({{-24,0,p},{24,0,p},i?neutral:Vec4f(.46f,.23f,.24f,1)});
            }
            InitializeCamera(*document,message);
        }
    };

#include "SceneViewportWorkspace.inl"
#include "SceneOpening.inl"
#include "OpeningViewport.inl"

    ProjectEditorHost::ProjectEditorHost(fs::path settings, std::optional<fs::path> direct)
        : BaseApp(ApplicationStartup::ProjectBrowser), popupInput(std::make_unique<PopupInput>()), browser(settings), preferences(std::move(settings))
    {
        if (direct) Request({std::move(*direct), {}});
    }
    ProjectEditorHost::~ProjectEditorHost()
    {
        if(resizeWindowId)SDL_DelEventWatch(ObserveNativeEvent,this);
        if(session)SaveViewWorkspace();
    }

    int SDLCALL ProjectEditorHost::ObserveNativeEvent(void* data,SDL_Event* event)
    {
        auto& host=*static_cast<ProjectEditorHost*>(data);
        if(std::this_thread::get_id()!=host.resizeThread)return 0;
        if(event->type==SDL_MOUSEBUTTONDOWN && event->button.button==SDL_BUTTON_LEFT){
            host.pendingSceneDoubleClick=event->button.windowID==host.resizeWindowId && event->button.clicks==2;
            return 0;
        }
        if(event->type!=SDL_WINDOWEVENT || event->window.windowID!=host.resizeWindowId)return 0;
        if(event->window.event==SDL_WINDOWEVENT_FOCUS_LOST)host.pendingSceneDoubleClick=false;
        if(event->window.event!=SDL_WINDOWEVENT_SIZE_CHANGED)return 0;
        // The Windows sizing loop runs inside SDL_PollEvent. Only its owner thread
        // may service the framebuffer here. Ordinary resizes use the normal frame loop.
        GUITHREADINFO gui{sizeof(gui)};
        if(!GetGUIThreadInfo(GetCurrentThreadId(),&gui) || !(gui.flags&GUI_INMOVESIZE))return 0;
        if(host.renderingViewportFrame || !host.session || host.progress || host.confirmClose || host.showingBrowser ||
           host.SettingsActive() || host.session->content.AssetWorkspaceActive() || host.IsRenderingSuspended())return 0;
        host.GetWindow()->RefreshDimensions();
        const auto size=host.GetWindow()->GetFramebufferPixelSize();
        if(size.Width && size.Height && size!=host.session->measuredWindow && host.GetWindow()->IsCurrent())host.Render();
        return 0;
    }

    ApplicationInitializationResult ProjectEditorHost::Initialize(const std::initializer_list<WindowProperties>& properties)
    {
        if (auto result = BaseApp::Initialize(properties); !result) return result;
        auto programs = preferences / "ShaderPrograms";
        // Keep explicitly isolated cold/warm traces out of the user's cache,
        // including its bounded eviction policy.
        if (SDL_getenv("GENGINE_REVIEW_LOADING_TRACE"))
            if (const auto* path = SDL_getenv("GENGINE_REVIEW_SHADER_CACHE"); path && *path)
                if (auto root = PathFromUtf8(path); root.is_absolute()) programs = root / "ShaderPrograms";
        shaderReload = std::make_unique<SceneShaderReload>(programs);
        const auto path = (preferences / "imgui.ini").u8string();
        iniFilename.assign(path.begin(),path.end());
        ImGui::GetIO().IniFilename = iniFilename.c_str();
        E::Numeric::Reset();
        display.vsync=properties.size()?properties.begin()->m_IsVsync:true;
        display.limit=GetManualFrameRateLimit();
        std::ifstream displayFile(preferences/"display.txt");
        int version{},vsync{},overlay{},open{};unsigned cap{};
        if(displayFile>>version>>vsync>>cap>>overlay>>open && version==1 && (vsync==0||vsync==1) &&
            (cap==0||cap==30||cap==60||cap==120||cap==144||cap==165||cap==240) &&
            overlay>=0 && overlay<=2 && (open==0||open==1)) {
            display={.overlay=overlay,.vsync=bool(vsync),.profilerOpen=bool(open),.limit=cap};
            int iconSize{};
            bool lights{},cameras{},selected{},all{},transform{},physics{};
            if(displayFile>>lights>>cameras>>selected>>all>>transform>>physics>>iconSize && iconSize>=16 && iconSize<=64){
                display.lightIcons=lights;display.cameraIcons=cameras;display.selectedBounds=selected;display.allBounds=all;
                display.transform=transform;display.iconSize=iconSize;
                display.colliderMode=physics?2:0;
                int mode{},pivot{};
                if(displayFile>>mode>>pivot && mode>=0 && mode<=2 && pivot>=0 && pivot<=3){
                    display.colliderMode=mode;display.pivotMode=pivot;
                    E::PlacementPreferences p;
                    if(displayFile>>p.grid>>p.rotation>>p.scale>>p.surface>>p.avoid>>p.relative>>p.align
                        >>p.gridStep>>p.rotationStep>>p.scaleStep>>p.targets>>p.offset &&
                        size_t(p.gridStep)<p.gridSteps.size() && size_t(p.rotationStep)<p.rotationSteps.size() &&
                        size_t(p.scaleStep)<p.scaleSteps.size() && p.targets>=0 && p.targets<=2 &&
                        std::isfinite(p.offset) && std::abs(p.offset)<=1000.f) placement=p;
                }
            }
            SetManualFrameRateLimit(cap);
            if(SDL_GL_SetSwapInterval(vsync)!=0)browser.diagnostic=std::string("VSync request: ")+SDL_GetError();
        }
        // Older display files end after the placement preferences.
        bool hierarchy,propertiesOpen,world,content,diagnostics,legacy;
        if(displayFile>>hierarchy>>propertiesOpen>>world>>content>>diagnostics>>legacy){
            display.hierarchy=hierarchy;display.properties=propertiesOpen;display.world=world;
            display.content=content;display.diagnostics=diagnostics;display.legacyTheme=legacy;
            if(displayFile>>display.bottomCollapsed){
                for(auto& tab:display.bottomTabSelection)if(!(displayFile>>tab))break;
                bool numpad{};
                if(displayFile>>numpad)display.numpadCameraShortcuts=numpad;
            }
        }
        D::SetLegacyTheme(display.legacyTheme);
        uiScalePercent=D::DefaultScalePercent;
        int saved{};
        std::ifstream input(preferences/"ui-scale.txt");
        if(input>>saved && (input>>std::ws).eof() && std::ranges::find(D::ScalePercentages,saved)!=D::ScalePercentages.end())
            uiScalePercent=saved;
        if(!D::InstallFonts(uiScalePercent))
            return std::unexpected(PlatformError{PlatformErrorCode::UserInterface,"Editor typography","Could not load the installed Inter and Noto font resources."});
        m_ViewportBounds[0]=m_ViewportBounds[1]=Vec2f(0);
        auto view=GetInputManager()->Subscribe(Manager::InputLayer::View,[this](Manager::InputDelivery& delivery) {
            if (!session) return;
            auto& s=*session;
            const auto& event=delivery.event;
            auto& input=*GetInputManager();
            const bool captured=input.PointerCapture()==Manager::InputLayer::View;
            if(!s.openViews)return;
            const bool key=event.kind==Manager::InputKind::KeyDown || event.kind==Manager::InputKind::KeyUp;
            const unsigned slot=s.Captured() || key || s.pilot?s.activeView:s.routeView;auto& pane=s.Pane(slot);
            const bool eligible=!SettingsActive() && !s.content.AssetWorkspaceActive() && !progress && !showingBrowser && !confirmClose && !s.dragging &&
                (captured || (pane.visible && (!key || pane.focused) && !ImGui::GetIO().WantTextInput));
            if (!eligible && !event.cleanup){
                if(event.kind==Manager::InputKind::ButtonUp && event.button==GENGINE_BUTTON_RIGHT)s.rightPending=false;
                return;
            }
            using K=Manager::InputKind;
            if(eligible && !key && !event.cleanup){
                if(!s.Captured() && !s.pilot && (event.kind==K::ButtonDown || event.kind==K::Wheel))s.activeView=slot;
                pane.navigationPending|=captured || event.kind==K::ButtonDown || event.kind==K::Wheel;
            }
            auto& nav=s.pilot ? s.pilot->navigator : pane.camera;
            if(event.kind==K::KeyDown && !event.repeated && eligible && !s.pilot && !s.Captured()){
                if(const auto* binding=CameraShortcut(event)){
                    const auto& ui=*ImGui::GetCurrentContext();
                    const bool numberOwnsKey=s.gizmoActive && !(event.modifiers&(Manager::LeftControl|Manager::RightControl|Manager::LeftAlt));
                    const bool pendingFocusChange=std::any_of(ui.InputEventsQueue.begin(),ui.InputEventsQueue.end(),[](const ImGuiInputEvent& queued){
                        return (queued.Type==ImGuiInputEventType_MouseButton && queued.MouseButton.Down) ||
                               (queued.Type==ImGuiInputEventType_Focus && !queued.AppFocused.Focused);
                    });
                    if(!numberOwnsKey && !s.gesture.number.editing && !s.transformPending && !s.content.AwaitingViewportDrop() &&
                       !ui.ActiveId && !ui.IO.WantTextInput && !ui.DragDropActive && !ui.MovingWindow && !ui.NavWindowingTarget &&
                       ui.OpenPopupStack.empty() && ui.NavLayer==ImGuiNavLayer_Main && !pendingFocusChange &&
                       ui.NavWindow==ImGui::FindWindowByName(s.PanelName(slot))){
                        s.preferencesDirty|=pane.ApplyCameraCommand(binding->command,*s.document);
                        delivery.Handle();
                        return;
                    }
                }
            }
            if(eligible && !s.Captured() && (event.kind==K::ButtonDown || event.kind==K::Wheel))s.activeView=slot;
            if(event.cleanup || event.kind==K::Cancel || event.kind==K::FocusLost){
                s.rightPending=s.rightMenu=false;
            }else if(!s.pilot && eligible && event.kind==K::ButtonDown && event.button==GENGINE_BUTTON_RIGHT && !event.modifiers){
                auto origin=ImGui::GetMainViewport()->Pos;s.rightStart={origin.x+event.x,origin.y+event.y};s.rightMotion={};
                s.rightPending=true;s.rightNavigated=false;delivery.Handle();return;
            }else if(s.rightPending && event.kind==K::Motion){
                s.rightMotion.x+=float(event.dx);s.rightMotion.y+=float(event.dy);
                if(ImLengthSqr(s.rightMotion)<E::Px(5)*E::Px(5)){delivery.Handle();return;}
                s.rightPending=false;s.rightNavigated=true;
                Manager::InputEvent down;down.kind=K::ButtonDown;down.button=GENGINE_BUTTON_RIGHT;
                if(auto result=nav.OnViewInput(down,true);!result)s.message=result.error().message;
                ImGui_ImplSDL2_SetViewNavigation(input.PointerCapture()==Manager::InputLayer::View);
            }else if(s.rightPending && event.kind==K::ButtonUp && event.button==GENGINE_BUTTON_RIGHT){
                s.rightMenu=true;s.rightPending=false;delivery.Handle();return;
            }
            if (auto result=nav.OnViewInput(event,eligible); !result) s.message=result.error().message;
            if(eligible && event.kind==Manager::InputKind::Wheel){
                int x{},y{};SDL_GetMouseState(&x,&y);
                const auto origin=ImGui::GetMainViewport()->Pos;
                if(captured || (x+origin.x>=pane.bounds[0].x && y+origin.y>=pane.bounds[0].y &&
                    x+origin.x<pane.bounds[1].x && y+origin.y<pane.bounds[1].y)){
                    if(!s.pilot && pane.initialLens.projection==Projection::Orthographic &&
                       !input.GetViewState().m_Mouse.isButtonHeld(GENGINE_BUTTON_RIGHT)){
                        // Zoom the lens about the image center without dollying through the subject.
                        auto& height=pane.initialLens.orthographicHeight;
                        height=std::clamp(height*std::exp2(-event.wheelY/6.0),.001,1.e7);
                    }else nav.OnMouseScroll(event.wheelY);
                }
            }
            if (event.kind!=Manager::InputKind::Motion && event.kind!=Manager::InputKind::Wheel)
                ImGui_ImplSDL2_SetViewNavigation(input.PointerCapture()==Manager::InputLayer::View);
            delivery.Handle();
        });
        if (!view) return std::unexpected(PlatformError{PlatformErrorCode::InputMode,"Project viewport","Could not connect the viewport input route"});
        viewInput=std::move(*view);
        auto drop=GetEventManager()->Subscribe(Manager::Event::FileDrop,[this](Manager::FileDropParam event){
            if(session && !SettingsActive() && !progress && !showingBrowser && !confirmClose && !session->pilot &&
               session->mode==E::EditorMode::Edit &&
               event.window==GetInputManager()->Routing().window)
                session->content.ExternalDrop(event.path,event.x,event.y);
        });
        if(!drop)return std::unexpected(PlatformError{PlatformErrorCode::UserInterface,"Editor", "Could not subscribe to external file drops."});
        fileDrops=std::move(*drop);
        resizeWindowId=GetWindow()->GetWindowID();
        resizeThread=std::this_thread::get_id();
        SDL_AddEventWatch(ObserveNativeEvent,this);
        return {};
    }

    static bool NeedsOpeningSpotPage(const EntityRecord& entity)
    {
        return entity.light && entity.lightEnabled && entity.light->intensity>0 && entity.light->castShadows &&
               entity.light->kind==Component::RenderLightKind::Spot;
    }

    void ProjectEditorHost::TraceOpening(const char* stage) const
    {
        if(const auto* path=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")){
            OpeningTrace::Mark(stage,unsigned(openingGeneration));
            const auto elapsed=std::chrono::duration<double,std::milli>(Clock::now()-operationStart).count();
            std::ofstream trace(PathFromUtf8(path),std::ios::app);
            trace<<"mark,"<<stage<<','<<elapsed<<','<<openingTraceScene<<'\n';
            const auto memory=GpuMemoryCharge::Usage();
            trace<<"memory,"<<stage<<','<<memory.live<<','<<memory.peak<<','<<memory.byKind[static_cast<size_t>(GpuMemoryKind::Texture)]<<','<<memory.refused<<'\n';
            if (std::string_view(stage) == "input-enabled" || std::string_view(stage) == "refused-or-cancelled") {
                trace << "response," << openingGeneration << ',' << openingTicks << ',' << maxOpeningGap << ','
                      << openingGaps << ',' << elapsed << '\n';
                if (session) trace << "document," << openingGeneration << ',' << session->document->Revision() << ','
                    << session->document->Dirty() << ',' << session->selected << ',' << session->document->Project().startupScene << '\n';
            }
        }
    }

    void ProjectEditorHost::Request(OpenRequest request)
    {
        if(opening || progress){
            if(session)session->message="A scene is already opening. Wait for it or press Escape to cancel.";
            if(auto& log=Log::GetCoreLogger())log->warn("Scene request refused while opening another scene: {}",request.sceneUri);
            return;
        }
        cancelOpening=false;
        opening = std::move(request);
        if (session && (session->content.HasUnsavedAssets() || session->document->Dirty() || session->document->WorkingPosesDiffer())) {
            confirmClose = true;
            return;
        }
        BeginOpening();
    }

    void ProjectEditorHost::BeginOpening()
    {
        if (shaderReload) shaderReload->Cancel();
        if (session) session->content.CancelAssetChanges();
        pendingSceneDoubleClick=false;
        ++openingGeneration;
        maxOpeningGap = 0;
        openingTicks = openingGaps = 0;
        previousOpeningTick = lastLoadingFrame = operationStart = Clock::now();
        if (session) transferBoundary = std::make_unique<SceneTransferBoundary>();
        traceFeedback=traceFirstFrame=SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")!=nullptr;
        if(traceFeedback){openingTraceScene=opening->sceneUri;TraceOpening("request");}
        loadingStep = 0;
        progress = std::make_unique<OpeningViewport>();
        progress->saved = ReadWorkspace(preferences);
        if (!session) layoutPrepared=false;
        if (!session && progress->saved) {
            auto& layout = progress->startup;
            layout.openViews = progress->saved->mask;
            layout.activeView = progress->saved->active;
            layout.layout = progress->saved->layout;
        }
        if(opening->recoveryNotice.empty())openingFailure.reset();
        operationLabel = opening->newProjectName.empty() ? "Opening project" : "Creating Sandbox project";
        if(!opening->sceneUri.empty()){
            operationLabel=(opening->recoveryNotice.empty() ? "Opening " : "Restoring ")+SceneLabel(opening->sceneUri);
            if(auto& log=Log::GetCoreLogger())log->info("Opening scene {}",opening->sceneUri);
        }
    }

    void ProjectEditorHost::PresentLoadingActivity(const char* detail,std::uint64_t completed,std::uint64_t total)
    {
        const auto now=Clock::now();
        if (now-lastLoadingFrame<std::chrono::milliseconds(33)) return;
        // Leave input and close events queued for the application's normal dispatch.
        SDL_PumpEvents();
        auto& window=*GetWindow();
        auto ui=window.BeginUI();
        if (!ui) {FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure,"Editor",{},"Present loading progress",{},ui.error().message});return;}
        GLint framebuffer{},viewport[4]{};
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&framebuffer);
        glGetIntegerv(GL_VIEWPORT,viewport);
        const auto pixels=window.GetFramebufferPixelSize();
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);glViewport(0,0,pixels.Width,pixels.Height);
        E::BeginFrame();
        if(loadingStep<5 && restoreDiagnostic.empty() && ImGui::IsKeyPressed(ImGuiKey_Escape,false))cancelOpening=true;
        // Keep the last resolved viewport during indivisible owner operations.
        // The callback may run inside publication, so only consume the UI snapshot.
        progress->activity = total ? std::format("{}   {} / {}", detail, completed, total) : detail;
        DrawProject(true);
        DrawOpeningOverlay();
        progress->activity.clear();
        E::EndFrame();
        auto drawn=window.EndUI();
        if (drawn) window.SwapBuffer();
        submittedViewportImages={};
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,framebuffer);glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
        if (!drawn) FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure,"Editor",{},"Present loading progress",{},drawn.error().message});
        lastLoadingFrame=now;
    }

    void ProjectEditorHost::Update(Timestep ts)
    {
        OpeningTrace::Scope updateTimer{"update"};
        if (progress) {
            progress->serviceInput = false;
            if (progress->trialBoundary) {
                auto done = progress->trialBoundary->Poll();
                if (done && !*done) { progress->serviceInput = true; return; }
                if (!done) session->openingViewError = done.error().detail;
                progress->trialBoundary.reset();
                TraceOpening("trial-gpu-complete");
            }
        }
        if(!D::RefreshFonts(uiScalePercent)) {
            FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure,"Editor",{},"Update typography",{},"Could not rebuild the Editor font atlas."});
            return;
        }
        if (std::exchange(closeRequested,false)) CloseProject();
        const auto& io = ImGui::GetIO();
        shaderReload->PumpRequired(!progress && (io.MouseDelta.x || io.MouseDelta.y || io.MouseWheel ||
            ImGui::IsAnyMouseDown() || std::ranges::any_of(io.KeysData, &ImGuiKeyData::Down) ||
            GetInputManager()->PointerCapture()==Manager::InputLayer::View));
        if (progress && shaderReload->PreparingDriver()) {
            progress->serviceInput = true;
            return;
        }
        // Keep the first-open retry path live after a broken startup shader.
        // With no project open there are no lighting products to schedule.
        if (!session && !progress && !opening) shaderReload->Update({});
        if (session && !progress && !opening && !showingBrowser && !confirmClose &&
            session->document->Resources().Publication().CanPublish())
        {
            if (shaderReload->Update([this](std::function<void()> task, size_t bytes) {
                return session->content.ScheduleAuthoring(std::move(task), bytes);
            }))
            {
                for (unsigned i = 0; i < 4; ++i)
                    if (session->openViews & (1u << i)) session->Pane(i).imageValid = false;
            }
        }
        if (session) {
            const unsigned closing=std::exchange(session->pendingClose,0u);
            for(unsigned i=0;closing && i<4;++i)if(closing&(1u<<i))CloseViewport(i);
            ApplyQueuedImpulse();
        }
        if (session && !progress && !showingBrowser) {
            const bool editing = session->mode == E::EditorMode::Edit;
            session->content.PollImports(editing);
            if (session->content.PollAssetChanges(editing && !opening && !confirmClose))
                for (unsigned i=0; i<4; ++i) if (session->openViews & (1u << i)) session->Pane(i).imageValid=false;
        }
        const bool profiling=session && !progress && !showingBrowser && WantsDetailedMetrics();
        SetTimingActive(profiling);
        // The interval ending at this tick belongs to the previous rendered frame.
        if(session && !progress && !showingBrowser)session->performance.BeginInterval(
            GetFrameTime().rawDelta.count()*1000.,m_Pacing.measureWait?m_Pacing.waitMs:-1.,
            m_Pacing.limiter,m_Pacing.interval,GetManualFrameRateLimit());
        else if(session)session->performance.BreakInterval();
        // Arm the next tick before the UI can switch Unlimited to a cap.
        // BaseApp takes the timer samples only when manual pacing is enabled.
        m_Pacing.measureWait=true;
        if(session){
            session->measuring=profiling;
            auto* system=session->document->Scene().GetPhysicsSystem();
            auto* world=system?system->GetPhysicsWorld():nullptr;
            const bool needStep=profiling && session->playback==E::SimulationState::Running;
            if(world && world->GetWorldDomain()!=session->observedWorld){
                session->observedWorld=world->GetWorldDomain();session->ownsStepObserver=false;session->nextMemorySample=0;
            }
            if(world && world->GetBackend()==PhysicsBackend::Jolt) {
                if(needStep && !session->ownsStepObserver) {
                    auto old=world->ReadJoltDiagnostics();
                    if(old && !old->enabled)session->ownsStepObserver=bool(world->EnableJoltDiagnostics(true));
                }else if(!needStep && session->ownsStepObserver){
                    (void)world->EnableJoltDiagnostics(false);session->ownsStepObserver=false;
                }
            }
            session->physicsMs=session->stepMs=-1;
        }
        if(session)session->simulationUpdates=0;
        if(session && !progress && session->playback==E::SimulationState::Running)++session->liveRevision;
        if (session && !progress && session->playback == E::SimulationState::Running) {
            auto& scene=session->document->Scene();
            const auto start=profiling?Clock::now():Clock::time_point{};
            scene.Update(ts);
            ++session->simulationUpdates;
            if(profiling) {
                session->physicsMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                if(scene.GetPhysicsTiming().stepsLastUpdate)if(auto* world=scene.GetPhysicsSystem()->GetPhysicsWorld())
                    if(auto sample=world->ReadJoltDiagnostics();sample && sample->enabled)session->stepMs=sample->updateMilliseconds;
            }
        }
        if (session && !progress) {
            auto& s=*session;
            if(auto replay=std::exchange(s.replay,{})) {
                auto previous=s.SelectedIds();
                bool changedAsset{};std::string changedTextureUri;
                if(Accepted(s.document->Replay(*replay,changedAsset,&changedTextureUri),s.message)){
                    if(previous.size()>1)s.RestoreGroup(previous);
                    if(changedAsset)s.content.RefreshAfterHistory(changedTextureUri);
                    s.worldRevision=s.propertyRevision=0;
                }
            }
            if(s.document->MixedLightingPending() && !opening && !s.lightingEdit && !s.pilot &&
               s.mode==E::EditorMode::Edit && s.document->Resources().Publication().CanPublish()){
                auto ready=s.document->AdvanceMixedLighting();
                if(!ready){
                    s.lightingError=ready.error().detail;
                    if(auto& log=Log::GetCoreLogger())log->warn("Mixed surface fallback to live lighting. {}",s.lightingError);
                }else if(*ready){s.lightingError.clear();s.worldRevision=0;}
            }
            // Link at most one newly admitted receiver per update. Continue
            // presenting the previous document until validation, allocation
            // and the settings transaction all succeed.
            if(s.lightingEdit && !opening && !showingBrowser && !confirmClose &&
               s.document->Resources().Publication().CanPublish()){
                if(s.qualityRevision!=s.document->Revision() || s.mode!=E::EditorMode::Edit || s.pilot){
                    s.document->CancelLightingQuality();
                    s.lightingError="Lighting change cancelled because the scene changed.";
                    s.lightingEdit.reset();
                }else{
                    auto ready=s.document->AdvanceLightingQuality(*s.lightingEdit);
                    if(!ready){
                        s.message=s.lightingError=ready.error().detail;
                        s.document->CancelLightingQuality();
                        s.lightingEdit.reset();
                    }else if(*ready){
                        s.lightingEdit.reset();
                        s.lightingError.clear();
                        s.message="Lighting updated.";
                    }
                }
            }
            if(auto samples=std::exchange(s.sampleEdit,{})){
                auto settings=s.document->ViewSettings();settings.samples=*samples;
                if(Accepted(s.document->SetViewSettings(settings),s.message)){
                    s.sampleError.clear();s.message="Viewport anti-aliasing updated.";
                }else s.sampleError=s.message;
            }
            if(auto change=std::exchange(s.pendingView,{})){
                if(s.document->Revision()!=s.qualityRevision || s.mode!=E::EditorMode::Edit)
                    s.message="Quality change cancelled because the scene changed.";
                else if(Accepted(s.document->SetViewSettings(*change),s.message)){
                    s.sampleError.clear();
                    s.message="Rendering quality updated.";
                }else {
                    s.sampleError=s.message;
                    s.viewDraft=s.document->ViewSettings();
                }
            }
            if (s.appliedViewRevision!=s.document->Revision() || s.appliedSkyGeneration!=s.document->SkyGeneration()) {
                s.appliedSkyGeneration=s.document->SkyGeneration();
                s.appliedViewRevision=s.document->Revision();
                s.RefreshSceneEnvironment();
                if (const auto& settings=s.document->ViewSettings(); settings.shadows!=GetShadowQuality().requested) {
                    // Project handoff can replace the host independently.
                    // Edits and history use the bound transaction below.
                    if(auto request=RequestShadowQuality(settings.shadows);!request)s.message=request.error().message;
                }
            }
        }
        if (!progress || confirmClose) return;
        OpeningTrace::Scope openingTick{"step",unsigned(loadingStep)};
        std::optional<InitializationProgress::Scope> observer;
        if (!InitializationProgress::observer) {
            observer.emplace(this,[](void* user,const InitializationProgress::State& state) {
                auto& host=*static_cast<ProjectEditorHost*>(user);
                host.PresentLoadingActivity(state.detail.data(),state.completed,state.total);
            },true);
        }
        if (traceFirstFrame) {
            const auto now = Clock::now();
            const auto elapsed = std::chrono::duration<double, std::milli>(now - previousOpeningTick).count();
            previousOpeningTick = now;
            maxOpeningGap = std::max(maxOpeningGap, elapsed);
            ++openingTicks;
            if (elapsed > 500) ++openingGaps;
            if (elapsed > 100) if (const auto* path = SDL_getenv("GENGINE_REVIEW_LOADING_TRACE"))
                std::ofstream(PathFromUtf8(path), std::ios::app) << "gap," << openingGeneration << ','
                    << loadingStep << ',' << elapsed << '\n';
        }
        // SDL has dispatched this tick, but ImGui consumes its queue later,
        // possibly over several frames. Never deliver a loading-time edit to
        // the newly enabled document. Keep releases, focus and pointer tracking.
        const auto endLoadingInput = [&] {
            pendingSceneDoubleClick=false;
            auto& queue=ImGui::GetCurrentContext()->InputEventsQueue;
            if(queue.empty())return;
            auto keepEnd=std::remove_if(queue.begin(),queue.end(),[](const ImGuiInputEvent& e){
                return (e.Type==ImGuiInputEventType_MouseButton && e.MouseButton.Down) ||
                       (e.Type==ImGuiInputEventType_Key && e.Key.Down) ||
                       e.Type==ImGuiInputEventType_Text || e.Type==ImGuiInputEventType_MouseWheel;
            });
            if(keepEnd!=queue.end()){
                OpeningTrace::Mark("retired-input",unsigned(queue.end()-keepEnd));
                queue.resize(int(keepEnd-queue.begin()));
            }
        };
        const auto fail = [&](std::string diagnostic) {
            shaderReload->Cancel();
            if (auto& log = Log::GetCoreLogger()) log->warn("Opening stopped at stage {} for {}: {}", loadingStep,
                pendingDescriptor ? pendingDescriptor->startupScene : opening->sceneUri, diagnostic);
            if (session && session->awaitingOpeningView) {
                session->awaitingOpeningView = false;
                pendingSession = std::move(session);
                session = std::move(outgoingSession);
            }
            if (preparing) preparing->Cancel();
            progress->completedColor={};
            const bool cancelled=diagnostic=="Opening cancelled.";
            if (!cancelled) {
                openingFailure = PreparationStep("Scene opening", TaskState::Failed);
                openingFailure->detail = operationLabel + " stopped. Resolve the problem and reopen the scene.";
                openingFailure->diagnostic = diagnostic;
            }
            // Recovery may have to reopen the saved scene after a clean
            // handoff. Keep the original request and outcome through that open.
            restoreDiagnostic=operationLabel+(cancelled ? " cancelled." : " failed.");
            if(!opening->recoveryNotice.empty())
                restoreDiagnostic=opening->recoveryNotice+" "+restoreDiagnostic;
            operationLabel = session ? "Restoring previous scene" : "Stopping scene preparation";
            unwinding = true;
            if (!transferBoundary) transferBoundary = std::make_unique<SceneTransferBoundary>();
            TraceOpening("restore-started");
        };
        if (!restoreDiagnostic.empty()) {
            if (!restoreError.empty()) return;
            if (unwinding) {
                // Stop producing work. The old and new resource sets stay charged
                // until the final submitted work and outstanding worker reads are over.
                if (transferBoundary) {
                    if (preparing && !preparing->Stop()) return;
                    if (pendingSession && !pendingSession->content.CancelOpeningJobs()) return;
                    auto safe = transferBoundary->Poll();
                    if (!safe) { restoreError = safe.error().detail; return; }
                    if (!*safe) return;
                    transferBoundary.reset();
                    if (preparing) progress->retiring = std::move(preparing->doc);
                    else if (pendingSession) progress->retiring = std::move(pendingSession->document);
                    preparing.reset();
                    pendingSession.reset();
                }
                if (!progress->FinishRetirement()) return;
                unwinding = false;
                if (switchResidency) switchResidency->BeginRestore();
                TraceOpening("incoming-released");
            }
            // Drop the trial's MSAA and post-process overlap before rebuilding
            // the old payload. The original scene may need all of that headroom.
            if (session) {
                const auto& previous = session->document->ViewSettings();
                if (previous.shadows != GetShadowQuality().requested) {
                    if (GetShadowQualityError()) { restoreError = GetShadowQualityError()->message; return; }
                    if (auto changed = RequestShadowQuality(previous.shadows); !changed) restoreError = changed.error().message;
                    return;
                }
                if (restoreViews) {
                    if (auto restored = Session::ConfigureViews(*this, previous.samples, &previous, true); !restored) {
                        restoreError = restored.error().message;
                        return;
                    }
                    restoreViews = false;
                    TraceOpening("previous-views-restored");
                }
            }
            if (switchResidency) {
                auto restored = switchResidency->Restore(session->content);
                if (!restored) { restoreError = restored.error().detail; return; }
                if (!*restored) return;
                switchResidency->Trace("restored");
                switchResidency.reset();
                TraceOpening("previous-images-restored");
            }
            if (session) {
                for (unsigned i = 0; i < 4; ++i) if (session->openViews & (1u << i)) {
                    auto& pane = session->Pane(i);
                    pane.imageValid = pane.pickValid = false;
                    pane.sizePending = true;
                }
                session->RefreshSceneEnvironment();
                session->message = restoreDiagnostic + " Kept " + session->sceneName + ".";
                if(openingFailure)session->message+=" "+openingFailure->diagnostic;
            } else (void)ReleaseProjectView();
            endLoadingInput();
            TraceOpening("refused-or-cancelled");
            traceFirstFrame = restoreViews = cancelOpening = false;
            auto back = std::move(progress->returnOnFailure);
            auto notice=std::exchange(restoreDiagnostic,{});
            if(back)back->recoveryNotice=std::move(notice);
            else if(!session || showingBrowser){
                browser.diagnostic=std::move(notice);
                if(openingFailure)browser.diagnostic+=" "+openingFailure->diagnostic;
            }
            progress.reset();
            pendingDescriptor.reset();
            opening.reset();
            loadingStep = 0;
            if (std::exchange(closeAfterRecovery, false)) OnCloseRequested();
            else if (back) Request(std::move(*back));
            return;
        }
        // After the trial has committed there is no outgoing session to
        // restore. Honor a close request as soon as retirement completes.
        if (std::exchange(cancelOpening, false) && !progress->retiring) { fail("Opening cancelled."); return; }
        switch (loadingStep++) {
        case 0:
            if (transferBoundary) {
                auto safe = transferBoundary->Poll();
                if (!safe) { fail(safe.error().detail); return; }
                if (!*safe) { --loadingStep; return; }
                transferBoundary.reset();
                TraceOpening("outgoing-gpu-complete");
            }
            if (session) {
                if (!session->content.RetireScenePreview()) { --loadingStep; return; }
                TraceOpening("preview-released");
                // Resident compact handles are readers of the outgoing scene.
                // Release them after the transfer fence and before testing retirement.
                session->submission.RetireSceneViewCaches(session->view.registry);
                TraceOpening("outgoing-view-caches-retired");
                if (!session->document->Resources().PrepareRetirement()) {
                    fail("The current scene is still in use by a reader.");
                    return;
                }
            }
            return;
        case 1: {
            Result<Descriptor> descriptor = std::unexpected(Project::Error{Project::ErrorCode::InvalidDocument,{},{}});
            if (opening->newProjectName.empty()) descriptor = OpenProject(opening->location);
            else {
                auto seed = RuntimeAssets::TryFile("Templates/Sandbox/template.json");
                if (!seed) { fail(seed.error().message); return; }
                descriptor = CreateProject(opening->location,opening->newProjectName,
                    PathFromUtf8(*seed).parent_path(),InstantiateSandbox);
            }
            if (!descriptor) { fail(Describe(descriptor.error())); return; }
            if (auto profile = LoadEditorProfile(*descriptor); !profile) {
                if (auto& log = Log::GetCoreLogger()) log->warn("Ignoring Editor profile: {}", Describe(profile.error()));
            }
            // Explicit opens and recovery take precedence over project defaults.
            opening->sandbox = opening->sceneUri.empty() && (opening->sandbox || descriptor->editor.startupSandbox);
            if (opening->sandbox) {
                descriptor->startupScene.clear();
                operationLabel="Creating empty Sandbox";
            } else if (opening->sceneUri.empty() && !descriptor->editor.startupScene.empty())
                opening->sceneUri = descriptor->editor.startupScene;
            if(!opening->sceneUri.empty()){
                auto file=ResolveProjectUri(descriptor->Root(),opening->sceneUri);
                std::error_code ec;
                if(!file || file->extension()!=".gescene" || !fs::is_regular_file(*file,ec)){
                    fail("The selected project scene is unavailable.");return;
                }
                descriptor->startupScene=opening->sceneUri;
                if(opening->recoveryNotice.empty())operationLabel="Opening "+SceneLabel(opening->sceneUri);
            }
            // A large surface field can prevent two documents from coexisting.
            // Use the normal single-document lifecycle only for clean switches.
            // A failed/cancelled open returns to the saved source, without a retry loop.
            if (session && descriptor->editor.preferCompact && !session->pilot &&
                descriptor->file == session->document->Project().file &&
                !session->content.HasUnsavedAssets() && !session->document->Dirty() &&
                !session->document->WorkingPosesDiffer()) {
                const auto capacity = StaticLighting::Device();
                const auto largeField = [&](const SceneViewSettings& view) {
                    if (view.lightingQuality == LightingQuality::Standard || view.MixedSurface()) return false;
                    auto file = ResolveProjectUri(descriptor->Root(), view.LightingUri());
                    std::error_code ec;
                    const auto bytes = file ? fs::file_size(*file, ec) : 0;
                    return !ec && capacity.pressureKnown && bytes > capacity.Headroom();
                };
                bool incomingLarge=false;
                if (!opening->sandbox) {
                    auto incoming = SceneDocument::ReadPreview(*descriptor,descriptor->startupScene);
                    if (!incoming) { fail(Describe(incoming.error())); return; }
                    incomingLarge=largeField(incoming->view);
                }
                if (largeField(session->document->ViewSettings()) || incomingLarge) {
                    const auto& previous = session->document->Project();
                    progress->returnOnFailure = OpenRequest{previous.file, {}, previous.startupScene, {}, session->document->Untitled()};
                    auto& layout = progress->startup;
                    layout.maximized = session->maximized;
                    layout.sceneDock = session->sceneDock;
                    layout.dockExtent = session->dockExtent;
                    layout.dockReferences = session->dockReferences;
                    CloseProject();
                    TraceOpening("clean-scene-retired");
                }
            }
            if (descriptor->editor.width) {
                progress->saved = ReadWorkspace(preferences, &*descriptor);
                if (!session && progress->saved) {
                    auto& layout = progress->startup;
                    layout.openViews = progress->saved->mask;
                    layout.activeView = progress->saved->active;
                    layout.layout = progress->saved->layout;
                }
            }
            pendingDescriptor = std::move(*descriptor);
            if(traceFirstFrame){openingTraceScene=pendingDescriptor->startupScene;TraceOpening("descriptor");}
            return;
        }
        case 2: {
            auto programs = shaderReload->PrepareDisplay();
            if (!programs) { fail(programs.error()); return; }
            if (!*programs) { --loadingStep; return; }
            if(auto ready=PrepareProjectServices();!ready){fail(ready.error().message);return;}
            TraceOpening("services");
            return;
        }
        case 3: {
            if (!preparing) {
                auto next = opening->sandbox ? SceneDocument::StageSandbox(*pendingDescriptor, GetEngineContext())
                                             : SceneDocument::StageOpen(*pendingDescriptor, GetEngineContext());
                if (!next) { fail(Describe(next.error())); return; }
                TraceOpening("document-read");
                preparing = std::make_unique<SceneOpening>(std::move(*next), preferences / "Thumbnails-v1",
                                                           session ? session->document.get() : nullptr);
                if (!session) PrepareHierarchy(*preparing->doc);
                const auto& view = preparing->doc->ViewSettings();
                if (!m_RenderTarget) {
                    // Bootstrap only the empty view. Its real storage is part of the plan below.
                    if (auto size = SetEditorViewport({}, {}); !size) { fail(size.error().message); return; }
                    auto ready = InitializeProjectView(view.shadows, view.samples);
                    if (!ready) {
                        ReportApplicationError(ready.error());
                        fail(std::format("Cannot allocate the requested {}x project view. See the Editor log.", view.samples));
                        return;
                    }
                }
                preparing->selectionMultisample = view.samples > 1;
            }
            if (!preparing->programsReady)
            {
                const auto& view = preparing->doc->ViewSettings();
                auto ready = shaderReload->PrepareView(
                    m_RenderTarget->Description().Storage.Depth == FramebufferFormat::Depth24Stencil8,
                    view.localDiffuseBounce && view.AllowsLocalDiffuseBounce());
                if (!ready) { fail(ready.error()); return; }
                preparing->programsReady = *ready;
            }
            if (!preparing->viewReady) {
                const auto& view = preparing->doc->ViewSettings();
                SceneTransitionPlan::Views workspace;
                if (!preparing->planned && !preparing->inventoryRead.valid()) {
                    const auto saved = progress->saved.value_or(SavedWorkspace{});
                    const auto mask = session ? session->openViews : saved.mask;
                    const auto client = m_Window->GetFramebufferPixelSize();
                    bool needsLut = false;
                    for (unsigned i = 0; i < 4; ++i) if (mask & (1u << i)) {
                        ++workspace.count;
                        const auto& resolution = session ? session->Pane(i).resolution : saved.saved[i].resolution;
                        const auto panel = session ? session->Pane(i).pixels : progress->panelPixels[i].Width ?
                            progress->panelPixels[i] : EditorViewportPixelSize{client.Width, client.Height};
                        const auto size = resolution.Target(panel);
                        // A 4x HDR/depth pair can become resident at first use even
                        // with no baked lighting. Feed the existing pre-sky retirement
                        // forecast for ordinary views too, without billing it twice.
                        if (view.samples == 4 || (view.lightingQuality == LightingQuality::HighFidelity && view.samples > 1))
                            workspace.sampleOwners = std::max(workspace.sampleOwners,
                                size_t(size.Width) * size.Height * view.samples * sizeof(std::uint32_t));
                        if (i == (session ? session->activeView : saved.active)) progress->pixels = size;
                        const bool extent = !i && size.Width == m_RenderTarget->GetWidth() && size.Height == m_RenderTarget->GetHeight();
                        const bool replacement = !extent || view.samples != m_RenderTarget->GetSamples();
                        if (replacement) workspace.bytes += ViewTargetBytes(*m_RenderTarget, size.Width, size.Height, view.samples);
                        // The first HDR draw creates the depth-sharing Editor ink layer lazily.
                        if (!m_RenderTarget->OverlayBytes())
                            workspace.bytes += size_t(size.Width) * size.Height * view.samples * FramebufferTexelBytes(FramebufferFormat::RGBA8);
                        needsLut |= view.toneMapping[i] == ToneMapping::AgX;
                        if (view.bloom[i].Active() && (!extent || !m_RenderTarget->Description().bloom.Active()))
                            workspace.bytes += BloomTargetBytes(size.Width, size.Height);
                    }
                    if (needsLut && m_RenderTarget->DisplayToneMapping() != ToneMapping::AgX) {
                        if (auto file = RuntimeAssets::TryFile("Textures/AgX_Base_sRGB.rgb32f")) {
                            std::error_code ec;
                            const auto bytes = std::filesystem::file_size(PathFromUtf8(*file), ec);
                            if (!ec) workspace.bytes += bytes;
                        }
                    }
                    preparing->plannedViews = workspace;
                }
                OpeningTrace::Scope planTimer{"plan"};
                const auto sliceStart=SceneOpening::Clock::now();
                auto ready = preparing->PlanOpening(session ? session->document.get() : nullptr, preparing->plannedViews, switchResidency);
                if (!ready) { fail(Describe(ready.error())); return; }
                progress->Observe(*preparing);
                if (*ready) {
                    // Preserve the all-lighting-charged boundary and yield
                    // after the last verification slice.
                    TraceOpening("deserialized");
                    --loadingStep;
                    return;
                }
                // The worker and authoring queue have independent inputs.
                // During transfer only use the remainder of this same slice.
                auto overlap=preparing->CanOverlapLighting(sliceStart);
                if (!overlap) { fail(Describe(overlap.error())); return; }
                if (!*overlap) { --loadingStep; return; }
            }
            if(!preparing->installedLibrary){
                OpeningTrace::Scope advanceTimer{"resources"};
                auto done=preparing->Advance();if(!done){fail(Describe(done.error()));return;}
            }
            // Interleave required GL preparation with an outstanding CPU request.
            // Each step admits at most one shader program on the context owner.
            if(preparing->programsReady && preparing->selectionVariants<2){
                const auto prepareStart=SceneOpening::Clock::now();
                OpeningTrace::Scope rendererTimer{"renderer"};
                auto ready=preparing->PrepareRenderer(m_RenderTarget->Description().Storage.Depth==FramebufferFormat::Depth24Stencil8);
                preparing->rendererPrepareTime+=SceneOpening::Clock::now()-prepareStart;
                if(!ready){fail(DescribeSubmissionError(ready.error()));return;}
            }
            progress->Observe(*preparing);
            if(!preparing->viewReady || !preparing->installedLibrary || preparing->selectionVariants<2){--loadingStep;return;}
            auto space = preparing->FinishTransfers();
            if (!space) { fail(Describe(space.error())); return; }
            if (!*space) { --loadingStep; return; }
            TraceOpening("scene-resources");
            // Only overlap real shadow maps and sky processing if the whole
            // additional transient fits. Otherwise keep the inspection light.
            progress->earlyLights = preparing->plan.shadows + preparing->plan.views + preparing->plan.EnvironmentPeak()
                <= GpuMemoryCharge::Forecast().available;
            auto next=std::move(preparing->doc);
            auto library=std::move(*preparing->installedLibrary);
            preparing->worker.FinishOpeningJobs();
            pendingSession=std::make_unique<Session>(std::move(next),std::move(*preparing->submission),preparing->editorView,
                std::move(preparing->worker),std::move(library));
            // An emissive transport field supplies its own direct illumination.
            // With no analytic lamps the automatic inspection sun would otherwise
            // be added to the authored exposure. Leave the manual toggle available.
            if(pendingSession->UsesEmissiveSurfaces())pendingSession->inspection=false;
            // Keep the original watch alive until the session has its own.
            const bool changed=preparing->watch.Changed(*pendingSession->document);
            preparing.reset();
            if (changed) { fail("A project asset changed during preparation. Reopen the current revision."); return; }
            TraceOpening("session-prepared");
            const auto& shadows=pendingSession->document->ViewSettings().shadows;
            if (shadows!=GetShadowQuality().requested)
                if (auto requested=RequestShadowQuality(shadows);!requested) {fail(requested.error().message);return;}
            return;
        }
        case 4: {
            OpeningTrace::Scope environmentTimer{"environment"};
            auto skies=pendingSession->content.PrepareOpeningSkies(session?&session->content:nullptr,progress->receiversReady);
            if(!skies){fail(Describe(skies.error()));return;}
            progress->readySkies=progress->skies-pendingSession->document->PendingSkies().size();
            if (!progress->lightsReady && (*skies || (progress->earlyLights &&
                    pendingSession->document->ViewSettings().shadows==GetShadowQuality().requested))) {
                auto lights = pendingSession->document->AdmitOpeningLights();
                if (!lights) { fail(Describe(lights.error())); return; }
                progress->lightsReady = true;
            }
            // Reject edits made during the environment/probe work before
            // presenting a baked receiver, even on a long-running preview.
            if (pendingSession->content.OpeningAssetsChanged()) {
                fail("A scene input changed during preparation. Reopen the current revision.");
                return;
            }
            if(!*skies){--loadingStep;return;}
            TraceOpening("environment-ready");
            if (pendingSession->document->ViewSettings().shadows!=GetShadowQuality().requested) {
                fail(GetShadowQualityError() ? GetShadowQualityError()->message : "The requested shadow targets are unavailable.");
                return;
            }
            auto& next=*pendingSession;
            if (progress->initialized) {
                // The docked view can have a different framing and pose.
                // Only the committed camera may seed its light and cascade history.
                next.submission.ResetViewHistory();
                next.submission.InvalidatePassContents();
            }
            GLint textureEdge{},cubeEdge{},layers{};
            glGetIntegerv(GL_MAX_TEXTURE_SIZE,&textureEdge);glGetIntegerv(GL_MAX_CUBE_MAP_TEXTURE_SIZE,&cubeEdge);
            glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS,&layers);
            next.shadowMapLimit=layers>=6?unsigned(std::min(textureEdge,cubeEdge)):0;
            next.anisotropyLimit=Asset::GpuSampler::MaximumAnisotropy();
            const auto requested=next.document->ViewSettings().samples;
            // Prove the current attachment combination with the same allocator and completeness/readback checks.
            // A 1x1 probe admits exact single/multisample and resolve storage once per open.
            auto probe=m_RenderTarget->Description();probe.Storage.Width=probe.Storage.Height=1;
            for(size_t i=0;i<next.admittedSamples.size();++i){
                probe.Storage.Samples=SceneViewSettings::SampleLevels[i];
                next.admittedSamples[i]=bool(RenderTarget::Create(probe));
            }
            if(!next.admittedSamples[std::ranges::find(SceneViewSettings::SampleLevels,requested)-SceneViewSettings::SampleLevels.begin()]){
                fail(std::format("{}x MSAA is unavailable for the RGBA16F scene and its depth attachment.",requested));return;
            }
            const bool ms=requested>1;
            const bool shared=m_RenderTarget->Description().Storage.Depth==FramebufferFormat::Depth24Stencil8;
            for(bool multiple:{false,true})
                if(auto ready=next.submission.PrepareSelectionPrograms(ms,shared,multiple);!ready){
                    fail(DescribeSubmissionError(ready.error()));return;
                }
            auto prepareShadow=[this,view=pendingSession.get()](EntityRenderId owner,const Component::RenderLightComponent& lamp)->Result<void>{
                if(auto allocated=view->submission.ReserveProjectShadow(owner,lamp,view->Pane(view->activeView).view,
                    GetShadowQuality().resolution,view->document->ViewSettings().shadows.byteBudget,
                    GetShadowQuality().memory.allocatedDepthBytes);!allocated)
                    return std::unexpected(Project::Error{Project::ErrorCode::Limit,{},DescribeSubmissionError(allocated.error())});
                return {};
            };
            for(const auto& e:next.document->Entities()){
                if(NeedsOpeningSpotPage(e)){
                    const auto owner=next.document->Resolve(e.id);
                    if(!owner){fail("The Spot Light could not be resolved.");return;}
                    if(auto ready=prepareShadow(*owner,*e.light);!ready){fail(ready.error().detail);return;}
                    // Keep this opening step bounded. The first view admits the other relevant Spots.
                    break;
                }
            }
            next.document->BindShadowTarget(prepareShadow);
            restoreViews = bool(session);
            if(auto applied=Session::ConfigureViews(*this, requested, &next.document->ViewSettings(), true);!applied){
                fail(applied.error().message);return;
            }
            next.document->BindViewportTargets([this,view=pendingSession.get()](const SceneViewSettings& settings)->Result<void>{
                // Stage the host pair and the visible per-view shadow owners,
                // then commit the whole MSAA / post set last. A failure leaves
                // the previous settings and targets usable, including on undo.
                std::string reason;
                const auto configure=[&](const ShadowQualityState& candidate)->FramebufferResult{
                    if(candidate.fallbackReason && settings.shadows!=GetShadowQuality().requested){
                        reason="Requested shadow resolution unavailable. Previous settings kept.";
                        return std::unexpected(*candidate.fallbackReason);
                    }
                    const bool replacing=candidate.resolution!=GetShadowQuality().resolution;
                    struct Reservations {
                        FrameSubmission& pool;
                        bool publish{};
                        ~Reservations(){pool.FinishShadowQuality(publish);}
                    } changes{view->submission};
                    if(replacing)for(unsigned slot=0;slot<4;++slot)if(view->openViews&(1u<<slot)){
                        for(auto id:view->shadowOwners[slot]){
                            if(!id)continue;
                            auto lamp=view->document->Scene().RenderData().Get<Component::RenderLightComponent>(id);
                            if(!lamp || !lamp->castShadows || lamp->shadow.quality!=Component::LightShadowQuality::World)continue;
                            if(auto ready=view->submission.ReserveProjectShadow(id,*lamp,view->Pane(slot).view,
                                    candidate.resolution,settings.shadows.byteBudget,candidate.memory.allocatedDepthBytes,true);!ready){
                                reason=DescribeSubmissionError(ready.error());
                                return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation,"Shadow targets unavailable"});
                            }
                        }
                    }
                    auto result=Session::ConfigureViews(*this,settings.samples,&settings);
                    changes.publish=bool(result);
                    return result;
                };
                auto result=settings.shadows==GetShadowQuality().requested ? configure(GetShadowQuality()) :
                    ApplyQualityTargets(settings.shadows,configure);
                if(!result)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},
                    reason.empty()?std::string(result.error().message):std::move(reason)});
                return {};
            });
            if (next.content.OpeningAssetsChanged()) {
                fail("An asset changed before presentation. Reopen the current revision.");
                return;
            }
            next.focusOpenedScene=!opening->sceneUri.empty();
            if (session) {
                if (!session->document->Resources().PrepareRetirement()) {
                    fail("An outgoing scene reader is still active.");
                    return;
                }
                SaveViewWorkspace();
            }
            outgoingSession = std::move(session);
            session = std::move(pendingSession);
            session->awaitingOpeningView = true;
            session->RefreshSceneEnvironment();
            LoadViewWorkspace();
            auto& previousLayout = outgoingSession ? static_cast<SceneWorkspace&>(*outgoingSession) : progress->startup;
            session->sceneDock = previousLayout.sceneDock;
            session->dockExtent = previousLayout.dockExtent;
            session->dockReferences = previousLayout.dockReferences;
            if (previousLayout.openViews == session->openViews)
                session->maximized = previousLayout.maximized;
            if (progress->moved && session->openViews) {
                auto& pane = session->Pane(session->activeView);
                pane.SetPose(progress->Bookmark());
                pane.pendingAuthoredFocus=false;
                pane.direction=ViewDirection::Free;
                pane.freeView.reset();
            }
            showingBrowser = false;
            progress->completedColor={};
            TraceOpening("trial-view");
            return;
        }
        default:
            if (!progress->retiring) {
                if(!session->openingViewError.empty()){
                    TraceOpening("first-viewport-refused");
                    fail("Could not present " + session->sceneName + ". " + session->openingViewError);
                    return;
                }
                if (session->content.OpeningAssetsChanged()) {
                    fail("A scene input changed during presentation. Reopen the current revision.");
                    return;
                }
                if (!progress->replay.failure.empty()) { fail(progress->replay.failure); return; }
                if (progress->replay.pending) {
                    if (!shaderReload->Read().busy) {
                        progress->replay.pending = false;
                        session->Pane(0).imageValid = false;
                    }
                    --loadingStep;
                    return;
                }
                if (!session->openingViewPresented) { --loadingStep; return; }
                // The previous scheduler tick swapped the complete, input-disabled trial view.
                // Until this point even unsaved content and the undo stack belonged to the old session.
                if (switchResidency) switchResidency->Trace("commit");
                OpeningTrace::Scope timer{"retire-outgoing"};
                switchResidency.reset();
                if (outgoingSession) progress->retiring = std::move(outgoingSession->document);
                outgoingSession.reset();
            }
            if (!progress->FinishRetirement()) { --loadingStep; return; }
            restoreViews = false;
            browser.Remember(pendingDescriptor->file);
            TraceOpening("published");
            // A second shadowed point can enter the reflected or primary
            // view on the first turn. Reserve its six faces while input is
            // still disabled, after retiring the outgoing scene. Do not
            // speculate among competing lamps or evict another generation.
            const auto reservePointPair=[&]{
                const auto& owners=session->shadowOwners[session->activeView];
                if(!owners[2] || owners[3])return;
                const Component::RenderLightComponent* other=nullptr;
                EntityRenderId next{};
                for(const auto& entity:session->document->Entities()){
                    if(!entity.light || !entity.lightEnabled || !entity.light->castShadows ||
                       entity.light->intensity<=0.f)continue;
                    const auto id=session->document->Resolve(entity.id);
                    if(!id)return;
                    if(std::ranges::find(owners,*id)!=owners.end())continue;
                    if(other || entity.light->kind!=Component::RenderLightKind::Point)return;
                    other=&*entity.light;
                    next=*id;
                }
                if(!other)return;
                const auto& quality=GetShadowQuality();
                const auto bytes=FrameSubmission::ProjectShadowBytes(*other,quality.resolution);
                const auto room=GpuMemoryCharge::Forecast();
                const auto guard=(2ull*64<<20)+((1ull<<30)-std::min<std::uint64_t>(room.reserve,1ull<<30));
                if(!room.sampled || room.available<bytes+guard)return;
                const auto ready=session->submission.ReserveProjectShadow(next,*other,{},quality.resolution,
                    session->document->ViewSettings().shadows.byteBudget,quality.memory.allocatedDepthBytes,true);
                session->submission.FinishShadowQuality(bool(ready));
            };
            reservePointPair();
            session->awaitingOpeningView=false;
            if(!opening->recoveryNotice.empty()){
                session->message=opening->recoveryNotice+" Restored "+session->sceneName+".";
                if(openingFailure)session->message+=" "+openingFailure->diagnostic;
                if(auto& log=Log::GetCoreLogger())log->info("{}",session->message);
            }
            if(std::exchange(traceFirstFrame,false))TraceOpening("scene-presented");
            if(auto& log=Log::GetCoreLogger()){
                const auto memory=GpuMemoryCharge::Usage();
                const auto& doc=*session->document;
                const auto& identity=doc.Untitled()?session->sceneName:doc.Project().startupScene;
                log->info("Scene presented {} (managed GPU bytes {}, textures {}, shadows {}, allocation refusals {})",
                    identity,memory.live,memory.byKind[size_t(GpuMemoryKind::Texture)],
                    memory.byKind[size_t(GpuMemoryKind::Shadow)],memory.refused);
                const auto& view=doc.ViewSettings();
                log->info("Active scene {} id {} in project {} ({} entities, requested surface field {})",
                    identity,FormatId(doc.SceneId()),FormatId(doc.Project().id),doc.Entities().size(),
                    view.lightingQuality==LightingQuality::Standard ? "none" : view.LightingUri());
                if (session->document->Project().editor.preferCompact)
                    log->info("Project viewport {}x{} {}x MSAA, {}x AF, swap interval {}, FPS limit {}",
                        m_RenderTarget->GetWidth(),m_RenderTarget->GetHeight(),m_RenderTarget->GetSamples(),
                        session->document->ViewSettings().anisotropy,SDL_GL_GetSwapInterval(),GetManualFrameRateLimit());
            }
            endLoadingInput();
            progress.reset(); opening.reset(); pendingDescriptor.reset();
            TraceOpening("input-enabled");
            if (std::exchange(closeAfterRecovery, false)) OnCloseRequested();
        }
    }

    void ProjectEditorHost::ProcessInput(Timestep ts)
    {
        if (!session || SettingsActive() || showingBrowser || progress || confirmClose || session->content.AssetWorkspaceActive()) return;
        auto& s=*session;
        if (s.pilot && s.pilot->revision!=s.document->Revision()) s.pilot.reset();
        if(!s.openViews)return;
        auto& pane=s.Pane(s.activeView);
        auto& thumbs=s.content.Thumbnails();
        if(!s.pilot && s.mode==E::EditorMode::Edit && thumbs.RecallRequested()){
            if(const auto* lens=thumbs.PreviewCamera()){
                pane.initialLens.projection=lens->projection;
                pane.initialLens.orthographicHeight=lens->orthographicHeight;
                pane.initialLens.verticalFovRadians=lens->verticalFovRadians;
                pane.initialLens.shiftY=lens->shiftY;
                pane.initialLens.nearPlane=lens->nearPlane;pane.initialLens.farPlane=lens->farPlane;
                pane.navigationOffset=SetNavigationPose(pane.camera,*lens);
                pane.direction=ViewDirection::Free;pane.freeView.reset();
                pane.imageValid=pane.pickValid=false;
            }
        }
        auto& nav=s.pilot ? s.pilot->navigator : pane.camera;
        if (std::exchange(pane.navigationPending,false) || s.viewportFocused || GetInputManager()->PointerCapture()==Manager::InputLayer::View) {
            const float yaw=nav.GetYaw(),pitch=nav.GetPitch(),distance=nav.GetDistance();
            nav.OnUpdate(ts);
            nav.UpdateView();
            if(!s.pilot){
                if(nav.GetYaw()!=yaw || nav.GetPitch()!=pitch)pane.direction=ViewDirection::Free;
                if(pane.initialLens.projection==Projection::Orthographic && distance>0 && nav.GetDistance()!=distance)
                    pane.initialLens.orthographicHeight=std::clamp(pane.initialLens.orthographicHeight*nav.GetDistance()/distance,.001,1.e7);
            }
        }
    }

    void ProjectEditorHost::Render()
    {
        renderingViewportFrame=true;
        struct EndFrame {
            ProjectEditorHost& host;
            ~EndFrame(){host.submittedViewportImages={};host.renderingViewportFrame=false;}
        } endFrame{*this};
        if ((progress && progress->serviceInput) ||
            (!progress && session && session->mode==E::EditorMode::Edit && shaderReload->PreparingDriver())) {
            // A native first use can serialize even a swap on the other
            // context. Keep dispatching the normal SDL and ImGui input over
            // the last presented image without queuing another GPU frame.
            auto ui = m_Window->BeginUI();
            if (ui) {
                const auto* loading = progress.get();
                const bool expanded = loading && loading->expanded, stopping = cancelOpening;
                ImGuiRender();
                if (loading && loading == progress.get()) {
                    if (expanded != progress->expanded) TraceOpening("details-input");
                    if (!stopping && cancelOpening) TraceOpening("cancel-input");
                    progress->overlay = progress->displayed = false;
                }
                ui = m_Window->EndUI(UIFrameDisposition::Discard);
            }
            if (!ui) FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure,"Editor",{},"Service loading input",{},ui.error().message});
            if (!GetManualFrameRateLimit()) SDL_Delay(4);
            return;
        }
        const bool workspace=session && !SettingsActive() && !showingBrowser && !progress && session->content.AssetWorkspaceActive();
        const bool picker=session && session->mode==E::EditorMode::Edit && session->content.SceneEnvironmentPickerOpen();
        const bool multi=session && (session->openViews!=1 || session->updates==ViewUpdates::OnDemand || picker);
        const bool canDraw=session && !SettingsActive() && !workspace && !showingBrowser &&
            (!progress || (session->awaitingOpeningView && !progress->replay.pending));
        // The toggle was issued while authoring the preceding frame. Read the new dock
        // rectangle before drawing another expensive scene at the outgoing size.
        const auto windowPixels=m_Window->GetFramebufferPixelSize();
        const bool drawNewLayout=canDraw && !multi && !progress && (session->sizePending || session->resizeOwner ||
            session->measuredMaximized!=session->maximized || session->measuredWindow!=windowPixels);
        if(canDraw)session->measuredWindow=windowPixels;
        if(canDraw && !multi && !drawNewLayout && session->visible && session->sizePending)PrepareViewResolution(0);
        const bool sceneVisible=canDraw && !multi && !drawNewLayout && session->openingViewError.empty() && HasVisibleViewport() && session->visible && session->logical.Width>0 && session->logical.Height>0;
        RenderContext context{*m_Window,*GetWindowManager(),sceneVisible ? m_RenderTarget.get() : nullptr,sceneVisible};
        context.editorUI = {this,[](void* user) -> ScheduleResult {
            static_cast<ProjectEditorHost*>(user)->ImGuiRender();
            return {};
        }};
        const auto check = [&](const auto& result) {
            if (!result) FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure,"Renderer",
                std::to_string(int(result.error().stage)),"project frame",{},DescribeScheduleError(result.error())});
        };
        if(canDraw && (multi || drawNewLayout)){
            UpdateSceneOutline();
            context.uploads = session->awaitingOpeningView ? session->content.PendingUploads() :
                session->content.PreparePreview(*m_MousePickFrameBuffer, *m_PointShadowFrameBuffer,
                    *m_CascadeShadowFrameBuffer, session->Captured() || session->mode != E::EditorMode::Edit);
            context.authorUIBeforeViews=picker && GetWindowManager()->GetWindows().size()==1;
            if(context.authorUIBeforeViews){
                // ImGui records texture names. Admit storage before authoring the
                // image, then draw the chosen environment into those same targets.
                for(unsigned i=0;i<4;++i)if((session->openViews&(1u<<i)) && session->Pane(i).visible)PrepareViewResolution(i);
                context.sceneViews={this,[](void* user)->ScheduleResult{
                    auto& host=*static_cast<ProjectEditorHost*>(user);
                    if(!host.session || host.progress || host.showingBrowser || host.SettingsActive() || host.session->content.AssetWorkspaceActive())return {};
                    auto& s=*host.session;
                    if(s.appliedViewRevision!=s.document->Revision() || s.appliedSkyGeneration!=s.document->SkyGeneration())
                        s.RefreshSceneEnvironment();
                    host.RenderSceneViews(true);return {};
                }};
            }else if(!drawNewLayout)context.sceneViews={this,[](void* user)->ScheduleResult{static_cast<ProjectEditorHost*>(user)->RenderSceneViews();return {};}};
            session->multiMetrics.reset();
            session->drawMeasuredLayout=drawNewLayout;
            check(FrameScheduler::Render(context));
            session->drawMeasuredLayout=false;
            TraceViewportDraws();
            if(session->multiMetrics)session->performance.Submit(*session->multiMetrics,m_Window->Timings());
            // A stationary open picker with a clean scene need not fill the
            // display queue with identical frames ahead of the user's selection.
            // Native input wakes the normal SDL event loop without consuming it.
            if(context.authorUIBeforeViews && !session->renderedViews && session->cachedViews &&
                session->content.SceneEnvironmentPickerIdle() &&
                !ImGui::GetIO().MouseDelta.x && !ImGui::GetIO().MouseDelta.y && !ImGui::GetIO().MouseWheel)
                SDL_WaitEventTimeout(nullptr,32);
            return;
        }
        if (!sceneVisible) {
            if(session && !progress && SettingsActive())context.uploads=session->content.PendingUploads();
            if (progress && session && (!loadingStep || !restoreDiagnostic.empty())) context.uploads = session->content.PendingUploads();
            if(progress && preparing)context.uploads=preparing->worker.Queue();
            if(progress && pendingSession)context.uploads=pendingSession->content.PendingUploads();
            if(progress && restoreDiagnostic.empty() && !confirmClose && progress->hasPane && (preparing || pendingSession))
                context.sceneViews={this,[](void* user)->ScheduleResult{
                    static_cast<ProjectEditorHost*>(user)->RenderOpeningViewport();
                    return {};
                }};
            if(workspace && !(SDL_GetWindowFlags(SDL_GetWindowFromID(GetWindow()->GetWindowID())) & (SDL_WINDOW_MINIMIZED|SDL_WINDOW_HIDDEN)))context.uploads=session->content.PreparePreview(*m_MousePickFrameBuffer,*m_PointShadowFrameBuffer,*m_CascadeShadowFrameBuffer);
            {
                OpeningTrace::Scope timer{"opening-frame"};
                check(FrameScheduler::Render(context));
            }
            if(progress && std::exchange(traceFeedback,false))TraceOpening("feedback-presented");
            if(progress && traceFirstFrame)TraceOpeningPresentation();
            if(progress && preparing)preparing->Dispatch();
            return;
        }
        auto& s = *session;
        const bool deferThumbnails=s.mode!=E::EditorMode::Edit || s.dragging || s.marquee.owner ||
            s.content.SceneDragActive() ||
            GetInputManager()->PointerCapture()==Manager::InputLayer::View ||
            (s.viewportHovered && ImGui::GetIO().MouseWheel!=0.f);
        context.uploads = s.awaitingOpeningView ? s.content.PendingUploads() :
            s.content.PreparePreview(*m_MousePickFrameBuffer, *m_PointShadowFrameBuffer,
                                     *m_CascadeShadowFrameBuffer, deferThumbnails);
        UpdateSceneOutline();
        s.renderedViews=1;s.cachedViews=0;
        RenderSceneViewport(0,context,true);
        TraceViewportDraws();
    }

    void ProjectEditorHost::UpdateSceneOutline()
    {
        auto& s=*session;auto& scene=s.document->Scene();
        const auto selected=s.document->Resolve(s.selected).value_or(EntityRenderId{});
        s.selection.Prune(scene.RenderData());
        if (selected && !s.selection.Contains(selected)) s.selection.Select(scene.RenderData(),selected,false);
        if (s.outlineRevision!=s.document->SceneRenderRevision() || s.lastOutlined!=s.selection.sorted) {
            s.lastOutlined=s.selection.sorted;s.outlineRevision=s.document->SceneRenderRevision();s.outline.clear();
            s.outlineParts.clear();s.outlineOwners.clear();++s.outlineOwnersRevision;
            std::uint16_t owner=0;
            for (const auto id:s.selection.sorted) {
                ++owner;
                auto live=scene.RenderData().Resolve(id);if (!live) continue;
                const auto* model=s.document->ModelBinding(_Entity{*live,&scene}.GetUUID());
                if (!model) {s.outlineParts.emplace_back(id,owner);continue;}
                for (const auto& draw:model->draws)
                    if (auto child=s.document->Resolve(draw.entity)) s.outlineParts.emplace_back(*child,owner);
            }
            if (s.outlineParts.size()>FrameSubmissionDesc::SelectionCapacity) {
                s.message=std::format("The selection contains {} drawable parts. The outline supports {}.",s.outlineParts.size(),FrameSubmissionDesc::SelectionCapacity);
            } else {
                std::ranges::sort(s.outlineParts);
                for(const auto& [part,root]:s.outlineParts){
                    s.outline.push_back(part);
                    if(owner>1)s.outlineOwners.push_back(root);
                }
            }
        }
    }

    void ProjectEditorHost::RenderSceneViewport(unsigned slot,RenderContext& context,bool frameOwner,SceneViewBatch* batch)
    {
        auto& s=*session;auto& pane=s.Pane(slot);auto& scene=s.document->Scene();
        auto* color=ViewColor(slot);auto* picking=ViewPicking(slot);
        const bool piloting=s.pilot && slot==s.activeView;
        const auto check=[&](const auto& result){if(!result)FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure,"Renderer",{},"project view",{},DescribeScheduleError(result.error())});};
        if (!scene.ValidateEditorViewIdentity(pane.view)) {
            auto view = scene.CreateEditorViewIdentity();
            if (!view) { FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure,"Scene",{},"Create Editor view",{},"Scene identity unavailable"}); return; }
            if(pane.view){
                // BuildScene replaced the registry. Retire its shadow cache entries.
                // Retained readers still own their original generation and depth charge.
                if(pane.view.registry!=view->registry)s.submission.RetireSceneShadowDepths(pane.view.registry);
                if(slot)s.submission.RetireEditorView(pane.view);else s.submission.InvalidatePassContents();
            }
            pane.view = *view;
        }
        CameraSnapshotDesc desc=piloting ? s.pilot->view : pane.initialLens;
        desc.exposureEV=s.DisplayExposure(slot);
        desc.toneMapping=s.DisplayToneMapping(slot);
        const auto& nav=piloting ? s.pilot->navigator : pane.camera;
        desc.position=nav.GetPosition();
        desc.orientation=glm::normalize(nav.GetOrientation()*(piloting ? s.pilot->orientationOffset:pane.navigationOffset));
        desc.visibleLayers &= s.document->ViewSettings().visibleLayers;
        desc.viewport.logicalOrigin = pane.bounds[0];
        desc.viewport.logicalSize = {pane.logical.Width,pane.logical.Height};
        desc.viewport.pixelSize = {color->GetWidth(),color->GetHeight()};
        desc.viewport.framingPixelSize = {pane.framingPixels.Width,pane.framingPixels.Height};
        const auto authored=s.document->ViewSettings().cascadeSplits;
        const auto splits=E::CameraCascadeSplits(authored,.1,1000,desc.nearPlane,desc.farPlane).value_or(authored);
        FrameSubmissionDesc targets{*color,*picking,*m_PointShadowFrameBuffer,*m_CascadeShadowFrameBuffer,
            {},splits,float(desc.verticalFovRadians),float(pane.framingPixels.Width)/pane.framingPixels.Height,
            float(desc.nearPlane),float(desc.farPlane),.1f,100.f};
        static constexpr glm::vec4 workspaceBackground{.147f,.160f,.184f,1.f};
        const auto& settings=s.document->ViewSettings();
        const glm::vec4 authoredClear(settings.background==BackgroundType::Gradient?settings.gradientBottom:settings.backgroundColor,1.f);
        targets.texelScaledPointShadows=true;
        targets.projectShadowResolution=GetShadowQuality().resolution;
        targets.shadowByteBudget=settings.shadows.byteBudget;
        targets.shadowFilter=settings.shadowFilter;
        targets.externalShadowBytes=GetShadowQuality().memory.allocatedDepthBytes;
        targets.smoothPunctualFalloff=true;
        const auto sky=s.content.SkySampling();
        targets.skyDegrees=sky.x;targets.skyIntensity=sky.y*s.authoredSkyScale;targets.projectSkySrgb=s.authoredProjectSky;
        if(settings.iblEnabled)targets.environmentLighting=s.authoredLighting.lock();
        targets.iblIntensity=sky.z;
        targets.localDiffuseBounce=settings.localDiffuseBounce && settings.AllowsLocalDiffuseBounce();
        if(settings.localProbe || settings.NeedsIndirectReceiver())s.document->ApplyLocalProbe(targets);
        // A staged pose changes the rendered geometry before the document
        // revision advances. Use the same unmapped receivers as a stale edit
        // without disturbing the document cache needed by cancel and undo.
        if(s.hasTransformPreview && s.previewChangesLightmap && (targets.directionalLightmap || targets.reflectionVisibility)){
            targets.directionalLightmap.reset();
            targets.highFidelity.reset();
            targets.lightmapDraws={};
            targets.lightmapReceivers={};
            targets.cellLightmapReceivers={};
            targets.reflectionGeometryCurrent=false;
            if(settings.reflectionVisibility && !settings.reflectionVisibility->radianceSha256.empty())
                targets.localProbe.reset();
        }
        s.lightmapFallback=settings.directionalLightmap && !targets.directionalLightmap;
        if(s.NeedsUnlitPreview()){
            // Neutral diagnostic only. Never save it to the view or camera,
            // and never display stale lighting for a transformed receiver.
            targets.previewBaseColor=piloting || s.mode!=E::EditorMode::Edit || !s.inspection;
            desc.exposureEV=0.f;
            if(targets.previewBaseColor)desc.toneMapping=ToneMapping::RawClipping;
        }
        if(slot==s.activeView)s.baseColorPreview=targets.previewBaseColor;
        auto snapshot = CameraSnapshot::Create(desc);
        if (!snapshot) { FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure,"Camera",{},"Editor viewport",{},"Invalid viewport pose or dimensions"}); return; }
        pane.snapshot = *snapshot;
        pane.pickValid=false;
        auto camera = FrameCamera::FromSnapshot(pane.view,*snapshot);
        s.submission.PrepareProjectLightView(camera);
        if (slot == s.activeView && (s.tracedLightingRevision != s.document->Revision() || s.tracedSelection != s.selected ||
            s.tracedLightmap != bool(targets.directionalLightmap) || s.tracedReflection != targets.reflectionGeometryCurrent)) {
            s.tracedLightingRevision = s.document->Revision();
            s.tracedSelection = s.selected;
            s.tracedLightmap = bool(targets.directionalLightmap);
            s.tracedReflection = targets.reflectionGeometryCurrent;
            if (const auto* path = SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")) {
                std::ofstream row(PathFromUtf8(path), std::ios::app);
                row << "lighting," << openingGeneration << ',' << s.tracedLightingRevision << ',' << s.document->Dirty()
                    << ',' << s.selected << ',' << targets.lightmapDraws.size() << ',' << s.lightmapFallback << ','
                    << s.tracedReflection << ',' << bool(targets.environmentLighting) << ',' << bool(targets.localProbe)
                    << ',' << settings.anisotropy << ',' << s.document->Project().startupScene << '\n';
            }
        }
        targets.hideSkybox=settings.background!=BackgroundType::Skybox || !settings.skyVisible;
        if(settings.background==BackgroundType::Solid || settings.background==BackgroundType::Gradient)targets.backgroundColor=&authoredClear;
        else if(!piloting && s.mode==E::EditorMode::Edit)targets.backgroundColor=&workspaceBackground;
        if(settings.background==BackgroundType::Gradient)targets.gradientTop=&settings.gradientTop;
        targets.selectedEntity = s.document->Resolve(s.selected).value_or(EntityRenderId{});
        targets.selectionPixelsPerDip=glm::vec2(glm::dvec2(desc.viewport.pixelSize)/desc.viewport.logicalSize);
        targets.selectedEntities=s.outline;
        targets.selectedOwners=s.outlineOwners;
        targets.selectedOwnersRevision=s.outlineOwnersRevision;
        targets.sortedSelection=true;targets.solidPickOcclusion=true;
        // Navigation owns the pointer until release. The first interactive frame
        // checks the current camera against the last rendered picking image.
        targets.auxiliaryView=slot?pane.view:EntityRenderId{};
        targets.pickingEnabled=s.awaitingOpeningView || slot!=s.activeView || GetInputManager()->PointerCapture()!=Manager::InputLayer::View;
        // The splitter owns the pointer. One selected root gets its visible outline
        // from the selection mask. Multiple roots can still use picking for their boundaries.
        if(!s.awaitingOpeningView && pane.resizeOwner && s.outlineOwners.empty())targets.pickingEnabled=false;
        // Replay admission belongs to one extent. Distinct tiled views
        // can alternate extents on the same submission every frame.
        if (s.awaitingOpeningView && progress && s.openViews==1 && targets.highFidelity)
            targets.openingPrograms=&progress->replay;
        FrameSceneInput input{scene,s.document->Resources(),s.submission,targets,pane.picks,{&camera,1}};
        if(targets.pickingEnabled)input.pickingReadback={&pane,[](void* p)->ScheduleResult {
            static_cast<SceneViewport*>(p)->pickValid=true;return {};
        }};
        const DirectionalLightData inspection{pane.view,1,glm::normalize(Vec3f(-.6f,-.95f,-.75f)),Vec3f(1),1.85f};
        if(!piloting && s.mode==E::EditorMode::Edit){
            if(s.inspection)input.extraction.inspectionLight=&inspection;
            if(s.showGrid)input.debugLines=s.grid;
        }
        RetainedDepthLines guides;
        if(!s.pilot && (display.colliderMode || s.localPreview)){
            guides=s.PrepareColliderGuides(display.colliderMode,!input.debugLines.empty(),targets.selectionPixelsPerDip.y);
            if(!guides.vertices.empty()){
                input.targets.depthLines=&guides;
                input.debugLines={}; // The retained batch includes the visible construction grid.
                s.colliderBufferActive=true;
            }
        }else if(s.colliderGuides)s.colliderGuides.reset();
        if(!input.targets.depthLines && s.colliderBufferActive){
            s.submission.RetireEditorDepthLines();s.colliderBufferActive=false;
        }
        const bool detailed=s.measuring && slot==s.activeView;
        std::optional<E::PerformanceFrame> snapshotMetrics;
        if(detailed){
            ReadSlowMetrics();auto& f=snapshotMetrics.emplace();
            f.captureEpoch=s.performance.CaptureEpoch();f.detail=true;
            f.running=s.playback==E::SimulationState::Running;f.paused=s.playback==E::SimulationState::Paused;
            f.physics=s.physicsMs;f.step=s.stepMs;f.frequency=1./scene.GetPhysicsStep().count();f.ticks=scene.GetPhysicsTiming().totalSteps;
            f.jolt=scene.GetPhysicsBackend()==PhysicsBackend::Jolt;
            if(auto* sys=scene.GetPhysicsSystem();sys && sys->GetPhysicsWorld())f.bodies=int(sys->GetPhysicsWorld()->GetBodyCount());
            f.activeBodies=s.activeBodies;f.sleepingBodies=s.sleepingBodies;
            f.shadowBytes=GetShadowQuality().memory.allocatedDepthBytes;
            const auto payload=[](const FrameBufferSpecification& storage)->std::int64_t {
                unsigned stride=FramebufferTexelBytes(storage.Depth);
                for(unsigned i=0;i<storage.ColorCount;++i)stride+=FramebufferTexelBytes(storage.Colors[i]);
                return std::int64_t(storage.Width)*storage.Height*storage.Samples*storage.Layers*stride;
            };
            const auto& source=color->Buffer(),&resolve=color->Buffer(RenderTargetSurface::Resolved);
            f.viewportBytes=payload(source.Description());
            if(&source!=&resolve && f.viewportBytes>=0){
                const auto extra=payload(resolve.Description());f.viewportBytes=extra<0?-1:f.viewportBytes+extra;
            }
            const auto& displayTarget=color->Buffer(RenderTargetSurface::Display);
            if(&displayTarget!=&resolve)f.viewportBytes+=payload(displayTarget.Description());
            f.viewportBytes+=color->OverlayBytes()+color->BloomStorageBytes();
            f.msaa=color->GetSamples();f.availableVram=s.availableVram;f.processBytes=s.workingSet;
            f.textureUploads=s.document->MaterialAssets().uploads;f.meshUploads=s.document->Resources().AuthoredMeshUploads();
            s.content.ReadThumbnailStats(f.thumbs,f.thumbGenerations,f.adoptions);
        }
        input.targets.measureSubmission=detailed && m_Window->Timings().Enabled();
        const auto generation=pane.extentGeneration;
        const auto drawnStorage=color->Buffer(RenderTargetSurface::Display).StorageIdentity();
        const auto publish=[&]{
            if (targets.openingPrograms && progress->replay.pending) {
                auto armed=progress->trialBoundary.emplace().Poll();
                if (!armed) {
                    progress->trialBoundary.reset();
                    s.openingViewError=armed.error().detail;
                } else TraceOpening("trial-gpu-submitted");
            }
            if(auto saved=pane.RecordResolvedImage(*color,drawnStorage,generation);!saved){
                s.message=saved.error().message;
                if(s.awaitingOpeningView)s.openingViewError=s.message;
                return;
            }
            // Only a resolved image belonging to this published document and
            // extent can feed the cache. Never sample a trial or recovered frame.
            if(slot==s.activeView && !progress && !opening && !s.awaitingOpeningView &&
               s.content.Thumbnails().NeedsCapture() && pane.completedDisplay==drawnStorage &&
               pane.completedGeneration==generation && generation==pane.extentGeneration &&
               s.mode==E::EditorMode::Edit && !s.Captured() && !s.pilot &&
               !s.hasTransformPreview && !s.pendingView && !s.sampleEdit && !s.lightingEdit && !s.lightmapFallback &&
               !s.content.Dirty() && !s.content.SceneDragActive() && targets.pickingEnabled)
                s.content.Thumbnails().CaptureScene(*color,desc);
        };
        const auto result=[&]()->std::expected<ScheduledFrameStats,ScheduleError>{
            if(frameOwner){
                // The normal scheduler resolves the scene before it asks ImGui for the image.
                // Its error-only UI fallback must never mark an unsuccessful draw as complete.
                auto author=[&]()->ScheduleResult{publish();ImGuiRender();return {};};
                auto frame=context;
                frame.editorUI={&author,[](void* data)->ScheduleResult{return (*static_cast<decltype(author)*>(data))();}};
                return FrameScheduler::Render(frame,&input);
            }
            ScheduledFrameStats stats;
            if(auto draw=FrameScheduler::DrawView(context,&input,stats,batch);!draw)return std::unexpected(draw.error());
            return stats;
        }();
        if(!result){
            if(const auto* submission=std::get_if<SubmissionError>(&result.error().cause);submission &&
               ((std::get_if<SubmissionCode>(&submission->cause) && std::get<SubmissionCode>(submission->cause)==SubmissionCode::InvalidShadowSettings) ||
                std::holds_alternative<FramebufferError>(submission->cause))){
                s.lightCapacityMessage="Viewport retained. "+DescribeSubmissionError(*submission);
                if(s.awaitingOpeningView)s.openingViewError=s.lightCapacityMessage;
                RenderContext ui{*m_Window,*GetWindowManager(),nullptr,false};ui.editorUI=context.editorUI;
                if(frameOwner)check(FrameScheduler::Render(ui));return;
            }
            const auto* extraction=std::get_if<RenderExtractionError>(&result.error().cause);
            const auto* cause=extraction?std::get_if<FrameError>(&extraction->cause):nullptr;
            if(cause && cause->section==FrameSection::Lights &&
                (cause->code==FrameErrorCode::LightLimitExceeded || cause->code==FrameErrorCode::CapacityExceeded)){
                s.lightCapacityMessage=cause->code==FrameErrorCode::LightLimitExceeded?
                    std::format("{} lights affect this view (limit {}). First excess entity {} generation {}, scene {}. Disable a light or change the view.",
                        cause->element,MaxFrameLights,extraction->entity.index,extraction->entity.generation,extraction->entity.registry):
                    "The view exceeds the tile storage budget. Reduce the viewport size or number of local lights.";
                if(s.awaitingOpeningView)s.openingViewError=s.lightCapacityMessage;
                RenderContext ui{*m_Window,*GetWindowManager(),nullptr,false};ui.editorUI=context.editorUI;
                if(frameOwner)check(FrameScheduler::Render(ui));return;
            }
        }
        check(result);
        if(result){
            if(batch && result->extraction.preparationMicroseconds>0)++s.scenePreparations;
            if(s.awaitingOpeningView && !pane.renders)TraceOpening("first-viewport-drawn");
            if(!frameOwner)publish();
            pane.imageValid=pane.completedColor && pane.completedDisplay==drawnStorage && pane.completedGeneration==pane.extentGeneration;
            ++pane.renders;
            if(frameOwner && !progress && !opening && std::exchange(traceFirstFrame,false))TraceOpening("scene-presented");
            pane.draws=result->submission.submittedDrawCalls;pane.triangles=result->submission.submittedTriangles;
            pane.selectionBytes=result->submission.selectionScratchBytes;pane.dirtyShadows=0;
            for(const auto& sh:result->submission.ownedShadows)pane.dirtyShadows+=sh.dirtyMask!=0;
            for(size_t i=0;i<s.shadowOwners[slot].size();++i)
                s.shadowOwners[slot][i]=result->submission.ownedShadows[i].light;
        }
        if(result && slot==s.activeView){
            s.viewLighting=result->submission.lighting;s.lightCapacityMessage.clear();
            if(settings.localDiffuseBounce && !settings.AllowsLocalDiffuseBounce()){
                s.viewLighting.localDiffuse=LocalDiffuseState::Fallback;
                s.viewLighting.localDiffuseReason="This view is configured for another lighting provider.";
            }
            s.shadowPayload=result->submission.shadowPoolBytes;
            for(std::size_t i=0;i<s.shadowReadback.size();++i){
                const auto& owner=result->submission.ownedShadows[i];
                auto& previous=s.shadowReadback[i];
                if(owner.light && (previous.light!=owner.light || previous.filter!=owner.filter)){
                    const auto& paths=result->submission.lighting;
                    if(auto& log=Log::GetCoreLogger())log->info(
                        "Shadow receiver {} slot {} light {} filter {} map {} updated {} complete {} profile {} compact {}",
                        i<2?"Directional":i<4?"Point":"Spot",i,owner.light.index,ShadowFilterNames[int(owner.filter)],
                        owner.resolution,std::popcount(owner.dirtyMask),paths.completeReceiver,paths.profileReceiver,paths.compactReceiver);
                }
                previous={owner.light,owner.resolution,owner.layers,static_cast<unsigned>(std::popcount(owner.dirtyMask)),owner.filter};
            }
            s.sampledShadowSizes={result->submission.ownedShadows[0].resolution,result->submission.ownedShadows[2].resolution,
                result->submission.ownedShadows[4].resolution};
        }
        if(!snapshotMetrics || !result)return;
        auto& f=*snapshotMetrics;const auto& sub=result->submission;const auto& extract=result->extraction;
        f.shadowBytes+=sub.shadowPoolBytes;
        f.extraction=(extract.preparationMicroseconds+extract.extractionMicroseconds)*.001;
        f.draws=sub.submittedDrawCalls;f.instances=sub.submittedInstances;f.triangles=sub.submittedTriangles;
        f.visible=sub.visibility.visible;f.authoredLights=extract.lightCandidates;
        f.lights=extract.directionalLights+extract.pointLights+extract.spotLights;
        f.shadowDraws=sub.shadowDraws;f.selectionBytes=sub.selectionCurrentScratchBytes;
        for(const auto& owner:sub.ownedShadows)if(owner.light){
            if(owner.dirtyMask)++f.dirtyShadows;else ++f.reusedShadows;
        }
        if(frameOwner)s.performance.Submit(f,m_Window->Timings());
        else s.multiMetrics=f;
    }

    void ProjectEditorHost::ReadSlowMetrics()
    {
        auto& s=*session;
        if(ImGui::GetTime()<s.nextMemorySample)return;
        s.nextMemorySample=ImGui::GetTime()+1.;
        PROCESS_MEMORY_COUNTERS memory{};memory.cb=sizeof(memory);
        s.workingSet=GetProcessMemoryInfo(GetCurrentProcess(),&memory,sizeof(memory))?std::int64_t(memory.WorkingSetSize):-1;
        if(GLAD_GL_NVX_gpu_memory_info) {
            GLint kib=-1;glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX,&kib);
            s.availableVram=kib<0?-1:std::int64_t(kib)*1024;
        }
        s.activeBodies=s.sleepingBodies=-1;
        auto* sys=s.document->Scene().GetPhysicsSystem();
        auto* world=sys?sys->GetPhysicsWorld():nullptr;
        if(!world || world->GetBodyCount()>512)return;
        int active=0,sleeping=0;
        for(size_t i=0;i<world->GetBodyCount();++i){
            auto id=world->BodyAt(i);if(!id)return;
            auto body=world->ReadEffectiveBody(*id);if(!body)return;
            if(body->type==Component::BodyType::Static)continue;
            if(body->sleeping)++sleeping;else ++active;
        }
        s.activeBodies=active;s.sleepingBodies=sleeping;
    }

    bool ProjectEditorHost::WantsDetailedMetrics() const
    {
        return session && (display.overlay==int(E::OverlayMode::Detailed) || session->performance.Capturing() || session->diagnosticsVisible);
    }
    void ProjectEditorHost::SetTimingActive(bool needed)
    {
        auto& timing=m_Window->Timings();
        if(!needed) {
            if(ownsTimings){timing.Reset();ownsTimings=false;}
            timingUnavailable=false;
        } else if(!timing.Enabled() && !timingUnavailable) {
            if(auto init=timing.Initialize(true);init){
                ownsTimings=true;session->performance.ResetQuerySource();
            }else{timingUnavailable=true;session->message="GPU timestamp queries are unavailable.";}
        }
    }

    void ProjectEditorHost::ChooseScene()
    {
        const auto& project=session->document->Project();
        if(auto uri=BrowseScene(project.Root(),session->message);!uri.empty())
            Request({project.file,{},std::move(uri)});
    }

    bool ProjectEditorHost::Save(bool asNewFile,bool leaving)
    {
        if (!session || session->mode != E::EditorMode::Edit) return false;
        auto& s=*session;
        auto& doc=*s.document;
        if(!s.content.SaveChanges(s.message,leaving))return false;
        if(leaving && doc.Untitled() && !doc.Dirty())return true;
        const bool changed=doc.Dirty();
        if(!Accepted(asNewFile?doc.SaveAs(s.saveName):doc.Save(),s.message))return false;
        if(asNewFile){
            s.sceneName=SceneLabel(doc.Project().startupScene);
            s.saveName.clear();
        }
        if(changed || asNewFile)s.content.SceneSaved(asNewFile);
        s.message=doc.WorkingPosesDiffer() ? "Authored scene saved. Working poses retained." : "Scene saved.";
        return true;
    }

    void ProjectEditorHost::BeginPilot()
    {
        auto& s=*session;
        auto& doc=*s.document;
        const auto* target=doc.Find(s.selected);
        const auto id=doc.Resolve(s.selected);
        if (!id || !target || !target->camera || target->body || s.mode!=E::EditorMode::Edit || s.dragging) return;
        Mat4 parent(1);
        if (target->parent) {
            const auto transform=E::GizmoWorldMatrix(doc.Scene(),doc.Scene().GetEntityByUUID(target->parent));
            if (!transform) {s.message="Camera parent pose is unavailable.";return;}
            parent=*transform;
        }
        const glm::mat3 linear(parent);
        const float scale=glm::length(linear[0]);
        if (!std::isfinite(scale) || scale<=1.e-7f) {s.message="Pilot Camera requires a nonsingular parent.";return;}
        const glm::mat3 axes=linear/scale, metric=glm::transpose(axes)*axes;
        for (int i=0;i<3;++i) for (int j=0;j<3;++j)
            if (!std::isfinite(metric[i][j]) || std::abs(metric[i][j]-(i==j ? 1.f:0.f))>1.e-5f || glm::determinant(axes)<=0) {
                s.message="Pilot Camera requires a rigid or uniformly scaled parent.";return;
            }
        auto access=doc.Resources().Publication().BeginFrame();
        const auto snapshot=doc.Scene().SnapshotSceneCamera(*id,doc.Resources().ForFrame(access),{});
        if (!snapshot) {s.message="Invalid camera projection or pose.";return;}
        const auto view=snapshot->Description();
        Session::Pilot pilot{s.selected,doc.Revision(),s.Pane(s.activeView).camera,view,parent,glm::normalize(glm::quat_cast(axes)),{}};
        auto& nav=pilot.navigator;
        pilot.orientationOffset=SetNavigationPose(nav,view);
        Manager::InputEvent cancel{};cancel.kind=Manager::InputKind::Cancel;
        if (!nav.OnViewInput(cancel,false)) return;
        s.pilot=std::move(pilot);
        s.Pane(s.activeView).imageValid=false; // Pilot mode changes the grid and inspection lighting even at the same pose.
    }

    void ProjectEditorHost::FinishPilot(bool commit)
    {
        auto& s=*session;
        if (!s.pilot) return;
        auto& p=*s.pilot;
        if (auto stopped=GetInputManager()->CancelInput(Manager::InputCancelReason::Transfer,Manager::InputLayer::View); !stopped) {
            s.message="Could not release camera navigation.";return;
        }
        const auto* target=s.document->Find(p.target);
        if (commit && target && p.revision==s.document->Revision()) {
            auto value=target->transform;
            value.translation=Vec3f(glm::inverse(p.parent)*glm::vec4(p.navigator.GetPosition(),1));
            value.rotation=glm::normalize(glm::inverse(p.parentRotation)*p.navigator.GetOrientation()*p.orientationOffset);
            if (!Accepted(s.document->SetTransform(p.target,value),s.message)) return;
        }
        s.pilot.reset();
        s.Pane(s.activeView).imageValid=false;
    }

    void ProjectEditorHost::CloseProject()
    {
        if (shaderReload) shaderReload->Cancel();
        if(session)SaveViewWorkspace();
        SetTimingActive(false);
        if (session) session->HideGizmo();
        session.reset();
        if (auto closed = ReleaseProjectView(); !closed) browser.diagnostic = "Unable to release the project view.";
        showingBrowser = false;
    }

    void ProjectEditorHost::OnCloseRequested()
    {
        if (progress) {
            closeAfterRecovery = true;
            if (restoreDiagnostic.empty()) cancelOpening = true;
            return;
        }
        if (!session || (!session->content.HasUnsavedAssets() && !session->document->Dirty() && !session->document->WorkingPosesDiffer())) { ShutDown(); return; }
        confirmClose = true; quitAfterClose = true;
    }

    namespace
    {
        struct GizmoFieldLayout
        {
            ImRect panel, field;
            float pad{}, header{};
            bool footer{}, offerCenter{};
        };

        GizmoFieldLayout PlaceGizmoField(ImVec2 origin, ImVec2 size, float toolbarHeight, glm::vec4 pivotClip, bool rotation, const char* unit)
        {
            GizmoFieldLayout layout;
            const float margin=E::Px(7);
            layout.pad=E::Px(7);
            auto* unitFont=D::Font(D::Type::Medium);
            const float unitSpace=E::Px(7)+std::ceil(unitFont->CalcTextSizeA(D::LineHeight(unitFont),FLT_MAX,0,unit).x);
            const float width=std::min(2*layout.pad+E::Px(180)+unitSpace,size.x-2*margin);
            const float fieldHeight=std::max(E::Px(36),D::LineHeight(D::Font(D::Type::Medium18))+E::Px(4));
            layout.header=D::ButtonHeight(D::ButtonKind::Compact);
            const float core=layout.header+fieldHeight+3*layout.pad;
            const float foot=D::LineHeight(D::Font(D::Type::Caption))+layout.pad;
            if (width-2*layout.pad-unitSpace<E::Px(55) || size.y<core+2*margin) return layout;
            layout.footer=size.y>=core+foot+2*margin;
            // Use the same projected pivot and handle clearance as the field's collision test.
            const float clearance=std::max(E::Px(38),size.x*.10f);
            const bool inFront=pivotClip.w>0.f;
            const float x=origin.x+(.5f+.5f*(inFront ? pivotClip.x/pivotClip.w : 0.f))*size.x;
            const float y=origin.y+(.5f-.5f*(inFront ? pivotClip.y/pivotClip.w : 0.f))*size.y;
            const float topEdge=origin.y+toolbarHeight;
            const bool low=y+clearance>origin.y+size.y;
            const bool clipped=!inFront || std::abs(pivotClip.z)>pivotClip.w || low || y-clearance<topEdge ||
                x-clearance<origin.x || x+clearance>origin.x+size.x;
            const float action=layout.header+layout.pad;
            layout.offerCenter=clipped && width>=E::Px(140) && size.y>=toolbarHeight+core+action+2*margin;
            const float height=core+(layout.offerCenter ? action : layout.footer ? foot : 0.f);
            ImVec2 pos{origin.x+margin,origin.y+size.y-margin-height};
            // Keep the field stationary for a gesture and away from its starting handles.
            if (layout.offerCenter && low && topEdge+margin+height<y-clearance)
                pos.y=topEdge+margin;
            else if (inFront) {
                if (rotation && y+clearance<pos.y)
                    pos.x=std::clamp(x-width*.5f,pos.x,std::max(pos.x,origin.x+size.x-margin-width));
                else if (x<pos.x+width+clearance && y>pos.y-clearance)
                    pos.x=origin.x+size.x-margin-width;
            }
            layout.panel={pos,{pos.x+width,pos.y+height}};
            const float top=pos.y+2*layout.pad+layout.header;
            layout.field={{pos.x+layout.pad,top},{pos.x+width-layout.pad-unitSpace,top+fieldHeight}};
            return layout;
        }

        float GizmoDragValue(const E::TransformSession& gesture,E::TransformTool tool,int axis)
        {
            if (tool==E::TransformTool::Scale) {
                const int i=axis==3 ? 0 : axis;
                return glm::length(Vec3f(gesture.gizmo[i]))/glm::length(Vec3f(gesture.origin[i]));
            }
            const auto direction=glm::normalize(Vec3f(gesture.origin[axis]));
            if (tool==E::TransformTool::Translate)
                return glm::dot(Vec3f(gesture.gizmo[3]-gesture.origin[3]),direction);
            const int adjacent=(axis+1)%3;
            const auto from=Vec3f(gesture.origin[adjacent]),to=Vec3f(gesture.gizmo[adjacent]);
            return glm::degrees(std::atan2(glm::dot(direction,glm::cross(from,to)),glm::dot(from,to)));
        }
    }

    bool ProjectEditorHost::DrawGizmo(unsigned slot,ImVec2 origin, ImVec2 size, float toolbarHeight)
    {
        auto& s=*session;
        auto& doc=*s.document;
        auto& g=s.gesture;
        auto& n=g.number;
        s.snapping=&placement;
        if (!s.gizmoActive) return false;
        if ((s.dragging && g.generation!=doc.Revision()) || !doc.Resolve(s.selected)) {
            s.HideGizmo();
            return false;
        }
        const auto world=E::GizmoWorldMatrix(doc.Scene(),doc.Scene().GetEntityByUUID(s.selected));
        if (!world) {s.HideGizmo();return false;}
        Vec3f originWorld((*world)[3]);
        if(!s.dragging && (s.pivotMode==E::GroupPivot::Bounds || (s.selection.count>1 && s.pivotMode==E::GroupPivot::Median))){
            s.MeasureSelection();originWorld=s.pivotMode==E::GroupPivot::Median?s.extent.mean:s.extent.center;
        }
        Mat4 pivot=glm::translate(Mat4(1),originWorld);
        if (s.localAxes) for (unsigned i=0;i<3;++i) {
            if (glm::length(Vec3f((*world)[i]))<=1.e-7f) {s.HideGizmo();return false;}
            pivot[i]=glm::vec4(glm::normalize(Vec3f((*world)[i])),0);
        }
        auto& ctx=*ImGui::GetCurrentContext();
        const auto& io=ctx.IO;
        const auto key=[](ImGuiKey k){return ImGui::IsKeyPressed(k,false);};
        const bool navigation=GetInputManager()->PointerCapture()==Manager::InputLayer::View;
        const bool unmodified=!io.KeyCtrl && !io.KeyAlt && !io.KeySuper;
        const bool hotkeys=s.Pane(slot).focused && unmodified && !navigation && !io.WantTextInput;
        const auto tool=s.tool==ImGuizmo::SCALE ? E::TransformTool::Scale :
            s.tool==ImGuizmo::ROTATE ? E::TransformTool::Rotate : E::TransformTool::Translate;
        const bool scale=tool==E::TransformTool::Scale;
        const bool move=tool==E::TransformTool::Translate;
        const char* unit=move ? "m" : scale ? "factor" : "deg";
        const auto layout=PlaceGizmoField(origin,size,toolbarHeight,s.Pane(slot).snapshot->Projection()*s.Pane(slot).snapshot->View()*(s.dragging?g.origin:pivot)[3],
            tool==E::TransformTool::Rotate,unit);
        const bool visible=layout.panel.GetWidth()>0 && !layout.panel.IsInverted();
        const bool overField=visible && ctx.HoveredWindow==ImGui::GetCurrentWindow() && layout.panel.Contains(io.MousePos);
        const bool click=ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        const bool overValue=overField && layout.field.Contains(io.MousePos);
        if (n.editing && ((!overField && click) || !visible)) {
            pivot=g.origin;
            s.EndGesture();
        }

        const auto beginNumber=[&](int axis) {
            if (!s.BeginGesture(pivot)) return false;
            // The handle will no longer see mouse release while the text widget owns the gesture.
            if (ImGuizmo::IsUsing()) ImGuizmo::Enable(false);
            s.gizmoAxis=n.axis=axis;
            n.staged.reset();
            n.editing=true;n.focus=true;
            return true;
        };
        const int keyAxis=key(ImGuiKey_X)?0:key(ImGuiKey_Y)?1:key(ImGuiKey_Z)?2:-1;
        if (n.editing && ctx.ActiveId==n.fieldId && unmodified && !io.KeyShift && keyAxis>=0 && keyAxis!=n.axis) {
            s.gizmoAxis=n.axis=keyAxis;n.staged.reset();
        } else if (visible && !n.editing && hotkeys) {
            const bool prefix=std::any_of(ctx.InputEventsTrail.begin(),ctx.InputEventsTrail.end(),
                [&](const auto& event){return E::GizmoNumberKey(event,io)!=0;}) ||
                std::any_of(io.InputQueueCharacters.begin(),io.InputQueueCharacters.end(),E::GizmoNumberPrefix);
            const int axis=keyAxis>=0 ? keyAxis : prefix ? (s.dragging ? int(ImGuizmo::GetActiveAxis()) : s.gizmoAxis) : -1;
            if (axis>=0) beginNumber(axis);
        }

        ImGuizmo::SetOrthographic(s.Pane(slot).snapshot->Description().projection==Component::CameraProjection::Orthographic);
        ImGuizmo::SetDrawlist();ImGuizmo::SetRect(origin.x,origin.y,size.x,size.y);
        bool handleOwnsPress=false;
        if (n.editing) {
            // Keep the preview handles visible. Native text editing exclusively owns input.
            auto presentation=g.gizmo;
            ImGuizmo::Enable(false);
            ImGuizmo::Manipulate(glm::value_ptr(s.Pane(slot).snapshot->View()),glm::value_ptr(s.Pane(slot).snapshot->Projection()),
                s.tool,s.localAxes ? ImGuizmo::LOCAL:ImGuizmo::WORLD,glm::value_ptr(presentation));
        } else {
            auto next=s.dragging ? s.rawHandle : pivot;
            const bool wasUsing=ImGuizmo::IsUsing();
            const int previousAxis=int(ImGuizmo::GetActiveAxis());
            const bool allowHandle=wasUsing || (!navigation && !io.KeyAlt && (!click || (s.Pane(slot).hovered && !overField)));
            ImGuizmo::Enable(allowHandle);
            ImGuizmo::SetValueLabelRenderer(visible ? +[](ImDrawList& list,ImVec2 at,const char* label,ImVec2 lo,ImVec2 hi) {
                // A plane or screen drag has no single editable axis value.
                if (ImGuizmo::GetActiveAxis()==ImGuizmo::AxisHandle::None) D::GizmoValueLabel(list,at,label,lo,hi);
            } : D::GizmoValueLabel);
            const bool changed=ImGuizmo::Manipulate(glm::value_ptr(s.Pane(slot).snapshot->View()),glm::value_ptr(s.Pane(slot).snapshot->Projection()),
                s.tool,s.localAxes ? ImGuizmo::LOCAL:ImGuizmo::WORLD,glm::value_ptr(next));
            ImGuizmo::SetValueLabelRenderer(nullptr);
            const bool usingHandle=ImGuizmo::IsUsing();
            if (usingHandle || wasUsing) {
                handleOwnsPress=true;
                const int axis=usingHandle ? int(ImGuizmo::GetActiveAxis()) : previousAxis;
                if (s.BeginGesture(pivot)) {
                    if (axis>=0) s.gizmoAxis=axis;
                    if(usingHandle)s.movePlane=ImGuizmo::GetTranslationPlane();
                    if (changed) {
                        s.rawHandle=next;
                        const int i=axis>=0 && axis<3 ? axis : 0;
                        float factor=glm::length(Vec3f(next[i]))/glm::length(Vec3f(g.origin[i]));
                        if(move && placement.grid && !placement.surface) {
                            Vec3f first;std::optional<Vec3f> second;
                            if(axis>=0 && axis<3) first=Vec3f(g.origin[axis]);
                            else if(s.movePlane>=0 && s.movePlane<3) {
                                first=Vec3f(g.origin[(s.movePlane+1)%3]);second=Vec3f(g.origin[(s.movePlane+2)%3]);
                            } else {
                                const auto camera=glm::inverse(s.Pane(slot).snapshot->View());
                                first=Vec3f(camera[0]);second=Vec3f(camera[1]);
                            }
                            next[3]=glm::vec4(E::SnapTranslation(Vec3f(g.origin[3]),Vec3f(next[3]),first,second,
                                placement.gridSteps[placement.gridStep],placement.relative),1);
                        } else if(tool==E::TransformTool::Rotate && placement.rotation) {
                            // Quantize the actual delta relative to the gesture start. ImGuizmo's
                            // plane-angle origin can differ slightly from the identity rotation.
                            auto change=glm::normalize(glm::quat_cast(Mat3(next)*glm::inverse(Mat3(g.origin))));
                            if(change.w<0.f)change=-change;
                            const Vec3f imaginary{change.x,change.y,change.z};
                            const float length=glm::length(imaginary),step=glm::radians(placement.rotationSteps[placement.rotationStep]);
                            next=g.origin;
                            if(length>1.e-7f){
                                const float angle=step*std::round(2.f*std::atan2(length,change.w)/step);
                                const auto q=glm::angleAxis(angle,imaginary/length);
                                for(int a=0;a<3;++a)next[a]=glm::vec4(q*Vec3f(g.origin[a]),0);
                            }
                        } else if(scale && placement.scale) {
                            const float step=placement.scaleSteps[placement.scaleStep];
                            factor=std::max(step,1.f+std::round((factor-1.f)/step)*step);
                            next=g.origin;
                            for(int a=0;a<3;++a)if(axis==3 || a==axis)next[a]*=factor;
                        }
                        std::optional<CameraRay> ray;
                        if(move && placement.surface)if(auto cursorRay=s.Pane(slot).snapshot->PixelToRay({(io.MousePos.x-origin.x)*ViewColor(slot)->GetWidth()/size.x,
                            (io.MousePos.y-origin.y)*ViewColor(slot)->GetHeight()/size.y}))ray=*cursorRay;
                        s.PreviewTransform(tool,next,factor,axis,ray);
                    }
                    if (!ImGui::IsMouseDown(0)) s.EndGesture(true);
                } else s.EndGesture();
            }
        }
        if (!visible) return handleOwnsPress;
        const auto& box=layout.panel;
        const auto offset=ImGui::GetMainViewport()->Pos;
        if (!GetInputManager()->AddUIRegion({box.Min.x-offset.x,box.Min.y-offset.y,box.Max.x-offset.x,box.Max.y-offset.y}))
            s.message="Unable to register the transform input region.";

        const auto restore=ImGui::GetCursorScreenPos();
        auto& draw=*ImGui::GetWindowDrawList();
        const float gap=E::Px(3);
        draw.AddRectFilled(box.Min,box.Max,IM_COL32(28,32,39,243),E::Px(5));
        draw.AddRect(box.Min,box.Max,D::Line,E::Px(5));
        ImGui::PushClipRect(box.Min,box.Max,true);
        ImGui::PushID("Transform value");
        constexpr std::array labels{"X","Y","Z","All"};
        const std::array accents{IM_COL32(235,135,130,255),IM_COL32(139,206,151,255),IM_COL32(130,181,239,255),D::Ink};
        const int count=scale ? 4 : 3;
        const float inner=box.GetWidth()-2*layout.pad;
        const float cell=std::min(E::Px(24),(inner-(count-1)*gap)/count);
        const float firstX=box.Max.x-layout.pad-count*(cell+gap)+gap;
        const float top=box.Min.y+layout.pad;
        const char* title=move?"Move":scale?"Scale":"Rotate";
        auto* medium=D::Font(D::Type::Medium);
        if (firstX-layout.field.Min.x>=ImGui::CalcTextSize(title).x+gap)
            D::CenteredLabel(draw,{layout.field.Min.x,top},{firstX-gap,top+layout.header},title,medium,D::LineHeight(medium),D::Ink);
        for (int i=0;i<count;++i) {
            ImGui::SetCursorScreenPos({firstX+i*(cell+gap),top});
            ImGui::PushStyleColor(ImGuiCol_Text,accents[i]);
            const bool activated=D::Button(labels[i],D::ButtonKind::Compact,{cell,layout.header},s.gizmoAxis==i);
            ImGui::PopStyleColor();
            if (activated || ImGui::IsItemClicked()) {
                if (!n.editing) beginNumber(i);
                else {s.gizmoAxis=n.axis=i;n.staged.reset();n.focus=true;}
            }
        }

        auto* caption=D::Font(D::Type::Caption);
        const ImRect& field=layout.field;
        D::CenteredLabel(draw,{field.Max.x+E::Px(7),field.Min.y},{box.Max.x-layout.pad,field.Max.y},
            unit,medium,D::LineHeight(medium),D::Muted);
        ImGui::SetCursorScreenPos(field.Min);
        constexpr char label[]="##GizmoRelativeValue";
        const auto id=ImGui::GetID(label);
        bool submitted=false,active=false;
        const bool valueClick=overValue && field.Contains(io.MousePos) && click;
        if (ImGui::ItemAdd(field,id,&field,ImGuiItemFlags_Inputable)) {
            const bool navActivation=ctx.NavActivateInputId==id || ctx.NavActivateId==id ||
                (ctx.LastItemData.StatusFlags&ImGuiItemStatusFlags_FocusedByTabbing);
            bool unavailable=false;
            if (!n.editing && (valueClick || navActivation)) {
                const float initial=s.dragging ? GizmoDragValue(g,tool,s.gizmoAxis) : (scale ? 1.f : 0.f);
                if (beginNumber(s.gizmoAxis)) ImFormatString(n.text.data(),int(n.text.size()),"%.2f",initial);
                else unavailable=true;
            }
            const bool fresh=n.fieldId==0;
            const bool focus=std::exchange(n.focus,false) || (n.editing && click && overField && !valueClick);
            if (n.editing) {
                n.fieldId=id;
                if (focus) {
                    ctx.LastItemData.StatusFlags|=ImGuiItemStatusFlags_FocusedByTabbing;
                    if (ctx.NavActivateInputId==id) ctx.NavActivateInputId=0;
                    if (ctx.NavActivateId==id) ctx.NavActivateId=0;
                }
                if (focus || ctx.ActiveId==id) E::RouteGizmoNumberText(ctx,fresh);
            } else {
                const float current=s.dragging && int(ImGuizmo::GetActiveAxis())>=0 ?
                    GizmoDragValue(g,tool,s.gizmoAxis) : (scale ? 1.f : 0.f);
                ImFormatString(n.text.data(),int(n.text.size()),"%.2f",current);
            }
            if (unavailable) {
                s.message="The selection has no editable transform with an invertible parent.";
                D::CenteredLabel(draw,field.Min,field.Max,"Unavailable",medium,D::LineHeight(medium),D::Muted);
            } else {
                ImGui::PushFont(D::Font(D::Type::Medium18));
                const float verticalPadding=std::floor((field.GetHeight()-ImGui::GetFontSize())*.5f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{E::Px(11),verticalPadding});
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,E::Px(4.5f));
                submitted=ImGui::InputTextEx(label,scale?"1.00":"0.00",n.text.data(),int(n.text.size()),field.GetSize(),
                    ImGuiInputTextFlags_MergedItem|ImGuiInputTextFlags_CharsScientific|ImGuiInputTextFlags_AutoSelectAll|ImGuiInputTextFlags_EnterReturnsTrue);
                active=ImGui::IsItemActive();
                ImGui::PopStyleVar(2);
                ImGui::PopFont();
            }
            submitted|=focus && unmodified && (key(ImGuiKey_Enter)||key(ImGuiKey_KeypadEnter));
            if (active) draw.AddRect(field.Min,field.Max,accents[s.gizmoAxis],E::Px(4.5f),0,E::Px(1.5f));
        }
        const char* detail=n.error ? n.error : g.invalid ? s.message.c_str() : nullptr;
        if (layout.offerCenter && !detail && !s.dragging && !n.editing && !navigation) {
            ImGui::SetCursorScreenPos({field.Min.x,field.Max.y+layout.pad});
            if (D::Button("Center gizmo",D::ButtonKind::Primary,{inner,layout.header}))
                s.Pane(slot).CenterOnPivot(glm::dvec3(originWorld));
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Center this view on the transform pivot. The selection stays in place.");
        } else if (layout.footer) {
            const char* hint=detail ? detail : "Enter  Apply     Esc  Cancel";
            const ImVec2 a{field.Min.x,field.Max.y+layout.pad};
            ImVec2 limit{box.Max.x-layout.pad,box.Max.y};
            if (!detail && tool==E::TransformTool::Rotate && s.dragging && (n.editing || ImGuizmo::GetActiveAxis()!=ImGuizmo::AxisHandle::None)) {
                const float angle=n.editing ? n.staged.value_or(0.f) : GizmoDragValue(g,tool,s.gizmoAxis);
                char radians[32];
                ImFormatString(radians,sizeof(radians),"%.2f rad",glm::radians(angle));
                const float width=caption->CalcTextSizeA(D::LineHeight(caption),FLT_MAX,0,radians).x;
                if (width<inner*.5f) {
                    draw.AddText(caption,D::LineHeight(caption),{limit.x-width,a.y},D::Muted,radians);
                    limit.x-=width+layout.pad;
                    hint="Enter / Esc";
                }
            }
            D::TextClipped(draw,a,limit,hint,caption,detail ? accents[0] : D::Muted);
        }
        if (detail && overField) ImGui::SetTooltip("%s",detail);
        ImGui::PopID();
        ImGui::PopClipRect();
        ImGui::SetCursorScreenPos(restore);

        if (n.editing) {
            if (!active && !submitted) {s.EndGesture();return overField;}
            float value{};
            const auto error=E::Numeric::Parse(std::string_view(n.text.data()),value,
                scale ? E::Numeric::Positive<float>() : E::Numeric::Bounds<float>{});
            if (error) {
                if (submitted) {n.error=error;n.focus=true;}
            } else {
                n.error=nullptr;
                if (n.staged!=value) s.PreviewNumber(tool,value);
                if (submitted) {
                    if (g.invalid) n.focus=true;
                    else s.EndGesture(true);
                }
            }
        }
        return handleOwnsPress || overField;
    }

    RetainedDepthLines ProjectEditorHost::Session::PrepareColliderGuides(int mode,bool includeGrid,float pixelsPerDip)
    {
        auto& doc=*document;
        auto& scene=doc.Scene();
        const auto* draft=localPreview && localPreview==selected && previewRevision==doc.Revision()?authoredPreview.get():nullptr;
        const ColliderGuides::Key key{&doc,doc.Revision(),outlineOwnersRevision,localPreview,draft,mode,includeGrid};
        if(!colliderGuides)colliderGuides.emplace();
        auto& cache=*colliderGuides;
        const bool rebuild=cache.key!=key;
        if(rebuild){
            cache.key=key;
            cache.instances.clear();cache.localVertices.clear();cache.vertices.clear();
            if(includeGrid)for(const auto& edge:grid){
                cache.vertices.push_back({edge.start,edge.color});cache.vertices.push_back({edge.end,edge.color});
            }
            cache.gridEnd=cache.vertices.size();
            std::array<FrameDebugLine,768> scratch;
            const auto append=[&](std::uint64_t id,bool isDraft,const DebugGeometry& wire,const Vec4f& color){
                const auto first=cache.vertices.size();
                for(const auto& edge:wire.Lines())for(const auto p:{edge.start,edge.end}){
                    cache.localVertices.push_back(p);
                    cache.vertices.push_back({p,color});
                }
                if(cache.vertices.size()>first)cache.instances.push_back({id,first,cache.vertices.size(),isDraft,color.a});
            };
            auto* physics=scene.GetPhysicsSystem();
            for(const bool highlighted:{false,true}){
                if(physics)for(const auto& record:doc.Entities()){
                    if(!record.body || !record.body->Bound())continue;
                    const auto id=record.id;
                    const bool isSelected=selection.Contains(doc.Resolve(id).value_or(EntityRenderId{}));
                    if(isSelected!=highlighted || (mode!=2 && !(isSelected && (mode==1 || localPreview==id))))continue;
                    const auto binding=scene.GetBodyBinding(scene.GetEntityByUUID(id));
                    DebugGeometry wire(scratch);
                    if(binding && physics->AppendPresentationGeometry(wire,*binding,{},Quat(1,0,0,0)))
                        append(id,false,wire,(isSelected?Vec4f(126,245,255,255):Vec4f(70,198,207,245))/255.f);
                }
                if(!highlighted)cache.ordinaryEnd=cache.vertices.size();
            }
            if(draft){
                DebugGeometry wire(scratch);
                if(PhysicsSystem::AppendColliderPreview(wire,*draft,{},Quat(1,0,0,0),Vec4f(1)))
                    append(localPreview,true,wire,Vec4f(118,232,191,250)/255.f);
            }
        }
        if(cache.instances.empty())return {};
        const auto simulation=liveRevision+scene.GetPhysicsTiming().totalSteps;
        if(rebuild || cache.live!=simulation || cache.preview!=transformPreviewRevision || cache.playback!=playback){
            bool changed=rebuild;
            for(auto& instance:cache.instances){
                auto entity=scene.GetEntityByUUID(instance.id);
                std::optional<SceneBodyPose> pose;
                if(instance.draft){
                    const auto world=E::GizmoWorldMatrix(scene,entity);
                    if(world){
                        Mat3 basis(*world);
                        if(glm::length(basis[0])>1.e-6f && glm::length(basis[1])>1.e-6f && glm::length(basis[2])>1.e-6f){
                            for(auto i:{0,1,2})basis[i]=glm::normalize(basis[i]);
                            // Collider dimensions already contain the authored scale.
                            pose=SceneBodyPose{Vec3f((*world)[3]),glm::normalize(glm::quat_cast(basis))};
                        }
                    }
                }else if(const auto body=scene.ReadBodyTransform(entity))pose=body->presentation;
                if(!pose){
                    if(rebuild || instance.visible){
                        for(auto i=instance.first;i<instance.end;++i)cache.vertices[i].color.a=0.f;
                        changed=true;instance.visible=false;
                    }
                    continue;
                }
                if(instance.visible && instance.pose.translation==pose->translation && instance.pose.rotation==pose->rotation)continue;
                instance.pose=*pose;instance.visible=true;changed=true;
                for(auto i=instance.first;i<instance.end;++i){
                    cache.vertices[i].position=pose->translation+pose->rotation*cache.localVertices[i-cache.gridEnd];
                    cache.vertices[i].color.a=instance.alpha;
                }
            }
            cache.live=simulation;cache.preview=transformPreviewRevision;cache.playback=playback;
            if(changed)++colliderRevision;
        }
        RetainedDepthLines packet;
        packet.vertices=cache.vertices;packet.revision=colliderRevision;
        packet.runs={{{cache.gridEnd,1.f},{cache.ordinaryEnd,E::Px(2.f)*pixelsPerDip},
            {cache.vertices.size(),E::Px(2.5f)*pixelsPerDip}}};
        return packet;
    }

    std::uint64_t ProjectEditorHost::DrawSceneGuides(unsigned slot,ImVec2 origin,ImVec2 size)
    {
        auto& s=*session;auto& doc=*s.document;const auto& camera=*s.Pane(slot).snapshot;
        if(!display.lightIcons && !display.cameraIcons && !display.selectedBounds && !display.allBounds)return 0;
        auto& draw=*ImGui::GetWindowDrawList();
        draw.PushClipRect(origin,{origin.x+size.x,origin.y+size.y},true);
        auto clip=[&](Vec3f v){return camera.ViewProjection()*glm::dvec4(v,1.);};
        auto screen=[&](const glm::dvec4& v){return ImVec2{origin.x+size.x*float(.5+.5*v.x/v.w),origin.y+size.y*float(.5-.5*v.y/v.w)};};
        const float stroke=std::max(1.f,E::Px(1));
        auto line=[&](Vec3f from,Vec3f to,ImU32 color){
            auto a=clip(from),b=clip(to);double lo=0,hi=1;
            for(int i=0;i<3;++i)for(double sign:{-1.,1.}){
                const double u=a.w+sign*a[i],v=b.w+sign*b[i];if(u<0&&v<0)return;
                if(u<0)lo=std::max(lo,u/(u-v));else if(v<0)hi=std::min(hi,u/(u-v));
            }
            if(lo<=hi){auto start=glm::mix(a,b,lo),end=glm::mix(a,b,hi);
                if(start.w>0 && end.w>0)draw.AddLine(screen(start),screen(end),color,stroke);}
        };
        static const auto circle=[]{
            std::array<glm::vec2,49> points{};
            for(size_t i=0;i+1<points.size();++i){const float t=glm::two_pi<float>()*i/(points.size()-1);points[i]={std::cos(t),std::sin(t)};}
            points.back()=points.front();return points;
        }();
        auto ring=[&](Vec3f center,Vec3f u,Vec3f v,ImU32 color){
            Vec3f last=center+u;
            for(size_t j=1;j<circle.size();++j){Vec3f p=center+circle[j].x*u+circle[j].y*v;line(last,p,color);last=p;}
        };
        const auto mouse=ImGui::GetIO().MousePos;
        const float iconSize=E::Px(float(display.iconSize));
        std::uint64_t hit{};double nearest=std::numeric_limits<double>::infinity();
        ImVec2 hoverPos{};D::Icon hoverIcon{};bool hoverSelected=false;
        auto paint=[&](ImVec2 p,D::Icon icon,ImU32 color,bool hover){
            draw.AddCircleFilled(p,iconSize*.56f,hover?IM_COL32(43,50,62,241):IM_COL32(24,28,35,206),24);
            if(hover)draw.AddCircle(p,iconSize*.56f,color,24,stroke);
            D::Glyph(draw,icon,p,iconSize*.87f,color);
        };
        for(auto [index,id]:s.overlayEntities){
            if(index>=doc.Entities().size()||doc.Entities()[index].id!=id)continue;
            const auto& e=doc.Entities()[index];
            const bool selected=s.selected==id || s.selection.Contains(doc.Resolve(id).value_or(EntityRenderId{}));
            const bool bounds=e.light && (display.allBounds||(display.selectedBounds && selected));
            const bool icon=e.light?display.lightIcons:display.cameraIcons;
            if(!bounds&&!icon)continue;
            auto pose=E::GizmoWorldMatrix(doc.Scene(),doc.Scene().GetEntityByUUID(id));if(!pose)continue;
            const Vec3f pos=Vec3f((*pose)[3]);
            using K=Component::RenderLightKind;
            const auto kind=e.light?e.light->kind:K::Point;
            const ImU32 tint=!e.visibility.enabled || (e.light&&!e.lightEnabled)?IM_COL32(135,143,155,200):
                selected?D::Gold:IM_COL32(229,222,192,255);
            if(bounds){
                auto axis=Vec3f((*pose)[2]);
                if(glm::length(axis)>1.e-6f){
                    const auto d=-glm::normalize(axis);
                    const auto u=glm::normalize(glm::cross(d,std::abs(d.y)<.9f?Vec3f(0,1,0):Vec3f(1,0,0)));
                    const auto v=glm::cross(d,u);const auto r=e.light->range;
                    if(kind==K::Directional){
                        const auto& lens=camera.Description();
                        const double height=lens.projection==Component::CameraProjection::Orthographic?lens.orthographicHeight:
                            2.*std::max(lens.nearPlane,clip(pos).w)*std::tan(lens.verticalFovRadians*.5);
                        const float shaft=std::clamp(float(height/size.y)*E::Px(78),.1f,200.f);
                        for(float x:{-.18f,.18f})for(float y:{-.18f,.18f}){
                            const Vec3f start=pos+shaft*(x*u+y*v),tip=start+d*shaft;
                            line(start,tip,tint);line(tip,tip+shaft*(-.17f*d+.075f*u),tint);line(tip,tip+shaft*(-.17f*d-.075f*u),tint);
                        }
                    }else if(kind==K::Point){
                        const Vec3f a{r,0,0},b{0,r,0},c{0,0,r};
                        ring(pos,a,b,tint);ring(pos,b,c,tint);ring(pos,c,a,tint);
                    }else{
                        for(auto angle:{e.light->outerConeRadians,e.light->innerConeRadians}){
                            const Vec3f end=pos+d*(r*std::cos(angle));
                            const float radius=r*std::sin(angle);
                            ring(end,u*radius,v*radius,tint);
                            for(auto direction:{u,-u,v,-v})line(pos,end+direction*radius,tint);
                            if(e.light->innerConeRadians==e.light->outerConeRadians)break;
                        }
                        line(pos,pos+d*r,tint);
                    }
                }
            }
            const auto c=clip(pos);
            if(!icon||c.w<=0||std::abs(c.x)>c.w||std::abs(c.y)>c.w||std::abs(c.z)>c.w)continue;
            auto point=screen(c);
            if(s.marquee.owner && ImGui::IsMouseReleased(ImGuiMouseButton_Left)){
                const float radius=iconSize*std::sqrt(.31f);
                if(s.marquee.Bounds(mouse).Overlaps({{point.x-radius,point.y-radius},{point.x+radius,point.y+radius}})){
                    if(s.marquee.icons.size()==E::EntitySelection::Capacity)s.marquee.iconOverflow=true;
                    else s.marquee.icons.push_back({point,radius,c.z/c.w,id,e.light.has_value() && e.visibility.enabled});
                }
            }
            auto glyph=!e.light?D::Icon::Camera:kind==K::Directional?D::Icon::Sun:kind==K::Spot?D::Icon::Spotlight:D::Icon::Lights;
            paint(point,glyph,tint,false);
            const float dx=mouse.x-point.x,dy=mouse.y-point.y;const double depth=c.z/c.w;
            if(s.Pane(slot).hovered && dx*dx+dy*dy<=iconSize*iconSize*.31f && (depth<nearest||(depth==nearest&&id<hit))){
                nearest=depth;hit=id;hoverPos=point;hoverIcon=glyph;hoverSelected=selected;
            }
        }
        if(hit)paint(hoverPos,hoverIcon,hoverSelected?D::Gold:D::Ink,true);
        draw.PopClipRect();return hit;
    }

    void ProjectEditorHost::PrepareProjectPanels(bool editing)
    {
        auto& s=*session;
        auto& doc=*s.document;
        if(s.fitJob){
            auto& job=*s.fitJob;
            job.cancelled|=!editing || s.selected!=job.subject || doc.Revision()!=job.revision;
            if(job.queued && (job.cancelled || s.content.ScheduleAuthoring([task=job.queued]{(*task)();},job.reservation)))
                job.queued.reset();
            if(job.result.wait_for(std::chrono::seconds(0))==std::future_status::ready){
                try{
                    auto generated=job.cancelled?Result<FittedCollider>{std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Cancelled"})}:job.result.get();
                    if(job.cancelled)s.message="Hull generation cancelled. The stored collider was retained.";
                    else if(!generated)s.message=generated.error().detail;
                    else if(Accepted(doc.SetCollider(job.subject,generated->shape,&generated->recipe),s.message)){
                        s.localPreview=job.subject;s.lastFitMs=generated->milliseconds;s.fitTimingSubject=job.subject;s.fitTimingRevision=doc.Revision();
                        s.propertyRevision=0;s.message="Generated hull applied.";
                    }
                }catch(const std::exception& ex){s.message=ex.what();}
                s.fitJob.reset();
            }
        }
        // Only changed effective dimensions require new local preview geometry. A
        // document revision may also represent a pose edit or an unrelated entity.
        const uint64_t previewed=s.localPreview==s.selected?s.localPreview:0;
        if(s.previewSubject!=previewed || (previewed && s.previewRevision!=doc.Revision())){
            const auto* entity=previewed?doc.Find(previewed):nullptr;
            std::optional<CollisionShapeDesc> effective;
            if(entity && entity->body && entity->body->colliderAttached && !entity->body->Bound())
                effective=EffectiveProjectCollider(*entity->body,entity->transform.scale);
            if(s.previewSubject!=previewed || bool(effective)!=bool(s.previewSource) ||
               (effective && !SameCollider(*effective,*s.previewSource))){
                s.previewSource=std::move(effective);
                s.authoredPreview.reset();s.pendingPreview.reset();s.previewAttempted=false;++s.previewGeneration;
            }
            s.previewSubject=previewed;s.previewRevision=doc.Revision();
        }
        if(s.previewSource && !s.previewAttempted && !s.previewJob.valid()){
            if(!s.pendingPreview)s.pendingPreview=std::make_shared<Session::PreviewTask>([value=*s.previewSource]{
                auto shape=CreateCollisionShape(value);
                return shape?std::shared_ptr<const PhysicalShape>(std::move(*shape)):nullptr;
            });
            if(s.content.ScheduleAuthoring([task=s.pendingPreview]{(*task)();},1024*1024)){
                s.previewJob=s.pendingPreview->get_future();s.pendingPreview.reset();
                s.previewJobGeneration=s.previewGeneration;s.previewAttempted=true;
            }
        }
        if(s.previewJob.valid() && s.previewJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{auto shape=s.previewJob.get();
                if(s.previewJobGeneration==s.previewGeneration && s.previewSource){
                    s.authoredPreview=std::move(shape);
                    if(!s.authoredPreview)s.message="The authored collider cannot be previewed.";
                }
            }catch(const std::exception& ex){s.message=ex.what();}
        }
        // Transfer ownership on the initiating press, before the destination panel handles it.
        // Hover alone has no effect. The numeric field lives inside the viewport image.
        if (s.gizmoActive) {
            const auto& ctx=*ImGui::GetCurrentContext();
            const auto* view=ImGui::FindWindowByName(s.PanelName(s.activeView));
            const auto mouse=ctx.IO.MousePos;
            const bool inView=ctx.HoveredWindow==view && mouse.x>=m_ViewportBounds[0].x && mouse.y>=m_ViewportBounds[0].y &&
                mouse.x<m_ViewportBounds[1].x && mouse.y<m_ViewportBounds[1].y;
            const bool press=ImGui::IsMouseClicked(0) || ImGui::IsMouseClicked(1) || ImGui::IsMouseClicked(2);
            const bool lostAppFocus=std::any_of(ctx.InputEventsTrail.begin(),ctx.InputEventsTrail.end(),[](const ImGuiInputEvent& event) {
                return event.Type==ImGuiInputEventType_Focus && !event.AppFocused.Focused;
            });
            if ((press && !inView) || (s.viewportFocused && ctx.NavWindow!=view) || lostAppFocus) s.HideGizmo();
        }
        if (s.hierarchyRevision!=doc.Revision() || s.indexedSearch!=s.hierarchySearch) {
            s.hierarchyOrder.clear();s.overlayEntities.clear();s.modelDrawRoots.clear();
            std::erase_if(s.folded,[&](auto id){return !doc.Find(id);});
            std::erase_if(s.openModels,[&](auto id){return !doc.Find(id);});
            PrepareHierarchy(doc);
            s.indexedSearch=s.hierarchySearch;s.hierarchyRevision=doc.Revision();
        }
    }

    void ProjectEditorHost::PrepareHierarchy(SceneDocument& doc)
    {
        auto& layout=session ? static_cast<SceneWorkspace&>(*session) : progress->startup;
        layout.hierarchyRows.clear();
        std::unordered_map<std::uint64_t,std::vector<const EntityRecord*>> children;
        for(const auto& entity:doc.Entities()){
            children[entity.parent].push_back(&entity);
            if (!session) continue;
            if(entity.model)if(auto* model=doc.ModelBinding(entity.id))
                for(const auto& draw:model->draws)session->modelDrawRoots.emplace(draw.entity,entity.id);
            const size_t index=&entity-doc.Entities().data();
            if(entity.light || entity.camera)session->overlayEntities.emplace_back(index,entity.id);
        }
        const bool search=layout.hierarchySearch[0]!=0;
        auto matches=[&](const std::string& text){return !search || ImStristr(text.c_str(),nullptr,layout.hierarchySearch.data(),nullptr);};
        std::vector<std::pair<const EntityRecord*,unsigned>> stack;
        auto pushChildren=[&](auto parent,unsigned depth){
            if(auto c=children.find(parent);c!=children.end())
                for(auto it=c->second.rbegin();it!=c->second.rend();++it)stack.emplace_back(*it,depth);
        };
        pushChildren(0,0);
        while(!stack.empty()){
            const auto [e,depth]=stack.back();stack.pop_back();
            const auto identity=session ? doc.Resolve(e->id).value_or(EntityRenderId{}) : EntityRenderId{};
            const bool branch=children.contains(e->id)||e->model.has_value();
            const bool expanded=e->model ? session && session->openModels.contains(e->id) : !session || !session->folded.contains(e->id);
            if(matches(e->name)){
                const auto icon=HierarchyIcon(*e);
                layout.hierarchyRows.push_back({e->id,depth,e->name,icon,branch,false,expanded,identity,
                    (e->mesh || e->model || e->visual) && !e->IsSky(),e->visibility.enabled});
                if (session) session->hierarchyOrder.push_back(identity);
            }
            if(expanded||search){
                pushChildren(e->id,depth+1);
                if(session && e->model){
                    auto& models=doc.ModelAssets().models;
                    if(auto model=models.find(e->model->asset.uri);model!=models.end()){
                        const auto& nodes=model->second.record.model.nodes;
                        std::vector<std::vector<size_t>> links(nodes.size()+1);
                        for(size_t i=0;i<nodes.size();++i)links[nodes[i].parent.value_or(nodes.size())].push_back(i);
                        std::vector<std::pair<size_t,unsigned>> queue;
                        auto push=[&](size_t parent,unsigned level){for(auto n=links[parent].rbegin();n!=links[parent].rend();++n)queue.emplace_back(*n,level);};
                        push(nodes.size(),depth+1);
                        while(!queue.empty()){auto [n,level]=queue.back();queue.pop_back();push(n,level+1);
                            if(matches(nodes[n].name))layout.hierarchyRows.push_back({e->id,level,nodes[n].name,D::Icon::Models,false,true});
                        }
                    }
                }
            }
        }
    }

    void ProjectEditorHost::DrawProject(bool popupInputOwned,bool sceneDoubleClick)
    {
        // The UI may begin without a document. While storage is being reused,
        // author the same windows from metadata and leave editing code idle.
        const bool locked = bool(progress);
        const bool preview = locked && (!session || !session->awaitingOpeningView);
        auto& layout = session ? static_cast<SceneWorkspace&>(*session) : progress->startup;
        const auto* panelDoc = session ? session->document.get() : preparing ? preparing->doc.get() :
            pendingSession ? pendingSession->document.get() : nullptr;
        const auto selectionAtEntry=session ? session->selected : 0;
        const bool editing=!locked && session->mode==E::EditorMode::Edit && !session->pilot;
        const auto mode=session ? session->mode : E::EditorMode::Edit;
        bool releasedOnView=false,sceneTarget=false;
        if (!preview) PrepareProjectPanels(editing);
        if (locked) {
            progress->hasPane=false;
            progress->displayed=false;
            UpdateOpeningTasks();
        }
        const bool historyAvailable=editing && !session->content.Dirty() && !session->dragging && !session->pendingView && !session->sampleEdit && !session->lightingEdit && !session->replay;
        const auto replay=[&](bool redo) {
            if (!historyAvailable) return;
            session->replay=redo;
        };
        const auto select = [&](std::uint64_t id,bool modifiers=false,bool hierarchy=false,
                                std::optional<SelectionOp> gestureOperation={}) {
            if (locked) return;
            auto& s=*session;
            auto& doc=*s.document;
            if (s.pilot || s.content.Dirty()) return;
            s.HideGizmo();
            s.content.ClearSelection();
            if (const auto item=doc.Resolve(id)) {
                auto& ecs=doc.Scene().RenderData();
                const auto& io=ImGui::GetIO();
                const bool toggle=gestureOperation ? *gestureOperation==SelectionOp::Toggle : modifiers && io.KeyCtrl;
                const bool add=gestureOperation ? *gestureOperation==SelectionOp::Add : modifiers && io.KeyShift && !io.KeyCtrl;
                bool ok;
                if(hierarchy && modifiers && io.KeyShift)ok=s.selection.SelectRange(ecs,s.hierarchyOrder,*item,io.KeyCtrl);
                else if(add){
                    ok=s.selection.SelectSet(ecs,{&*item,1},SelectionOp::Add);
                    if(ok)s.selection.anchor=*item;
                }else ok=s.selection.Select(ecs,*item,toggle);
                if(!ok)s.message="The selection changed or exceeds the 4,096-entity limit.";
                s.SyncSelection(ok?id:0);return;
            } else {
                s.selection.Clear();
                if (id && std::ranges::any_of(doc.Assemblies(),[id](const auto& a){return a.id==id;})) {s.selected=id;return;}
            }
            s.selected=0;
        };
        auto& context=*ImGui::GetCurrentContext();
        auto* view=ImGui::FindWindowByName(layout.PanelName(layout.activeView));
        const bool popup=popupInputOwned || ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel);
        bool canActivate=false, shortcuts=false;
        const auto activate=[&](ImGuizmo::OPERATION tool) {
            if (!canActivate) return;
            session->ActivateGizmo(tool);
            ImGui::SetWindowFocus(layout.PanelName(layout.activeView));
        };
        if (!locked) {
            auto& s=*session;
            auto& doc=*s.document;
            const bool waitingForDrop=s.content.AwaitingViewportDrop();
            // Delivery owns the destination immediately. Subsequent input can supersede that
            // gesture even before a first-use model has finished copying or uploading.
            const bool keepDrop=waitingForDrop && context.NavWindow==view && !popup && !context.NavWindowingTarget &&
                !ImGui::IsMouseClicked(0) && !ImGui::IsMouseClicked(1) && !ImGui::IsMouseClicked(2) &&
                !std::any_of(context.InputEventsTrail.begin(),context.InputEventsTrail.end(),[](const ImGuiInputEvent& e){
                    return e.Type==ImGuiInputEventType_Focus && !e.AppFocused.Focused;
                });
            const bool cancelDrop=keepDrop && ImGui::IsKeyPressed(ImGuiKey_Escape,false);
            if(!keepDrop || cancelDrop)s.deferredDropTool.reset();
            const auto placed=s.content.CompletePlacement(editing && !s.dragging && !s.replay && !confirmClose,
                                                         keepDrop,cancelDrop,s.message);
            if(placed)select(placed);
            canActivate=editing && display.transform && s.openViews && s.Pane(s.activeView).snapshot && doc.Resolve(s.selected).has_value();
            if(!s.content.AwaitingViewportDrop()){
                if(placed && canActivate && s.deferredDropTool)activate(*s.deferredDropTool);
                s.deferredDropTool.reset();
            }
            const bool lightOwnsEscape=s.selection.count==1 && s.selected==s.propertySubject &&
                context.NavWindow==ImGui::FindWindowByName("Properties") && (s.lightPending || s.aimPending || s.coneDirty);
            shortcuts=!popup && !s.pilot && !confirmClose && !s.transformPending &&
                GetInputManager()->PointerCapture()!=Manager::InputLayer::View;
            if(s.marquee.owner && !popup && ImGui::IsKeyPressed(ImGuiKey_Escape,false)){
                s.marquee.Cancel();
            } else if (shortcuts && !cancelDrop && !lightOwnsEscape && !s.independentEscapeOwner && !s.content.EnvironmentNumberActive() && ImGui::IsKeyPressed(ImGuiKey_Escape,false)) {
                if (s.gizmoActive) s.HideGizmo();
                else if (s.selected) select(0);
            } else if (shortcuts && !s.marquee.owner && (canActivate || (display.transform && s.content.AwaitingViewportDrop())) && !s.dragging && !ImGui::IsAnyItemActive() && !context.IO.WantTextInput &&
                       !context.IO.KeyCtrl && !context.IO.KeyAlt && !context.IO.KeySuper &&
                       (context.NavWindow==view || context.NavWindow==ImGui::FindWindowByName("Hierarchy"))) {
                const auto requestTool=[&](ImGuizmo::OPERATION tool){
                    if(s.content.AwaitingViewportDrop())s.deferredDropTool=tool;
                    else activate(tool);
                };
                if (ImGui::IsKeyPressed(ImGuiKey_T,false)) requestTool(ImGuizmo::TRANSLATE);
                else if (ImGui::IsKeyPressed(ImGuiKey_R,false)) requestTool(ImGuizmo::ROTATE);
                else if (ImGui::IsKeyPressed(ImGuiKey_S,false)) requestTool(ImGuizmo::SCALE);
            }
        }
        const bool transportAvailable=!locked && !session->pilot && !session->content.Dirty();
        auto setMode=[&](E::EditorMode nextMode){
            if (!transportAvailable) return;
            auto& s=*session;
            if(s.mode==nextMode)return;
            s.document->Pause();s.HideGizmo();s.playback=E::SimulationState::Ready;s.mode=nextMode;
            for(unsigned i=0;i<4;++i)if(s.openViews&(1u<<i))s.Pane(i).imageValid=false;
        };
        auto playPause=[&]{
            if (locked) return;
            auto& s=*session;
            auto& doc=*s.document;
            const auto next=E::DescribePlayback(E::EditorMode::Simulation,s.playback,true).nextPlayState;
            if(next==E::SimulationState::Running){
                if(!Accepted(doc.Start(),s.message))return;
                s.HideGizmo();s.mode=E::EditorMode::Simulation;
            }else doc.Pause();
            s.playback=next;
        };
        bool overTool=false;
        auto overlayAction=[&](const char* label,D::Icon icon,bool selected=false,bool iconOnly=true){
            const bool hit=D::Action(label,icon,D::ButtonKind::Overlay,iconOnly,selected);
            // A disabled button is still opaque to picking and navigation.
            // Keep the gaps between the actual button rectangles interactive.
            ImRect rect=context.LastItemData.Rect;
            rect.ClipWith(ImGui::GetCurrentWindow()->ClipRect);
            const auto offset=ImGui::GetMainViewport()->Pos;
            if(!locked && !GetInputManager()->AddUIRegion({rect.Min.x-offset.x,rect.Min.y-offset.y,rect.Max.x-offset.x,rect.Max.y-offset.y}))
                session->message="Unable to register a viewport tool.";
            overTool|=rect.Contains(context.IO.MousePos);
            return hit && !locked;
        };
        auto transport=[&](bool menu){
            if (!session) return;
            auto& s=*session;
            auto& doc=*s.document;
            const bool running=s.playback==E::SimulationState::Running;
            const bool paused=s.playback==E::SimulationState::Paused;
            const auto controls=E::DescribePlayback(E::EditorMode::Simulation,s.playback,transportAvailable);
            auto item=[&](const char* label,D::Icon icon,bool available){
                if(menu)return D::MenuItem(label,nullptr,false,available,icon);
                ImGui::BeginDisabled(!available);
                const bool hit=overlayAction(label,icon);
                ImGui::EndDisabled();
                return hit;
            };
            if(item(running?"Pause (P)":paused?"Resume (P)":"Start simulation",running?D::Icon::Pause:D::Icon::Play,controls.canPlay))playPause();
            if(!menu)ImGui::SameLine();
            if(item("Stop simulation",D::Icon::Stop,controls.canStop)){doc.Pause();s.playback=E::SimulationState::Ready;}
            if(!menu)ImGui::SameLine();
            if(item("Reset working pose",D::Icon::Reset,transportAvailable)){
                doc.Pause();s.playback=E::SimulationState::Ready;
                if(Accepted(doc.ResetWorkingPose(),s.message))++s.liveRevision;
            }
        };
        if(transportAvailable && shortcuts && session->mode==E::EditorMode::Simulation &&
           session->playback!=E::SimulationState::Ready && !context.IO.WantTextInput && !ImGui::IsAnyItemActive() &&
           context.NavWindow==view && !context.IO.KeyCtrl && !context.IO.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_P,false))playPause();

        const auto panels=[&]{return std::array{display.hierarchy,display.properties,display.world,display.content,display.diagnostics};};
        const auto previousPanels=panels();
        constexpr std::array bottomNames{"Content Browser","Performance Profiler","Diagnostics"};
        bool restoreBottomTabs=false;
        const auto saveScene=[&](bool as){
            if(as || session->document->Untitled()){
                session->saveAsRequested=true;
                session->message.clear();
            }else Save(false);
        };
        const auto newScene=[&]{Request({session->document->Project().file,{},{},{},true});};
        if (D::BeginMainMenuBar()) {
            D::Label("GEngine",D::Type::Semibold);ImGui::Separator();
            const auto header=[&](const char* name) {
                if (!locked) return popupInput->BeginHeader(name);
                if (D::BeginMenu(name,{},false)) ImGui::EndMenu();
                return false;
            };
            if (header("File")) {
                auto& s=*session;
                auto& doc=*s.document;
                if (D::MenuItem("Project Browser",nullptr,false,editing,D::Icon::Open)) showingBrowser=true;
                D::MenuSeparator();
                if (D::MenuItem("New Scene", "Ctrl+N",false,editing,D::Icon::Plus)) newScene();
                if (D::MenuItem("Open Scene...", "Ctrl+O",false,editing,D::Icon::Open)) ChooseScene();
                if (D::MenuItem("Save", "Ctrl+S",false,editing,D::Icon::Save)) saveScene(false);
                if (D::MenuItem("Save As...", "Ctrl+Shift+S",false,editing,D::Icon::Save)) saveScene(true);
                D::MenuSeparator();
                if (D::MenuItem("Reopen project",nullptr,false,editing,D::Icon::Reset))Request({doc.Project().file,{}});
                D::MenuSeparator();
                if (D::MenuItem("Close Project",nullptr,false,editing,D::Icon::Folder)) {
                    if (s.content.HasUnsavedAssets() || doc.Dirty() || doc.WorkingPosesDiffer()) confirmClose=true;
                    else closeRequested=true;
                }
                ImGui::EndMenu();
            }
            if (header("Edit")) {
                auto& s=*session;
                if (D::MenuItem("Undo","Ctrl+Z",false,historyAvailable,D::Icon::Undo)) replay(false);
                if (D::MenuItem("Redo","Ctrl+Y",false,historyAvailable,D::Icon::Redo)) replay(true);
                D::MenuSeparator();
                if (D::MenuItem("Reload Changed Shaders",nullptr,false,true,D::Icon::Reset)) shaderReload->Request();
                E::Tooltip("Check live scene shaders and their includes. See Diagnostics for details.");
                if (D::MenuItem("Reset Layout",nullptr,false,true,D::Icon::Grid)){
                    resetLayout=true;s.dockExtent={};s.maximized=-1;display.bottomCollapsed=false;display.bottomTabSelection={};display.hierarchy=display.properties=display.world=display.content=display.diagnostics=display.profilerOpen=true;
                    SaveDisplay();
                }
                if(D::MenuItem("Project Settings",nullptr,false,true,D::Icon::Settings))s.layerManager.request=s.layerManager.visibility;
                if(D::AppearanceMenu())openAppearance=true;
                ImGui::EndMenu();
            }
            if(header("View")){
                auto& s=*session;
                D::MenuItem("Hierarchy",nullptr,&display.hierarchy);
                D::MenuItem("Properties",nullptr,&display.properties);
                D::MenuItem("World Settings",nullptr,&display.world);
                auto bottomPanel=[&](const char* title,bool& open){
                    bool visible=open && !display.bottomCollapsed;
                    if(D::MenuItem(title,nullptr,&visible)){open=visible;display.bottomCollapsed=false;SaveDisplay();}
                };
                bottomPanel("Content Browser",display.content);
                bottomPanel("Diagnostics",display.diagnostics);
                D::MenuSeparator();
                ViewportMenu();
                if(D::MenuItem("Model Editor",nullptr,false,editing && s.content.HasModelDocument(),D::Icon::Models))s.content.ResumeModelWorkspace();
                if(D::MenuItem("Material Editor",nullptr,false,editing && s.content.HasMaterialDocument(),D::Icon::Materials))s.content.ResumeMaterialWorkspace();
                if(D::MenuItem("Import Assets",nullptr,false,editing && !s.content.Dirty(),D::Icon::Open))s.content.ResumeImportWorkspace();
                D::MenuItem("Construction grid",nullptr,&s.showGrid);
                D::MenuItem("Inspection lighting",nullptr,&s.inspection);
                D::MenuSeparator();
                if(bool visible=display.profilerOpen && !display.bottomCollapsed;D::MenuItem("Performance Profiler",nullptr,&visible)){
                    display.profilerOpen=visible;display.bottomCollapsed=false;
                    if(!visible)s.performance.Stop();
                    SaveDisplay();
                }
                ImGui::EndMenu();
            }
            const char* projectTitle = panelDoc ? panelDoc->Project().name.c_str() :
                pendingDescriptor ? pendingDescriptor->name.c_str() : operationLabel.c_str();
            D::ObserveText(D::Font(),projectTitle);
            const char* workspace=mode==E::EditorMode::Edit?"Scene":"Simulation";
            const float right=ImGui::GetWindowWidth()-ImGui::CalcTextSize(workspace).x-E::Px(32);
            const float title=ImGui::CalcTextSize(projectTitle).x;
            const float center=(ImGui::GetWindowWidth()-title)*.5f;
            if(center>ImGui::GetCursorPosX() && center+title<right){
                ImGui::SetCursorPosX(center);D::Label(projectTitle,D::Type::Semibold);
            }
            ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),right));
            if(header(workspace)){
                auto& s=*session;
                if(D::MenuItem(editing?"Enter simulation mode":"Return to Edit",nullptr,false,transportAvailable,D::Icon::Physics))
                    setMode(editing?E::EditorMode::Simulation:E::EditorMode::Edit);
                transport(true);D::MenuSeparator();
                if(D::MenuItem("Model Editor",nullptr,false,editing && s.content.HasModelDocument()))s.content.ResumeModelWorkspace();
                if(D::MenuItem("Material Editor",nullptr,false,editing && s.content.HasMaterialDocument()))s.content.ResumeMaterialWorkspace();
                ImGui::EndMenu();
            }
            ImGui::EndMainMenuBar();
        }
        auto* barViewport=ImGui::GetMainViewport();
        if (shortcuts && !ImGui::GetIO().WantTextInput && !ImGui::IsAnyItemActive() && editing && ImGui::GetIO().KeyCtrl) {
            if (ImGui::IsKeyPressed(ImGuiKey_N,false)) newScene();
            if (ImGui::IsKeyPressed(ImGuiKey_O,false)) ChooseScene();
            if (ImGui::IsKeyPressed(ImGuiKey_S,false)) saveScene(ImGui::GetIO().KeyShift);
            if (ImGui::IsKeyPressed(ImGuiKey_Z,false)) replay(false);
            if (ImGui::IsKeyPressed(ImGuiKey_Y,false)) replay(true);
        }
        if(ImGui::BeginViewportSideBar("##WorkspaceStatus",barViewport,ImGuiDir_Down,ImGui::GetTextLineHeight()+E::Px(6),
            ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)){
            ImGui::SetCursorPos({E::Px(8),E::Px(2)});
            ImGui::BeginDisabled(locked);
            if(ImGui::SmallButton(display.bottomCollapsed?"Show bottom tools":"Collapse bottom tools")){
                if(!display.bottomCollapsed){
                    for(size_t i=0;i<bottomNames.size();++i){
                        const auto* window=ImGui::FindWindowByName(bottomNames[i]);
                        display.bottomTabSelection[i]=window && window->DockNode && window->DockNode->SelectedTabId==window->TabId?window->TabId:0;
                    }
                }else restoreBottomTabs=true;
                display.bottomCollapsed=!display.bottomCollapsed;
                if(!display.bottomCollapsed && !display.content && !display.diagnostics && !display.profilerOpen)display.content=true;
                SaveDisplay();
            }
            ImGui::EndDisabled();
            E::Tooltip("Show or hide the Content Browser, Performance Profiler and Diagnostics.");
            ImGui::SameLine();
            if (locked) {
                DrawBackgroundTasks(*shaderReload,nullptr,openingFailure,&progress->operation);
                DrawOpeningStatus();
            } else {
                auto& s=*session;
                const auto& doc=*s.document;
                if(s.feedbackRevision!=doc.Revision() && s.message==s.displayedMessage)s.message.clear();
                s.feedbackRevision=doc.Revision();
                if(s.displayedMessage!=s.message)s.displayedMessage=s.message;
                const auto& status=s.lightCapacityMessage.empty()?s.message:s.lightCapacityMessage;
                DrawBackgroundTasks(*shaderReload, &s.content, openingFailure);
                ImGui::SameLine();
                if(doc.ViewSettings().localDiffuseBounce && s.viewLighting.localDiffuse==LocalDiffuseState::Fallback){
                    ImGui::TextDisabled("Local bounce inactive. Using scene lighting.");
                    E::Tooltip(s.viewLighting.localDiffuseReason);
                    ImGui::SameLine();
                }
                if(s.lightmapFallback){
                    if(s.baseColorPreview)ImGui::TextDisabled("Bake inactive. Showing base colors only.");
                    else if(s.NeedsUnlitPreview())ImGui::TextDisabled("Bake inactive. Inspection preview at 0 EV.");
                    else if(doc.ViewSettings().lightingQuality!=LightingQuality::Standard)
                        ImGui::TextDisabled("Surface lighting inactive. Preview uses scene lighting.");
                    else ImGui::TextDisabled(s.hasTransformPreview && s.previewChangesLightmap ? "Transform preview uses scene lighting." :
                        "Baked lighting is out of date. Using scene lighting.");
                    ImGui::SameLine();
                }
                if(doc.Dirty() || s.content.HasUnsavedAssets()){ImGui::TextDisabled("Unsaved changes");if(!status.empty())ImGui::SameLine();}
                if(!status.empty() && !(doc.Dirty() && status=="Scene saved.")){
                    const auto a=ImGui::GetCursorScreenPos();
                    D::TextClipped(*ImGui::GetWindowDrawList(),a,{a.x+ImGui::GetContentRegionAvail().x,a.y+ImGui::GetTextLineHeight()},status.c_str(),D::Font(),D::Ink);
                    ImGui::Dummy({ImGui::GetContentRegionAvail().x,ImGui::GetTextLineHeight()});E::Tooltip(status.c_str());
                }
                else if(!doc.Dirty() && !s.content.HasUnsavedAssets())ImGui::TextDisabled(doc.Untitled()?"Untitled Sandbox":"All changes saved");
            }
        }
        ImGui::End();
        if(!preview) session->measuredMaximized=layout.maximized;
        const bool selectInitialContentTab = !layoutPrepared || resetLayout;
        E::PrepareLayout(layoutPrepared,resetLayout,layoutVersion,true);
        // The previous workspace may have had no scene toolbar. Use the space reserved by this frame's bars.
        const ImRect sceneWork=static_cast<ImGuiViewportP*>(barViewport)->GetBuildWorkRect();
        DrawWorkspaceDock(layout,sceneWork,selectInitialContentTab);

        const bool submitHierarchy=display.hierarchy;
        const bool hierarchyVisible=submitHierarchy && ImGui::Begin("Hierarchy",&display.hierarchy);
        using Command=Session::Command;
        Command command=locked ? Command::None : std::exchange(session->viewportCommand,Command::None);
        auto menuItems=[&](Command& command){
                if (locked) return;
                auto& s=*session;
                auto& doc=*s.document;
                const auto* e=doc.Find(s.contextEntity);
                auto item=[&](Command c,const char* label,const char* shortcut,bool available){
                    if(D::MenuItem(label,shortcut,false,available))command=c;
                };
                item(Command::Empty,"Create Empty Entity",nullptr,editing);
                item(Command::Child,"Create Child Entity",nullptr,editing&&e);
                D::MenuSeparator();
                item(Command::Rename,"Rename","F2",editing&&e&&s.selection.count==1);
                item(Command::Cut,"Cut","Ctrl+X",editing&&s.contextEntity);
                item(Command::Copy,"Copy","Ctrl+C",s.contextEntity!=0);
                item(Command::Paste,"Paste","Ctrl+V",editing&&s.clipboard.has_value());
                item(Command::Duplicate,"Duplicate","Ctrl+D",editing&&s.contextEntity);
                item(Command::Delete,"Delete subtree","Delete",editing&&s.contextEntity);
                item(Command::Unparent,"Unparent",nullptr,editing&&e&&e->parent&&s.selection.count==1);
                D::MenuSeparator();item(Command::Focus,"Frame Selection",nullptr,e!=nullptr);
                item(Command::DropGroup,"Drop to Ground","End (Viewport)",editing && e);
                item(Command::DropEach,"Drop Each to Surface",nullptr,editing && e && s.selection.count>1);

        };
        auto reparent=[&](std::uint64_t id,std::uint64_t parent){
            auto& s=*session;
            auto& doc=*s.document;
            const auto end=std::ranges::count_if(doc.Entities(),[&](const auto& e){return e.parent==parent&&e.id!=id;});
            if(Accepted(doc.Reparent(id,parent,end),s.message)){s.folded.erase(parent);s.openModels.insert(parent);s.message.clear();}
        };
        if(hierarchyVisible){
            ImGui::BeginDisabled(locked);
            auto destination=[&](std::uint64_t parent){
                if(!editing || !ImGui::BeginDragDropTarget())return;
                if(const auto* data=ImGui::AcceptDragDropPayload("GE_ENTITY_PARENT")){
                    if(data->DataSize==sizeof(std::uint64_t))reparent(*static_cast<const std::uint64_t*>(data->Data),parent);
                }
                ImGui::EndDragDropTarget();
            };
            ImGui::SetNextItemWidth(std::max(E::Px(40),ImGui::GetContentRegionAvail().x-ImGui::GetFrameHeight()-E::Px(12)));
            ImGui::InputTextWithHint("##findEntity","Search entities",layout.hierarchySearch.data(),layout.hierarchySearch.size());
            E::Tooltip("Filter the hierarchy by name.");
            ImGui::SameLine();
            ImGui::BeginDisabled(!editing);
            if(D::Action("Create entity",D::Icon::Plus,D::ButtonKind::Toolbar,true))command=Command::Empty;
            ImGui::EndDisabled();
            char sceneLabel[64];
            if (panelDoc) ImFormatString(sceneLabel,sizeof(sceneLabel),"Scene   %zu entities",panelDoc->Entities().size());
            else ImFormatString(sceneLabel,sizeof(sceneLabel),"Reading scene...");
            D::Label(sceneLabel,D::Type::Caption,D::Muted);
            destination(0);
            bool openContext=ImGui::IsItemClicked(ImGuiMouseButton_Right);
            if (session) {
                auto& s=*session;
                auto& doc=*s.document;
                if(openContext)s.contextEntity=0;
                if(s.selection.count>1){
                    ImGui::SameLine();char count[48];ImFormatString(count,sizeof(count),"%zu selected",s.selection.count);
                    if(ImGui::CalcTextSize(count).x<=ImGui::GetContentRegionAvail().x)ImGui::TextDisabled("%s",count);
                    else {ImGui::TextDisabled("%zu",s.selection.count);E::Tooltip(count);}
                }
                for(const auto& a:doc.Assemblies()){
                    ImGui::PushID(int(a.id));
                    if(ImGui::Selectable(a.name.c_str(),s.selected==a.id))select(a.id);
                    if(ImGui::IsItemClicked(ImGuiMouseButton_Right)){select(a.id);s.contextEntity=a.id;openContext=true;}
                    ImGui::PopID();
                }
            }
            const float height=std::max(ImGui::GetTextLineHeight(),E::Px(20));
            ImGuiListClipper clip;clip.Begin(int(layout.hierarchyRows.size()),height+ImGui::GetStyle().ItemSpacing.y);
            while(clip.Step())for(int i=clip.DisplayStart;i<clip.DisplayEnd;++i){
                const auto& row=layout.hierarchyRows[i];
                ImGui::PushID(i);
                const auto a=ImGui::GetCursorScreenPos();auto* draw=ImGui::GetWindowDrawList();
                const bool selected=!row.modelNode && session && session->selection.Contains(row.identity);
                const float width=ImGui::GetContentRegionAvail().x;
                if(selected){
                    ImGui::PushStyleColor(ImGuiCol_Header,D::Gold);
                    ImGui::PushStyleColor(ImGuiCol_HeaderHovered,D::Gold);
                    ImGui::PushStyleColor(ImGuiCol_HeaderActive,D::Accent);
                }
                const bool clicked=ImGui::Selectable("##entity",selected,0,{std::max(1.f,width-height-ImGui::GetStyle().ItemSpacing.x),height});
                if(selected)ImGui::PopStyleColor(3);
                const auto ink=selected?D::Window:row.modelNode?D::Muted:D::Ink;
                const float start=a.x+E::Px(3)+std::min(E::Px(D::TreeIndent)*row.depth,ImGui::GetItemRectSize().x*.46f);
                const float mid=a.y+.5f*height;
                if(row.branch){
                    const float x=start+E::Px(4),r=E::Px(3);
                    if(row.expanded)draw->AddTriangleFilled({x-r,mid-r/2},{x+r,mid-r/2},{x,mid+r},D::Muted);
                    else draw->AddTriangleFilled({x-r/2,mid-r},{x+r,mid},{x-r/2,mid+r},D::Muted);
                }
                D::Glyph(*draw,row.icon,{start+E::Px(18),mid},E::Px(15),ink);
                D::ObserveText(D::Font(),row.name.c_str());
                D::TextClipped(*draw,{start+E::Px(30),mid-ImGui::GetTextLineHeight()*.5f},ImGui::GetItemRectMax(),row.name.c_str(),D::Font(),ink);
                if(row.modelNode){
                    if(ImGui::IsItemHovered())ImGui::SetTooltip("Imported model node");
                }else if(!locked){
                    auto& s=*session;
                    auto& doc=*s.document;
                    if(clicked){
                        if(row.branch && ImGui::GetIO().MousePos.x<start+E::Px(14)){
                            if(doc.Find(row.id)->model){if(row.expanded)s.openModels.erase(row.id);else s.openModels.insert(row.id);}
                            else {if(row.expanded)s.folded.insert(row.id);else s.folded.erase(row.id);}
                            s.hierarchyRevision=0;
                        }else select(row.id,true,true);
                    }
                    if(ImGui::IsItemClicked(ImGuiMouseButton_Right)){
                        if(!s.selection.Contains(row.identity))select(row.id);
                        s.contextEntity=row.id;openContext=true;
                    }
                    if(editing && ImGui::BeginDragDropSource()){
                        ImGui::SetDragDropPayload("GE_ENTITY_PARENT",&row.id,sizeof(row.id));ImGui::TextUnformatted(row.name.c_str());ImGui::EndDragDropSource();
                    }
                    destination(row.id);
                }
                if(row.canHide){
                    ImGui::SameLine();ImGui::BeginDisabled(!editing);
                    const auto eye=ImGui::GetCursorScreenPos();
                    const bool visible=row.visible;
                    // Keep the same item extent and row advance while read-only.
                    if(ImGui::InvisibleButton("##visibility",{height,height}) && editing){
                        auto& doc=*session->document;
                        if(const auto* entity=doc.Find(row.id)){
                            auto next=entity->visibility;next.enabled=!next.enabled;
                            Accepted(doc.SetVisibility(row.id,next),session->message);
                        }
                    }
                    D::Glyph(*draw,visible?D::Icon::Visibility:D::Icon::Hidden,{eye.x+height*.5f,mid},E::Px(14),D::Muted);
                    E::Tooltip(visible?"Hide geometry":"Show geometry");ImGui::EndDisabled();
                }
                ImGui::PopID();
            }
            ImGui::EndDisabled();
            if (!locked) {
                auto& s=*session;
                if(!ImGui::IsAnyItemHovered() && ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)){
                    s.contextEntity=0;openContext=true;
                }
                if(openContext)ImGui::OpenPopup("Hierarchy commands");
                if(D::BeginMenuPopup("Hierarchy commands")){menuItems(command);ImGui::EndPopup();}
            }
        }
        if (!locked) {
            auto& s=*session;
            auto& doc=*s.document;
            const bool hierarchyKeys=hierarchyVisible && ImGui::IsWindowFocused();
            const bool viewportKeys=context.NavWindow==ImGui::FindWindowByName("Viewport") && shortcuts && !s.gizmoActive;
            if(command==Command::None && (hierarchyKeys || viewportKeys) && !ImGui::IsAnyItemActive() && !ImGui::GetIO().WantTextInput &&
               !s.dragging && !s.marquee.owner && !popup && !s.content.Dirty() && !s.pilot){
                s.contextEntity=s.selected;
                auto key=[](ImGuiKey k){return ImGui::IsKeyPressed(k,false);};
                if(ImGui::GetIO().KeyCtrl){
                    if(key(ImGuiKey_X)&&editing)command=Command::Cut;else if(key(ImGuiKey_C))command=Command::Copy;else if(key(ImGuiKey_V)&&editing)command=Command::Paste;
                    else if(key(ImGuiKey_D)&&editing)command=Command::Duplicate;else if(hierarchyKeys && key(ImGuiKey_A))command=Command::All;
                }else if(editing){
                    if(viewportKeys && !context.IO.KeyShift && !context.IO.KeyAlt && !context.IO.KeySuper && key(ImGuiKey_End) && s.selected)command=Command::DropGroup;else if(key(ImGuiKey_Delete))command=Command::Delete;else if(hierarchyKeys && key(ImGuiKey_F2))command=Command::Rename;
                }
            }
            if(command!=Command::None){
                std::vector<std::uint64_t> ids;
                for(auto id:s.selection.ids)if(auto live=doc.Scene().RenderData().Resolve(id))ids.push_back(_Entity{*live,&doc.Scene()}.GetUUID());
                if(ids.empty()&&s.contextEntity)ids.push_back(s.contextEntity);
                auto created=[&](auto result){if(Accepted(result,s.message)){select(*result);s.message.clear();}};
                auto paste=[&](const SceneContents& copy){
                    std::vector<std::uint64_t> roots;
                    auto placed=doc.PasteEntities(copy,&roots);
                    if(!Accepted(placed,s.message))return;
                    if(roots.size()<2){select(*placed);return;}
                    std::vector<EntityRenderId> group;group.reserve(roots.size());
                    for(auto root:roots)if(auto item=doc.Resolve(root))group.push_back(*item);
                    s.SelectGroup(group,SelectionOp::Replace);
                };
                if(command==Command::DropGroup || command==Command::DropEach){s.DropSelection(command==Command::DropEach,placement);}
                else if(command==Command::All){
                    s.SelectGroup(s.hierarchyOrder,SelectionOp::Replace);
                }else if(command==Command::Empty || command==Command::Child){
                    EntityRecord e;e.name="Empty Entity";e.parent=command==Command::Child?s.contextEntity:0;
                    s.folded.erase(e.parent);s.openModels.insert(e.parent);created(doc.Create(std::move(e)));
                }else if(command==Command::Unparent)reparent(s.contextEntity,0);
                else if(command==Command::Paste && s.clipboard)paste(*s.clipboard);
                else if(command==Command::Delete && !ids.empty()){if(Accepted(doc.DeleteEntities(ids),s.message))select(0);}
                else if(command==Command::Cut || command==Command::Copy || command==Command::Duplicate){
                    if(command==Command::Duplicate && ids.size()==1)created(doc.Duplicate(ids.front()));
                    else if(auto copy=doc.CopyEntities(ids);Accepted(copy,s.message)){
                        if(command==Command::Cut){
                            if(Accepted(doc.DeleteEntities(ids),s.message)){s.clipboard=std::move(*copy);select(0);}
                        }else if(command==Command::Copy)s.clipboard=std::move(*copy);else paste(*copy);
                    }
                }else if(command==Command::Rename){
                    if(auto* e=doc.Find(s.contextEntity)){s.message.clear();s.renameEntity=e->id;s.renameText=e->name;
                        ImGui::SetWindowFocus("Hierarchy");ImGui::OpenPopup("Rename entity");}
                }else if(command==Command::Focus){
                    if(s.Pane(s.activeView).snapshot && s.selection.count){
                        s.MeasureSelection();
                        auto v=s.Pane(s.activeView).snapshot->Description();
                        const double aspect=std::max(.01,double(v.viewport.pixelSize.x)/std::max(1u,v.viewport.pixelSize.y));
                        const double fov=std::atan(std::tan(v.verticalFovRadians*.5)*std::min(1.,aspect));
                        const double distance=std::max(1.,1.12*s.extent.radius/std::sin(fov));
                        if(v.projection==Component::CameraProjection::Orthographic)
                            s.Pane(s.activeView).initialLens.orthographicHeight=std::max(1.,2.24*s.extent.radius/std::min(1.,aspect));
                        v.position=glm::dvec3(s.extent.frameCenter)-v.orientation*glm::dvec3(0,0,-distance);
                        s.Pane(s.activeView).camera.SetDistance(float(distance));
                        s.Pane(s.activeView).pendingAuthoredFocus=false;
                        s.Pane(s.activeView).navigationOffset=SetNavigationPose(s.Pane(s.activeView).camera,v);
                    }
                }
            }
            if(hierarchyVisible && ImGui::BeginPopup("Rename entity")){
                if(ImGui::IsWindowAppearing())ImGui::SetKeyboardFocusHere();
                const bool enter=ImGui::InputText("##Name",&s.renameText,ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_AutoSelectAll);
                if((D::Button("Rename")||enter)&&Accepted(doc.Rename(s.renameEntity,s.renameText),s.message))ImGui::CloseCurrentPopup();
                ImGui::SameLine();if(D::Button("Cancel"))ImGui::CloseCurrentPopup();
                if(!s.message.empty())ImGui::TextWrapped("%s",s.message.c_str());
                ImGui::EndPopup();
            }
        }
        if(submitHierarchy)ImGui::End();
        if (!preview) {
            auto& s=*session;
            if(s.requestedLayout>=0)ApplyViewLayout(std::exchange(s.requestedLayout,-1));
            s.pivotMode=static_cast<E::GroupPivot>(display.pivotMode);
        }
        const auto drawToolbar=[&](unsigned slot,SceneViewport& pane,ImVec2 origin,ImVec2 available) {
            const ImRect imageRect{origin,{origin.x+available.x,origin.y+available.y}};
            ImGui::PushClipRect(imageRect.Min,imageRect.Max,true);
            auto& drawList=*ImGui::GetWindowDrawList();
            ImGui::BeginDisabled(preview);
            const float inset=E::Px(D::OverlayInset),pad=E::Px(D::OverlayPadding),gap=E::Px(D::OverlayGap);
            const float button=D::ActionSize("",D::ButtonKind::Overlay,true).x;
            const float groupHeight=button+2*pad;
            const auto groupWidth=[&](int count){return count*button+(count-1)*gap+2*pad;};
            const bool simulation=mode==E::EditorMode::Simulation;
            const auto labeled=[&](const char* label){return D::ActionSize(label,D::ButtonKind::Overlay).x;};
            const float actions=simulation?3*(gap+button):0;
            const float labels=labeled("Edit")+labeled("Simulation");
            const bool labelMode=available.x>=2*(inset+groupWidth(4)+gap)+2*pad+labels+actions;
            const float segments=2*pad+(labelMode?labels:2*button);
            const bool wrapTransport=simulation && available.x<segments+actions+2*inset;
            const float centerWidth=segments+(wrapTransport?0:actions);
            const bool needsTwoLines=available.x<2*(inset+groupWidth(3)+gap)+centerWidth;
            const float rowStep=groupHeight+gap;
            const bool tiny=available.x<2*(inset+groupWidth(1))+gap ||
                available.y<inset+groupHeight+(needsTwoLines?rowStep:0)+(wrapTransport?rowStep:0);
            const bool twoLines=needsTwoLines && !tiny;
            const float sideRoom=(available.x-(twoLines?0:centerWidth))*.5f-inset-gap;
            const char* space=session && session->localAxes?"Local":"World";
            const char* camera=directionNames[int(pane.direction)];
            const bool individual=sideRoom>=groupWidth(4);
            const bool showSpace=individual && sideRoom>=groupWidth(4)+gap+labeled(space);
            const bool directGizmos=sideRoom>=groupWidth(2);
            const bool directSnap=sideRoom>=groupWidth(3);
            const bool directCamera=sideRoom>=groupWidth(4);
            const bool directMax=sideRoom>=groupWidth(5);
            const int rightCount=1+int(directGizmos)+int(directSnap)+int(directCamera)+int(directMax);
            const bool labelCamera=directCamera && sideRoom>=groupWidth(rightCount)-button+labeled(camera);
            const float rightWidth=groupWidth(rightCount)+(labelCamera?labeled(camera)-button:0);
            const float leftWidth=groupWidth(individual?4:1)+(showSpace?gap+labeled(space):0);
            const float top=origin.y+(tiny?0:inset),sideTop=top+(twoLines?rowStep:0)+(wrapTransport?rowStep:0);
            const float hudOffset=std::min(available.y,inset+groupHeight+(twoLines?rowStep:0)+(wrapTransport?rowStep:0));
            overTool=false;
            auto backdrop=ImGui::ColorConvertU32ToFloat4(D::Window);backdrop.w=D::OverlayOpacity;
            auto group=[&](float x,float y,float width){
                drawList.AddRectFilled({x,y},{x+width,y+groupHeight},
                    ImGui::GetColorU32(backdrop),E::Px(D::OverlayRounding));
                ImGui::SetCursorScreenPos({x+pad,y+pad});
            };
            auto tool=[&](const char* name,D::Icon icon,ImGuizmo::OPERATION operation,bool menu){
                const bool selected=session && session->gizmoActive && session->tool==operation;
                if(menu?D::MenuItem(name,nullptr,selected,canActivate,icon):overlayAction(name,icon,selected)){
                    session->activeView=session->routeView=slot;activate(operation);
                }
            };
            auto tools=[&](bool menu){
                ImGui::BeginDisabled(!editing || session->dragging);
                const char* select="Select (Esc to hide gizmo)";
                if(menu?D::MenuItem(select,nullptr,!session || !session->gizmoActive,true,D::Icon::Select):overlayAction(select,D::Icon::Select,!session || !session->gizmoActive))session->HideGizmo();
                ImGui::BeginDisabled(!canActivate);
                if(!menu)ImGui::SameLine();
                tool("Move (T)",D::Icon::Transform,ImGuizmo::TRANSLATE,menu);
                if(!menu)ImGui::SameLine();
                tool("Rotate (R)",D::Icon::Rotate,ImGuizmo::ROTATE,menu);
                if(!menu)ImGui::SameLine();
                tool("Scale (S)",D::Icon::Scale,ImGuizmo::SCALE,menu);
                ImGui::EndDisabled();ImGui::EndDisabled();
            };
            auto coordinates=[&]{
                auto& s=*session;
                ImGui::BeginDisabled(!editing || session->dragging);
                if(D::MenuItem("World",nullptr,!s.localAxes))s.localAxes=false;
                if(D::MenuItem("Local",nullptr,s.localAxes))s.localAxes=true;
                D::MenuSeparator();D::Subheading("Transform pivot");
                constexpr std::array names{"Median Point","Bounding Box Center","Active Entity","Individual Origins"};
                for(int i=0;i<int(names.size());++i)if(D::MenuItem(names[i],nullptr,display.pivotMode==i)){
                    s.EndGesture();display.pivotMode=i;s.pivotMode=static_cast<E::GroupPivot>(i);SaveDisplay();
                }
                ImGui::EndDisabled();
            };
            auto maximize=[&](bool menu){
                const bool unavailable = locked || session->pilot || session->Captured();
                const char* label=layout.maximized==int(slot)?"Restore viewport":"Maximize viewport";
                ImGui::BeginDisabled(unavailable);
                if(menu?D::MenuItem(label,nullptr,false,true,D::Icon::Maximize):overlayAction(label,D::Icon::Maximize)){
                    auto& s=*session;
                    s.activeView=s.routeView=slot;s.maximized=s.maximized==int(slot)?-1:int(slot);pane.pickValid=false;
                    s.focusAfterResize=int(slot);
                }
                ImGui::EndDisabled();
            };
            auto gizmos=[&]{
                D::Subheading("Gizmo visibility");
                bool changed=E::Check("Transform gizmos",display.transform);
                changed|=E::Check("Light icons",display.lightIcons);
                changed|=E::Check("Camera icons",display.cameraIcons);
                changed|=E::Check("Selected light bounds",display.selectedBounds);
                changed|=E::Check("All light bounds",display.allBounds);
                {E::PropertyRow row("Collider outlines");changed|=ImGui::Combo("##mode",&display.colliderMode,"Off\0Selected\0All\0");}
                {E::PropertyRow row("Icon size");changed|=ImGui::SliderInt("##size",&display.iconSize,16,64,"%d px");}
                if(changed){if(!display.transform)session->HideGizmo();SaveDisplay();}
            };
            auto toolPopup=[&](const char* title,D::Icon icon,bool direct,const auto& contents){
                const bool pressed=direct?overlayAction(title,icon):D::Action(title,icon,D::ButtonKind::Compact);
                if(pressed)ImGui::OpenPopup(title);
                if(!locked && D::BeginToolPopup(title)){contents();D::EndToolPopup();}
            };
            auto snap=[&]{DrawPlacementSettings();};
            auto options=[&]{
                if(!directCamera)toolPopup("Camera views",D::Icon::Camera,false,[&]{CameraToolbar(slot);});
                if(!directMax)maximize(true);
                if(!showSpace && D::BeginMenu("Coordinates and pivot")){coordinates();ImGui::EndMenu();}
                E::Check("Construction grid",session->showGrid);
                ImGui::BeginDisabled(!editing);
                if(!directGizmos)toolPopup("Gizmos",D::Icon::Gizmos,false,gizmos);
                if(!directSnap)toolPopup("Snapping and placement",D::Icon::Snapping,false,snap);
                ImGui::EndDisabled();
            };
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{gap,gap});
            if(!tiny){
                group(origin.x+inset,sideTop,leftWidth);
                if(individual)tools(false);
                else{
                    if(overlayAction("Transform tools",D::Icon::Transform))ImGui::OpenPopup("Tools");
                    if(!locked && D::BeginToolPopup("Tools")){tools(true);D::EndToolPopup();}
                }
                if(showSpace){
                    ImGui::SameLine();
                    if(overlayAction(space,D::Icon::Environments,false,false))ImGui::OpenPopup("Coordinate space");
                    E::Tooltip("Coordinate space and transform pivot");
                    if(!locked && D::BeginToolPopup("Coordinate space")){coordinates();D::EndToolPopup();}
                }
                group(imageRect.Max.x-inset-rightWidth,sideTop,rightWidth);
                if(directCamera){
                    if(overlayAction(camera,D::Icon::Camera,false,!labelCamera))ImGui::OpenPopup("Camera views");
                    E::Tooltip("Camera view and navigation shortcuts");
                    if(!locked && D::BeginToolPopup("Camera views")){CameraToolbar(slot);D::EndToolPopup();}
                    ImGui::SameLine();
                }
                ImGui::BeginDisabled(!editing);
                if(directSnap){toolPopup("Snapping and placement",D::Icon::Snapping,true,snap);ImGui::SameLine();}
                if(directGizmos){toolPopup("Gizmos",D::Icon::Gizmos,true,gizmos);ImGui::SameLine();}
                ImGui::EndDisabled();
                if(showSpace && directMax){
                    if(overlayAction("Construction grid",D::Icon::Grid,!session || session->showGrid))session->showGrid=!session->showGrid;
                }else toolPopup("More viewport tools",D::Icon::Settings,true,options);
                if(directMax){ImGui::SameLine();maximize(false);}
            }
            if(available.x>=centerWidth && available.y>=groupHeight){
                group(imageRect.GetCenter().x-centerWidth*.5f,top,centerWidth);
                auto segment=[&](const char* name,D::Icon icon,E::EditorMode option){
                    if(overlayAction(name,icon,mode==option,!labelMode))setMode(option);
                };
                ImGui::BeginDisabled(!transportAvailable);
                segment("Edit",D::Icon::Select,E::EditorMode::Edit);
                ImGui::SameLine(0,0);
                segment("Simulation",D::Icon::Physics,E::EditorMode::Simulation);
                ImGui::EndDisabled();
                if(simulation && session->mode==E::EditorMode::Simulation){
                    if(!wrapTransport){ImGui::SameLine();transport(false);}
                    else if(available.y>=2*groupHeight+gap){
                        const bool compact=available.x<groupWidth(3);
                        const float width=groupWidth(compact?1:3);
                        group(imageRect.GetCenter().x-width*.5f,top+rowStep,width);
                        if(!compact)transport(false);
                        else{
                            if(overlayAction("Simulation transport",D::Icon::Play))ImGui::OpenPopup("Transport");
                            if(!locked && D::BeginToolPopup("Transport")){transport(true);D::EndToolPopup();}
                        }
                    }
                }
                if(tiny && available.y>=3*rowStep+groupHeight){
                    group(imageRect.GetCenter().x-groupWidth(1)*.5f,top+(wrapTransport?2:1)*rowStep,groupWidth(1));
                    if(overlayAction("Viewport tools",D::Icon::Settings))ImGui::OpenPopup("Compact tools");
                    if(!locked && D::BeginToolPopup("Compact tools")){tools(true);D::MenuSeparator();options();D::EndToolPopup();}
                }
            }
            ImGui::PopStyleVar();ImGui::EndDisabled();ImGui::PopClipRect();
            return hudOffset;
        };
        const auto drawPane=[&](unsigned slot){
        bool keep=true;
        auto flags=ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoFocusOnAppearing;
        if(layout.maximized==int(slot)){
            // Keep the dock tab active behind the maximized view. Recreating a
            // missing tab on restore otherwise exposes the bare dock for one frame.
            ImGui::Begin(layout.DockedPanelName(slot),nullptr,flags|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoBringToFrontOnFocus);
            ImGui::End();
            ImGui::SetNextWindowPos(sceneWork.Min);ImGui::SetNextWindowSize(sceneWork.GetSize());
            flags|=ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove;
        }
        // Maximize swaps between two ImGui windows. Transfer focus once,
        // after the dock placeholder, to the view that now owns the keys.
        if(!locked && layout.focusAfterResize==int(slot)){
            layout.focusAfterResize=-1;
            ImGui::SetNextWindowFocus();
        }
        const bool viewportVisible=ImGui::Begin(layout.PanelName(slot),&keep,flags);
        if (preview) {
            // Never measure or resize the outgoing pane's targets against the incoming image.
            const auto area = ImGui::GetContentRegionAvail();
            if (viewportVisible && area.x > 0 && area.y > 0) {
                if (auto scale = UI::CurrentViewportFramebufferScale())
                    if (auto pixels = ToFramebufferPixels({area.x, area.y}, *scale)) progress->panelPixels[slot]=*pixels;
                const auto origin=ImGui::GetCursorScreenPos();
                const bool active=slot==layout.activeView;
                if (active) DrawOpeningImage(slot);
                else {
                    ImGui::TextDisabled("Preview in Viewport %u", layout.activeView+1);
                    ImGui::Dummy({area.x,std::max(0.f,ImGui::GetContentRegionAvail().y)});
                }
                const auto end=ImGui::GetCursorScreenPos();
                const auto rect=active ? progress->image : ImRect(origin,{origin.x+area.x,origin.y+area.y});
                const float offset=drawToolbar(slot,*progress,rect.Min,rect.GetSize());
                ImGui::SetCursorScreenPos(end);
                if (active) {
                    progress->SetOverlayBounds(rect.Min,rect.GetSize(),offset);
                    if (!overTool && ImGui::IsWindowHovered() && progress->canNavigate &&
                        ImGui::IsMouseHoveringRect(progress->image.Min,progress->image.Max)) progress->Navigate(false);
                }
            }
            ImGui::End();
            return;
        }
        auto& s=*session;
        auto& doc=*s.document;
        auto& pane=s.Pane(slot);auto* target=ViewColor(slot);auto* pick=ViewPicking(slot);
        const auto nextDock=ImGui::GetWindowDockID();
        if(s.maximized<0 && s.layout && pane.dockNode && pane.dockNode!=nextDock && ImGui::IsMouseReleased(0)){
            s.layout=4;s.preferencesDirty=true;
        }
        pane.dockNode=nextDock;
        if(viewportVisible && ImGui::IsWindowFocused() && !s.Captured() && !s.pilot &&
           (ImGui::IsMouseClicked(0)||ImGui::IsMouseClicked(1)||ImGui::IsMouseClicked(2)))s.activeView=slot;
        if (viewportVisible) {
            if (s.pilot && slot==s.activeView && !popup && !s.independentEscapeOwner && ImGui::IsKeyPressed(ImGuiKey_Escape,false))
                FinishPilot(false);
        }
        const ImVec2 panelStart=ImGui::GetCursorScreenPos(),panelSize=ImGui::GetContentRegionAvail();
        const bool hasArea=viewportVisible && panelSize.x>0 && panelSize.y>0;
        if(hasArea && !pane.visible)pane.imageValid=pane.pickValid=false;
        pane.visible=hasArea;pane.overlayHovered=false;
        if(pane.resizeOwner && (pane.resizeOwner!=context.ActiveId || !hasArea))pane.resizeOwner=0;
        if(auto scale=UI::CurrentViewportFramebufferScale();scale && (!selectInitialContentTab || HasVisibleViewport() || slot)){
            const EditorViewportLogicalSize extent=hasArea?EditorViewportLogicalSize{panelSize.x,panelSize.y}:EditorViewportLogicalSize{};
            if(auto pixels=ToFramebufferPixels(extent,*scale)){
                const auto start=ImGui::GetCursorScreenPos();
                const Vec2f pos{start.x,start.y},size{extent.Width,extent.Height};
                const bool layoutChanged=pane.panelOrigin!=pos || pane.panelSize!=size || *pixels!=pane.pixels;
                if(layoutChanged){
                    if(*pixels!=pane.pixels && context.ActiveId && ImGui::IsMouseDown(ImGuiMouseButton_Left)){
                        const auto cursor=ImGui::GetMouseCursor();
                        if(cursor==ImGuiMouseCursor_ResizeEW || cursor==ImGuiMouseCursor_ResizeNS)
                            pane.resizeOwner=context.ActiveId;
                    }
                    const auto choice=pane.requestedResolution.value_or(pane.resolution);
                    const auto desired=choice.Target(*pixels);
                    pane.RequestExtent(desired);
                    pane.panelOrigin=pos;pane.panelSize=size;pane.pixels=*pixels;pane.sizePending=true;
                    pane.FitImage(choice.FollowsPanel()?*pixels:desired);
                    // BaseApp owns the last admitted storage dimensions. Publishing unadmitted
                    // geometry here would cause a second, unbudgeted resize at its frame boundary.
                    if(!slot && target)SetEditorViewportPixels(pane.logical,
                        {unsigned(target->GetWidth()),unsigned(target->GetHeight())});
                }
            }
        }
        if(hasArea && s.drawMeasuredLayout && target && pick){
            PrepareViewResolution(slot);
            if(pane.logical.Width>0 && pane.logical.Height>0){
                RenderContext resized{*m_Window,*GetWindowManager(),target,true};
                RenderSceneViewport(slot,resized,false);
            }
        }
        pane.focused=hasArea && ImGui::IsWindowFocused();
        pane.hovered=false;
        if(slot==s.activeView && s.marquee.owner && (!hasArea || !pane.focused || popup || s.pilot || context.IO.AppFocusLost ||
            context.DragDropActive || context.IO.KeyAlt || ImGui::IsMouseClicked(1) || ImGui::IsMouseClicked(2) ||
            doc.Revision()!=s.marquee.revision))s.marquee.Cancel();
        if (hasArea && pane.logical.Width>0 && pane.logical.Height>0 && target && *target && pick) {
            const bool current=pane.completedColor && pane.completedGeneration==pane.extentGeneration &&
                pane.completedDisplay==target->Buffer(RenderTargetSurface::Display).StorageIdentity();
            const bool retained=!pane.sizePending && !pane.resolutionError.empty();
            const bool pendingImage=pane.completedColor && !current;
            const auto imageSize=pendingImage?pane.FittedSize(pane.completedPixels):Vec2f{pane.logical.Width,pane.logical.Height};
            const auto imageOrigin=pendingImage?pane.panelOrigin+(pane.panelSize-imageSize)*.5f:pane.bounds[0];
            const ImVec2 origin{imageOrigin.x,imageOrigin.y},available{imageSize.x,imageSize.y};
            // A moving splitter can cover a portion of the last completed image.
            // Clip its input and overlays along with its pixels, including the toolbar edge.
            const bool clipToPanel=pane.sizePending && pane.resolution.FollowsPanel();
            if(clipToPanel)ImGui::PushClipRect({pane.panelOrigin.x,pane.panelOrigin.y},
                {pane.panelOrigin.x+panelSize.x,pane.panelOrigin.y+panelSize.y},true);
            if(pane.panelOrigin!=imageOrigin){
                ImGui::GetWindowDrawList()->AddRectFilled({pane.panelOrigin.x,pane.panelOrigin.y},
                    {pane.panelOrigin.x+panelSize.x,pane.panelOrigin.y+panelSize.y},IM_COL32(18,21,26,255));
                ImGui::SetCursorScreenPos(origin);
            }
            // ImGui consumes its texture IDs after authoring. A later view pass
            // can complete a replacement in that interval, so pin the emitted image.
            if(!current)pane.pickValid=false;
            if(pane.completedColor){
                submittedViewportImages[slot]=pane.completedColor;
                if(auto drawn=::GEngine::UI::FramebufferImage(submittedViewportImages[slot],available.x,available.y);!drawn){
                    s.message=drawn.error().message;
                    if(s.awaitingOpeningView)s.openingViewError=s.message;
                }
            }else{
                pane.pickValid=false;
                ImGui::Dummy(available);
            }
            if(retained){
                const auto warning=std::format("{}  Active image: {} x {}",pane.resolutionError,target->GetWidth(),target->GetHeight());
                ImGui::GetWindowDrawList()->AddText({origin.x+E::Px(10),origin.y+available.y-E::Px(32)},IM_COL32(255,207,124,255),warning.c_str());
            }
            const auto& number=s.gesture.number;
            const bool ownsField=number.editing && number.fieldId && ImGui::GetActiveID()==number.fieldId;
            pane.hovered=current && ImGui::IsItemHovered(ownsField || s.marquee.owner ? ImGuiHoveredFlags_AllowWhenBlockedByActiveItem : ImGuiHoveredFlags_None);
            const auto imageItem=context.LastItemData;
            const auto imageCursor=ImGui::GetCursorScreenPos();
            const ImRect imageRect{origin,{origin.x+available.x,origin.y+available.y}};
            auto& drawList=*ImGui::GetWindowDrawList();
            drawList.ChannelsSplit(2);drawList.ChannelsSetCurrent(1);
            const auto hudOffset=drawToolbar(slot,pane,origin,available);
            if (locked && slot==s.activeView) progress->SetOverlayBounds(origin,available,hudOffset);
            const ImVec2 hudOrigin{origin.x,origin.y+hudOffset},hudArea{available.x,available.y-hudOffset};
            drawList.ChannelsSetCurrent(0);
            ImGui::SetCursorScreenPos(imageCursor);
            context.LastItemData=imageItem;
            const bool axisHovered=DrawOrientation(pane,hudOrigin,hudArea,!s.pilot && !s.Captured() && !popup,s.preferencesDirty,*GetInputManager());
            pane.overlayHovered=overTool || axisHovered;
            if(pane.hovered && !s.Captured() && !s.pilot){
                s.routeView=slot;
                if(ImGui::IsMouseClicked(0)||ImGui::IsMouseClicked(1)||ImGui::IsMouseClicked(2))s.activeView=slot;
            }
            if(pane.overlayHovered)pane.hovered=false;
            if (editing && !pane.overlayHovered && !s.content.SceneDragActive() &&
                pane.snapshot && pane.pickValid && ImGui::BeginDragDropTarget()) {
                const auto mouse = ImGui::GetIO().MousePos;
                const glm::dvec2 pixel{(mouse.x-origin.x)*target->GetWidth()/available.x,
                                       (mouse.y-origin.y)*target->GetHeight()/available.y};
                auto ray = pane.snapshot->PixelToRay(pixel);
                std::optional<Vec3f> placement;
                if (ray && std::abs(ray->direction.y)>1e-6) {
                    const double t = -ray->origin.y/ray->direction.y;
                    if (t>=ray->tNear && t<=ray->tFar) placement=Vec3f(ray->origin+t*ray->direction);
                }
                EntityRenderId hit{};
                const auto readback=pane.snapshot->ReadbackPixelAt({mouse.x,mouse.y});
                if (readback) {
                    const auto sample=pick->ReadPixel(int(readback->x),int(readback->y));
                    if (sample && *sample!=EntityPickTable::InvalidPixel) {
                        if (const auto decoded=pane.picks.Decode(*sample)) hit=*decoded;
                    }
                }
                const auto* drag=ImGui::GetDragDropPayload();
                if(drag){
                    auto* list=ImGui::GetWindowDrawList();auto cursor=ImGui::GetIO().MousePos;
                    const bool material=drag->IsDataType("GE_MATERIAL");
                    const bool surface=hit && (drag->IsDataType("GE_GEOMETRY") || drag->IsDataType("GE_MODEL"));
                    if(surface && readback && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
                        if(auto contact=SurfaceUnderCursor(*pick,*pane.snapshot,*readback))placement=*contact;
                    const bool ok=material?bool(hit):placement.has_value()&&!drag->IsDataType("GE_TEXTURE");
                    const ImU32 color=ok?D::Gold:D::Muted;
                    list->AddCircle(cursor,E::Px(10),color,20,E::Px(2));
                    list->AddText({cursor.x+E::Px(15),cursor.y+E::Px(8)},color,material?(hit?"Assign material":"Aim at a mesh"):(ok?(surface?"Place on surface":"Place on grid"):"Incompatible drop"));
                }
                AssetPlacement fit;
                const auto& prefs=this->placement;
                if(drag && (drag->IsDataType("GE_GEOMETRY") || drag->IsDataType("GE_MODEL")) &&
                    (prefs.surface || prefs.avoid || prefs.grid) && ImGui::IsMouseReleased(ImGuiMouseButton_Left)){
                    s.PrepareSpace(false);std::optional<E::PlacementHit> surface;
                    bool exceeded=false;
                    if(ray && prefs.surface)surface=s.space.Ray(Vec3f(ray->origin+ray->direction*ray->tNear),Vec3f(ray->direction),float(ray->tFar-ray->tNear),prefs.targets,&exceeded);
                    if(surface)placement=surface->point;
                    else if(prefs.surface){
                        placement.reset();
                        if(ray && std::abs(ray->direction.y)>1.e-6){const double t=-ray->origin.y/ray->direction.y;
                            if(t>=ray->tNear && t<=ray->tFar)placement=Vec3f(ray->origin+t*ray->direction);}
                    }
                    fit=[&s,prefs,surface,exceeded,normal=surface?surface->normal:Vec3f(0,1,0),contact=placement](EditorTransformValue& t,
                        std::span<const E::PlacementBox> boxes,std::string& why){
                        if(exceeded){why="Surface triangle budget reached. Choose Collider bounds for this asset drop.";return false;}
                        if(!contact)return false;
                        if(s.document->WorkingPosesDiffer()){why="Commit or reset the working poses before placing an asset.";return false;}
                        const Mat3 rotation=prefs.surface && prefs.align?E::AlignPlacement(Mat3(1),normal):Mat3(1);
                        const Vec3f tangent=glm::normalize(glm::cross(std::abs(normal.y)<.9f?Vec3f(0,1,0):Vec3f(0,0,1),normal));
                        const auto point=prefs.grid?E::SnapTranslation(normal*glm::dot(*contact,normal),*contact,tangent,glm::cross(normal,tangent),
                            prefs.gridSteps[prefs.gridStep],prefs.relative):*contact;
                        float low=FLT_MAX;for(const auto& box:boxes){const auto b=box.Transformed(Mat4(rotation));low=std::min(low,glm::dot(normal,b.center)-b.Radius(normal));}
                        t.translation=point+normal*((prefs.surface?prefs.offset:0.f)-low);
                        t.rotation=glm::normalize(glm::quat_cast(rotation));
                        const auto world=glm::translate(Mat4(1),t.translation)*Mat4(rotation);
                        if(surface && !std::ranges::any_of(boxes,[&](const auto& b){return s.space.Supports(b.Transformed(world),*surface,prefs.offset);})){
                            why="The snapped asset would miss the finite support surface.";return false;
                        }
                        if(prefs.avoid){
                            for(const auto& box:boxes){const auto placed=box.Transformed(world);
                                if(!s.space.ClearPath(placed,placed,false)){why="Asset placement overlaps another object's bounds.";return false;}}
                        }
                        return true;
                    };
                }
                std::uint64_t created{};
                const auto drop=s.content.Drop(placement,hit,created,s.message,fit);
                ImGui::EndDragDropTarget();
                if(drop!=ProjectContent::DropResult::None){
                    if(created)select(created);
                    if(drop==ProjectContent::DropResult::Deferred)s.HideGizmo();
                    ImGui::SetWindowFocus();
                    pane.focused=ImGui::IsWindowFocused();
                    if(pane.focused)s.MarkViewportActive();
                }
            }
            if(!s.pilot && doc.Entities().empty() && !ImGui::GetDragDropPayload()){
                auto* draw=ImGui::GetWindowDrawList();
                const char* title="Empty Sandbox";const char* hint="Drag geometry or a model into the viewport";
                const auto mid=ImVec2{origin.x+available.x*.5f,origin.y+available.y*.37f};
                const ImVec2 t=ImGui::CalcTextSize(title),h=ImGui::CalcTextSize(hint);
                draw->AddRectFilled({mid.x-h.x*.5f-E::Px(15),mid.y-E::Px(8)},{mid.x+h.x*.5f+E::Px(15),mid.y+E::Px(44)},IM_COL32(26,30,37,218),E::Px(5));
                draw->AddText({mid.x-t.x*.5f,mid.y},D::Ink,title);
                draw->AddText({mid.x-h.x*.5f,mid.y+E::Px(19)},D::Muted,hint);
            }
            const auto billboard=!current||s.pilot||!pane.snapshot?0:DrawSceneGuides(slot,origin,available);
            E::DrawPerformanceOverlay(s.performance,static_cast<E::OverlayMode>(display.overlay),hudOrigin,hudArea,pane.snapshot && hudArea.x>=E::Px(100) && hudArea.y>=E::Px(90));
            const bool gizmoOwnsPointer=current && editing && pane.snapshot && slot==s.activeView && (!pane.overlayHovered || s.dragging || s.gesture.number.editing) && !popupInputOwned && display.transform && DrawGizmo(slot,origin,available,hudOffset);
            if(slot==s.activeView){
            const bool owned=GetInputManager()->PointerCapture()==Manager::InputLayer::View || s.dragging;
            if (pane.hovered && !owned && !s.marquee.owner && !popup && !s.content.Dirty() && !s.pilot && !ImGui::GetIO().KeyAlt && !ImGui::GetDragDropPayload() && !gizmoOwnsPointer &&
                pane.pickValid && pane.snapshot && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                // A framebuffer image has no native button. Focus it on the same press used to pick.
                if (!pane.focused) {
                    ImGui::SetWindowFocus();
                    pane.focused=ImGui::IsWindowFocused();
                }
                auto& m=s.marquee;
                m.viewport={origin,{origin.x+available.x,origin.y+available.y}};
                m.start=context.IO.MousePos;m.pressedGuide=billboard;m.revision=doc.Revision();
                m.operation=context.IO.KeyCtrl?SelectionOp::Toggle:context.IO.KeyShift?SelectionOp::Add:SelectionOp::Replace;
                auto* window=ImGui::GetCurrentWindow();m.owner=window->GetID("##SceneMarquee");
                ImGui::SetActiveID(m.owner,window);
            }
            const ImRect sceneRect(origin,{origin.x+available.x,origin.y+available.y});
            if(!s.pilot && !popup && !s.marquee.owner && !s.content.Dirty() && !context.DragDropActive && !ownsField){
                // Unfocused view clicks can arrive through ImGui before the native camera layer owns the view.
                if(pane.hovered && ImGui::IsMouseClicked(1) && !s.rightPending && !owned){
                    s.rightStart=context.IO.MousePos;s.rightNavigated=false;
                }
                bool released=std::exchange(s.rightMenu,false);
                if(!released && pane.hovered && !context.IO.KeyAlt && ImGui::IsMouseReleased(1) && !s.rightNavigated &&
                    context.IO.MouseDragMaxDistanceSqr[1]<E::Px(5)*E::Px(5) && sceneRect.Contains(context.IO.MouseClickedPos[1])){
                    s.rightStart=context.IO.MouseClickedPos[1];released=true;
                }
                if(released && pane.hovered && pane.pickValid && pane.snapshot && sceneRect.Contains(s.rightStart)){
                    auto hit=billboard;
                    if(!hit)if(auto pixel=pane.snapshot->ReadbackPixelAt({s.rightStart.x,s.rightStart.y})){
                        auto sample=pick->ReadPixel(int(pixel->x),int(pixel->y));
                        if(sample)if(auto id=pane.picks.Decode(*sample))if(auto live=doc.Scene().RenderData().Resolve(*id)){
                            if(auto child=doc.IdentifyModelChild(*id))hit=child->root;else hit=_Entity{*live,&doc.Scene()}.GetUUID();
                        }
                    }
                    s.HideGizmo();s.contextEntity=hit;
                    if(hit && !s.selection.Contains(doc.Resolve(hit).value_or(EntityRenderId{})))select(hit);
                    ImGui::SetWindowFocus();ImGui::OpenPopup("Scene commands");
                }
            }else s.rightMenu=false;
            if(!ImGui::IsMouseDown(1))s.rightPending=false;
            if(D::BeginMenuPopup("Scene commands")){menuItems(s.viewportCommand);ImGui::EndPopup();}
            if(s.marquee.owner){
                auto& m=s.marquee;
                const auto end=ImVec2{origin.x+available.x,origin.y+available.y};
                if(context.ActiveId!=m.owner || origin.x!=m.viewport.Min.x || origin.y!=m.viewport.Min.y ||
                   end.x!=m.viewport.Max.x || end.y!=m.viewport.Max.y) m.Cancel();
                else{
                    ImGui::KeepAliveID(m.owner);
                    const auto pos=context.IO.MousePos;
                    const float dx=pos.x-m.start.x,dy=pos.y-m.start.y,threshold=E::Px(5);
                    m.dragged|=std::max(dx*dx+dy*dy,context.IO.MouseDragMaxDistanceSqr[0])>=threshold*threshold;
                    const auto rect=m.Bounds(pos);
                    if(ImGui::IsMouseReleased(0)){
                        if(!pane.pickValid){m.Cancel();}
                        else if(m.dragged){
                            std::vector<EntityRenderId> ids;
                            try{
                                if(m.Collect(*pick,pane.picks,doc,s.modelDrawRoots,rect,ids))s.SelectGroup(ids,m.operation);
                                else s.message="Could not read the visible region or its selection exceeds the 4,096-entry limit.";
                            }catch(const std::bad_alloc&){s.message="Insufficient memory to select this region.";}
                        }else if(m.pressedGuide)select(m.pressedGuide,false,false,m.operation);
                        else if(pane.snapshot)if(auto pixel=pane.snapshot->ReadbackPixelAt({m.start.x,m.start.y})){
                            auto code=pick->ReadPixel(int(pixel->x),int(pixel->y));
                            if(code && *code==EntityPickTable::InvalidPixel){
                                if(m.operation==SelectionOp::Replace)select(0);
                            }else if(code)if(auto id=pane.picks.Decode(*code))if(auto live=doc.Scene().RenderData().Resolve(*id)){
                                const auto child=doc.IdentifyModelChild(*id);
                                const std::uint64_t uuid=_Entity{*live,&doc.Scene()}.GetUUID();
                                select(child?child->root:uuid,false,false,m.operation);
                            }
                        }
                        m.Cancel();
                    }else if(!ImGui::IsMouseDown(0))m.Cancel();
                    else if(m.dragged){
                        auto* list=ImGui::GetWindowDrawList();
                        list->PushClipRect(origin,end,true);
                        list->AddRectFilled(rect.Min,rect.Max,IM_COL32(68,147,226,48));
                        list->AddRect(rect.Min,rect.Max,IM_COL32(112,184,255,230),0,0,E::Px(1));
                        list->PopClipRect();
                    }
                }
            }
            if(pane.focused && shortcuts && !s.dragging && !s.marquee.owner && !context.IO.WantTextInput &&
                !ImGui::IsAnyItemActive() && context.IO.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A,false)){
                std::vector<EntityRenderId> eligible;
                for(const auto& e:doc.Entities()){
                    if(!e.visibility.enabled || !(e.visibility.layers & doc.ViewSettings().visibleLayers))continue;
                    if((e.mesh && e.mesh->pickable) || e.model || (e.light && display.lightIcons))
                        if(auto id=doc.Resolve(e.id))eligible.push_back(*id);
                }
                s.SelectGroup(eligible,SelectionOp::Replace);
            }
            const bool clicked=ImGui::IsMouseClicked(0)||ImGui::IsMouseClicked(1)||ImGui::IsMouseClicked(2);
            if(pane.hovered && clicked)s.MarkViewportActive();
            if(!owned && !pane.focused && (clicked||ImGui::IsAnyItemActive()||ImGui::GetIO().WantTextInput))s.viewportActive=false;
            }
            auto& draw=*ImGui::GetWindowDrawList();
            ImVec2 edge=origin,end{origin.x+available.x,origin.y+available.y};
            if(clipToPanel){
                edge.x=std::max(edge.x,pane.panelOrigin.x);edge.y=std::max(edge.y,pane.panelOrigin.y);
                end.x=std::max(edge.x,std::min(end.x,pane.panelOrigin.x+panelSize.x));
                end.y=std::max(edge.y,std::min(end.y,pane.panelOrigin.y+panelSize.y));
            }
            auto scale=UI::CurrentViewportFramebufferScale();
            const float sx=scale?scale->X:1.f,sy=scale?scale->Y:1.f,dpi=ImGui::GetWindowViewport()->DpiScale;
            const ImVec2 a{std::ceil(edge.x*sx)/sx,std::ceil(edge.y*sy)/sy};
            const ImVec2 b{std::floor(end.x*sx)/sx,std::floor(end.y*sy)/sy};
            auto ring=[&](float width,ImU32 color){
                const float px=std::max(1.f,std::round(width*dpi));
                const float x=std::min(px/sx,(b.x-a.x)*.5f),y=std::min(px/sy,(b.y-a.y)*.5f);
                draw.PrimReserve(24,16);draw.PrimRect(a,{b.x,a.y+y},color);draw.PrimRect({a.x,b.y-y},b,color);
                draw.PrimRect({a.x,a.y+y},{a.x+x,b.y-y},color);draw.PrimRect({b.x-x,a.y+y},{b.x,b.y-y},color);
            };
            draw.PushClipRect(edge,end,true);
            if(slot==s.activeView && (s.openViews!=1 || s.viewportActive))ring(2,D::Accent);
            else ring(1,pane.hovered?D::Gold:D::Line);
            draw.PopClipRect();drawList.ChannelsMerge();
            if(clipToPanel)ImGui::PopClipRect();
        }else{
            if(hasArea)ImGui::Dummy(panelSize);
            if(slot==s.activeView && !hasArea){s.viewportActive=false;s.HideGizmo();}
        }
        // Opening a document needs no pick or image coordinates. Include the
        // fitted view's margins even while its render target is being resized.
        const ImRect panel{panelStart,{panelStart.x+panelSize.x,panelStart.y+panelSize.y}};
        if(editing && hasArea && !popup && !pane.overlayHovered &&
           ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
           ImGui::IsMouseHoveringRect(panel.Min,panel.Max)){
            if(!context.DragDropActive && ImGui::IsMouseReleased(0) && ImGui::IsMouseDragPastThreshold(0))
                releasedOnView=true;
            if(s.content.SceneDragActive() && ImGui::BeginDragDropTargetCustom(panel,ImGui::GetID("##SceneDrop"))){
                sceneTarget=true;
                auto scene=s.content.AcceptSceneDrop(s.message);
                ImGui::EndDragDropTarget();
                if(!scene.empty()){
                    OpeningTrace::Mark("scene-drop",slot);
                    Request({doc.Project().file,{},std::move(scene)});
                }
            }
        }
        ImGui::End();
        if(!locked && !keep)s.pendingClose|=1u<<slot;
        };
        const bool nested=layout.layout!=0 || layout.openViews!=1;
        bool hostVisible=true;
        if(nested){
            hostVisible=ImGui::Begin("Viewport",nullptr,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
            const auto id=ImGui::GetID("SceneViewsDock");
            if(hostVisible && layout.maximized<0){
                const auto area=ImGui::GetContentRegionAvail();
                if(layout.rebuildDocks || !ImGui::DockBuilderGetNode(id)){
                    ImGui::DockBuilderRemoveNode(id);
                    ImGui::DockBuilderAddNode(id,ImGuiDockNodeFlags_DockSpace);
                    ImGui::DockBuilderSetNodeSize(id,{std::max(1.f,area.x),std::max(1.f,area.y)});
                    unsigned count=std::popcount(layout.openViews);ImGuiID left=id,right=id,bl=id,br=id;
                    if(count>=2)ImGui::DockBuilderSplitNode(id,ImGuiDir_Left,.5f,&left,&right);
                    if(count==3)ImGui::DockBuilderSplitNode(right,ImGuiDir_Up,.5f,&right,&bl);
                    if(count>=4){ImGui::DockBuilderSplitNode(left,ImGuiDir_Up,.5f,&left,&bl);ImGui::DockBuilderSplitNode(right,ImGuiDir_Up,.5f,&right,&br);}
                    const std::array nodes{left,right,bl,br};unsigned n=0;
                    for(unsigned i=0;i<4;++i)if(layout.openViews&(1u<<i))ImGui::DockBuilderDockWindow(viewTitles[i],nodes[n++]);
                    ImGui::DockBuilderFinish(id);layout.rebuildDocks=false;
                }
                if(layout.dockNewSlot>=0){
                    const auto child=std::exchange(layout.dockNewSlot,-1);
                    auto* node=ImGui::DockBuilderGetNode(layout.dockBeside);
                    if(!node || !node->IsLeafNode())node=ImGui::DockBuilderGetCentralNode(id);
                    if(node){ImGui::DockBuilderDockWindow(viewTitles[child],node->ID);ImGui::DockBuilderFinish(id);}
                }
                if(!layout.openViews && !locked && ImGui::Button("Open New Viewport"))layout.requestedLayout=0;
                ImGui::DockSpace(id);
            }else ImGui::DockSpace(id,{},ImGuiDockNodeFlags_KeepAliveOnly);
            ImGui::End();
        }
        for(unsigned i=0;i<4;++i)if(layout.openViews&(1u<<i)){
            const bool hidden=layout.maximized>=0 ? layout.maximized!=int(i) :
                !hostVisible && (!session || session->Pane(i).dockNode);
            if (hidden) {
                if (!preview) {
                    auto& pane=session->Pane(i);
                    pane.visible=pane.hovered=pane.focused=false;
                }
                continue;
            }
            drawPane(i);
        }
        if (!preview) {
            auto& s=*session;
            if(s.openViews && !s.Pane(s.activeView).visible && !s.Captured() && !s.pilot){
                for(unsigned i=0;i<4;++i)if((s.openViews&(1u<<i)) && s.Pane(i).visible){
                    s.activeView=s.routeView=i;if(s.Pane(i).focused)break;
                }
            }
            if(s.openViews){
                auto& active=s.Pane(s.activeView);s.viewportFocused=active.focused;s.viewportHovered=active.hovered;
                m_ViewportBounds[0]=active.bounds[0];m_ViewportBounds[1]=active.bounds[1];
            }else s.viewportFocused=s.viewportHovered=false;
        }
        if(display.properties)DrawProperties();
        const bool submitWorld=display.world;
        if (submitWorld && ImGui::Begin("World Settings",&display.world)) {
            if (preview) {
                ImGui::BeginDisabled();
                DrawOpeningSettings(panelDoc);
                ImGui::EndDisabled();
            }
            else DrawWorldSettings(editing);
        }
        if(submitWorld)ImGui::End();

        if (!preview && !sceneTarget && session->content.SceneDragActive() && ImGui::IsMouseReleased(0))
            session->message="Drop the scene inside the Viewport, clear of its controls.";
        const bool submitContent=display.content && !display.bottomCollapsed;
        if(submitContent && ImGui::Begin("Content Browser",&display.content)){
            if (preview) {
                ImGui::BeginDisabled();
                if (session) {
                    std::string unused;
                    auto selected=session->selected;
                    session->content.DrawTabs(false,selected,unused,false,true);
                } else {
                    D::Header("Project Assets",pendingDescriptor ? pendingDescriptor->name.c_str() : "",D::Icon::Folder);
                    if (pendingDescriptor) {
                        const auto scene=SceneLabel(pendingDescriptor->startupScene);
                        E::ReadOnly("Opening scene",scene.c_str());
                    }
                    ImGui::TextDisabled("Waiting for the project library");
                }
                ImGui::EndDisabled();
            } else {
                auto& s=*session;
                auto& doc=*s.document;
                const auto previous=s.selected;
                if(auto next=s.content.DrawTabs(editing && !opening,s.selected,s.message,releasedOnView,false,sceneDoubleClick);!next.empty())
                    Request({doc.Project().file,{},std::move(next)});
                if(previous!=s.selected){
                    if(s.selected)select(s.selected);else{s.selection.Clear();s.HideGizmo();}
                }
            }
        }
        if(submitContent)ImGui::End();
        if(display.profilerOpen && !display.bottomCollapsed) {
            if(!preview && std::exchange(session->moveProfiler,false)) {
                ImGui::SetNextWindowDockID(session->profilerExpanded?0:session->restoreDock,ImGuiCond_Always);
                if(session->profilerExpanded || !session->restoreDock) {
                    auto* vp=ImGui::GetMainViewport();
                    ImGui::SetNextWindowPos(session->profilerExpanded?vp->WorkPos:session->restorePos);
                    ImGui::SetNextWindowSize(session->profilerExpanded?vp->WorkSize:session->restoreSize);
                }
                ImGui::SetNextWindowFocus();
            }
            if (ImGui::Begin("Performance Profiler",&display.profilerOpen)) {
                if (preview) ImGui::TextDisabled("Profiling paused during scene preparation");
                else if (auto& s=*session; E::DrawPerformanceProfiler(s.performance,s.profilerExpanded)) {
                    if(!s.profilerExpanded){s.restoreDock=ImGui::GetWindowDockID();s.restorePos=ImGui::GetWindowPos();s.restoreSize=ImGui::GetWindowSize();}
                    s.profilerExpanded=!s.profilerExpanded;s.moveProfiler=true;
                }
            }
            ImGui::End();
            if(!preview && !display.profilerOpen){session->performance.Stop();SaveDisplay();}
        }
        const bool submitDiagnostics=display.diagnostics && !display.bottomCollapsed;
        const bool diagnostics=submitDiagnostics && ImGui::Begin("Diagnostics",&display.diagnostics);
        if (!preview) session->diagnosticsVisible=diagnostics;
        if (diagnostics && preview) {
            D::Label(operationLabel.c_str(),D::Type::Semibold);
            ImGui::TextWrapped("%s",progress->operation.detail.c_str());
            ImGui::TextWrapped("%s",progress->operation.diagnostic.c_str());
        } else if (diagnostics) {
            auto& s=*session;
            auto& doc=*s.document;
            s.content.DrawAssetDiagnostics();
            const auto& reload = shaderReload->Read();
            if (ImGui::TreeNodeEx("Shader hot reload", ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen)) {
                if (D::Button("Reload changed shaders", D::ButtonKind::Compact)) shaderReload->Request();
                E::Tooltip("Recheck the files below, including shared GLSL includes. Retry a failed compile after saving.");
                if (ImGui::GetContentRegionAvail().x > ImGui::CalcTextSize("Reload automatically").x + ImGui::GetFrameHeight() * 2)
                    ImGui::SameLine();
                ImGui::Checkbox("Reload automatically", &shaderReload->automatic);
                if (!reload.workingDirectory.empty()) {
                    if (ImGui::Checkbox("Use source tree", &shaderReload->useWorkingDirectory)) shaderReload->Request();
                    E::Tooltip("Switch between the worktree and the staged Release or Debug shader files.");
                }
                ImGui::TextWrapped("%s", reload.message.c_str());
                if (!reload.diagnostic.empty()) {
                    if (D::Button("Copy shader error", D::ButtonKind::Compact))
                        ImGui::SetClipboardText(reload.diagnostic.c_str());
                    if (!reload.failedStage.empty() && D::Button("Copy compiled source", D::ButtonKind::Compact))
                        ImGui::SetClipboardText(reload.failedStage.c_str());
                    ImGui::TextWrapped("%s", reload.diagnostic.c_str());
                }
                ImGui::TextWrapped("%s", (shaderReload->useWorkingDirectory ? reload.workingDirectory : reload.directory).c_str());
                ImGui::TextWrapped("Live files   %s", reload.sources.c_str());
                ImGui::TextWrapped("%s", reload.driver.c_str());
                ImGui::TreePop();
            }
            if(s.openViews && ImGui::TreeNodeEx("Viewport rendering",ImGuiTreeNodeFlags_SpanAvailWidth)){
                const auto slot=s.SettingsViewport();
                if(const auto* view=ViewColor(slot);view && *view && view->IsLinearHdr()){
                    ImGui::Text("Viewport %u   Scene RGBA16F (%ux)   Resolved RGBA16F (1x)   Display RGBA8 (sRGB)",
                                slot+1,view->GetSamples());
                    const auto mode=view->InspectionMode();
                    const char* presentation=mode==HdrInspection::Off?"Production HDR":
                        mode==HdrInspection::SimulatedSdr?"SDR (Simulated)":"HDR preview";
                    ImGui::Text("%s   |   %s",presentation,ToneNames[static_cast<size_t>(view->DisplayToneMapping())]);
                    ImGui::Text("Exposure %.2f EV   |   Preview brightness %.2f%%",view->ExposureEV(),100.f*std::exp2(view->InspectionEV()));
                    ImGui::Text("Bloom  %zu RGBA16F levels   |   %.2f MiB",view->BloomLevels().size(),view->BloomStorageBytes()/1048576.);
                    if(ImGui::SmallButton("Probe viewport center")){
                        const int x=view->GetWidth()/2,y=view->GetHeight()/2;
                        auto rgb=view->Buffer(RenderTargetSurface::Resolved).ReadLinearPixel(0,x,y);
                        s.hdrProbes[slot]=rgb?std::format("Viewport {} ({}, {})  resolved linear RGB before Bloom  {:.5g}, {:.5g}, {:.5g}",
                            slot+1,x,y,(*rgb)[0],(*rgb)[1],(*rgb)[2]):rgb.error().message;
                    }
                    if(!s.hdrProbes[slot].empty())ImGui::TextUnformatted(s.hdrProbes[slot].c_str());
                    const auto samples=m_Window->Timings().Collected();
                    for(auto pass:{RenderPass::Resolve,RenderPass::BloomDownsample,RenderPass::BloomReconstruct,RenderPass::BloomCompose,RenderPass::ToneDisplay,RenderPass::Present}) {
                        auto sample=std::find_if(samples.rbegin(),samples.rend(),[&](const auto& row){return row.pass==pass && row.completed;});
                        if(sample==samples.rend())continue;
                        ImGui::Text("%s  CPU %.3f ms",pass==RenderPass::Resolve?"Resolve + display":PassLabel(pass).data(),sample->cpuNanoseconds*1.e-6);
                        if(sample->gpuNanoseconds){ImGui::SameLine();ImGui::Text("GPU %.3f ms",*sample->gpuNanoseconds*1.e-6);}
                    }
                }
                ImGui::TreePop();
            }
            if((s.openViews!=1 || s.updates!=ViewUpdates::Adaptive) && ImGui::CollapsingHeader("Scene Viewports")){
                ImGui::Text("%s  |  %u rendered  |  %u cached",updateNames[int(s.updates)],s.renderedViews,s.cachedViews);
                ImGui::TextDisabled("Scene preparations %u  |  Simulation updates %u",s.scenePreparations,s.simulationUpdates);
                for(unsigned i=0;i<4;++i)if(s.openViews&(1u<<i)){
                    const auto& pane=s.Pane(i);const auto* target=ViewColor(i);
                    const auto bytes=target?ViewTargetBytes(*target,target->GetWidth(),target->GetHeight(),target->GetSamples())+target->BloomStorageBytes():0;
                    ImGui::Text("View %u  |  %s  |  %d x %d  |  %.1f MiB",i+1,
                        !pane.visible?"Hidden":i==s.activeView?"Active":"Visible",target?target->GetWidth():0,target?target->GetHeight():0,double(bytes+pane.selectionBytes)/1048576.);
                    if(target && ImGui::IsItemHovered()){
                        const auto* pick=ViewPicking(i);
                        ImGui::SetTooltip("Framebuffer storage\nScene %llu  |  Resolve %llu  |  Picking %llu",
                            target->Buffer().StorageIdentity().registry,target->Buffer(RenderTargetSurface::Resolved).StorageIdentity().registry,
                            pick?pick->Buffer().StorageIdentity().registry:0);
                    }
                    ImGui::TextDisabled("Draws %zu  |  Triangles %zu  |  Shadow updates %zu  |  Renders %llu  |  Reuses %llu",
                        pane.draws,pane.triangles,pane.dirtyShadows,static_cast<unsigned long long>(pane.renders),static_cast<unsigned long long>(pane.reuses));
                }
                E::Tooltip("Logical color, depth, resolve, picking and selection storage. Shared scene assets and shadow pages are counted separately.");
            }
            if(!s.lightCapacityMessage.empty())ImGui::TextWrapped("%s",s.lightCapacityMessage.c_str());
            if(ImGui::CollapsingHeader("GPU memory")){
                const auto memory=GpuMemoryCharge::Usage();constexpr double MiB=1048576.;
                ImGui::Text("Allocated %.1f MiB  |  Peak %.1f MiB  |  Limit %.0f MiB",memory.live/MiB,memory.peak/MiB,memory.limit/MiB);
                constexpr std::array labels{"Material textures","Geometry","Shadows","Viewports","Thumbnails","Submission","Transfers","Environment products"};
                for(std::size_t i=0;i<labels.size();++i)ImGui::Text("%s  %.1f MiB",labels[i],memory.byKind[i]/MiB);
                if(memory.refused)ImGui::TextWrapped("Last refused allocation: %.1f MiB requested, %.1f MiB available.",memory.lastRequest/MiB,memory.lastAvailable/MiB);
                E::Tooltip("Logical engine allocations. The graphics driver also manages memory for the desktop and other applications.");
            }
            if(!s.message.empty())ImGui::TextWrapped("%s",s.message.c_str());
                if(ImGui::TreeNode("Scene lighting and filtering")){
                    E::ReadOnly("Device filtering limit",std::format("{:g}x",doc.MaximumAnisotropy()).c_str());
                    E::ReadOnly("Active filtering",std::format("{:g}x",doc.EffectiveAnisotropy()).c_str());
                    if(doc.ViewSettings().localDiffuseBounce){
                        const auto state=s.viewLighting.localDiffuse;
                        E::ReadOnly("Local diffuse bounce",state==LocalDiffuseState::Active ? "Active" :
                            state==LocalDiffuseState::Pending ? "Verifying" :
                            state==LocalDiffuseState::Fallback ? "Using scene lighting" : "Inactive");
                        if(state==LocalDiffuseState::Fallback)
                            ImGui::TextWrapped("%s",s.viewLighting.localDiffuseReason);
                    }
                    ImGui::TextWrapped("Lights in view  %zu directional / %zu local",s.viewLighting.directional,s.viewLighting.local);
                    if(ImGui::IsItemHovered())
                        ImGui::SetTooltip("Up to %zu lights contribute. Shadow capacity depends on the active view and memory budget.",MaxFrameLights);
                    ImGui::Text("Shadow owners  %u directional / %u point / %u spot",s.viewLighting.shadowDirections,s.viewLighting.shadowPoints,s.viewLighting.shadowSpots);
                    ImGui::TextDisabled("Local lights  %s",s.viewLighting.tiled?"16 x 16 tiles":"Short list");
                    ImGui::TreePop();
                }
            E::DrawPerformanceDiagnostics(s.performance);
        }
        if(submitDiagnostics)ImGui::End();
        if(previousPanels!=panels())SaveDisplay();
        if (preview) {
            if (selectInitialContentTab && !session && display.content && !display.bottomCollapsed)
                if (auto* browserWindow=ImGui::FindWindowByName("Content Browser"); browserWindow && browserWindow->DockNode) {
                    auto& bottom=*browserWindow->DockNode;
                    bottom.SelectedTabId=browserWindow->TabId;
                    if (bottom.TabBar) bottom.TabBar->NextSelectedTabId=browserWindow->TabId;
                }
            return;
        }
        auto& s=*session;
        auto& doc=*s.document;
        if(doc.TakePoseConflict()){s.message.clear();ImGui::OpenPopup("Retained simulation poses");}
        if(ImGui::BeginPopupModal("Retained simulation poses",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
            const auto working=doc.FirstWorkingPose();
            const auto* moved=working && *working?doc.Find(*working):nullptr;
            ImGui::TextWrapped("Commit or reset the simulation poses before retrying this edit.");
            if(moved){
                ImGui::Text("Moved body: %s",moved->name.c_str());
                if(D::Button("Commit this pose",D::ButtonKind::Primary)){
                    if(Accepted(doc.CommitWorkingPose(moved->id),s.message)){s.message="Working pose committed.";ImGui::CloseCurrentPopup();}
                }
                ImGui::SameLine();
            }
            if(D::Button("Reset all working poses") && Accepted(doc.ResetWorkingPose(),s.message)){
                ++s.liveRevision;
                s.message="Authored poses restored.";ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();if(D::Button("Cancel")){s.message.clear();ImGui::CloseCurrentPopup();}
            if(!s.message.empty())ImGui::TextWrapped("%s",s.message.c_str());
            ImGui::EndPopup();
        }
        auto* browserWindow=ImGui::FindWindowByName("Content Browser");
        if(restoreBottomTabs){
            for(size_t i=0;i<bottomNames.size();++i){
                auto* window=ImGui::FindWindowByName(bottomNames[i]);
                if(!display.bottomTabSelection[i] || !window || !window->Active || !window->DockNode)continue;
                auto& node=*window->DockNode;
                node.SelectedTabId=window->TabId;
                if(node.TabBar)node.TabBar->NextSelectedTabId=window->TabId;
            }
        }
        const bool browse=s.content.TakeBrowserFocus();
        const bool leavingScene=s.content.AssetWorkspaceActive() || SettingsActive();
        if(display.content && !display.bottomCollapsed && browserWindow && browserWindow->DockNode){
            auto& bottom=*browserWindow->DockNode;
            if(selectInitialContentTab || browse){
                bottom.SelectedTabId=browserWindow->TabId;
                ImGui::FocusWindow(browserWindow);
            }else if(s.bottomTabBeforeWorkspace && !leavingScene){
                bottom.SelectedTabId=s.bottomTabBeforeWorkspace;
                if(bottom.TabBar)bottom.TabBar->NextSelectedTabId=s.bottomTabBeforeWorkspace;
            }
            s.bottomTabBeforeWorkspace=leavingScene?bottom.SelectedTabId:0;
        }
        // Reappearing dock windows can gain focus during the first frame back. Return to the
        // originating authoring context before the normal independent-panel selection policy runs.
        if(leavingScene){
            auto* source=SettingsActive() && s.lastScenePanel?ImGui::FindWindowByID(s.lastScenePanel):
                s.selected?ImGui::FindWindowByName("Properties"):browserWindow;
            s.workspaceReturnPanel=source?source->ID:0;
        }else if(const auto sourceId=std::exchange(s.workspaceReturnPanel,ImGuiID{});sourceId && !browse){
            if(auto* source=ImGui::FindWindowByID(sourceId);source && source->Active)ImGui::FocusWindow(source);
        }
        if(std::exchange(s.focusOpenedScene,false)){
            ImGui::SetWindowFocus(s.PanelName(s.activeView));
            s.MarkViewportActive();
        }
        // Use the native focused panel, including child controls and dock tabs. Hover and temporary
        // popup focus do not transfer scene ownership. Let Properties finish any edit on deactivation.
        if (!leavingScene && !s.content.ImportOwnsNavigation() && context.NavWindow && !popup && context.OpenPopupStack.empty() && !context.DragDropActive &&
            !context.NavWindowingTarget && !s.pilot && GetInputManager()->PointerCapture()!=Manager::InputLayer::View) {
            const std::string_view panel=context.NavWindow->RootWindow->Name;
            if (panel==s.PanelName(s.activeView) || panel=="Viewport" || panel=="Hierarchy" || panel=="Properties") {
                s.lastScenePanel=context.NavWindow->RootWindow->ID;s.scenePanelFocused=true;
            } else if (panel=="Content Browser" || panel=="World Settings" || panel=="Performance Profiler" || panel=="Diagnostics") {
                s.lastScenePanel=context.NavWindow->RootWindow->ID;s.viewportActive=false;
                // A destination action may already have selected an asset or a newly placed entity.
                if (std::exchange(s.scenePanelFocused,false) && s.selected && s.selected==selectionAtEntry) select(0);
            }
        }
    }

    void ProjectEditorHost::DrawWorldSettings(bool editing)
    {
        auto& s=*session;
        auto& doc=*s.document;
        if (s.worldRevision!=doc.Revision()) {
            s.gravityDraft=doc.WorldGravity();s.sleepDraft=doc.WorldSleep();
            s.viewDraft=doc.ViewSettings();s.worldRevision=doc.Revision();
            s.lightingError.clear();
        }
        D::Header("Scene settings",s.sceneName.c_str(),D::Icon::Settings);
        auto requestQuality=[&](const SceneViewSettings& next){
            // Apply at the next safe boundary, including combined target and
            // shadow changes. Never overwrite an intervening document edit.
            if(next==doc.ViewSettings())return;
            s.qualityRevision=doc.Revision();
            s.pendingView=next;
        };
        if(D::WorldSection("Environment",D::Icon::Environments,true)){
            ImGui::BeginDisabled(!editing);
            D::WorldSubheading("Background");
            auto settings=doc.ViewSettings();int mode=int(settings.background);
            {E::PropertyRow row("Background type");
            if(ImGui::Combo("##background",&mode,"None\0Solid Color\0Gradient\0Skybox\0")){
                settings.background=BackgroundType(mode);Accepted(doc.SetViewSettings(settings),s.message);
            }}
            auto color=[&](const char* label,Vec3f& value){E::ColorSwatch(label,&value.x);};
            if(settings.background==BackgroundType::Solid || settings.background==BackgroundType::Gradient){
                if(settings.background==BackgroundType::Solid)color("Background color",s.viewDraft.backgroundColor);
                else {color("Top color",s.viewDraft.gradientTop);color("Bottom color",s.viewDraft.gradientBottom);}
                const bool pendingColor=settings.backgroundColor!=s.viewDraft.backgroundColor ||
                    settings.gradientTop!=s.viewDraft.gradientTop || settings.gradientBottom!=s.viewDraft.gradientBottom;
                if(pendingColor && D::Button("Apply colors",D::ButtonKind::Compact)){
                    settings.backgroundColor=s.viewDraft.backgroundColor;settings.gradientTop=s.viewDraft.gradientTop;
                    settings.gradientBottom=s.viewDraft.gradientBottom;Accepted(doc.SetViewSettings(settings),s.message);
                }
            }
            s.content.EnvironmentSettings(editing,s.message);
            ImGui::EndDisabled();
        }
        if (D::WorldSection("Rendering",D::Icon::Materials,true)) {
            if(s.openViews){
                static constexpr std::array names{"Viewport 1","Viewport 2","Viewport 3","Viewport 4"};
                static constexpr std::array activeNames{"Active (Viewport 1)","Active (Viewport 2)","Active (Viewport 3)","Active (Viewport 4)"};
                E::PropertyRow row("Target Viewport","Choose the viewport for resolution, exposure, HDR comparison, Bloom and the Diagnostics probe.");
                const auto* active=activeNames[s.activeView];
                if(ImGui::BeginCombo("##ResolutionTarget",s.resolutionTarget<0?active:names[s.resolutionTarget])){
                    if(ImGui::Selectable(active,s.resolutionTarget<0))s.resolutionTarget=-1;
                    for(unsigned i=0;i<names.size();++i)if(s.openViews&(1u<<i))
                        if(ImGui::Selectable(names[i],s.resolutionTarget==int(i)))s.resolutionTarget=int(i);
                    ImGui::EndCombo();
                }
            }
            D::WorldSubheading("Quality");
            ImGui::BeginDisabled(!editing || s.pendingView || s.sampleEdit || s.lightingEdit);
            const auto& applied=doc.ViewSettings();
            using Filter=Component::LightShadowFilter;
            {
                E::PropertyRow row("Quality Profile","Sets shadows, filtering, texture detail and MSAA. Lighting and viewport resolution stay independent.");
                struct Preset {
                    const char* name;
                    ShadowQuality shadows;
                    Filter filter;
                    TextureDetail texture;
                    unsigned samples,af;
                };
                constexpr Preset choices[]{
                    {"Performance",ShadowQuality::Low,Filter::Hard,TextureDetail::Quarter,1,1},
                    {"Low",ShadowQuality::Low,Filter::Pcf,TextureDetail::Half,2,2},
                    {"Medium",ShadowQuality::Medium,Filter::Pcf,TextureDetail::Full,4,8},
                    {"High",ShadowQuality::High,Filter::Profile,TextureDetail::Full,4,16},
                    {"Ultra",ShadowQuality::High,Filter::Profile,TextureDetail::Full,8,16}
                };
                auto match=std::ranges::find_if(choices,[&](const Preset& p){
                    return p.shadows==applied.shadows.quality && p.filter==applied.shadowFilter &&
                        p.texture==applied.textureDetail && p.samples==applied.samples && p.af==applied.anisotropy;
                });
                const bool custom=match==std::end(choices);
                if(ImGui::BeginCombo("##quality",custom?"Custom":match->name)){
                    for(const auto& p:choices){
                        const auto i=std::ranges::find(SceneViewSettings::SampleLevels,p.samples)-SceneViewSettings::SampleLevels.begin();
                        if(!s.admittedSamples[i] || p.af>s.anisotropyLimit)continue;
                        auto next=applied;
                        next.shadows.quality=p.shadows;
                        const auto plan=PlanShadowQuality(next.shadows);
                        if(!plan || plan->resolution>s.shadowMapLimit || plan->estimatedBytes>next.shadows.byteBudget)continue;
                        if(ImGui::Selectable(p.name,&p==match)){
                            next.samples=p.samples;next.anisotropy=p.af;
                            next.shadowFilter=p.filter;next.textureDetail=p.texture;
                            requestQuality(next);
                        }
                    }
                    if(ImGui::Selectable("Custom",custom) && !custom){
                        // Expose the size control at the same requested extent.
                        auto next=applied;
                        next.shadows.customResolution=PlanShadowQuality(applied.shadows)->resolution;
                        next.shadows.quality=ShadowQuality::Custom;
                        requestQuality(next);
                    }
                    ImGui::EndCombo();
                }
            }
            {
                E::PropertyRow row("Lighting Quality",applied.MixedSurface() ?
                    "Standard uses live lighting. High Fidelity requests the complete mixed lighting pair." :
                    "Balanced uses baked surface lighting. High Fidelity also uses available reflection and surface detail data. Both require a matching bake.");
                constexpr std::array modes{LightingQuality::Standard,LightingQuality::Balanced,LightingQuality::HighFidelity};
                constexpr std::array labels{"Standard","Balanced","High Fidelity"};
                const auto level=std::ranges::find(modes,applied.lightingQuality)-modes.begin();
                if(ImGui::BeginCombo("##LightingQuality",labels[level])){
                    for(size_t i=0;i<modes.size();++i)if((!applied.MixedSurface() || modes[i]!=LightingQuality::Balanced) &&
                        ImGui::Selectable(labels[i],i==level) && i!=level){
                        s.qualityRevision=doc.Revision();
                        s.lightingEdit=modes[i];
                        s.lightingError.clear();
                    }
                    ImGui::EndCombo();
                }
            }
            ImGui::EndDisabled();
            if(s.lightingEdit){
                ImGui::TextDisabled("Preparing lighting...");
                ImGui::SameLine();
                if(D::Button("Cancel##lighting",D::ButtonKind::Compact)){
                    doc.CancelLightingQuality();
                    s.lightingEdit.reset();
                }
            }
            if(applied.MixedSurface()){
                if(doc.MixedLightingPending())ImGui::TextDisabled("Mixed lighting pending. Live lighting active.");
                else if(s.lightmapFallback)ImGui::TextWrapped("Mixed lighting inactive. Live lighting active.");
                else if(s.viewLighting.mixedReflections==MixedReflectionState::Off)
                    ImGui::TextWrapped("Waiting for mixed lighting in this view.");
                else{
                    if(applied.directionalLightmap->diagnostic)ImGui::TextWrapped("Diagnostic surface data active. Partial measurements.");
                    else ImGui::TextDisabled("Mixed surface lighting active.");
                    using Mode=MixedReflectionState;
                    const char* path=nullptr;
                    switch(s.viewLighting.mixedReflections){
                        case Mode::Hybrid: path="Hybrid reflections active.";break;
                        case Mode::Queued: path="Queued exact reflections active.";break;
                        case Mode::Forward: path="Forward exact reflections active.";break;
                        case Mode::PreparingHybrid: path="Preparing hybrid reflections. Forward exact active.";break;
                        case Mode::PreparingQueue: path="Preparing the reflection queue. Forward exact active.";break;
                        case Mode::HybridFallback: path="Hybrid reflections unavailable. Forward exact active.";break;
                        case Mode::QueueFallback: path="Reflection queue unavailable. Forward exact active.";break;
                        case Mode::Off: break;
                    }
                    if(path)ImGui::TextWrapped("%s",path);
                }
            }
            if(!s.lightingError.empty())ImGui::TextWrapped("%s",s.lightingError.c_str());
            else if(s.NeedsUnlitPreview())
                ImGui::TextWrapped(applied.lightingQuality==LightingQuality::Standard ?
                    "Bake inactive. Save this draft and bake the edited scene to restore lighting." :
                    "Bake inactive. Undo the changes or select Standard to save a draft for a new bake.");
            else if(!applied.MixedSurface() && s.lightmapFallback && applied.lightingQuality!=LightingQuality::Standard)
                ImGui::TextWrapped("Surface lighting is inactive. Restore the bake or select Standard.");
            ImGui::BeginDisabled(!editing || s.pendingView || s.sampleEdit || s.lightingEdit);
            {
                E::PropertyRow row("Shadow Quality","Resolution for directional and point lights that inherit world quality.");
                int value=int(applied.shadows.quality);
                if(ImGui::Combo("##shadowTier",&value,"Low\0Medium\0High\0Custom\0")){
                    auto next=applied;
                    next.shadows.quality=ShadowQuality(value);
                    if(next.shadows.quality==ShadowQuality::Custom)
                        next.shadows.customResolution=PlanShadowQuality(applied.shadows)->resolution;
                    requestQuality(next);
                }
            }
            if(applied.shadows.quality==ShadowQuality::Custom){
                E::PropertyRow row("Shadow Size","Width and height of each cascade or cubemap face, in pixels.");
                const auto current=applied.shadows.customResolution;
                const auto label=std::format("{} × {} px",current,current);
                if(ImGui::BeginCombo("##resolution",label.c_str())){
                    constexpr std::array<unsigned,6> edges{256,512,1024,2048,4096,8192};
                    auto option=[&](unsigned edge,bool existing){
                        auto choice=applied.shadows;choice.customResolution=edge;
                        const auto plan=PlanShadowQuality(choice);
                        const bool admitted=plan && plan->estimatedBytes<=choice.byteBudget && edge<=s.shadowMapLimit;
                        if(!admitted && !existing)return;
                        ImGui::BeginDisabled(!admitted);
                        auto title=std::format("{} × {} px{}",edge,edge,admitted?"":" (unavailable)");
                        if(ImGui::Selectable(title.c_str(),edge==current) && edge!=current){
                            auto next=applied;next.shadows=choice;requestQuality(next);
                        }
                        ImGui::EndDisabled();
                    };
                    if(std::ranges::find(edges,current)==edges.end())option(current,true);
                    for(auto edge:edges)option(edge,edge==current);
                    ImGui::EndCombo();
                }
            }
            {
                E::PropertyRow row("Shadow Filter","Per Light uses authored filters. Named modes apply to all lights set to Use World. Forced filters stay independent. Contact Hardening needs a nonzero source.");
                int value=int(applied.shadowFilter);
                if(ImGui::Combo("##shadowFilter",&value,"Per Light\0PCF\0Contact Hardening\0Hard\0")){
                    auto next=applied;next.shadowFilter=Filter(value);
                    requestQuality(next);
                }
            }
            const auto requested=doc.ViewSettings().samples;
            {
                E::PropertyRow row("Anti-Aliasing","Multisample anti-aliasing for scene geometry.");
                constexpr std::array labels{"Disabled","MSAA 2x","MSAA 4x","MSAA 8x","MSAA 16x"};
                const auto index=std::ranges::find(SceneViewSettings::SampleLevels,requested)-SceneViewSettings::SampleLevels.begin();
                if(ImGui::BeginCombo("##aa",labels[index])){
                    for(size_t i=0;i<labels.size();++i)if(s.admittedSamples[i] && ImGui::Selectable(labels[i],i==index))
                        s.sampleEdit=SceneViewSettings::SampleLevels[i];
                    ImGui::EndCombo();
                }
            }
            {
                E::PropertyRow row("Texture Detail","Finest sampled mip for world-filtered textures. Source textures stay resident. Explicit samplers are preserved.");
                int detail=int(applied.textureDetail);
                if(ImGui::Combo("##textureDetail",&detail,"Full\0Half\0Quarter\0")){
                    auto next=applied;next.textureDetail=TextureDetail(detail);
                    requestQuality(next);
                }
            }
            {
                E::PropertyRow row("Anisotropy","Anisotropic filtering keeps mipmapped surfaces sharp at grazing angles.");
                constexpr std::array textureLabels{"Off (1x)","2x","4x","8x","16x"};
                auto settings=doc.ViewSettings();
                const auto level=std::ranges::find(SceneViewSettings::AnisotropyLevels,settings.anisotropy)-SceneViewSettings::AnisotropyLevels.begin();
                if(ImGui::BeginCombo("##anisotropy",textureLabels[level])){
                    for(size_t i=0;i<textureLabels.size();++i){
                        const auto value=SceneViewSettings::AnisotropyLevels[i];
                        if(value<=s.anisotropyLimit && ImGui::Selectable(textureLabels[i],settings.anisotropy==value)){
                            settings.anisotropy=value;requestQuality(settings);
                        }
                    }
                    ImGui::EndCombo();
                }
            }
            ImGui::EndDisabled();
            if(s.openViews){
                const unsigned slot=s.SettingsViewport();
                {
                    E::PropertyRow row("Render Resolution","Render size for this viewport. Saved with the Editor workspace.");
                    DrawResolutionCombo(slot);
                }
                auto* target=ViewColor(slot);
                {
                    E::PropertyRow row("Effective Resolution","Actual allocated scene dimensions in pixels.");
                    if(target && *target)ImGui::Text("%d x %d",target->GetWidth(),target->GetHeight());
                    else ImGui::TextDisabled("Waiting for viewport");
                }
                if(target && *target && target->IsLinearHdr()){
                    ImGui::PushID(int(slot));
                    D::WorldSubheading("Post Processing");
                    auto authored=doc.ViewSettings();
                    auto& bloom=authored.bloom[slot];
                    auto& draft=s.viewDraft.bloom[slot];
                    ImGui::BeginDisabled(!editing);
                    const bool cameraOwner=s.pilot && slot==s.activeView;
                    const float savedEV=cameraOwner?s.pilot->view.exposureEV:authored.exposureEV[slot];
                    ImGui::PushID(cameraOwner?"camera":"viewport");
                    // Each gesture previews retained scene color and commits one undo item on release.
                    if(s.exposureDraftSlot!=slot || s.exposureDraftFrame!=ImGui::GetFrameCount()-1)
                        s.exposureDraft=savedEV;
                    const auto gesture=DrawExposure(s.exposureDraft);
                    bool changed=false;
                    if(editing && gesture.active){
                        s.exposureDraftSlot=slot;s.exposureDraftFrame=ImGui::GetFrameCount();
                    }else if(editing && s.exposureDraft!=savedEV && gesture.finished){
                        authored.exposureEV[slot]=s.exposureDraft;changed=true;
                    }
                    auto mode=s.DisplayToneMapping(slot);
                    if(DrawToneMapping(mode) && editing){authored.toneMapping[slot]=mode;changed=true;}
                    ImGui::PopID();
                    changed|=E::Check("Bloom",bloom.enabled,"Scatter scene light around bright surfaces. Saved for this scene viewport.");
                    ImGui::BeginDisabled(!bloom.enabled);
                    {
                        E::PropertyRow row("Bloom Strength","Fraction of scene light scattered across neighboring pixels.");
                        if(DrawPostNumber("##strength",draft.strength,bloom.strength,.001f,0.f,.2f,BloomSettings{}.strength)){
                            bloom.strength=draft.strength;changed=true;
                        }
                    }
                    {
                        E::PropertyRow row("Bloom Radius","Spread of the filter at each pyramid level, in texels.");
                        if(DrawPostNumber("##radius",draft.radius,bloom.radius,.01f,.5f,1.5f,BloomSettings{}.radius)){
                            bloom.radius=draft.radius;changed=true;
                        }
                    }
                    ImGui::EndDisabled();ImGui::EndDisabled();
                    if(changed)Accepted(doc.SetViewSettings(authored),s.message);
                    D::WorldSubheading("Viewport Preview");
                    const int range=DrawDynamicRange(*target);
                    DrawPreviewBrightness(*target,range,s.previewDragStartEV,s.message);
                    ImGui::PopID();
                }
            }
            if(s.openViews){
                const auto slot=s.SettingsViewport();
                const auto& view=s.Pane(slot);
                if(!view.resolutionError.empty())ImGui::TextWrapped("%s",view.resolutionError.c_str());
            }
            const auto wanted=s.sampleEdit.value_or(requested);
            if(!m_RenderTarget || !*m_RenderTarget)
                ImGui::TextWrapped("MSAA unavailable (%ux requested).",wanted);
            else if(wanted!=m_RenderTarget->GetSamples())
                ImGui::TextWrapped("MSAA: %ux requested, %ux active",wanted,m_RenderTarget->GetSamples());
            const auto filtering=doc.ViewSettings().anisotropy;
            if(doc.EffectiveAnisotropy()!=filtering)
                ImGui::TextWrapped("Texture filtering: %ux requested, %gx active",filtering,doc.EffectiveAnisotropy());
            if(auto plan=PlanShadowQuality(doc.ViewSettings().shadows);plan && plan->resolution!=GetShadowQuality().resolution)
                ImGui::TextWrapped("Shadow resolution: %u px requested, %u px active",plan->resolution,GetShadowQuality().resolution);
            if(!s.sampleError.empty())ImGui::TextWrapped("%s",s.sampleError.c_str());
            D::WorldSubheading("Visibility");
            ImGui::BeginDisabled(!editing);
            if(NamedBits("Viewport layer filter",s.viewDraft.visibleLayers,doc.Project(),true,s.layerManager,0,"Scene-authored filter shared by scene viewports. Shows objects on any checked layer.")){
                auto value=doc.ViewSettings();value.visibleLayers=s.viewDraft.visibleLayers;Accepted(doc.SetViewSettings(value),s.message);
            }
            ImGui::EndDisabled();
            if(!s.lightCapacityMessage.empty())ImGui::TextWrapped("%s",s.lightCapacityMessage.c_str());
        }
        if (D::WorldSection("Shadows",D::Icon::Lights,false)) {
            ImGui::BeginDisabled(!editing || s.pendingView || s.sampleEdit || s.lightingEdit);
            const auto& applied=doc.ViewSettings();
            if(ImGui::TreeNodeEx("Cascade distribution",ImGuiTreeNodeFlags_SpanAvailWidth)){
                DrawCascadeDistribution(s.viewDraft.cascadeSplits,s.cascadeBoundary,s.draggedBoundary);
                if(D::Button("Reset to Default",D::ButtonKind::Compact))s.viewDraft.cascadeSplits=SceneViewSettings{}.cascadeSplits;
                if(ImGui::GetContentRegionAvail().x>ImGui::GetItemRectSize().x+E::Px(84))ImGui::SameLine();
                if(D::Button("Apply",D::ButtonKind::Primary)){
                    auto next=applied;next.cascadeSplits=s.viewDraft.cascadeSplits;
                    if(!E::CameraCascadeSplits(next.cascadeSplits,.1,1000,.1,1000))
                        s.message="Keep the four boundaries in increasing order between 0.1 and 1000 m.";
                    else Accepted(doc.SetViewSettings(next),s.message);
                }
                ImGui::TreePop();
            }
            ImGui::EndDisabled();
            if(ImGui::TreeNode("Runtime information##Shadows")){
                E::ReadOnly("Effective profile",ShadowQualityLabel(GetShadowQuality().effective).data());
                E::ReadOnly("Directional and Point depth",std::format("{:.1f} MiB",s.shadowPayload/1048576.).c_str());
                auto allocation=[&](unsigned kind,const char* label,const char* units){
                    const auto width=s.sampledShadowSizes[kind];
                    const auto summary=width?std::format("{} px {} · {}",width,units,s.sampledShadowSizes[kind]?"in use":"inactive"):
                        std::string("No active shadow map");
                    E::ReadOnly(label,summary.c_str());
                };
                allocation(0,"Directional","per cascade");allocation(1,"Point","per face");allocation(2,"Spot","per map");
                if(s.openViews && s.Pane(s.activeView).snapshot){
                    const auto& lens=s.Pane(s.activeView).snapshot->Description();
                    if(auto splits=E::CameraCascadeSplits(applied.cascadeSplits,.1,1000,lens.nearPlane,lens.farPlane)){
                        ImGui::TextUnformatted("Active camera coverage");
                        ImGui::Text("%.2f to %.2f m",lens.nearPlane,lens.farPlane);
                        for(size_t i=0;i<splits->size();++i)
                            ImGui::Text("C%zu   %.2f m – %.2f m",i+1,i?(*splits)[i-1]:lens.nearPlane,(*splits)[i]);
                    }
                }
                ImGui::TreePop();
            }
        }
        if (D::WorldSection("Physics World",D::Icon::Physics,false)) {
        E::ReadOnly("Physics backend",PhysicsBackendName(doc.Scene().GetPhysicsBackend()).data());
        const auto step=doc.Scene().GetPhysicsStep().count();
        E::ReadOnly("Fixed time step",std::format("{:.3f} ms ({:.0f} Hz)",step*1000.,1./step).c_str());
        if(auto* system=doc.Scene().GetPhysicsSystem();system && system->GetPhysicsWorld()) {
            if(auto solver=system->GetPhysicsWorld()->ReadJoltSettings()) {
                if(ImGui::TreeNode("World solver defaults")) {
                    if(s.solverRevision!=doc.Revision()){s.solverDraft=ProjectSolverDefaults::Read(*solver);s.solverRevision=doc.Revision();}
                    ImGui::BeginDisabled(!editing);
                    E::Number("Velocity iterations",s.solverDraft.velocitySteps,1.f,nullptr,E::Numeric::Closed(2,255));
                    E::Number("Position iterations",s.solverDraft.positionSteps,1.f,"Zero disables position correction.",E::Numeric::Closed(0,255));
                    E::Number("Collision substeps",s.solverDraft.collisionSteps,1.f,nullptr,E::Numeric::Closed(1,16));
                    ImGui::Checkbox("Allow sleeping",&s.solverDraft.allowSleeping);
                    if(D::Button("Apply solver defaults"))Accepted(doc.SetSolverDefaults(s.solverDraft),s.message);
                    ImGui::EndDisabled();ImGui::TreePop();
                }
            }
        }
        if(D::Button("Manage Collision Layers...",D::ButtonKind::Compact))s.layerManager.request=false;
        ImGui::BeginDisabled(!editing);
        E::XYZ("Gravity (m/s²)",&s.gravityDraft.x,0,.05f);
        E::Number("Sleep velocity (m/s)",s.sleepDraft.pointVelocityThreshold,.001f);
        E::Number("Time before sleep (s)",s.sleepDraft.timeBeforeSleep,.01f);
        if (D::Button("Apply world settings")) Accepted(doc.SetWorld(s.gravityDraft,s.sleepDraft),s.message);
        ImGui::EndDisabled();
        }
        if(D::WorldSection("Display",D::Icon::Display,false))DrawDisplay();
    }

    void ProjectEditorHost::DrawPlacementSettings()
    {
        auto& p=placement;
        bool changed=false;
        D::Subheading("Transform snapping");
        auto increment=[&](const char* label,bool& enabled,int& choice,const auto& values,const char* unit){
            E::PropertyRow row(label);
            changed|=ImGui::Checkbox("##enabled",&enabled);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1);
            char value[32];ImFormatString(value,sizeof(value),"%g%s",values[choice],unit);
            if(ImGui::BeginCombo("##step",value)){
                for(int i=0;i<int(values.size());++i){
                    ImFormatString(value,sizeof(value),"%g%s",values[i],unit);
                    if(ImGui::Selectable(value,choice==i)){choice=i;changed=true;}
                }
                ImGui::EndCombo();
            }
        };
        increment("Translation grid",p.grid,p.gridStep,p.gridSteps," m");
        {E::PropertyRow row("Grid mode",nullptr,E::Px(168));int mode=p.relative?1:0;
            if(ImGui::Combo("##mode",&mode,"Absolute world grid\0Relative increment\0")){p.relative=mode==1;changed=true;}}
        increment("Rotation",p.rotation,p.rotationStep,p.rotationSteps," deg");
        increment("Scale factor",p.scale,p.scaleStep,p.scaleSteps,"");
        ImGui::Separator();D::Subheading("Placement");
        changed|=E::Check("Snap to surface",p.surface);
        changed|=E::Check("Align to normal",p.align);
        {E::PropertyRow row("Surface offset");changed|=ImGui::DragFloat("##offset",&p.offset,.01f,-1000.f,1000.f,"%.2f m",ImGuiSliderFlags_AlwaysClamp);}
        {E::PropertyRow row("Targets",nullptr,E::Px(145));changed|=ImGui::Combo("##targets",&p.targets,"Visible geometry\0Collider bounds\0Both\0");}
        changed|=E::Check("Avoid collision",p.avoid);
        if(changed)SaveDisplay();
    }

    void ProjectEditorHost::SaveDisplay()
    {
        const auto temp=preferences/("display-"+FormatId(NewId())+".tmp");
        std::ofstream out(temp,std::ios::trunc);
        out<<1<<' '<<display.vsync<<' '<<display.limit<<' '<<display.overlay<<' '<<display.profilerOpen<<'\n'
           <<display.lightIcons<<' '<<display.cameraIcons<<' '<<display.selectedBounds<<' '<<display.allBounds<<' '
           <<display.transform<<' '<<(display.colliderMode!=0)<<' '<<display.iconSize<<'\n'
           <<display.colliderMode<<' '<<display.pivotMode<<'\n'
           <<placement.grid<<' '<<placement.rotation<<' '<<placement.scale<<' '<<placement.surface<<' '
           <<placement.avoid<<' '<<placement.relative<<' '<<placement.align<<' '<<placement.gridStep<<' '
           <<placement.rotationStep<<' '<<placement.scaleStep<<' '<<placement.targets<<' '<<placement.offset<<'\n'
           <<display.hierarchy<<' '<<display.properties<<' '<<display.world<<' '<<display.content<<' '
           <<display.diagnostics<<' '<<display.legacyTheme<<' '<<display.bottomCollapsed;
        for(auto tab:display.bottomTabSelection)out<<' '<<tab;
        out<<' '<<display.numpadCameraShortcuts<<'\n';out.close();
        std::error_code error;
        if(out)fs::rename(temp,preferences/"display.txt",error);
        if(!out || error){fs::remove(temp,error);if(session)session->message="Could not save the display preference.";}
    }
    void ProjectEditorHost::DrawDisplay()
    {
        auto& s=*session;
        bool changed=false;
        if(ImGui::Checkbox("VSync",&display.vsync)){
            changed=true;
            if(SDL_GL_SetSwapInterval(display.vsync?1:0)!=0)s.message=std::string("VSync request: ")+SDL_GetError();
            SaveDisplay();
        }
        if(!changed && m_Pacing.interval!=int(display.vsync))
            E::ReadOnly("Active swap interval",std::to_string(m_Pacing.interval).c_str(),"The display uses a different interval than requested.");
        {
            E::PropertyRow row("Frame Rate Limit","The manual limiter runs only when the actual swap interval is zero.");
            constexpr std::array<unsigned,7> caps{0,30,60,120,144,165,240};
            constexpr std::array labels{"Unlimited FPS","30 FPS","60 FPS","120 FPS","144 FPS","165 FPS","240 FPS"};
            const auto selected=std::ranges::find(caps,display.limit);
            if(ImGui::BeginCombo("##cap",selected!=caps.end()?labels[selected-caps.begin()]:"Custom")){
                for(size_t i=0;i<caps.size();++i)if(ImGui::Selectable(labels[i],caps[i]==display.limit)){
                    changed=true;display.limit=caps[i];SetManualFrameRateLimit(display.limit);SaveDisplay();
                }
                ImGui::EndCombo();
            }
        }
        const auto limit=GetManualFrameRateLimit();
        const double wait=m_Pacing.measureWait?m_Pacing.waitMs:-1.;
        E::ReadOnly("Manual limiter",changed?"Updating":E::ManualLimiterStatus(limit,m_Pacing.interval,m_Pacing.limiter,wait),
            "The limiter waits only when a frame finishes early. No wait means the frame already used the available time.");
        if(!changed && limit && m_Pacing.interval!=0)
            ImGui::TextWrapped("VSync controls pacing. Turn it off to use the %u FPS limit.",limit);
        if(ImGui::TreeNode("Runtime information##Display")){
            E::ReadOnly("Swap interval",std::to_string(m_Pacing.interval).c_str());
            if(!changed && m_Pacing.limiter && wait>=0.)
                E::ReadOnly("Last limiter wait",std::format("{:.2f} ms",wait).c_str());
            ImGui::TreePop();
        }
        {
            E::PropertyRow row("Performance Overlay");
            if(ImGui::Combo("##overlay",&display.overlay,"Off\0Basic\0Detailed\0"))SaveDisplay();
        }
        ImGui::Checkbox("Construction grid",&s.showGrid);
        ImGui::Checkbox("Inspection lighting",&s.inspection);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Lights unlit authored scenes in the Edit viewport only.");
    }

    bool ProjectEditorHost::SettingsActive() const
    {
        return openAppearance || (session && (session->layerManager.open || session->layerManager.request.has_value()));
    }

    void ProjectEditorHost::DrawSettingsWorkspace()
    {
        const bool preferencesPage=openAppearance;
        const auto* vp=ImGui::GetMainViewport();
        ImGui::SetNextWindowViewport(vp->ID);
        ImGui::SetNextWindowPos(vp->WorkPos);ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::Begin("Settings###SettingsWorkspace",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoSavedSettings);
        const bool browserOrigin=!session || showingBrowser;
        bool leave=D::Action(browserOrigin?"Project Browser":"Scene Editor",D::Icon::Back,D::ButtonKind::Compact);
        ImGui::SameLine();
        D::Label(preferencesPage?"Editor Preferences":"Project Settings",D::Type::PanelHeading);
        ImGui::Separator();
        const float width=ImGui::GetContentRegionAvail().x;
        const float nav=std::min(E::Px(205),width*.30f);
        ImGui::BeginChild("Settings navigation",{nav,0});
        if(!browserOrigin){
            D::Subheading("Project");
            if(ImGui::Selectable("Collision Layers",!preferencesPage && !session->layerManager.visibility)){
                openAppearance=false;session->layerManager.request=false;
            }
            if(ImGui::Selectable("Visibility Layers",!preferencesPage && session->layerManager.visibility)){
                openAppearance=false;session->layerManager.request=true;
            }
            ImGui::Spacing();
        }
        D::Subheading("Editor");
        if(ImGui::Selectable("Appearance",preferencesPage))openAppearance=true;
        ImGui::EndChild();ImGui::SameLine();
        ImGui::BeginChild("Settings content",{std::min(E::Px(620),ImGui::GetContentRegionAvail().x),0});
        if(openAppearance)DrawAppearance();
        else if(session){
            D::Header("Project layers",session->document->Project().name.c_str(),D::Icon::Settings);
            DrawLayerManager(session->layerManager,*session->document,session->mode==E::EditorMode::Edit && !session->pilot);
        }
        ImGui::EndChild();
        leave|=ImGui::IsKeyPressed(ImGuiKey_Escape,false) && !ImGui::IsAnyItemActive() && !ImGui::GetIO().WantTextInput &&
            !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel) && !popupInput->watching;
        if(leave){
            openAppearance=false;
            if(session){
                auto& layers=session->layerManager;
                if(layers.open)layers.drafts[layers.visibility]=LayerManager::Draft{layers.selected,layers.name,layers.error};
                layers.open=false;layers.request.reset();
            }
        }
        ImGui::End();
    }

    void ProjectEditorHost::DrawAppearance()
    {
        D::Header("Appearance","Application preferences",D::Icon::Display);
        {
            E::PropertyRow row("Theme");
            int theme=display.legacyTheme?1:0;
            if(ImGui::Combo("##theme",&theme,"Neutral dark\0Legacy slate\0")){
                display.legacyTheme=theme==1;D::SetLegacyTheme(display.legacyTheme);SaveDisplay();
            }
        }
        {
        E::PropertyRow row("UI scale","Applies to the Project Browser and Editor.");
        const auto current=std::to_string(uiScalePercent)+"%";
        if(ImGui::BeginCombo("##ui-scale",current.c_str(),ImGuiComboFlags_HeightLargest)){
            for(const int percent:D::ScalePercentages){
                const auto label=std::to_string(percent)+"%";
                const bool selected=percent==uiScalePercent;
                if(ImGui::Selectable(label.c_str(),selected) && !selected){
                    const auto temp=preferences/("ui-scale-"+FormatId(NewId())+".tmp");
                    std::ofstream out(temp,std::ios::trunc);
                    out<<percent<<'\n';out.close();
                    std::error_code error;
                    if(out)fs::rename(temp,preferences/"ui-scale.txt",error);
                    if(out && !error){uiScalePercent=percent;appearanceError.clear();}
                    else {appearanceError="The scale preference could not be saved.";fs::remove(temp,error);}
                }
                if(selected)ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        }
        ImGui::Spacing();
        ImGui::TextDisabled("Windows display scaling   %.0f%%",D::DisplayScale()*100.f);
        if(!appearanceError.empty())ImGui::TextWrapped("%s",appearanceError.c_str());

    }

    void ProjectEditorHost::ImGuiRender()
    {
        GetInputManager()->BeginUIRouting();
        E::BeginFrame();
        const bool dismiss=popupInput->TakeDismissal(*GetInputManager());
        const bool popupInputOwned=popupInput->watching && (dismiss || ImGui::IsMouseClicked(0) || ImGui::IsMouseClicked(1) || ImGui::IsMouseClicked(2));
        // ImGui trickles button transitions over frames. Two physical presses
        // can be farther apart in render time than the double-click interval.
        // Consume SDL's count only with the last press as it reaches ImGui.
        bool sceneDoubleClick=false;
        if(pendingSceneDoubleClick){
            const auto& queue=ImGui::GetCurrentContext()->InputEventsQueue;
            if(std::none_of(queue.begin(),queue.end(),[](const ImGuiInputEvent& e){
                return e.Type==ImGuiInputEventType_MouseButton && e.MouseButton.Button==ImGuiMouseButton_Left && e.MouseButton.Down;
            })){
                pendingSceneDoubleClick=false;
                sceneDoubleClick=!popupInputOwned && !confirmClose && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
            }
        }
        if ((progress || showingBrowser || confirmClose) && session) session->HideGizmo();
        if (progress) {
            const bool trial=session && session->awaitingOpeningView;
            // Use the normal menu, dock host, panels and viewport even during
            // recovery. Only the final trial is completely input-disabled.
            ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha,trial ? 1.f : .75f);
            if (trial) ImGui::BeginDisabled();
            DrawProject(true);
            if (trial) ImGui::EndDisabled();
            ImGui::PopStyleVar();
            if (trial && !progress->serviceInput) {
                const bool measured=session->openingLayoutMeasured;
                session->openingLayoutMeasured=layoutPrepared;
                bool ready=measured && session->openingViewError.empty() && !progress->replay.pending;
                bool visible = false;
                for(unsigned i=0;i<4;++i)if(session->openViews&(1u<<i)){
                    const auto& pane=session->Pane(i);
                    visible |= pane.visible;
                    if(pane.visible && (!pane.imageValid || !pane.pickValid || !pane.snapshot || pane.sizePending ||
                        !pane.completedColor || pane.completedGeneration!=pane.extentGeneration))ready=false;
                }
                // An intentionally empty workspace has no viewport to present.
                session->openingViewPresented = ready && (visible || !session->openViews);
                if (ready && !visible && session->openViews && !IsRenderingSuspended())
                    session->openingViewError = "No open viewport is visible in the saved workspace.";
            }
            const bool published=session && session->awaitingOpeningView && session->openingViewPresented;
            if (!published && !dismiss && !popupInput->watching && !confirmClose && restoreDiagnostic.empty() &&
                ImGui::IsKeyPressed(ImGuiKey_Escape, false)) cancelOpening = true;
            if(!published) DrawOpeningOverlay();
            lastLoadingFrame=Clock::now();
            if(!restoreError.empty()){
                ImGui::OpenPopup("Scene restoration");
                if(ImGui::BeginPopupModal("Scene restoration",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
                    ImGui::TextWrapped("%s",restoreError.c_str());
                    if(D::Button("Retry restoration")){restoreError.clear();ImGui::CloseCurrentPopup();}
                    ImGui::EndPopup();
                }
            }
        } else if(SettingsActive()){
            if(session && session->sceneDock)ImGui::DockSpace(session->sceneDock,{},ImGuiDockNodeFlags_KeepAliveOnly);
            DrawSettingsWorkspace();
        } else if (!session || showingBrowser) {
            if (auto open = browser.Draw(openAppearance)) Request(std::move(*open));
            if (session && !session->independentEscapeOwner && ImGui::IsKeyPressed(ImGuiKey_Escape,false)) showingBrowser = false;
        } else if(session->content.AssetWorkspaceActive()){
            if(session->sceneDock)ImGui::DockSpace(session->sceneDock,{},ImGuiDockNodeFlags_KeepAliveOnly);
            session->content.DrawAssetWorkspace(session->mode==E::EditorMode::Edit && !session->pilot);
        }
        else DrawProject(popupInputOwned,sceneDoubleClick);
        const auto sceneNameField=[&]{
            ImGui::TextDisabled("Project Assets / Scenes");
            if(ImGui::IsWindowAppearing())ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(E::Px(320));
            const bool enter=ImGui::InputTextWithHint("##Scene name","Scene name",&session->saveName,
                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
            if(ImGui::IsItemEdited())session->message.clear();
            ImGui::SameLine();ImGui::TextDisabled(".gescene");
            return enter;
        };
        if(session && std::exchange(session->saveAsRequested,false))ImGui::OpenPopup("Save Scene As");
        if(ImGui::BeginPopupModal("Save Scene As",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
            const bool enter=sceneNameField();
            if((D::Button("Save",D::ButtonKind::Primary) || enter) && Save(true))ImGui::CloseCurrentPopup();
            ImGui::SameLine();
            if(D::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape,false))ImGui::CloseCurrentPopup();
            if(!session->message.empty())ImGui::TextWrapped("%s",session->message.c_str());
            ImGui::EndPopup();
        }
        if (confirmClose) ImGui::OpenPopup("Unsaved project changes");
        if (ImGui::BeginPopupModal("Unsaved project changes",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
            if(opening && !opening->sceneUri.empty() && !quitAfterClose)
                ImGui::TextWrapped("Save changes to %s before opening %s?",session->sceneName.c_str(),SceneLabel(opening->sceneUri).c_str());
            else if(opening && opening->sandbox && !quitAfterClose)ImGui::TextUnformatted("Save changes before creating a new scene?");
            else ImGui::TextUnformatted("Save changes before leaving this project?");
            if(session->content.HasUnsavedAssets())ImGui::TextUnformatted("Save and leave also saves the open asset edits.");
            if (session->document->WorkingPosesDiffer()) ImGui::TextUnformatted("Uncommitted simulation poses will be discarded.");
            bool leave = false;
            ImGui::BeginDisabled(session->mode != E::EditorMode::Edit);
            const bool firstSave=session->document->Untitled() && session->document->Dirty();
            if(firstSave)sceneNameField();
            if (D::Button("Save and leave",D::ButtonKind::Primary))leave=Save(firstSave,true);
            ImGui::EndDisabled(); ImGui::SameLine();
            if (D::Button("Discard and leave",D::ButtonKind::Destructive)) leave = true;
            ImGui::SameLine();
            if (D::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                confirmClose=false; quitAfterClose=false;
                if(progress)cancelOpening=true;
                else {
                    if(opening && !opening->sceneUri.empty())
                        session->message="Opening "+SceneLabel(opening->sceneUri)+" cancelled. Kept "+session->sceneName+".";
                    opening.reset();
                }
                showingBrowser=false; ImGui::CloseCurrentPopup();
            } else if (leave) {
                confirmClose=false; ImGui::CloseCurrentPopup();
                if (quitAfterClose) ShutDown();
                else if (opening) BeginOpening();
                else closeRequested = true;
            }
            if (session && !session->message.empty()) ImGui::TextWrapped("%s",session->message.c_str());
            ImGui::EndPopup();
        }
        const auto origin=ImGui::GetMainViewport()->Pos;
        const auto& io=ImGui::GetIO();
        const auto* route=session && session->openViews?&session->Pane(session->Captured()?session->activeView:session->routeView):nullptr;
        const bool visible=route && route->visible && !SettingsActive() && !session->content.AssetWorkspaceActive() && !progress && !confirmClose && !showingBrowser;
        const auto* view=visible?ImGui::FindWindowByName(session->PanelName(session->Captured()?session->activeView:session->routeView)):nullptr;
        const auto& context=*ImGui::GetCurrentContext();
        const bool background=view && context.ActiveIdWindow==view && context.ActiveId==view->MoveId && !context.MovingWindow;
        const bool capture=GetInputManager()->PointerCapture()==Manager::InputLayer::View;
        // Finish authoring first so buffered edits reach the owning widget. A menu opened
        // inside a modal closes back to that modal and leaves its document draft intact.
        if(dismiss)ImGui::ClosePopupsExceptModals();
        const bool popup=ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel);
        const bool transient=popup && PopupInput::HasTransientPopup();
        popupInput->UpdateWatch(transient,GetWindow()->GetWindowID());
        const bool activeItem=!background && ImGui::IsAnyItemActive();
        if (session) {
            // NewFrame may dismiss a popup or release a widget before DrawProject sees Escape.
            // Keep the owner of that keystroke so it cannot also deselect the scene.
            session->independentEscapeOwner=popup || capture || context.DragDropActive || context.NavWindowingTarget ||
                context.NavLayer==ImGuiNavLayer_Menu || (activeItem && context.ActiveId!=session->gesture.number.fieldId && context.ActiveId!=session->marquee.owner);
        }
        const bool occupied=!capture && (activeItem || io.WantTextInput || popup || (visible && session->dragging));
        const auto* bounds=route?route->bounds:m_ViewportBounds;
        const Manager::InputRouting routing{GetWindow()->GetWindowID(),bounds[0].x-origin.x,bounds[0].y-origin.y,
            bounds[1].x-origin.x,bounds[1].y-origin.y,visible,visible && (route->focused || route->hovered),
            !visible || occupied,!visible || occupied || (io.WantCaptureKeyboard && !session->viewportFocused),transient};
        if (auto published=GetInputManager()->PublishRouting(routing);!published)
            FailRuntime({ApplicationRuntimeErrorCode::SubsystemFailure,"Input",{},"Publish viewport routing",{},"Editor input ownership could not be updated"});
        E::EndFrame();
    }

    bool ProjectEditorHost::DrawAssetProperties()
    {
        std::string scene;
        const bool editing=session->mode==E::EditorMode::Edit && !session->pilot && !opening;
        const bool visible=session->content.DrawProperties(editing,session->message,scene);
        if(!scene.empty())Request({session->document->Project().file,{},std::move(scene)});
        return visible;
    }

    void ProjectEditorHost::DrawMaterialAssignment(std::uint64_t id)
    {
        session->content.MaterialAssignment(id,session->mode==E::EditorMode::Edit,session->message);
    }

    namespace
    {
        void CountField(const char* label,std::uint32_t& value,int lower,int upper)
        {
            int next=static_cast<int>(value);
            if (E::Number(label,next,.2f,"Count",E::Numeric::Closed(lower,upper))) value=static_cast<unsigned>(next);
        }

        void GeometryFields(GeometryTemplates::Request& request)
        {
            using namespace GeometryTemplates;
            std::visit([](auto& g) {
                const auto length=[](const char* label,float& v) {
                    E::Number(label,v,.025f,"Local dimension in metres.",E::Numeric::Closed(MinimumDimension,MaximumDimension));
                };
                const auto radius=[](const char* label,float& v) {
                    E::Number(label,v,.025f,"Local radius in metres.",E::Numeric::Closed(MinimumRadius,MaximumRadius));
                };
                if constexpr (requires {g.width;}) length("Width (m)",g.width);
                if constexpr (requires {g.height;}) length("Height (m)",g.height);
                if constexpr (requires {g.depth;}) length("Depth (m)",g.depth);
                if constexpr (requires {g.radius;}) radius("Radius (m)",g.radius);
                if constexpr (requires {g.majorRadius;}) {
                    radius("Major radius (m)",g.majorRadius);radius("Minor radius (m)",g.minorRadius);
                    CountField("Major segments",g.majorSegments,3,MaximumSegments);
                    CountField("Minor segments",g.minorSegments,3,MaximumMinorSegments);
                }
                if constexpr (requires {g.cellsX;}) {
                    CountField("Cells X",g.cellsX,1,MaximumCells);CountField("Cells Z",g.cellsZ,1,MaximumCells);
                }
                if constexpr (requires {g.segments;}) CountField("Segments",g.segments,3,MaximumSegments);
                if constexpr (requires {g.rings;}) CountField("Rings",g.rings,2,MaximumRings);
                if constexpr (requires {g.heightSegments;}) CountField("Height segments",g.heightSegments,1,MaximumHeightSegments);
                if constexpr (requires {g.hemisphereRings;}) CountField("Hemisphere rings",g.hemisphereRings,1,MaximumHemisphereRings);
                auto& o=g.Options;
                Choice("Pivot",o.Pivot,"Center\0Base\0Minimum corner\0");
                Choice("Shading",o.Shading,"Primitive default\0Smooth\0Flat\0");
                ImGui::Checkbox("Generate UVs",&o.GenerateUVs);
                ImGui::BeginDisabled(!o.GenerateUVs);
                E::Number("U tiling",o.UVTiling.x,.02f,"UV repetitions.",E::Numeric::Closed(MinimumUVTiling,MaximumUVTiling));
                E::Number("V tiling",o.UVTiling.y,.02f,"UV repetitions.",E::Numeric::Closed(MinimumUVTiling,MaximumUVTiling));
                if constexpr (requires {g.UVLayout;}) Choice("UV layout",g.UVLayout,"Legacy reference\0Per face\0");
                ImGui::EndDisabled();
                Choice("Tangents",o.Tangents,"Primitive default\0Generate\0Omit\0");
            },request);
        }

        void CameraFields(Component::RenderCameraComponent& v,const Descriptor& project,LayerManager& manager)
        {
            Choice("Projection",v.projection,"Perspective\0Orthographic\0");
            if (v.projection==Component::CameraProjection::Perspective) {
                float degrees=glm::degrees(v.verticalFovRadians);
                if (E::Number("Vertical FOV (degrees)",degrees,.2f)) v.verticalFovRadians=glm::radians(degrees);
                E::Number("Vertical shift",v.shiftY,.001f,"Fraction of frame height, positive up",E::Numeric::Closed(-2.f,2.f));
            } else E::Number("Orthographic height (m)",v.orthographicHeight,.05f);
            E::Number("Near clip (m)",v.nearPlane,.01f);E::Number("Far clip (m)",v.farPlane,.1f);
            DrawExposure(v.exposureEV);
            DrawToneMapping(v.toneMapping);
            NamedBits("Visible categories",v.visibleLayers,project,true,manager);
            ImGui::Checkbox("Primary camera",&v.primary);
        }

        void BodyFields(ProjectBody& body,const Descriptor& project,bool jolt,LayerManager& manager)
        {
            auto& p=body.properties;
            auto group=[](const char* name){
                ImGui::PushFont(D::Font(D::Type::Semibold));
                const bool open=ImGui::TreeNodeEx(name,ImGuiTreeNodeFlags_DefaultOpen|ImGuiTreeNodeFlags_NoTreePushOnOpen|ImGuiTreeNodeFlags_SpanAvailWidth);
                ImGui::PopFont();return open;
            };
            const bool dynamic=p.type==Component::BodyType::Dynamic;
            if(group("Body")){
            Choice("Motion Type",p.type,"Static\0Dynamic\0Kinematic\0");
            if(dynamic){
                E::Number("Mass (kg)",p.mass,.05f,"Authored dynamic mass.",E::Numeric::Positive<float>());
                if(jolt)E::Number("Gravity Factor",p.gravityFactor,.01f,"World gravity multiplier.",E::Numeric::Closed(0.f,10.f));
            }
            }
            if(group("Dynamics")){
            E::Number("Friction",p.material.friction,.01f);E::Number("Restitution",p.material.restitution,.01f);
            if(dynamic&&jolt){
                E::Number("Linear Damping",p.linearDamping,.01f,nullptr,E::Numeric::Closed(0.f,1.f));
                E::Number("Angular Damping",p.angularDamping,.01f,nullptr,E::Numeric::Closed(0.f,1.f));
            }
            }
            if(group("Collision Filtering")){
            NamedBits("Belongs To",body.layer,project,false,manager,0,"Categories this body belongs to.");
            NamedBits("Collides With",body.mask,project,false,manager,0,"Both bodies must permit the pair. Backend motion and connection rules also apply.");
            E::Tooltip("Both bodies must allow each other’s layers. Motion and joint settings also apply.");
            }
            if((dynamic||p.type==Component::BodyType::Kinematic) && ImGui::TreeNode("Initial motion")){
                E::XYZ("Initial velocity (m/s)",&body.linearVelocity.x,0);
                E::XYZ("Initial spin (rad/s)",&body.angularVelocity.x,0);
            ImGui::TreePop();}
            if(ImGui::TreeNode("Contact resistance")){
            E::Number("Spin resistance (m)",p.material.spinResistanceLength,.001f);
            E::Number("Rolling resistance (m)",p.material.rollingResistanceLength,.001f);
            ImGui::TreePop();}
            if(dynamic && jolt && ImGui::TreeNode("Advanced dynamics")){
                ImGui::Checkbox("Continuous collision (CCD)",&p.continuousCollision);
                ImGui::Checkbox("Allow sleeping",&p.allowSleeping);
                ImGui::TreePop();
            }
            if(dynamic && jolt && ImGui::TreeNode("Solver overrides")){
                auto overrideSteps=[](const char* label,int& steps,int minimum){
                    ImGui::PushID(label);
                    {E::PropertyRow row(label,"Zero uses the world default. Jolt takes the largest request in each simulation island.",
                        ImGui::CalcTextSize("Use World Default").x+ImGui::GetFrameHeight()+2*ImGui::GetStyle().FramePadding.x);
                    int mode=steps!=0;
                    if(ImGui::Combo("##mode",&mode,"Use World Default\0Override\0"))steps=mode?minimum:0;}
                    if(steps)E::Number("Iterations",steps,1.f,nullptr,E::Numeric::Closed(minimum,255));
                    ImGui::PopID();
                };
                overrideSteps("Velocity steps",p.velocityStepsOverride,2);
                overrideSteps("Position steps",p.positionStepsOverride,1);
                ImGui::TreePop();
            }
            if(ImGui::TreeNode("Technical diagnostics")){
                ImGui::TextDisabled("Membership  0x%08X",body.layer);ImGui::TextDisabled("Mask  0x%08X",body.mask);
                ImGui::TreePop();
            }
        }

        std::optional<BoxShapeDesc> FitGeometryBox(SceneDocument& document, std::uint64_t id)
        {
            auto measured = document.Resources().Dimensions(document.Scene().GetEntityByUUID(id));
            if (!measured || measured->status != BoundsStatus::Valid) return std::nullopt;

            const auto& bounds = measured->geometry.bounds;
            BoxShapeDesc box;
            unsigned flatAxes = 0;
            for (int axis = 0; axis < 3; ++axis) {
                const double low = bounds.minimum[axis], high = bounds.maximum[axis];
                box.center[axis] = static_cast<float>((low + high) * 0.5);
                box.halfExtents[axis] = static_cast<float>((high - low) * 0.5);
                if (low == high) {
                    if (++flatAxes > 1) return std::nullopt;
                    const double scale = std::abs(double(measured->localScale[axis]));
                    if (!(scale > 0.0)) return std::nullopt;
                    // Plane/Grid face +Y and Quad faces +Z. Keep that surface on the mesh
                    // and extend the editable slab behind it. Physics applies scale once.
                    constexpr double slabHalfDepthMetres = 0.01;
                    box.halfExtents[axis] = static_cast<float>(slabHalfDepthMetres / scale);
                    box.center[axis] -= box.halfExtents[axis];
                }
            }
            if (!Math::IsFinite(box.center) || !Math::IsFinite(box.halfExtents) ||
                !glm::all(glm::greaterThan(box.halfExtents, Vec3f(0)))) return std::nullopt;
            return box;
        }

        Result<void> FitAttachedBox(SceneDocument& doc,const EntityRecord& record,ProjectBody& body)
        {
            if(record.model){
                auto source=ReadColliderSource(doc,record.id);if(!source)return std::unexpected(source.error());
                auto fit=FitCollider(*source,0,{});if(!fit)return std::unexpected(fit.error());
                body.collider=std::move(fit->shape);body.fit=fit->recipe;
            }else if(record.mesh){
                auto box=FitGeometryBox(doc,record.id);
                if(!box)return std::unexpected(Project::Error{Project::ErrorCode::Conflict,{},"Cannot fit a Box to these geometry bounds."});
                body.collider=*box;body.fit.reset();
            }
            return {};
        }

        #include "ColliderFields.inl"

        void Endpoint(const char* label,std::uint64_t& id,const SceneDocument& doc,const SceneAssembly& assembly)
        {
            E::PropertyRow row(label);
            const auto* current=doc.Find(id);
            if (!ImGui::BeginCombo("##endpoint",current ? current->name.c_str() : "Select body")) return;
            for (const auto member:assembly.members) {
                const auto* entity=doc.Find(member);
                if (!entity || !entity->body) continue;
                ImGui::PushID(static_cast<int>(member>>32));ImGui::PushID(static_cast<int>(member));
                if (ImGui::Selectable(entity->name.c_str(),id==member)) id=member;
                ImGui::PopID();ImGui::PopID();
            }
            ImGui::EndCombo();
        }

        void JointFields(SceneJoint& joint,const SceneDocument& doc,const SceneAssembly& assembly)
        {
            auto& v=joint.parameters;
            constexpr std::array names{"Distance","Ball and Socket","Hinge","Constant Velocity","Limited CV"};
            E::ReadOnly("Constraint",names[static_cast<unsigned>(v.kind)]);
            Endpoint("Body A",joint.bodyA,doc,assembly);Endpoint("Body B",joint.bodyB,doc,assembly);
            E::XYZ("Local anchor A (m)",&v.localAnchorA.x,0);E::XYZ("Local anchor B (m)",&v.localAnchorB.x,0);
            ImGui::Checkbox("Collide connected",&v.collideConnected);
            if (v.kind==JointKind::Distance) {E::Number("Target length (m)",v.targetDistance,.025f);return;}
            if (v.kind==JointKind::BallSocket) return;
            auto& a=v.angular;
            auto rotation=[](const char* label,Quat& q) {
                Vec3f angles=glm::degrees(glm::eulerAngles(q));
                if (E::XYZ(label,&angles.x,0,.25f)) q=Quat(glm::radians(angles));
            };
            rotation("Frame A (degrees)",a.localFrameA);rotation("Frame B (degrees)",a.localFrameB);
            if (v.kind==JointKind::Hinge) {
                ImGui::Checkbox("Enable hinge limits",&a.limitsEnabled);
                if (a.limitsEnabled) {E::Number("Lower limit (rad)",a.lower,.01f);E::Number("Upper limit (rad)",a.upper,.01f);}
                if (!a.motor && D::Button("Add motor")) a.motor.emplace();
            } else if (v.kind==JointKind::LimitedConstantVelocity) {
                ImGui::Checkbox("Enable CV limits",&a.limitsEnabled);
                E::Number("Half-angle U (rad)",a.halfAngleU,.01f);E::Number("Half-angle V (rad)",a.halfAngleV,.01f);
            }
        }

        void MoverFields(SceneMover& mover,const SceneDocument& doc,const SceneAssembly& assembly)
        {
            Endpoint("Platform",mover.platform,doc,assembly);Endpoint("Rider",mover.rider,doc,assembly);
            E::XYZ("Path center (m)",&mover.path.center.x,0);E::XYZ("Path direction",&mover.path.direction.x,0);
            E::Number("Amplitude (m)",mover.path.amplitude,.05f);
            E::Number("Frequency (Hz)",mover.path.frequencyHz,.001f,"Sine frequency in simulation time.",{},E::Numeric::Accept{},E::Numeric::PreciseFormat);
            E::Number("Initial phase (rad)",mover.path.phase,.01f);
        }

        void JointReadback(const SceneJoint& joint,_Scene& scene,PhysicsWorld& world)
        {
            const auto a=scene.GetBodyBinding(scene.GetEntityByUUID(joint.bodyA));
            const auto b=scene.GetBodyBinding(scene.GetEntityByUUID(joint.bodyB));
            if (!a || !b) return;
            for (std::size_t i=0;i<world.GetJointCount();++i) {
                const auto handle=world.JointAt(i);
                if (!handle) continue;
                const auto state=world.ReadJoint(*handle);
                if (!state || state->descriptor.kind!=joint.parameters.kind ||
                    state->descriptor.bodyA!=*a || state->descriptor.bodyB!=*b) continue;
                ImGui::Text("Provider error %.6g m",state->error);
                E::ReadOnly("World anchor A (m)",E::DecimalVector(state->worldAnchorA).c_str());
                E::ReadOnly("World anchor B (m)",E::DecimalVector(state->worldAnchorB).c_str());
                if (joint.parameters.kind==JointKind::Hinge) {
                    ImGui::Text("Hinge angle %.6g rad",state->angular.signedAngle);
                    if (state->descriptor.angular.motor) ImGui::Text("Motor speed %.6g rad/s",state->angular.motorSpeed);
                }
                if (joint.parameters.kind==JointKind::ConstantVelocity || joint.parameters.kind==JointKind::LimitedConstantVelocity)
                    ImGui::Text("CV U %.6g rad, V %.6g rad",state->angular.angleU,state->angular.angleV);
                return;
            }
        }

        void MoverReadback(const SceneMover& mover,_Scene& scene,PhysicsWorld& world)
        {
            const auto platform=scene.GetBodyBinding(scene.GetEntityByUUID(mover.platform));
            if (!platform) return;
            if (const auto sample=world.ReadMover(*platform)) {
                ImGui::Text("Simulation tick %llu  ·  Target error %.6g m",static_cast<unsigned long long>(sample->tick),sample->targetError);
                E::ReadOnly("Target (m)",E::DecimalVector(sample->target).c_str());
                E::ReadOnly("Platform position (m)",E::DecimalVector(sample->position).c_str());
                if (sample->slipValid) ImGui::Text("Rider slip %.6g m/s",sample->riderSlip);
            }
        }

        template<class Publish> void ApplyRow(const char* label,Publish publish,std::uint64_t& draftRevision)
        {
            ImGui::PushID(label);
            ImGui::BeginDisabled(E::Numeric::HasError());
            if (D::Button(label)) publish();
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (D::Button("Revert")) {draftRevision=0;E::Numeric::Reset();}
            ImGui::PopID();
        }
    }

    void ProjectEditorHost::ApplyQueuedImpulse()
    {
        auto& s=*session;
        auto action=std::exchange(s.pendingImpulse,std::nullopt);
        if (!action) return;
        auto& doc=*s.document;
        auto& scene=doc.Scene();
        auto* physics=scene.GetPhysicsSystem();
        if (progress || confirmClose || showingBrowser || s.dragging || s.mode!=E::EditorMode::Simulation ||
            !physics || physics->GetBackendFailure() || action->revision!=doc.Revision() || !physics->GetPhysicsWorld() ||
            action->targets.size()!=s.selection.ids.size()) {
            s.message="The scene, selection or mode changed before the impulse could be applied.";return;
        }
        auto& world=*physics->GetPhysicsWorld();
        std::vector<PhysicsImpulseCommand> commands;
        try {
            commands.reserve(action->targets.size());
            for (std::size_t i=0;i<action->targets.size();++i) {
                const auto& [identity,body]=action->targets[i];
                const auto handle=scene.RenderData().Resolve(identity);
                if (!handle || s.selection.ids[i]!=identity || scene.GetBodyBinding(_Entity{*handle,&scene})!=body) {
                    s.message="The selected body binding changed. Impulse cancelled.";return;
                }
                const auto motion=world.ReadImpulseMotion(body);
                if (!motion) {s.message=std::string(motion.error().operation);return;}
                commands.push_back(action->parameters.Command(body,*motion));
            }
            auto applied=world.ApplyImpulseBatch(commands);
            if (!applied) {s.message=std::string(applied.error().operation);return;}
            const auto& last=(*applied)->bodies.back();
            s.message=std::format("Applied to {} bodies at tick {}. Linear velocity {} m/s, angular velocity {} rad/s.",
                commands.size(),physics->GetCompletedSteps(),E::DecimalVector(last.after.linear),E::DecimalVector(last.after.angular));
        } catch (const std::bad_alloc&) {s.message="Unable to allocate the impulse command or its readback.";}
    }

    void ProjectEditorHost::DrawSimulationImpulse()
    {
        auto& s=*session;auto& doc=*s.document;auto& scene=doc.Scene();
        auto* physics=scene.GetPhysicsSystem();
        auto* world=physics && !physics->GetBackendFailure()?physics->GetPhysicsWorld():nullptr;
        if (!s.selection.ids.empty() && E::Component("Simulation impulse")) {
            ImGui::Text("%zu selected",s.selection.ids.size());
            E::DrawImpulseInputs(s.impulse);
            if (ImGui::TreeNode("Impulse options")) {E::DrawImpulseOptions(s.impulse);ImGui::TreePop();}
            const char* invalid=s.impulse.Validate();
            if (invalid) ImGui::TextWrapped("%s",invalid);
            ImGui::BeginDisabled(!world || invalid || E::Numeric::HasError() || bool(s.pendingImpulse) || s.dragging);
            if (D::Button("Apply Impulse")) {
                Session::PendingImpulse value{doc.Revision(),s.impulse};
                for (const auto id:s.selection.ids) {
                    const auto handle=scene.RenderData().Resolve(id);
                    if (!handle) break;
                    auto body=scene.GetBodyBinding(_Entity{*handle,&scene});
                    if (!body || !world->ReadImpulseMotion(*body)) break;
                    value.targets.emplace_back(id,*body);
                }
                if (value.targets.size()==s.selection.ids.size() && value.targets.size()<=PhysicsWorld::MaxImpulseBodies)
                    s.pendingImpulse=std::move(value);
                else s.message="Every selected target must have a live dynamic body.";
            }
            ImGui::EndDisabled();
        }
    }

    void ProjectEditorHost::DrawGroupProperties()
    {
        auto& s=*session;auto& doc=*s.document;auto& cache=s.group;
        const bool editing=s.mode==E::EditorMode::Edit && !s.pilot;
        if(cache.revision!=doc.Revision() || cache.members!=s.selection.sorted){
            cache.revision=doc.Revision();cache.members=s.selection.sorted;cache.common=~0u;cache.any=0;cache.mixed.fill(false);
            cache.exposureFrame=-1;
            cache.fields.clear();cache.indices.clear();cache.uuids.clear();cache.sameMaterial=cache.sameModel=true;cache.readSlot=SIZE_MAX;
            std::array<float,9> first{};bool initialized=false;
            // Use the authored records once per selection/document change, including model roots.
            for(const auto& e:doc.Entities()){
                const auto id=doc.Resolve(e.id);
                if(!id || !s.selection.Contains(*id))continue;
                unsigned present=unsigned(e.mesh.has_value()) | (unsigned(e.model.has_value())<<1) |
                    (unsigned(e.mesh || e.model)<<2) | (unsigned(e.light.has_value())<<3) |
                    (unsigned(e.camera.has_value())<<4) | (unsigned(e.body && e.body->rigidAttached)<<5) |
                    (unsigned(e.body && e.body->colliderAttached)<<6);
                cache.common&=present;cache.any|=present;
                cache.indices.push_back(size_t(&e-doc.Entities().data()));cache.uuids.push_back(e.id);
                if(e.mesh){if(!initialized)cache.material=e.mesh->material;else cache.sameMaterial&=cache.material==e.mesh->material;}
                if(e.model && initialized){const auto& root=doc.Entities()[cache.indices.front()];cache.sameModel&=root.model && root.model->asset==e.model->asset;}
                const auto rot=glm::degrees(glm::eulerAngles(e.transform.rotation));
                std::array<float,9> values{e.transform.translation.x,e.transform.translation.y,e.transform.translation.z,
                    rot.x,rot.y,rot.z,e.transform.scale.x,e.transform.scale.y,e.transform.scale.z};
                if(!initialized){first=values;initialized=true;}
                else for(size_t i=0;i<values.size();++i)cache.mixed[i]|=first[i]!=values[i];
            }
            for(size_t i=0;i<first.size();++i){
                if(cache.mixed[i] || !initialized)cache.text[i][0]=0;
                else ImFormatString(cache.text[i].data(),cache.text[i].size(),"%.2f",E::Numeric::DisplayValue(first[i]));
            }
        }
        char title[64];ImFormatString(title,sizeof(title),"%zu entities selected",s.selection.count);
        D::Header(title,"Shared components",D::Icon::Scenes);
        if(D::Section("Transform",D::Icon::Transform,true)){
            E::Tooltip("Enter commits one local axis for all selected entities.");
            if(!editing)D::Label("Authored local values",D::Type::Caption,D::Muted);
            ImGui::BeginDisabled(!editing || s.dragging);
            constexpr std::array names{"Position (m)","Rotation (degrees)","Scale"};
            constexpr std::array axes{"X","Y","Z"};
            for(int field=0;field<9;++field){
                const int axis=field%3,kind=field/3;
                if(!axis)D::Label(names[kind],D::Type::Medium);
                ImGui::PushID(field);
                {
                    constexpr ImU32 tints[]{IM_COL32(235,137,137,255),IM_COL32(142,201,149,255),IM_COL32(138,178,231,255)};
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(tints[axis]),"%s",axes[axis]);
                    ImGui::SameLine(0,E::Px(8));ImGui::SetNextItemWidth(-FLT_MIN);
                    auto& buffer=cache.text[field];
                    if(ImGui::InputTextWithHint("##axis",cache.mixed[field]?"Mixed":"",buffer.data(),buffer.size(),
                        ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_AutoSelectAll)){
                        float parsed{};
                        if(auto* error=E::Numeric::Parse(std::string_view(buffer.data()),parsed,{}))s.message=error;
                        else {
                            std::vector<EditorTransformEdit> edits;edits.reserve(s.selection.count);
                            auto& scene=doc.Scene();
                            for(auto id:s.selection.ids){
                                auto live=scene.RenderData().Resolve(id);auto value=scene.ReadEditorTransform(id);
                                if(!live || !value)break;
                                const _Entity entity{*live,&scene};const auto parent=entity.GetParent();
                                auto after=*value;
                                if(kind==0)after.translation[axis]=parsed;
                                else if(kind==2)after.scale[axis]=parsed;
                                else{
                                    auto degrees=glm::degrees(glm::eulerAngles(value->rotation));
                                    if(degrees[axis]!=parsed){degrees[axis]=parsed;after.rotation=Quat(glm::radians(degrees));}
                                }
                                edits.push_back({id,parent?scene.RenderData().Identify(parent).value_or(EntityRenderId{}):EntityRenderId{},
                                    scene.GetBodyBinding(entity).value_or(PhysicsBodyHandle{}),*value,after});
                            }
                            if(edits.size()!=s.selection.count)s.message="The Transform selection changed.";
                            else Accepted(doc.SetTransforms(edits,EditorTransformHierarchy::AuthoredLocal),s.message);
                            cache.revision=0;
                        }
                    }else if(ImGui::IsItemDeactivatedAfterEdit())cache.revision=0;
                }
                ImGui::PopID();
            }
            ImGui::EndDisabled();
        }
        if(cache.indices.empty())return;
        using B=BatchComponent;
        auto first=[&]() -> const EntityRecord& {return doc.Entities()[cache.indices.front()];};
        B component=B::Visibility;
        const auto apply=[&](auto update){
            if(!editing || s.dragging || cache.revision!=doc.Revision())return;
            auto retained=s.SelectedIds();
            if(Accepted(doc.EditComponents(cache.uuids,component,update),s.message))s.RestoreGroup(retained);
        };
        auto field=[&](const char* name,auto get,double units=1.)->Session::GroupInspector::Field&{
            const auto key=ImGui::GetID(name);
            auto [it,inserted]=cache.fields.try_emplace(key);auto& f=it->second;
            if(inserted){
                const auto original=get(first());
                f.value=static_cast<double>(original)*units;
                for(auto index:cache.indices){
                    const auto value=get(doc.Entities()[index]);
                    f.mixed|=value!=original;
                    if constexpr(std::same_as<std::remove_cvref_t<decltype(value)>,std::uint32_t>)
                        f.differingBits|=value^original;
                }
                if(!f.mixed)ImFormatString(f.text.data(),f.text.size(),"%.6g",f.value);
            }return f;
        };
        auto set=[&](auto get,auto value,bool validateEmitter=false){
            apply([&](EntityRecord& e)->Result<void>{
                using T=std::remove_cvref_t<decltype(get(e))>;
                get(e)=static_cast<T>(value);
                if(validateEmitter)if(const char* reason=E::ValidateLight(*e.light))
                    return std::unexpected(Project::Error{Project::ErrorCode::InvalidDocument,doc.Project().file,reason});
                return {};
            });
        };
        auto check=[&](const char* label,auto get){
            auto& f=field(label,get);bool value=bool(f.value);ImGui::PushItemFlag(ImGuiItemFlags_MixedValue,f.mixed);
            if(ImGui::Checkbox(label,&value))set(get,f.mixed?true:value);ImGui::PopItemFlag();
        };
        auto number=[&](const char* label,auto get,double units=1.,bool validateEmitter=false){
            auto& f=field(label,get,units);E::PropertyRow row(label,"Enter applies this field to the entire selection.");
            if(ImGui::InputTextWithHint("##value",f.mixed?"Mixed":"",f.text.data(),f.text.size(),
                ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_AutoSelectAll)){
                using T=std::remove_cvref_t<decltype(get(first()))>;
                if constexpr(std::integral<T>){int value{};if(auto reason=E::Numeric::Parse(std::string_view(f.text.data()),value,{}))s.message=reason;else set(get,value);}
                else{float value{};if(auto reason=E::Numeric::Parse(std::string_view(f.text.data()),value,{}))s.message=reason;else set(get,value/units,validateEmitter);}
            }else if(ImGui::IsItemDeactivatedAfterEdit())cache.revision=0;
        };
        auto bits=[&](const char* label,auto get,bool visibility,const char* help=nullptr){
            auto& f=field(label,get);auto value=static_cast<std::uint32_t>(f.value);
            if(auto touched=NamedBits(label,value,doc.Project(),visibility,s.layerManager,f.differingBits,help))
                apply([&](EntityRecord& e)->Result<void>{auto& v=get(e);v=(v&~touched)|(value&touched);return {};});
        };
        auto choice=[&](const char* label,auto get,std::span<const char* const> names,float minimumWidth=0.f){
            auto& f=field(label,get);E::PropertyRow row(label,nullptr,minimumWidth);
            if(ImGui::BeginCombo("##choice",f.mixed?"Mixed":names[size_t(f.value)])){
                for(size_t i=0;i<names.size();++i)if(ImGui::Selectable(names[i],!f.mixed && size_t(f.value)==i))set(get,i);
                ImGui::EndCombo();
            }
        };
        ImGui::BeginDisabled(!editing || s.dragging);
        if((cache.common&1) && D::Section("Geometry",D::Icon::Geometry,false)){
            component=B::Geometry;
            const auto& kind=field("##primitive",[](const auto& e){return e.mesh->geometry.index();});
            const auto& derived=field("##variation",[](const auto& e){return e.mesh->unique || e.mesh->bakedScale!=Vec3f(1);});
            if(kind.mixed)ImGui::TextWrapped("Select primitives of the same type to edit dimensions.");
            else if(derived.mixed || derived.value)ImGui::TextWrapped("Edit custom mesh dimensions individually.");
            else{
                const auto request=first().mesh->geometry;
                std::visit([&](const auto& shape){
                    using S=std::decay_t<decltype(shape)>;
                    auto dimension=[&](const char* label,auto member){
                        number(label,[member](auto& e)->auto&{return std::get<S>(e.mesh->geometry).*member;});
                    };
                    if constexpr(requires{shape.width;})dimension("Width (m)",&S::width);
                    if constexpr(requires{shape.height;})dimension("Height (m)",&S::height);
                    if constexpr(requires{shape.depth;})dimension("Depth (m)",&S::depth);
                    if constexpr(requires{shape.radius;})dimension("Radius (m)",&S::radius);
                    if constexpr(requires{shape.majorRadius;}){
                        dimension("Major radius (m)",&S::majorRadius);dimension("Minor radius (m)",&S::minorRadius);
                    }
                    if(ImGui::TreeNode("Mesh settings")){
                        if constexpr(requires{shape.cellsX;}){dimension("Cells X",&S::cellsX);dimension("Cells Z",&S::cellsZ);}
                        if constexpr(requires{shape.segments;})dimension("Segments",&S::segments);
                        if constexpr(requires{shape.rings;})dimension("Rings",&S::rings);
                        if constexpr(requires{shape.heightSegments;})dimension("Height segments",&S::heightSegments);
                        if constexpr(requires{shape.hemisphereRings;})dimension("Hemisphere rings",&S::hemisphereRings);
                        if constexpr(requires{shape.majorSegments;}){
                            dimension("Major segments",&S::majorSegments);dimension("Minor segments",&S::minorSegments);
                        }
                        check("Generate UVs",[](auto& e)->auto&{return std::get<S>(e.mesh->geometry).Options.GenerateUVs;});
                        number("U tiling",[](auto& e)->auto&{return std::get<S>(e.mesh->geometry).Options.UVTiling.x;});
                        number("V tiling",[](auto& e)->auto&{return std::get<S>(e.mesh->geometry).Options.UVTiling.y;});
                        ImGui::TreePop();
                    }
                },request);
            }
        }
        if((cache.common&4) && D::Section("Object Rendering",D::Icon::Display,true)){
            component=B::Visibility;
            check("Visible",[](auto& e)->auto&{return e.visibility.enabled;});
            bits("Visibility layers",[](auto& e)->auto&{return e.visibility.layers;},true);
        }
        if((cache.common&1) && D::Section("Mesh Renderer",D::Icon::Geometry,false)){
                component=B::Renderer;
                check("Cast shadows",[](auto& e)->auto&{return e.mesh->castShadows;});
                check("Receive shadows",[](auto& e)->auto&{return e.mesh->receiveShadows;});
                check("Pickable",[](auto& e)->auto&{return e.mesh->pickable;});
        }
        if((cache.common&3) && D::Section("Materials",D::Icon::Materials,true)){
            if(cache.common&1){
                component=B::Material;
                SceneAssetRef mixed{0,"Mixed"};
                if(auto mat=s.content.PickMaterial("Material",cache.sameMaterial?cache.material:mixed))
                    apply([&](EntityRecord& e)->Result<void>{e.mesh->material=*mat;return {};});
            }else if((cache.common&2) && cache.sameModel){
                const auto* slots=doc.ModelBinding(first().id);
                if(slots)ImGui::TextDisabled("%zu assignments per instance",slots->draws.size());
                ImGui::BeginDisabled(!editing);
                if(D::Action("Edit instance materials",D::Icon::Materials))s.content.OpenInstanceMaterials(cache.uuids);
                ImGui::EndDisabled();
            }else if(cache.common&2)ImGui::TextWrapped("Select instances of one model to edit material slots.");
        }
        if((cache.common&32) && D::Section("Rigid Body",D::Icon::Physics,false)){
            component=B::Body;
            const auto motion=[](auto& e)->auto&{return e.body->properties.type;};
            constexpr const char* types[]{"Static","Dynamic","Kinematic"};choice("Motion type",motion,types);
            const auto& type=field("Motion type",motion);
            const bool dynamic=!type.mixed && int(type.value)==int(Component::BodyType::Dynamic);
            const bool jolt=doc.Scene().GetPhysicsBackend()==PhysicsBackend::Jolt;
            if(dynamic){
                number("Mass (kg)",[](auto& e)->auto&{return e.body->properties.mass;});
                if(jolt){number("Gravity factor",[](auto& e)->auto&{return e.body->properties.gravityFactor;});
                number("Linear damping",[](auto& e)->auto&{return e.body->properties.linearDamping;});
                number("Angular damping",[](auto& e)->auto&{return e.body->properties.angularDamping;});}
            }
            number("Friction",[](auto& e)->auto&{return e.body->properties.material.friction;});
            number("Restitution",[](auto& e)->auto&{return e.body->properties.material.restitution;});
            bits("Belongs To",[](auto& e)->auto&{return e.body->layer;},false,"Categories these bodies belong to.");
            bits("Collides With",[](auto& e)->auto&{return e.body->mask;},false,"Both bodies must allow the pair. Backend motion and connection rules also apply.");
            if(ImGui::TreeNode("Advanced body settings")){
                if(dynamic && jolt){check("Allow sleeping",[](auto& e)->auto&{return e.body->properties.allowSleeping;});
                    check("Continuous collision (CCD)",[](auto& e)->auto&{return e.body->properties.continuousCollision;});
                    auto steps=[&](const char* label,auto get,int minimum){
                        auto& f=field(label,get);E::PropertyRow row(label,"World Default selects zero. An override applies to each selected body.",
                            ImGui::CalcTextSize("Use World Default").x+ImGui::GetFrameHeight()+2*ImGui::GetStyle().FramePadding.x);
                        if(ImGui::BeginCombo("##mode",f.mixed?"Mixed":f.value?"Override":"Use World Default")){
                            if(ImGui::Selectable("Use World Default"))set(get,0);
                            if(ImGui::Selectable("Override"))set(get,minimum);
                            ImGui::EndCombo();
                        }
                    };
                    steps("Velocity solver",[](auto& e)->auto&{return e.body->properties.velocityStepsOverride;},2);
                    steps("Position solver",[](auto& e)->auto&{return e.body->properties.positionStepsOverride;},1);
                    if(auto& f=field("Velocity solver",[](auto& e)->auto&{return e.body->properties.velocityStepsOverride;});!f.mixed&&f.value)number("Velocity iterations",[](auto& e)->auto&{return e.body->properties.velocityStepsOverride;});
                    if(auto& f=field("Position solver",[](auto& e)->auto&{return e.body->properties.positionStepsOverride;});!f.mixed&&f.value)number("Position iterations",[](auto& e)->auto&{return e.body->properties.positionStepsOverride;});
                }
                number("Spin resistance (m)",[](auto& e)->auto&{return e.body->properties.material.spinResistanceLength;});
                number("Rolling resistance (m)",[](auto& e)->auto&{return e.body->properties.material.rollingResistanceLength;});
                if(!type.mixed && int(type.value)!=int(Component::BodyType::Static) && ImGui::TreeNode("Initial motion")){
                    for(int a=0;a<3;++a){const char* axes[]={"X","Y","Z"};
                        number(std::format("Velocity {} (m/s)",axes[a]).c_str(),[a](auto& e)->auto&{return e.body->linearVelocity[a];});
                        number(std::format("Spin {} (rad/s)",axes[a]).c_str(),[a](auto& e)->auto&{return e.body->angularVelocity[a];});
                    }ImGui::TreePop();
                }
                ImGui::TreePop();
            }
        }
        if((cache.common&64) && D::Section("Collider",D::Icon::Geometry,false)){
            component=B::Collider;
            auto& kind=field("##ColliderKind",[](const auto& e){return e.body->collider.index();});
            if(kind.mixed)ImGui::TextWrapped("Select matching collider shapes to edit dimensions.");
            else if(std::holds_alternative<BoxShapeDesc>(first().body->collider)){
                D::Label("Box half-extents (m)",D::Type::Medium);
                for(int a=0;a<3;++a)number(std::array{"Width","Height","Depth"}[a],[a](auto& e)->auto&{return std::get<BoxShapeDesc>(e.body->collider).halfExtents[a];});
                if(ImGui::TreeNode("Local center (m)")){
                    for(int a=0;a<3;++a)number(std::array{"X","Y","Z"}[a],[a](auto& e)->auto&{return std::get<BoxShapeDesc>(e.body->collider).center[a];});
                    ImGui::TreePop();}
            }else if(std::holds_alternative<SphereShapeDesc>(first().body->collider))
                number("Radius (m)",[](auto& e)->auto&{return std::get<SphereShapeDesc>(e.body->collider).radius;});
            else if(std::holds_alternative<CapsuleShapeDesc>(first().body->collider)){
                number("Radius (m)",[](auto& e)->auto&{return std::get<CapsuleShapeDesc>(e.body->collider).radius;});
                number("Half length (m)",[](auto& e)->auto&{return std::get<CapsuleShapeDesc>(e.body->collider).halfLength;});
            }else ImGui::TextWrapped("Convex hull vertices require individual inspection.");
        }
        if((cache.common&8) && D::Section("Light",D::Icon::Lights,false)){
            component=B::Light;
            check("Light enabled",[](auto& e)->auto&{return e.lightEnabled;});
            number("Intensity",[](auto& e)->auto&{return e.light->intensity;});
            for(int a=0;a<3;++a)number(std::array{"Linear red","Linear green","Linear blue"}[a],[a](auto& e)->auto&{return e.light->color[a];});
            check("Cast Shadow",[](auto& e)->auto&{return e.light->castShadows;});
            const auto& kind=field("##LightKind",[](const auto& e){return int(e.light->kind);});
            if(!kind.mixed){
                const bool directional=first().light->kind==Component::RenderLightKind::Directional;
                constexpr const char* qualities[]{"World","Low","Medium","High"};
                constexpr const char* spotQualities[]{"Authored","Low","Medium","High"};
                const auto quality=[](auto& e)->auto&{return e.light->shadow.quality;};
                if(first().light->kind==Component::RenderLightKind::Spot)choice("Shadow Quality",quality,spotQualities);
                else choice("Shadow Quality",quality,qualities);
                const auto& setting=field("##filterChoice",[](const auto& e){return FilterChoice(e.light->shadow);});
                int index=setting.mixed?-1:int(setting.value);
                if(FilterSelector(index))apply([&](EntityRecord& e)->Result<void>{
                    SetFilterChoice(e.light->shadow,index);
                    return {};
                });
                const auto world=doc.ViewSettings().shadowFilter;
                const auto& mode=field("##shadowMode",[world](const auto& e){return int(e.light->shadow.EffectiveFilter(world));});
                E::ReadOnly("Effective filter",mode.mixed?"Mixed":ShadowFilterNames[int(mode.value)]);
                const auto effective=Component::LightShadowFilter(int(mode.value));
                if(!mode.mixed && directional && effective==Component::LightShadowFilter::ContactHardening)
                    number("Source Angle (°)",[](auto& e)->auto&{return e.light->shadow.sourceAngleDegrees;},1.,true);
                if(!mode.mixed && !directional && (effective==Component::LightShadowFilter::ContactHardening ||
                   (first().light->kind==Component::RenderLightKind::Point && effective==Component::LightShadowFilter::Pcf)))
                    number("Source Radius (m)",[](auto& e)->auto&{return e.light->shadow.sourceRadius;},1.,true);
            }
            const auto& finite=field("##finiteLights",[](const auto& e){return e.light->kind!=Component::RenderLightKind::Directional;});
            const bool punctual=!finite.mixed && finite.value;
            if(punctual){
                number("Range / cutoff (m)",[](auto& e)->auto&{return e.light->range;},1.,true);
                choice("Distance curve",[](auto& e)->auto&{return e.light->attenuation.distance;},DistanceCurveNames,FalloffChoiceWidth());
                const auto& custom=field("##customDistance",[](const auto& e){return e.light->attenuation.distance!=Component::DistanceFalloff::Current;});
                if(!custom.mixed && custom.value)
                    number("Fade start (%)",[](auto& e)->auto&{return e.light->attenuation.fadeStart;},100.);
            }
            if(!kind.mixed && first().light->kind==Component::RenderLightKind::Spot){
                number("Inner half-angle (deg)",[](auto& e)->auto&{return e.light->innerConeRadians;},180./glm::pi<double>(),true);
                number("Outer half-angle (deg)",[](auto& e)->auto&{return e.light->outerConeRadians;},180./glm::pi<double>(),true);
                choice("Angular curve",[](auto& e)->auto&{return e.light->attenuation.angular;},AngularCurveNames,FalloffChoiceWidth());
                number("Shadow resolution",[](auto& e)->auto&{return e.light->spotShadow.resolution;});
                number("Depth bias",[](auto& e)->auto&{return e.light->spotShadow.bias;});
                constexpr const char* filters[]{"Hard","PCF 3 × 3","PCF 5 × 5"};
                choice("Profile kernel",[](auto& e)->auto&{return e.light->spotShadow.pcfRadius;},filters);
            }
            if(punctual){
                const auto& custom=field("##modifiedFalloff",[](const auto& e){return e.light->attenuation!=Component::LightAttenuation{};});
                ImGui::BeginDisabled(!custom.mixed && !custom.value);
                if(D::Button("Reset Falloff to Default",D::ButtonKind::Compact))
                    apply([](EntityRecord& e)->Result<void>{e.light->attenuation={};return {};});
                ImGui::EndDisabled();
            }
        }
        if((cache.common&16) && D::Section("Camera",D::Icon::Camera,false)){
            component=B::Camera;
            const auto projection=[](auto& e)->auto&{return e.camera->projection;};constexpr const char* names[]{"Perspective","Orthographic"};
            choice("Projection",projection,names);
            if(!field("Projection",projection).mixed){
                if(first().camera->projection==Component::CameraProjection::Perspective){
                    number("Vertical FOV (deg)",[](auto& e)->auto&{return e.camera->verticalFovRadians;},180./glm::pi<double>());
                    number("Vertical shift",[](auto& e)->auto&{return e.camera->shiftY;});
                }
                else number("Height (m)",[](auto& e)->auto&{return e.camera->orthographicHeight;});
            }
            number("Near clip (m)",[](auto& e)->auto&{return e.camera->nearPlane;});
            number("Far clip (m)",[](auto& e)->auto&{return e.camera->farPlane;});
            const auto exposure=[](auto& e)->auto&{return e.camera->exposureEV;};
            auto& gain=field("Exposure",exposure);
            if(cache.exposureFrame!=ImGui::GetFrameCount()-1)cache.exposureDraft=static_cast<float>(gain.value);
            const auto gesture=DrawExposure(cache.exposureDraft,gain.mixed && cache.exposureFrame!=ImGui::GetFrameCount()-1);
            if(gesture.active)cache.exposureFrame=ImGui::GetFrameCount();
            if(gesture.finished)set(exposure,cache.exposureDraft);
            const auto tone=[](auto& e)->auto&{return e.camera->toneMapping;};
            const auto& mapping=field("Tone Mapping",tone);
            auto mode=static_cast<ToneMapping>(static_cast<int>(mapping.value));
            if(DrawToneMapping(mode,mapping.mixed))set(tone,mode);
            bits("Camera visibility",[](auto& e)->auto&{return e.camera->visibleLayers;},true);
        }
        if(D::Button("Add / Remove Components",D::ButtonKind::Secondary,{-1,0}))ImGui::OpenPopup("Batch components");
        if(D::BeginMenuPopup("Batch components")){
            auto action=[&](const char* name,unsigned bit,B owner,auto change){
                bool remove=bool(cache.common&bit);
                if(D::MenuItem(std::format("{} {}",remove?"Remove":"Add",name).c_str(),nullptr,false,remove || !(cache.any&bit))){
                    component=owner;apply([&](EntityRecord& e)->Result<void>{return change(e,!remove);});
                }
            };
            action("Rigid Body",32,B::Binding,[](EntityRecord& e,bool add)->Result<void>{
                if(!e.body){e.body.emplace();e.body->colliderAttached=false;}
                e.body->rigidAttached=add;if(!add && !e.body->colliderAttached)e.body.reset();return {};
            });
            action("Collider",64,B::Binding,[&](EntityRecord& e,bool add)->Result<void>{
                if(!e.body){e.body.emplace();e.body->rigidAttached=false;}
                e.body->colliderAttached=add;
                if(add)if(auto ok=FitAttachedBox(doc,e,*e.body);!ok)return ok;
                if(!add && !e.body->rigidAttached)e.body.reset();return {};
            });
            action("Camera",16,B::Camera,[](EntityRecord& e,bool add)->Result<void>{if(add)e.camera.emplace();else e.camera.reset();return {};});
            if(cache.common&8)action("Light",8,B::Light,[](EntityRecord& e,bool)->Result<void>{e.light.reset();return {};});
            else for(auto [label,kind]:{std::pair{"Directional Light",Component::RenderLightKind::Directional},{"Point Light",Component::RenderLightKind::Point},{"Spot Light",Component::RenderLightKind::Spot}})
                action(std::format("{} (disabled)",label).c_str(),8,B::Light,[kind](EntityRecord& e,bool)->Result<void>{
                    e.light.emplace().kind=kind;e.lightEnabled=false;return {};
                });
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();
    }

    void ProjectEditorHost::DrawProperties()
    {
        const bool visible=ImGui::Begin("Properties",&display.properties);
        if (visible && progress && (!session || !session->awaitingOpeningView)) {
            // Never dereference parked material handles or begin a property edit.
            if (session && session->selected) {
                D::Label("Current selection",D::Type::Caption,D::Muted);
                if (auto* item=session->document->Find(session->selected)) {
                    D::Label(item->name.c_str(),D::Type::Semibold);
                    E::ReadOnly("Scale",E::DecimalVector(item->transform.scale).c_str());
                }
                ImGui::TextDisabled("%zu selected",size_t(session->selection.count));
            } else D::EmptyState("Selection paused","Editing resumes when the scene is ready.",D::Icon::Settings);
            ImGui::End();
            return;
        }
        if (!visible || DrawAssetProperties()) {ImGui::End();return;}
        auto& s=*session;
        auto& doc=*s.document;
        auto& scene=doc.Scene();
        if(s.selection.count>1){
            DrawGroupProperties();
            if(s.mode!=E::EditorMode::Edit)DrawSimulationImpulse();
            ImGui::End();return;
        }
        const auto subject=s.selected;
        const auto identity=doc.Resolve(subject).value_or(EntityRenderId{});
        const auto* authored=doc.Find(subject);
        if (s.propertySubject!=subject || s.propertyIdentity!=identity || s.propertyRevision!=doc.Revision()) {
            const bool keepCone=s.coneDirty && s.propertySubject==subject && authored && authored->light && s.propertyDraft.light &&
                authored->light->kind==Component::RenderLightKind::Spot && s.propertyDraft.light->kind==authored->light->kind &&
                s.propertyDraft.light->innerConeRadians==authored->light->innerConeRadians &&
                s.propertyDraft.light->outerConeRadians==authored->light->outerConeRadians;
            s.lightPending=s.aimPending=false;s.coneDirty=keepCone;
            if(!keepCone && authored && authored->light)
                s.coneDegrees={glm::degrees(authored->light->innerConeRadians),glm::degrees(authored->light->outerConeRadians)};
            if(s.propertySubject!=subject){s.localPreview=0;s.authoredPreview.reset();s.fitTimingSubject=0;}
            if(authored && authored->body)s.hullSettings=authored->body->fit.value_or(ModelColliderFit{});
            s.propertyDraft=authored ? *authored : EntityRecord{};
            s.propertyRotation=glm::degrees(glm::eulerAngles(s.propertyDraft.transform.rotation));
            s.propertySubject=subject;s.propertyIdentity=identity;s.propertyRevision=doc.Revision();
            s.transformPending=false;s.dimensionAvailable=false;
            s.assemblyDrafts.clear();
            for (const auto& assembly:doc.Assemblies())
                if (assembly.id==subject || std::ranges::find(assembly.members,subject)!=assembly.members.end())
                    s.assemblyDrafts.push_back(assembly);
            if (authored) {
                const auto entity=scene.GetEntityByUUID(subject);
                if (authored->light) if (auto pose=E::GizmoWorldMatrix(scene,entity))
                    s.lightDirection=glm::normalize(-Vec3f((*pose)[2]));
                if (authored->mesh) {
                    const auto dims=doc.Resources().Dimensions(entity);
                    if (dims && dims->status==BoundsStatus::Valid) {s.dimensions=dims->dimensions;s.dimensionAvailable=true;}
                }
            }
            E::Numeric::Reset();
        }
        const bool editing=s.mode==E::EditorMode::Edit && !s.pilot;
        auto& draft=s.propertyDraft;
        auto& revision=s.propertyRevision;
        const auto current=[&] {return revision!=0 && revision==doc.Revision() && s.selected==subject;};
        const auto accept=[&](const auto& result) {
            if (!Accepted(result,s.message)) return false;
            revision=0;s.message.clear();return true;
        };
        ImGui::PushID(int(subject>>32));ImGui::PushID(int(subject));
        if(!subject || (!authored && s.assemblyDrafts.empty()))D::EmptyState("Nothing selected","Select an entity or asset.",D::Icon::Settings);
        if(authored){
            auto type=draft.mesh?"Geometry":draft.model?"Model instance":draft.light?"Light":draft.camera?"Camera":draft.visual?"Installed visual":"Scene entity";
            auto icon=draft.mesh?D::Icon::Geometry:draft.model?D::Icon::Models:draft.light?D::Icon::Lights:draft.camera?D::Icon::Camera:D::Icon::Scenes;
            D::Header(authored->name.c_str(),type,icon);
        }
        if(authored){
            ImGui::BeginDisabled(!editing);
            {E::PropertyRow row("Name");if(ImGui::InputText("##name",&draft.name,ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivatedAfterEdit())
                accept(doc.Rename(subject,draft.name));}
            if(current() && draft.light && !draft.mesh && !draft.model){
                if (E::Check("Enabled",draft.lightEnabled) && !accept(doc.SetLight(subject,*authored->light,draft.lightEnabled)))revision=0;
            }
            ImGui::EndDisabled();
        }
        if(current() && authored && editing){
            if(D::Action("Add Component",D::Icon::Plus,D::ButtonKind::Compact)){
                s.componentSearch.clear();ImGui::OpenPopup("Components");
            }
            ImGui::SetNextWindowSizeConstraints({E::Px(285),0},{E::Px(375),E::Px(440)});
            if(ImGui::BeginPopup("Components")){
                if(ImGui::IsWindowAppearing())ImGui::SetKeyboardFocusHere();
                ImGui::SetNextItemWidth(-1);
                ImGui::InputTextWithHint("##find","Search components",&s.componentSearch);
                bool any=false;const char* category=nullptr;
                auto item=[&](const char* name,D::Icon icon,const char* detail,auto action){
                    if(!s.componentSearch.empty()&&!ImStristr(name,nullptr,s.componentSearch.c_str(),nullptr))return;
                    if(category){D::Label(category,D::Type::Caption,D::Muted);category=nullptr;}
                    any=true;ImGui::PushID(name);
                    auto pos=ImGui::GetCursorScreenPos();auto& draw=*ImGui::GetWindowDrawList();
                    const bool choose=ImGui::Selectable("##option",false,0,{0,E::Px(43)});
                    const auto end=ImGui::GetItemRectMax();
                    D::Glyph(draw,icon,{pos.x+E::Px(14),pos.y+E::Px(21)},E::Px(20),D::Muted);
                    D::TextClipped(draw,{pos.x+E::Px(33),pos.y+E::Px(3)},end,name,D::Font(D::Type::Medium),D::Ink);
                    D::TextClipped(draw,{pos.x+E::Px(33),pos.y+E::Px(24)},end,detail,D::Font(D::Type::Caption),D::Muted);
                    ImGui::PopID();if(choose){action();ImGui::CloseCurrentPopup();}
                };
                const auto& initial=draft.body;
                if(!initial||!initial->Bound()){
                    category="Physics";
                    if(!initial||!initial->rigidAttached)item("Rigid Body",D::Icon::Physics,"Motion, mass and collision filtering",[&]{
                        auto v=initial.value_or(ProjectBody{});v.colliderAttached=initial&&initial->colliderAttached;
                        v.rigidAttached=true;accept(doc.SetBody(subject,v));
                    });
                    if(current()&&(!initial||!initial->colliderAttached))item("Collider",D::Icon::Geometry,"Independent collision geometry",[&]{
                        auto v=initial.value_or(ProjectBody{});v.rigidAttached=initial&&initial->rigidAttached;v.colliderAttached=true;
                        if(auto fit=FitAttachedBox(doc,draft,v);!fit){s.message=fit.error().detail;return;}
                        accept(doc.SetBody(subject,v));
                    });
                }
                if(current()&&!draft.light){
                    category="Lighting";
                    for(auto [name,kind]:{std::pair{"Directional Light",Component::RenderLightKind::Directional},
                        {"Point Light",Component::RenderLightKind::Point},{"Spot Light",Component::RenderLightKind::Spot}})
                        item(name,kind==Component::RenderLightKind::Point?D::Icon::Lights:kind==Component::RenderLightKind::Spot?D::Icon::Spotlight:D::Icon::Sun,
                            kind==Component::RenderLightKind::Directional?"Parallel light rays":kind==Component::RenderLightKind::Point?"Light emitted in every direction":"Light emitted inside a cone",
                            [&]{Component::RenderLightComponent v;v.kind=kind;accept(doc.SetLight(subject,v));});
                }
                if(current()&&!draft.camera){category="Camera";
                    item("Camera",D::Icon::Camera,"Scene view and projection",[&]{accept(doc.SetCamera(subject,Component::RenderCameraComponent{}));});}
                if(!any)ImGui::TextDisabled("No matching components");
                ImGui::EndPopup();
            }
        }
        if (current() && authored && E::Component("Transform")) {
            if (editing) {
                ImGui::BeginDisabled(s.dragging);
                auto& transform=draft.transform;
                bool changed=E::XYZ("Translation (m)",&transform.translation.x,0);
                if (E::XYZ("Rotation (degrees)",&s.propertyRotation.x,0,.25f)) {
                    transform.rotation=Quat(glm::radians(s.propertyRotation));changed=true;
                }
                changed|=E::XYZ("Scale",&transform.scale.x,1);
                s.transformPending|=changed;
                if (s.transformPending && ImGui::IsKeyPressed(ImGuiKey_Escape)) revision=0;
                else if (s.transformPending && !ImGui::IsAnyItemActive() && !E::Numeric::HasError()) {
                    s.transformPending=false;accept(doc.SetTransform(subject,transform));
                }
                ImGui::EndDisabled();
                if (current() && draft.body && scene.GetPhysicsTiming().totalSteps) {
                    const auto pose=scene.ReadBodyTransform(scene.GetEntityByUUID(subject));
                    if (pose && (pose->current.translation!=authored->transform.translation ||
                        std::abs(glm::dot(pose->current.rotation,authored->transform.rotation))<.9999999f) &&
                        D::Button("Use working pose as authored")) accept(doc.CommitWorkingPose(subject));
                }
            } else {
                auto live=scene.ReadEditorTransform(identity);
                if (live) {
                    if (draft.body) if (const auto pose=scene.ReadBodyTransform(scene.GetEntityByUUID(subject))) {
                        live->translation=pose->current.translation;live->rotation=pose->current.rotation;
                    }
                    E::ReadOnly("Live translation (m)",E::DecimalVector(live->translation).c_str());
                    E::ReadOnly("Live rotation (degrees)",E::DecimalVector(glm::degrees(glm::eulerAngles(live->rotation))).c_str());
                    E::ReadOnly("Live scale",E::DecimalVector(live->scale).c_str());
                }
            }
        }
        ImGui::BeginDisabled(!editing);
        if (current() && draft.mesh && D::Section("Geometry",D::Icon::Geometry,false)) {
            auto& mesh=*draft.mesh;
            E::ReadOnly("Primitive",GeometryNames[mesh.geometry.index()]);
            E::ReadOnly("Assignment",mesh.unique ? "Unique" : "Shared template");
            GeometryFields(mesh.geometry);
            ApplyRow("Regenerate geometry",[&]{accept(doc.SetGeometry(subject,mesh.geometry));},revision);
            if (current() && !mesh.unique && D::Button("Make Unique")) accept(doc.MakeGeometryUnique(subject));
            if (current() && D::Button("Bake Scale")) accept(doc.BakeScale(subject));
            if (current() && s.dimensionAvailable && ImGui::TreeNode("Object dimensions")) {
                E::Number("X (m)",s.dimensions[0],.025f);E::Number("Y (m)",s.dimensions[1],.025f);E::Number("Z (m)",s.dimensions[2],.025f);
                ApplyRow("Set dimensions",[&]{accept(doc.SetDimensions(subject,s.dimensions));},revision);
                ImGui::TreePop();
            }
        }
        if(current() && draft.model && D::Section("Model",D::Icon::Models,true))
            s.content.ModelProperties(subject,editing,s.message);
        if(current() && (draft.mesh || draft.model) && D::Section("Materials",D::Icon::Materials,true))
            DrawMaterialAssignment(subject);
        if(current() && draft.mesh && D::Section("Mesh Renderer",D::Icon::Geometry,false)){
                    auto& mesh=*draft.mesh;
                    E::Check("Cast shadows",mesh.castShadows);E::Check("Receive shadows",mesh.receiveShadows);
                    E::Check("Pickable",mesh.pickable);
                    ApplyRow("Apply renderer flags",[&]{accept(doc.SetMeshFlags(subject,mesh.castShadows,mesh.receiveShadows,mesh.pickable));},revision);
        }
        if(current() && (draft.mesh || draft.model || draft.visual) && D::Section("Object Rendering",D::Icon::Display,true)){
                if(E::Check("Visible",draft.visibility.enabled,"Object visibility. Physics participation uses the body and collider."))
                    accept(doc.SetVisibility(subject,draft.visibility));
                if(current() && (draft.mesh || draft.model) && NamedBits("Visibility layers",draft.visibility.layers,doc.Project(),true,s.layerManager,0,"Layers this object belongs to."))
                    accept(doc.SetVisibility(subject,draft.visibility));
                if(ImGui::TreeNode("Technical diagnostics")){ImGui::TextDisabled("Visibility  0x%08X",draft.visibility.layers);ImGui::TreePop();}
        }
        if (current() && draft.visual && E::Component("Installed visual"))
            E::ReadOnly("Resource",VisualNames[static_cast<unsigned>(*draft.visual)]);
        bool removeCamera=false,removeLight=false,removeRigid=false,removeCollider=false;
        auto* physics=current() ? doc.Scene().GetPhysicsSystem() : nullptr;
        auto* world=physics && !physics->GetBackendFailure() ? physics->GetPhysicsWorld() : nullptr;
        if(current() && draft.body && draft.body->rigidAttached && D::Section("Rigid Body",D::Icon::Physics,true,nullptr,editing?&removeRigid:nullptr)){
            const auto body=scene.GetBodyBinding(scene.GetEntityByUUID(subject));
            if(body && world && world->ReadEffectiveBody(*body))D::Label("Published to Physics World",D::Type::Caption,D::Muted);
            else D::Label(draft.body->colliderAttached?"Runtime binding unavailable":"Awaiting Collider",D::Type::Caption,D::Gold);
            BodyFields(*draft.body,doc.Project(),world && world->ReadJoltSettings().has_value(),s.layerManager);
            ApplyRow("Apply body",[&]{
                ProjectBody next=*draft.body;next.collider=doc.Find(subject)->body->collider;
                accept(doc.SetBody(subject,std::move(next)));
            },revision);
        }
        if(removeRigid && current()){
            auto value=*doc.Find(subject)->body;value.rigidAttached=false;accept(doc.SetBody(subject,value));
        }
        if(current() && draft.body && draft.body->colliderAttached && D::Section("Collider",D::Icon::Geometry,false,nullptr,editing?&removeCollider:nullptr)){
            if(!draft.body->rigidAttached)D::Label("Awaiting Rigid Body",D::Type::Caption,D::Gold);
            if(draft.model){
                constexpr std::array shapeNames{"Box","Sphere","Capsule","Convex hull"};
                const auto& component=*authored->body;E::ReadOnly("Shape",shapeNames[component.collider.index()]);
                auto binding=scene.GetBodyBinding(scene.GetEntityByUUID(subject));
                E::ReadOnly("Status",binding?"Published":"Authored collider");
                if(component.fit && component.fit->sourceVertices)ImGui::TextWrapped("%u source vertices   ·   %u draws",component.fit->sourceVertices,component.fit->sourceDraws);
                if(D::Action("Open Collision Editor",D::Icon::Physics,D::ButtonKind::Compact))s.content.OpenInstanceCollision(subject);
                if(D::Action("Fit to Model",D::Icon::Geometry,D::ButtonKind::Compact))s.content.OpenInstanceCollision(subject,true);
                bool show=s.localPreview==subject;
                if(ImGui::Checkbox("Show collider in scene",&show))s.localPreview=show?subject:0;
            }else {
            ImGui::BeginDisabled(s.fitJob.has_value());
            ColliderFields(draft.body->collider);
            ImGui::EndDisabled();
            const bool hull=std::holds_alternative<ConvexHullShapeDesc>(draft.body->collider);
            if(draft.mesh || draft.model){
                E::ReadOnly("Source geometry",draft.model?"Entire model":"Geometry");
                if(hull){
                    ImGui::BeginDisabled(s.fitJob.has_value());
                    auto& recipe=s.hullSettings;
                    constexpr std::array<unsigned,3> limits{24,64,128};
                    int quality=3;for(int i=0;i<3;++i)if(limits[i]==recipe.vertexLimit && recipe.tolerance==.001f)quality=i;
                    {E::PropertyRow row("Hull quality");
                     if(ImGui::Combo("##quality",&quality,"Low\0Balanced\0High\0Custom\0")){
                         if(quality<3){recipe.vertexLimit=limits[quality];recipe.tolerance=.001f;}
                         else if(std::ranges::find(limits,recipe.vertexLimit)!=limits.end())++recipe.vertexLimit;
                     }}
                    if(quality==3){
                        int limit=int(recipe.vertexLimit);if(E::Number("Vertex limit",limit,1.f,"Maximum generated vertices",E::Numeric::Closed(4,256)))recipe.vertexLimit=unsigned(limit);
                        E::Number("Tolerance (m)",recipe.tolerance,.0001f,"Requested source-to-hull tolerance in metres. The vertex limit can take precedence.",
                            E::Numeric::Closed(.000001f,1.f),E::Numeric::Accept{},E::Numeric::PreciseFormat);
                    }
                    ImGui::EndDisabled();
                    ImGui::TextWrapped("A single hull closes holes and bridges concave surfaces.");
                }
                ImGui::BeginDisabled(!editing || s.fitJob.has_value());
                if(D::Button(hull?"Generate hull from model":"Fit to Model",D::ButtonKind::Primary)){
                    auto source=ReadColliderSource(doc,subject);
                    if(!source)s.message=source.error().detail;
                    else if(hull){
                        const auto reserve=std::max<size_t>(1024*1024,source->vertices.size()*64+1024*1024);
                        auto task=std::make_shared<std::packaged_task<Result<FittedCollider>()>>(
                            [input=std::move(*source),settings=s.hullSettings]{return FitCollider(input,3,settings);});
                        s.fitJob.emplace(Session::FitJob{subject,doc.Revision(),task->get_future(),std::move(task),reserve});
                    }else{
                        auto result=FitCollider(*source,draft.body->collider.index(),{});
                        if(!result)s.message=result.error().detail;
                        else if(accept(doc.SetCollider(subject,result->shape,&result->recipe))){
                            s.localPreview=subject;s.lastFitMs=result->milliseconds;s.fitTimingSubject=subject;s.fitTimingRevision=doc.Revision();
                        }
                    }
                }
                ImGui::EndDisabled();
                if(s.fitJob){
                    D::Label("Generating hull…",D::Type::Caption);
                    if(D::Button("Cancel generation"))s.fitJob->cancelled=true;
                }
                if(const auto* stored=doc.Find(subject);stored && stored->body && stored->body->fit){
                    const auto& stats=*stored->body->fit;
                    if(stats.sourceVertices){
                        ImGui::TextWrapped("Source: %u vertices, %u triangles, %u draws",stats.sourceVertices,stats.sourceTriangles,stats.sourceDraws);
                        if(auto actual=std::get_if<ConvexHullShapeDesc>(&stored->body->collider)){
                            ImGui::TextWrapped("Generated: %zu vertices, %u faces",actual->points.size(),stats.faces);
                            if(stats.limited)ImGui::TextWrapped("Vertex limit reached before the requested tolerance.");
                        }
                        if(s.fitTimingSubject==subject && s.fitTimingRevision==doc.Revision())ImGui::Text("Last fit: %.2f ms",s.lastFitMs);
                    }
                }
            }
            bool preview=s.localPreview==subject;
            if(ImGui::Checkbox(draft.body->Bound()?"Show published collider":"Show authored collider",&preview)){
                s.localPreview=preview?subject:0;
            }
            const auto& shape=draft.body->collider;
            const auto body=scene.GetBodyBinding(scene.GetEntityByUUID(subject));
            if (const auto* box = std::get_if<BoxShapeDesc>(&shape)) {
                const Vec3f size = 2.f * box->halfExtents * glm::abs(authored->transform.scale);
                char value[96];
                std::snprintf(value, sizeof(value), "%.5g x %.5g x %.5g", size.x, size.y, size.z);
                E::ReadOnly("Scaled box size (m)", value, "Draft dimensions along the box axes after Transform scale.");
            }
            const bool canReplace=(!draft.body->Bound() || world) && (!hull || std::get<ConvexHullShapeDesc>(shape).points.size()>=4) && !s.fitJob;
            ImGui::BeginDisabled(!canReplace);
            ApplyRow("Apply collider",[&]{accept(doc.SetCollider(subject,shape));},revision);
            ImGui::EndDisabled();
            }
        }
        if(removeCollider && current()){
            auto value=*doc.Find(subject)->body;value.colliderAttached=false;accept(doc.SetBody(subject,value));
        }
        if (current()) for (auto& assembly:s.assemblyDrafts) {
            ImGui::PushID(int(assembly.id>>32));ImGui::PushID(int(assembly.id));
            if (E::Component(assembly.name.c_str(),!authored)) {
                ImGui::Text("Assembly %016llx, %zu members",static_cast<unsigned long long>(assembly.id),assembly.members.size());
                for (std::size_t i=0;i<assembly.joints.size();++i) {
                    auto& joint=assembly.joints[i];ImGui::PushID(static_cast<int>(i));
                    if (ImGui::TreeNode("Joint","Constraint %zu",i+1)) {
                        JointFields(joint,doc,assembly);if (world) JointReadback(joint,scene,*world);ImGui::TreePop();
                    }
                    auto& motor=joint.parameters.angular.motor;
                    if (joint.parameters.kind==JointKind::Hinge && motor && E::Component("Motor",false)) {
                        ImGui::Checkbox("Enabled",&motor->enabled);
                        E::Number("Target speed (rad/s)",motor->targetVelocity,.05f);
                        E::Number("Maximum torque (N m)",motor->maxTorque,.05f);
                        if(D::Button("Remove motor",D::ButtonKind::Destructive))motor.reset();
                    }
                    ImGui::PopID();
                }
                if (assembly.mover && ImGui::TreeNode("Mover")) {
                    MoverFields(*assembly.mover,doc,assembly);if (world) MoverReadback(*assembly.mover,scene,*world);ImGui::TreePop();
                }
                ApplyRow("Apply assembly",[&]{accept(doc.SetAssembly(assembly));},revision);
            }
            ImGui::PopID();ImGui::PopID();if (!current()) break;
        }
        if (current() && draft.camera && D::Section("Camera",D::Icon::Camera,true,nullptr,editing?&removeCamera:nullptr)) {
            CameraFields(*draft.camera,doc.Project(),s.layerManager);
            auto* invalid=E::ValidateCamera(*draft.camera);
            if (invalid) ImGui::TextWrapped("%s",invalid);
            ApplyRow("Apply camera",[&]{if (invalid) s.message=invalid;else accept(doc.SetCamera(subject,*draft.camera));},revision);
        }
        if(removeCamera)accept(doc.RemoveCamera(subject));
        if(current() && draft.light){
            using Kind=Component::RenderLightKind;
            auto& lamp=*draft.light;
            const char* heading=lamp.kind==Kind::Directional?"Directional Light":lamp.kind==Kind::Spot?"Spot Light":"Point Light";
            auto icon=lamp.kind==Kind::Directional?D::Icon::Sun:lamp.kind==Kind::Spot?D::Icon::Spotlight:D::Icon::Lights;
            if(D::Section(heading,icon,true,nullptr,editing?&removeLight:nullptr)){
                auto publish=[&](const Component::RenderLightComponent& value){
                    if(auto reason=E::ValidateLight(value)){s.message=reason;return false;}
                    return accept(doc.SetLight(subject,value,draft.lightEnabled));
                };
                const bool escape=ImGui::IsKeyPressed(ImGuiKey_Escape,false);
                auto& pending=s.lightPending;
                if(draft.mesh || draft.model)pending|=ImGui::Checkbox("Light enabled",&draft.lightEnabled);
                {E::PropertyRow row("Type");int kind=int(lamp.kind);
                if(ImGui::Combo("##kind",&kind,"Directional\0Point\0Spot\0")){
                    lamp.kind=Kind(kind);
                    pending=true;}}
                {E::PropertyRow row("Color","Linear RGB emitted by this light.");
                pending|=ImGui::ColorEdit3("##color",lamp.color.data(),ImGuiColorEditFlags_Float|ImGuiColorEditFlags_NoInputs);}
                pending|=E::Number("Intensity",lamp.intensity,.05f,"Linear light intensity.",E::Numeric::Nonnegative<float>());
                if(lamp.kind!=Kind::Point){
                    E::PropertyRow row("Direction","World-space emission along the Transform's local negative Z axis. Drag or Ctrl+click to edit.",E::Px(152));
                    s.aimPending|=ImGui::DragFloat3("##aim",&s.lightDirection.x,.01f,0,0,"%.2f");
                }
                if(lamp.kind!=Kind::Directional){
                    ImGui::Spacing();D::Label("Distance attenuation");
                    pending|=E::Number("Range / cutoff (m)",lamp.range,.05f,"Maximum distance from the light origin.",E::Numeric::Positive<float>());
                    pending|=FalloffChoice("Distance curve",lamp.attenuation.distance,DistanceCurveNames);
                    if(lamp.attenuation.distance==Component::DistanceFalloff::Current){
                        ImGui::PushTextWrapPos(0);
                        ImGui::TextDisabled("Fade start   %.2f m (50%%)",lamp.range*.5f);
                        ImGui::PopTextWrapPos();
                    }else{
                        float percent=lamp.attenuation.fadeStart*100.f;
                        if(E::Number("Fade start (%)",percent,.25f,"Fraction of the range before the extra fade begins.",E::Numeric::Bounds<float>{0.f,100.f,false,true})){
                            lamp.attenuation.fadeStart=percent/100.f;pending=true;
                        }
                    }
                    DrawFalloffPlot(lamp,FalloffPlot::Window);
                    if(ImGui::TreeNode("Distance response")){
                        DrawFalloffPlot(lamp,FalloffPlot::Response);
                        E::Tooltip(lamp.kind==Kind::Point?"Base gain = 80 / distance.":"Base gain = (80 / distance) × (1 − distance / range)².");
                        ImGui::TreePop();
                    }
                }
                if(lamp.kind==Kind::Spot){
                    ImGui::Spacing();D::Label("Cone attenuation");
                    s.coneDirty|=E::Number("Inner (°)",s.coneDegrees[0],.1f,"Half-angle from the light axis to full illumination.");
                    s.coneDirty|=E::Number("Outer (°)",s.coneDegrees[1],.1f,"Half-angle from the light axis to the edge of illumination and shadow projection.");
                    if(s.coneDirty){
                        auto cone=*authored->light;
                        cone.innerConeRadians=glm::radians(s.coneDegrees[0]);cone.outerConeRadians=glm::radians(s.coneDegrees[1]);
                        const auto reason=E::ValidateLight(cone);
                        if(reason)ImGui::TextWrapped("%s",reason);
                        ImGui::BeginDisabled(reason!=nullptr);
                        if(D::Button("Apply cone",D::ButtonKind::Compact) && publish(cone))s.coneDirty=false;
                        ImGui::EndDisabled();ImGui::SameLine();
                        if(D::Button("Revert",D::ButtonKind::Compact) || escape){s.coneDirty=false;revision=0;}
                    }
                    pending|=FalloffChoice("Angular curve",lamp.attenuation.angular,AngularCurveNames);
                    DrawFalloffPlot(lamp,FalloffPlot::Cone);
                }
                if(current()){
                    if(lamp.kind!=Kind::Directional){
                        ImGui::BeginDisabled(lamp.attenuation==Component::LightAttenuation{});
                        if(D::Button("Reset Falloff to Default",D::ButtonKind::Compact)){
                            auto reset=*authored->light;reset.attenuation={};
                            publish(reset);
                        }
                        ImGui::EndDisabled();
                    }
                    pending|=ImGui::Checkbox("Cast Shadow",&lamp.castShadows);
                    if(lamp.castShadows){
                        {E::PropertyRow row("Shadow Quality");int value=int(lamp.shadow.quality);
                        if(ImGui::Combo("##shadowTier",&value,lamp.kind==Kind::Spot?"Authored\0Low\0Medium\0High\0":"World\0Low\0Medium\0High\0")){
                            lamp.shadow.quality=Component::LightShadowQuality(value);pending=true;}}
                        int filterChoice=FilterChoice(lamp.shadow);
                        if(FilterSelector(filterChoice)){SetFilterChoice(lamp.shadow,filterChoice);pending=true;}
                        const auto effective=lamp.shadow.EffectiveFilter(doc.ViewSettings().shadowFilter);
                        E::ReadOnly("Effective filter",ShadowFilterNames[int(effective)]);
                        if(lamp.kind==Kind::Directional && effective==Component::LightShadowFilter::ContactHardening)
                            pending|=E::Number("Source Angle (°)",lamp.shadow.sourceAngleDegrees,.05f,"Full angular diameter of the light.",E::Numeric::Closed(0.f,20.f));
                        if(lamp.kind!=Kind::Directional && (effective==Component::LightShadowFilter::ContactHardening ||
                           (lamp.kind==Kind::Point && effective==Component::LightShadowFilter::Pcf)))
                            pending|=E::Number("Source Radius (m)",lamp.shadow.sourceRadius,.01f,"Radius of the emitting surface.",E::Numeric::Closed(0.f,100.f));
                        if(ImGui::TreeNode("Advanced##LightShadow")){
                            if(lamp.kind==Kind::Spot){
                                if(lamp.shadow.quality==Component::LightShadowQuality::World)
                                    pending|=E::Number("Map edge (px)",lamp.spotShadow.resolution,1.f,"Depth map resolution.",E::Numeric::Closed(1,8192));
                                pending|=E::Number("Depth bias",lamp.spotShadow.bias,.00001f,"Projected depth.",E::Numeric::Closed(0.f,1.f),E::Numeric::Accept{},E::Numeric::PreciseFormat);
                                if(effective==Component::LightShadowFilter::Profile || effective==Component::LightShadowFilter::Pcf){
                                    E::PropertyRow row("PCF kernel");
                                    pending|=ImGui::Combo("##pcf",&lamp.spotShadow.pcfRadius,"Single sample\0PCF 3 × 3\0PCF 5 × 5\0");
                                }
                            }
                            const auto identity=doc.Resolve(subject);
                            const auto item=std::ranges::find_if(s.shadowReadback,[&](const auto& v){return identity && v.light==*identity;});
                            if(item!=s.shadowReadback.end()){
                                E::ReadOnly("Active map",std::format("{} px",item->resolution).c_str());
                                E::ReadOnly("Submitted filter",ShadowFilterNames[int(item->filter)]);
                                E::ReadOnly("Updated this frame",std::format("{} / {}",item->updated,item->projections).c_str());
                            }else ImGui::TextDisabled("Outside the active shadow view");
                            ImGui::TreePop();
                        }
                    }
                    if(escape && (s.aimPending || pending)){s.aimPending=pending=false;revision=0;}
                    else if(!ImGui::IsAnyItemActive()){
                        if(pending){pending=false;if(!publish(lamp))revision=0;}
                        else if(s.aimPending){
                            s.aimPending=false;
                            Mat3 parent{1};
                            if(draft.parent)if(auto p=E::GizmoWorldMatrix(scene,scene.GetEntityByUUID(draft.parent)))parent=Mat3(*p);
                            const auto length=glm::length(s.lightDirection);
                            if(!Math::IsFinite(s.lightDirection) || length<1.e-6f || std::abs(glm::determinant(parent))<1.e-8f ||
                                std::abs(draft.transform.scale.z)<1.e-8f){s.message="A nonzero direction and invertible Transform are required.";revision=0;}
                            else{
                                auto t=authored->transform;
                                const auto local=glm::normalize(glm::inverse(parent)*(s.lightDirection/length));
                                const auto previous=t.rotation*Vec3f{0,0,t.scale.z<0?1.f:-1.f};
                                t.rotation=glm::normalize(glm::rotation(previous,local)*t.rotation);
                                accept(doc.SetTransform(subject,t));revision=0;
                            }
                        }
                    }
                }
            }
        }
        if(removeLight)accept(doc.RemoveLight(subject));
        ImGui::EndDisabled();
        if(!editing)DrawSimulationImpulse();
        // Provider details are available in Diagnostics.
        ImGui::PopID();ImGui::PopID();
        ImGui::End();
    }
}
