@echo off
setlocal
cd /d "%~dp0"
set "MODE=release"
if /I "%~1"=="debug" set "MODE=debug"
if defined VSCMD_VER goto configured
set "FINDER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%FINDER%" goto missing
for /f "usebackq tokens=*" %%i in (`"%FINDER%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "DEV=%%i"
if not defined DEV goto missing
call "%DEV%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
:configured
set "VSLANG=1033"
cmake --preset %MODE% || exit /b 1
cmake --build --preset %MODE% --parallel 4 || exit /b 1
ctest --preset %MODE% --output-on-failure || exit /b 1
exit /b 0
:missing
echo Visual Studio 2022 x64 C++ tools, Windows SDK and CMake are required.
exit /b 1
