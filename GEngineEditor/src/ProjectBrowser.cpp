#include "ProjectEditorHost.h"
#include "Core/Utf8Path.h"
#include "GEngineEditorCore/EditorWidgets.h"
#include <imgui/imgui.h>
#include <algorithm>
#include <fstream>
#include <shobjidl.h>
#include <shlobj.h>
#include <wrl/client.h>
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "uuid.lib")

namespace GEngine::Editor
{
    namespace fs = std::filesystem;
    namespace
    {
        std::string Utf8(const fs::path& path)
        {
            const auto text = path.u8string();
            return {text.begin(), text.end()};
        }

    }
    namespace
    {
        std::vector<fs::path> PickFiles(PickerKind kind,bool multiple,const fs::path& folder,std::string& diagnostic)
        {
            const bool folders=kind==PickerKind::Folder;
            Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
            auto hr=CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog));
            FILEOPENDIALOGOPTIONS options{};
            if(SUCCEEDED(hr))hr=dialog->GetOptions(&options);
            if(SUCCEEDED(hr))hr=dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR |
                (folders?FOS_PICKFOLDERS:FOS_FILEMUSTEXIST) | (multiple?FOS_ALLOWMULTISELECT:0));
            const COMDLG_FILTERSPEC filter=kind==PickerKind::Texture?COMDLG_FILTERSPEC{L"PNG and JPEG images",L"*.png;*.jpg;*.jpeg"}:
                kind==PickerKind::Scene?COMDLG_FILTERSPEC{L"GEngine scene",L"*.gescene"}:
                kind==PickerKind::Model?COMDLG_FILTERSPEC{L"Static models",L"*.glb;*.gltf;*.obj;*.fbx"}:
                kind==PickerKind::Assets?COMDLG_FILTERSPEC{L"Static models, images and GEngine assets",L"*.glb;*.gltf;*.obj;*.fbx;*.png;*.jpg;*.jpeg;*.gemodel;*.gematerial;*.getexture"}:
                COMDLG_FILTERSPEC{L"GEngine project",L"*.geproject"};
            if(SUCCEEDED(hr) && !folders)hr=dialog->SetFileTypes(1,&filter);
            if(SUCCEEDED(hr) && !folder.empty()){
                Microsoft::WRL::ComPtr<IShellItem> initial;
                if(SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(),nullptr,IID_PPV_ARGS(&initial))))dialog->SetFolder(initial.Get());
            }
            if(SUCCEEDED(hr))hr=dialog->SetTitle(folders?L"Choose folder":filter.pszName);
            if(SUCCEEDED(hr))hr=dialog->Show(static_cast<HWND>(ImGui::GetMainViewport()->PlatformHandleRaw));
            if(hr==HRESULT_FROM_WIN32(ERROR_CANCELLED))return {};
            Microsoft::WRL::ComPtr<IShellItemArray> results;
            if(SUCCEEDED(hr))hr=dialog->GetResults(&results);
            DWORD count{};
            if(SUCCEEDED(hr))hr=results->GetCount(&count);
            if(count>16){diagnostic="Choose up to 16 assets per batch.";return {};}
            std::vector<fs::path> paths;
            for(DWORD i=0;i<count && SUCCEEDED(hr);++i){
                Microsoft::WRL::ComPtr<IShellItem> item;PWSTR value{};
                hr=results->GetItemAt(i,&item);
                if(SUCCEEDED(hr))hr=item->GetDisplayName(SIGDN_FILESYSPATH,&value);
                if(SUCCEEDED(hr))paths.emplace_back(value);
                CoTaskMemFree(value);
            }
            if(FAILED(hr)){diagnostic=std::format("The file picker could not open (0x{:08x}).",static_cast<unsigned>(hr));return {};}
            return paths;
        }
    }
    std::optional<fs::path> BrowsePath(PickerKind kind,std::string& message)
    {
        auto paths=PickFiles(kind,false,{},message);
        if(paths.empty())return {};
        return std::move(paths.front());
    }
    std::vector<fs::path> BrowseAssetFiles(PickerKind kind,const fs::path& folder,std::string& message){return PickFiles(kind,true,folder,message);}

    std::string BrowseScene(const fs::path& root,std::string& diagnostic)
    {
        diagnostic.clear();
        auto files=PickFiles(PickerKind::Scene,false,root/"Assets"/"Scenes",diagnostic);
        if(files.empty())return {};
        std::error_code ec;
        const auto relative=fs::relative(files.front(),root,ec).generic_u8string();
        const auto uri="project://"+std::string(relative.begin(),relative.end());
        if(!ec && uri.ends_with(".gescene") && Project::ResolveProjectUri(root,uri))return uri;
        diagnostic="Choose a .gescene file inside "+Utf8(root)+".";
        return {};
    }

    ProjectBrowser::ProjectBrowser(fs::path preferences) : recentFile(std::move(preferences) / "recent-projects.txt")
    {
        std::ranges::copy(std::string_view("My Project"),name.begin());
        PWSTR documents{};
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &documents))) {
            const auto path = Utf8(documents);
            if (path.size() < location.size()) std::ranges::copy(path, location.begin());
            CoTaskMemFree(documents);
        }
        std::error_code ec;
        if (fs::file_size(recentFile, ec) > 65536 || ec) return;
        std::ifstream input(recentFile, std::ios::binary);
        std::string line;
        while (recent.size() < 12 && std::getline(input, line)) {
            const auto path = PathFromUtf8(line);
            if (path.is_absolute() && path.extension() == ".geproject") recent.push_back(path);
        }
    }

    void ProjectBrowser::WriteRecents()
    {
        auto temp = recentFile;
        temp += "." + Project::FormatId(Project::NewId()) + ".tmp";
        std::ofstream file(temp, std::ios::binary);
        for (const auto& entry : recent) file << Utf8(entry) << '\n';
        file.close();
        std::error_code ec;
        if (file) fs::rename(temp, recentFile, ec);
        if (!file || ec) {
            diagnostic = "Could not save Recent Projects in the Editor preferences directory.";
            fs::remove(temp, ec);
        }
    }

    void ProjectBrowser::Remember(const fs::path& descriptor)
    {
        std::erase(recent, descriptor);
        recent.insert(recent.begin(), descriptor);
        if (recent.size() > 12) recent.resize(12);
        WriteRecents();
    }

    std::optional<OpenRequest> ProjectBrowser::Draw(bool& openAppearance)
    {
        namespace UI=EditorCore;
        namespace D=EditorCore::Design;
        using I=D::Icon;
        using T=D::Type;
        const auto px=UI::Px;
        const auto* vp=ImGui::GetMainViewport();
        const bool horizontal=vp->WorkSize.x<px(835);
        const bool narrow=vp->WorkSize.x<px(520);
        const float margin=px(horizontal?18.f:28.f);
        const float header=px(horizontal?58.f:70.f);
        const float rail=std::clamp(vp->WorkSize.x*.18f,px(184),px(210));
        std::optional<OpenRequest> request;
        ImGui::SetNextWindowPos(vp->WorkPos);ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
        ImGui::PushStyleColor(ImGuiCol_WindowBg,D::Window);
        ImGui::Begin("Project Browser",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
            ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoSavedSettings);
        ImGui::PopStyleColor();ImGui::PopStyleVar();
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{px(10),px(8)});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{px(8),px(5)});
        const auto selectCard=[](const char* id,bool selected,ImVec2 size){
            ImGui::PushStyleColor(ImGuiCol_Header,ImU32(0));ImGui::PushStyleColor(ImGuiCol_HeaderActive,ImU32(0));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered,ImU32(0));
            const bool hit=ImGui::Selectable(id,selected,0,size);ImGui::PopStyleColor(3);return hit;
        };
        const auto origin=ImGui::GetWindowPos();auto& head=*ImGui::GetWindowDrawList();
        auto* brand=D::Font(T::BrowserProduct);
        D::Glyph(head,I::Brand,{origin.x+margin+px(15),origin.y+header*.5f},px(31),D::Gold);
        head.AddText(brand,D::LineHeight(brand),{origin.x+margin+px(44),origin.y+(header-D::LineHeight(brand))*.5f},D::Ink,"GEngine");
        auto* detail=D::Font(T::BrowserDetail);
        const float editWidth=px(56);
        if(!narrow) {
            const float end=origin.x+vp->WorkSize.x-margin-editWidth-px(18);
            const float width=detail->CalcTextSizeA(D::LineHeight(detail),FLT_MAX,0,"Project Browser").x;
            head.AddText(detail,D::LineHeight(detail),{end-width,origin.y+(header-D::LineHeight(detail))*.5f},D::Muted,"Project Browser");
        }
        ImGui::SetCursorPos({vp->WorkSize.x-margin-editWidth,(header-px(36))*.5f});
        ImGui::PushFont(D::Font(T::BrowserLabel));
        if(D::Button("Edit",D::ButtonKind::Secondary,{editWidth,px(36)}))ImGui::OpenPopup("Browser edit");
        if(D::BeginMenuPopup("Browser edit")){
            if(D::AppearanceMenu())openAppearance=true;
            ImGui::EndPopup();
        }
        ImGui::PopFont();
        head.AddLine({origin.x,origin.y+header-1},{origin.x+vp->WorkSize.x,origin.y+header-1},D::Line);
        ImGui::SetCursorPos({0,header});
        ImGui::PushStyleColor(ImGuiCol_ChildBg,D::Window);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{px(horizontal?12.f:10.f),px(horizontal?4.f:18.f)});
        ImGui::BeginChild("Navigation",horizontal?ImVec2(0,px(52)):ImVec2(rail,0),false,ImGuiWindowFlags_AlwaysUseWindowPadding);
        ImGui::PushFont(D::Font(T::BrowserNavigation));
        auto nav=[&](const char* title,const char* shortName,I icon,bool active){
            const char* label=narrow?shortName:title;
            const float h=px(42);
            const bool tiny=horizontal && vp->WorkSize.x<px(435);
            const float width=horizontal?ImGui::CalcTextSize(label).x+px(tiny?18.f:46.f):ImGui::GetContentRegionAvail().x;
            const auto a=ImGui::GetCursorScreenPos();
            ImGui::PushID(title);
            const bool hit=selectCard("##navigation",active,{width,h});
            ImGui::PopID();
            auto& draw=*ImGui::GetWindowDrawList();
            const ImVec2 b{a.x+width,a.y+h};
            draw.AddRectFilled(a,b,active?IM_COL32(44,58,75,255):ImGui::IsItemHovered()?D::Control:D::Window,px(4));
            if(ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)draw.AddRect(a,b,D::Accent,px(4));
            if(active)draw.AddRectFilled(a,{a.x+px(3),b.y},D::Accent,1);
            if(!tiny)D::Glyph(draw,icon,{a.x+px(17),a.y+h*.5f},px(19),active?D::Ink:D::Muted);
            draw.AddText({a.x+px(tiny?9.f:34.f),a.y+(h-ImGui::GetFontSize())*.5f},active?D::Ink:D::Muted,label);
            return hit;
        };
        if(nav("New Project","New",I::Plus,creating)){creating=true;diagnostic.clear();}
        if(horizontal)ImGui::SameLine();
        if(nav("Open Project","Open",I::Open,false))if(auto p=BrowsePath(PickerKind::Project,diagnostic))request=OpenRequest{*p,{}};
        if(horizontal)ImGui::SameLine();
        if(nav("Recent Projects","Recent",I::Recent,!creating)){creating=false;diagnostic.clear();}
        ImGui::PopFont();ImGui::EndChild();ImGui::PopStyleVar();ImGui::PopStyleColor();
        if(horizontal)ImGui::SetCursorPos({0,header+px(52)});else ImGui::SameLine(0,0);
        ImGui::BeginChild("Project workspace",{0,0});
        const float footer=creating?px(horizontal?71.f:61.f):0;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{margin,px(horizontal?13.f:23.f)});
        ImGui::BeginChild("Project details",{0,creating?-footer:0},false,ImGuiWindowFlags_AlwaysUseWindowPadding);
        const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
        const float formWidth=std::min(width,px(760));
        const bool shortWindow=vp->WorkSize.y<px(655);
        bool canCreate=false;
        fs::path parent;
        std::string destinationText,validation;
        const auto gap=[&](float logical){ImGui::Dummy({0,px(logical)});};
        D::Label(creating?"Create a new project":"Recent projects",T::BrowserPage);
        gap(horizontal?4.f:10.f);
        if(creating) {
            const bool shortCard=shortWindow || width<px(450);
            const float cardWidth=std::min(formWidth,px(shortCard?600.f:535.f));
            const float picture=shortCard?std::min(cardWidth*.29f,px(132)):cardWidth;
            const float artHeight=shortCard?px(76):std::clamp(cardWidth*.29f,px(100),px(157));
            auto* cardTitle=D::Font(T::BrowserTemplate);
            auto* body=D::Font(T::BrowserBody);
            const float inset=px(14);
            const float textWidth=cardWidth-(shortCard?picture:0)-2*inset;
            const float descriptionHeight=body->CalcTextSizeA(D::LineHeight(body),FLT_MAX,std::max(1.f,textWidth),"Empty 3D scene").y;
            const float captionHeight=px(18)+D::LineHeight(cardTitle)+px(3)+descriptionHeight;
            const float h=shortCard?std::max(artHeight,captionHeight):artHeight+captionHeight;
            const auto a=ImGui::GetCursorScreenPos();
            selectCard("##Sandbox",true,{cardWidth,h});
            auto& list=*ImGui::GetWindowDrawList();const ImVec2 b{a.x+cardWidth,a.y+h};
            list.AddRectFilled(a,b,D::Control,px(5));
            D::SandboxArt(list,{a.x+1,a.y+1},{a.x+picture-1,shortCard?b.y-1:a.y+artHeight});
            list.AddRect(a,b,D::Accent,px(5),0,px(1.5f));
            const float x=a.x+(shortCard?picture:0)+inset;
            const float y=shortCard?a.y+(h-D::LineHeight(cardTitle)-px(3)-descriptionHeight)*.5f:a.y+artHeight+px(8);
            list.AddText(cardTitle,D::LineHeight(cardTitle),{x,y},D::Ink,"Sandbox");
            list.AddText(body,D::LineHeight(body),{x,y+D::LineHeight(cardTitle)+px(3)},D::Muted,
                "Empty 3D scene",nullptr,textWidth);
            const ImVec2 check{a.x+picture-px(16),a.y+px(16)};
            list.AddCircleFilled(check,px(9),D::Accent);D::Glyph(list,I::Check,check,px(13),D::Ink);
            gap(horizontal?7.f:15.f);
            D::Label("Project name",T::BrowserLabel);
            ImGui::PushFont(body);ImGui::SetNextItemWidth(formWidth);
            ImGui::InputTextWithHint("##project-name","My Project",name.data(),name.size());
            D::ObserveText(body,name.data());ImGui::PopFont();
            gap(horizontal?3.f:8.f);
            D::Label("Project location",T::BrowserLabel);
            ImGui::PushFont(body);
            const float button=std::max(px(38),ImGui::GetFrameHeight()+px(3));
            ImGui::SetNextItemWidth(std::max(1.f,formWidth-button-ImGui::GetStyle().ItemSpacing.x));
            ImGui::InputText("##project-location",location.data(),location.size());ImGui::SameLine();
            D::ObserveText(body,location.data());
            if(D::Action("Browse for folder",I::Open,D::ButtonKind::Secondary,true,false,38))if(auto selected=BrowsePath(PickerKind::Folder,diagnostic)){
                auto path=Utf8(*selected);
                if(path.size()>=location.size())diagnostic="This folder path is too long.";
                else{location.fill(0);std::ranges::copy(path,location.begin());diagnostic.clear();}
            }
            ImGui::PopFont();gap(horizontal?3.f:7.f);
            const auto valid=Project::ValidateName(name.data());parent=PathFromUtf8(location.data());
            ImGui::PushFont(detail);ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+formWidth);
            if(valid && parent.is_absolute()){
                const auto destination=parent/PathFromUtf8(name.data());
                if(destination!=checkedDestination){
                    std::error_code error;destinationInUse=fs::exists(destination,error) || bool(error);checkedDestination=destination;
                }
                destinationText=Utf8(destination);
                D::ObserveText(detail,destinationText.c_str());
                if(destinationInUse)validation="Destination already exists. Choose another name or folder.";
            }else if(name[0])validation=!valid?valid.error().detail:"Choose an absolute project location.";
            if(!diagnostic.empty())validation=diagnostic;
            if(!horizontal){
                if(!destinationText.empty())ImGui::TextColored(UI::Color(0xB6C1D0),"Destination  %s",destinationText.c_str());
                if(!validation.empty())ImGui::TextColored(UI::Color(0xE7AE96),"%s",validation.c_str());
            }
            canCreate=valid && parent.is_absolute() && !destinationInUse;
            ImGui::PopTextWrapPos();ImGui::PopFont();
        }else{
            ImGui::PushFont(D::Font(T::BrowserBody));
            if(!diagnostic.empty())ImGui::TextWrapped("%s",diagnostic.c_str());
            if(recent.empty())D::EmptyState("No recent projects","Create a project or open a .geproject file.",I::Recent);
            for(size_t i=0;i<recent.size();++i){
                ImGui::PushID(int(i));const auto path=Utf8(recent[i]),title=Utf8(recent[i].stem());
                D::Label(title.c_str(),T::BrowserTemplate);
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+formWidth);
                D::Label(path.c_str(),T::BrowserDetail,D::Muted);ImGui::PopTextWrapPos();
                if(D::Action("Open",I::Open,D::ButtonKind::Secondary,false,false,36))request=OpenRequest{recent[i],{}};
                ImGui::SameLine();
                if(D::Button("Open scene...",D::ButtonKind::Secondary,{0,px(36)})){
                    // Pass an explicit URI through the normal project transaction.
                    // Never change the profile or silently use its startup scene on error.
                    if(auto uri=BrowseScene(recent[i].parent_path(),diagnostic);!uri.empty())
                        request=OpenRequest{recent[i],{},std::move(uri)};
                }
                UI::Tooltip("Choose a scene for this session. The project's startup scene stays the same.");
                if(!narrow)ImGui::SameLine();
                if(D::Button("Locate",D::ButtonKind::Secondary,{0,px(36)}))if(auto file=BrowsePath(PickerKind::Project,diagnostic))request=OpenRequest{*file,{}};
                ImGui::SameLine();const bool remove=D::Button("Remove",D::ButtonKind::Destructive,{0,px(36)});
                gap(5);ImGui::Separator();gap(6);ImGui::PopID();
                if(remove){recent.erase(recent.begin()+i);WriteRecents();break;}
            }
            ImGui::PopFont();
        }
        ImGui::EndChild();ImGui::PopStyleVar();
        if(creating){
            ImGui::Separator();ImGui::PushFont(D::Font(T::BrowserPrimary));
            const auto actionSize=D::ActionSize("Create Project",D::ButtonKind::Primary,false,42);
            const float h=actionSize.y;
            const float actionX=std::max(margin,ImGui::GetWindowSize().x-margin-actionSize.x);
            if(horizontal){
                const float rowTop=ImGui::GetCursorPosY();
                const float statusHeight=footer-px(10);
                ImGui::SetCursorPosX(margin);
                ImGui::PushFont(detail);ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{px(4),px(1)});
                ImGui::BeginChild("Destination preview",{std::max(1.f,actionX-margin-px(12)),statusHeight},false);
                ImGui::TextDisabled("Destination");
                if(!destinationText.empty())ImGui::TextWrapped("%s",destinationText.c_str());
                if(!validation.empty()) {
                    ImGui::PushTextWrapPos(0);
                    ImGui::TextColored(UI::Color(0xE7AE96),"%s",validation.c_str());ImGui::PopTextWrapPos();
                }
                ImGui::EndChild();ImGui::PopStyleVar();ImGui::PopFont();ImGui::SameLine(0,px(12));
                ImGui::SetCursorPosY(rowTop+std::max(0.f,(statusHeight-h)*.5f));
            }
            ImGui::SetCursorPosX(actionX);
            ImGui::BeginDisabled(!canCreate);
            if(D::Action("Create Project",I::Plus,D::ButtonKind::Primary,false,false,42))request=OpenRequest{parent,name.data()};
            ImGui::EndDisabled();ImGui::PopFont();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);ImGui::End();
        return request;
    }
}
