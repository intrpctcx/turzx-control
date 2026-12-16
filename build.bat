@echo off
rem Builds TurzxControl.exe (desktop app) and turzx-cli.exe (command line).
rem Requires Visual Studio 2022/2026 (Desktop development with C++) or the Build Tools, x64.
setlocal
cd /d "%~dp0"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSDIR="
for /f "usebackq tokens=*" %%i in (`call "%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (
  echo Visual Studio with the C++ tools was not found.
  exit /b 1
)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || exit /b 1

if not exist build\gui mkdir build\gui
if not exist build\cli mkdir build\cli

rc /nologo /fo build\app.res res\app.rc || exit /b 1

set CFLAGS=/nologo /std:c++20 /O2 /MT /EHsc /W4 /wd4100 /utf-8 /DUNICODE /D_UNICODE /Isrc
set COMMON=src\common.cpp src\ini.cpp src\settings.cpp src\turzx_device.cpp src\sysinfo.cpp src\layout.cpp src\catalog.cpp src\renderer.cpp
set GUI=src\engine.cpp src\ui.cpp src\designer.cpp src\palette.cpp src\gui_main.cpp
set LIBS=winusb.lib setupapi.lib bcrypt.lib gdiplus.lib pdh.lib iphlpapi.lib comctl32.lib shell32.lib ole32.lib comdlg32.lib advapi32.lib user32.lib gdi32.lib shlwapi.lib dwmapi.lib uxtheme.lib

cl %CFLAGS% %COMMON% %GUI% build\app.res /Fobuild\gui\ /FeTurzxControl.exe /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED %LIBS% || exit /b 1
cl %CFLAGS% %COMMON% src\cli_main.cpp build\app.res /Fobuild\cli\ /Feturzx-cli.exe /link /SUBSYSTEM:CONSOLE /MANIFEST:EMBED %LIBS% || exit /b 1

echo.
echo OK: TurzxControl.exe and turzx-cli.exe
endlocal
