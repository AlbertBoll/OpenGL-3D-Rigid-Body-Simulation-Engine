@echo off
setlocal
set "root=%~dp0..\..\..\.."
set "install=%root%\bin\Release\Stage4C-Integrated"
set "project=%root%\runtime\Stage4D-Bistro-Bar"
set "GENGINE_ASSET_ROOT=%install%\assets"
start "" /D "%project%" "%install%\GEngineEditor\GEngineEditor.exe" --project "%project%\Bistro Interior Stage 4C.geproject"
