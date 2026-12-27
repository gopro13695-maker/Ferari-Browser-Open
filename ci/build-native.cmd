@echo off
setlocal
cd /d "%~dp0..\GLASS"
set "FINDER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%FINDER%" exit /b 1
for /f "usebackq tokens=*" %%i in (`"%FINDER%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "DEV=%%i"
if not defined DEV exit /b 1
call "%DEV%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set VSLANG=1033
cmake --preset release -DFERARI_PUBLIC_RELEASE_POLICY=ON -DFERARI_STRICT_STORE_RUNTIME=OFF || exit /b 1
cmake --build --preset release --parallel 2 || exit /b 1
ctest --preset release --output-on-failure -j1 || exit /b 1
exit /b 0