@echo off
setlocal
cd /d "%~dp0.."
if defined VSCMD_VER goto configured
set "FINDER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%FINDER%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "DEV=%%i"
call "%DEV%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
:configured
set "VSLANG=1033"
set "TARGET="
if not "%~2"=="" set "TARGET=--target %~2"
if "%~2"=="clean-build" set "TARGET=--clean-first"
cmake --preset %1 || exit /b 1
cmake --build --preset %1 --parallel 4 %TARGET% || exit /b 1
