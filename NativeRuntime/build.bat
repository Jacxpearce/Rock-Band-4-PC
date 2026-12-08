@echo off
rem Builds RB4Native.exe and rb4link.exe with Visual Studio's clang-cl, into build\. Log: build.log
setlocal
set "ROOT=%~dp0"
set "LOG=%ROOT%build.log"
echo started %date% %time% > "%LOG%"
call :main >> "%LOG%" 2>&1
set "RC=%errorlevel%"
echo finished %date% %time% exit code %RC% >> "%LOG%"
exit /b %RC%

:main
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Llvm.Clang -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (echo ERROR: no Visual Studio with the Clang component & exit /b 11)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" || exit /b 12
set "PATH=%VSDIR%\VC\Tools\Llvm\x64\bin;%PATH%"
cd /d "%ROOT%"
clang-cl --version
cmake -S "%ROOT%." -B "%ROOT%build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl || exit /b 20
cmake --build "%ROOT%build" || exit /b 21
exit /b 0
