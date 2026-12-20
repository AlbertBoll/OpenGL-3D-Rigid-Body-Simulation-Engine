@echo off
setlocal
set "editor=%~dp0bin\Development\Release\GEngineEditor"
for %%P in ("%~dp0..\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject") do set "project=%%~fP"
if not exist "%editor%\GEngineEditor.exe" (
    echo Build GEngineEditor in GEngine.sln using Release x64 first.
    pause
    exit /b 1
)
if not exist "%project%" (
    echo Missing project "%project%".
    pause
    exit /b 1
)
if not exist "%project%.editor.json" (
    echo Missing Editor profile beside "%project%".
    pause
    exit /b 1
)
rem Keep the local review launch precautions. The Editor admits each allocation.
powershell.exe -NoProfile -NonInteractive -Command "if (Get-Process GEngineEditor -ErrorAction SilentlyContinue) {Write-Host 'An Editor is already running. Use its project browser.'; exit 1}; if ([IO.DriveInfo]::new('C').AvailableFreeSpace -lt 21GB) {Write-Host 'Showcase needs 21 GiB free on C: to protect the 20 GiB floor.'; exit 1}; if (Get-Command nvidia-smi.exe -ErrorAction SilentlyContinue) {$free = nvidia-smi.exe --query-gpu=memory.free --format=csv,noheader,nounits | Select-Object -First 1; if ($free -match '^\d+$' -and [int]$free -lt 7300) {Write-Host 'Close other GPU workloads before launching Showcase (7300 MiB free for review).'; exit 1}}"
if errorlevel 1 (
    pause
    exit /b 1
)
start "" /D "%editor%" "%editor%\GEngineEditor.exe" --project "%project%"
