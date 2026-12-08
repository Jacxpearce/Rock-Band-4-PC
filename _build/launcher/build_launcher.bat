@echo off
rem Builds "Rock Band 4 Launcher.exe" (this folder's CMakeLists.txt) with Visual Studio's clang-cl, as build.bat
rem builds the emulator. The build goes to launcher_build\, its log to launcher_build.log.
setlocal
cd /d "%~dp0"
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Llvm.Clang -property installationPath`) do set "VS=%%i"
if not defined VS (echo No Visual Studio with the Clang component> launcher_build.log & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" > nul
set "PATH=%VS%\VC\Tools\Llvm\x64\bin;%PATH%"
call :build > launcher_build.log 2>&1
exit /b

:build
cmake -S . -B launcher_build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl
if errorlevel 1 (echo finished %date% %time% exit code 1 & exit /b 1)
cmake --build launcher_build
echo finished %date% %time% exit code %errorlevel%
exit /b
