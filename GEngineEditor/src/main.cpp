#include "ProjectEditorHost.h"
#include "Core/RuntimeAssets.h"
#include "Core/Log.h"
#include <sdl2/SDL.h>
#include <shlobj.h>
#include <shellapi.h>

namespace
{
    int StartupError(const char* message)
    {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"GEngine Editor",message,nullptr);
        return 1;
    }
}

int main(int, char**)
{
    namespace fs = std::filesystem;
    using namespace GEngine;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const auto com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(com)) return StartupError("The Windows project picker could not initialize.");
    struct ComScope { ~ComScope() { CoUninitialize(); } } apartment;
    int argc{};
    auto** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return StartupError("Could not read the command line.");
    struct Arguments { LPWSTR* value; ~Arguments() { LocalFree(value); } } arguments{argv};
    if (argc >= 2 && std::wstring_view(argv[1]) == L"--shader-compiler")
        return SceneShaderReload::RunCompiler(argc, argv);
    std::optional<fs::path> project;
    if (argc == 3 && std::wstring_view(argv[1]) == L"--project" && *argv[2]) project = fs::path(argv[2]);
    else if (argc != 1) return StartupError("Usage: GEngineEditor.exe [--project <descriptor or directory>]");
    PWSTR local{};
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local)))
        return StartupError("The Editor could not locate your preferences folder.");
    const fs::path preferences = fs::path(local) / L"GEngine" / L"Editor";
    CoTaskMemFree(local);
    std::error_code ec;
    fs::create_directories(preferences,ec);
    if (ec) return StartupError("The Editor could not create its preferences folder.");
    if (auto logging = Log::Initialize(preferences/L"GEngine.log"); !logging)
        return StartupError(logging.error().message.c_str());
    if (auto assets = RuntimeAssets::Initialize("GEngineEditor"); !assets) return StartupError(assets.error().message.c_str());

    Editor::ProjectEditorHost host(preferences,std::move(project));
    WindowProperties properties{.m_Title="GEngine Editor",.m_Width=1280,.m_Height=800,.m_MinWidth=800,.m_MinHeight=540,
        .m_AspectRatio=16.f/10.f,.m_WinPos=WindowPos::Center,.m_XPaddingToCenterY=5,.m_YPaddingToCenterX=20,
        .ImGuiWindowProperties={.bMoveFromTitleBarOnly=true,.bDockingEnabled=true,.bViewPortEnabled=false}};
    properties.m_DpiAwareMinimum = true;
    properties.m_CompositionOnly = true;
    if (auto ready = host.Initialize({properties}); !ready) { ReportApplicationError(ready.error()); return 1; }
    if (auto run = host.Run(); !run) { ReportApplicationError(run.error()); return 1; }
    return 0;
}
