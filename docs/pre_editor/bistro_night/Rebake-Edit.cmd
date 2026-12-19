@echo off
setlocal EnableExtensions DisableDelayedExpansion
"C:\Python\venv\Scripts\python.exe" -I -B "%~dp0rebake.py" %*
set "status=%errorlevel%"
if not "%status%"=="0" pause
endlocal & exit /b %status%
