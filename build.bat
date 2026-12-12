@echo off
rem Builds the emulator (the fork at rb4dx 39e61201) with this project's patches (patches\). build_all.ps1 does the same
rem and shows its progress; this one only writes build.log.
rem Output: build\shadPS4.exe next to this script. Everything is logged to build.log.
setlocal
set "ROOT=%~dp0"
set "LOG=%ROOT%build.log"
echo Building the emulator with the Rock Band 4 fixes. This can take 20-60 minutes.
echo Progress is written to "%LOG%".
echo started %date% %time% > "%LOG%"
call :main >> "%LOG%" 2>&1
set "RC=%errorlevel%"
echo finished %date% %time% exit code %RC% >> "%LOG%"
if "%RC%"=="0" (echo Build succeeded.) else (echo Build FAILED with code %RC%. See build.log.)
pause
exit /b %RC%

:main
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (echo ERROR: Visual Studio Installer not found. & exit /b 10)
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Llvm.Clang -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (
  echo ERROR: No Visual Studio install has the "C++ Clang Compiler for Windows" component.
  "%VSWHERE%" -all -products * -property installationPath
  exit /b 11
)
echo Visual Studio: %VSDIR%
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" || exit /b 12
set "PATH=%VSDIR%\VC\Tools\Llvm\x64\bin;%PATH%"
where git || (echo ERROR: git not found on PATH. & exit /b 13)
clang-cl --version
cmake --version
ninja --version

rem Drive F: (exFAT) does not record file owners, so git calls the repositories "dubious".
rem Trust them for this script only; the global git config is not changed.
set "GIT_CONFIG_COUNT=1"
set "GIT_CONFIG_KEY_0=safe.directory"
set "GIT_CONFIG_VALUE_0=*"
set "SRC=%ROOT%src"
if not exist "%SRC%\.git" (
  git clone --branch rb4dx https://github.com/mothership-q/shadPS4-rb4.git "%SRC%" || exit /b 20
)
cd /d "%SRC%" || exit /b 21
rem The fork at the release's commit, then this project's patches in order (patches\*.patch, by name).
rem git needs a name for the commits "git am" makes and for undoing a failed one.
set "GIT_COMMITTER_NAME=Claude"
set "GIT_COMMITTER_EMAIL=noreply@anthropic.com"
set "GIT_AUTHOR_NAME=Claude"
set "GIT_AUTHOR_EMAIL=noreply@anthropic.com"
git am --abort >nul 2>&1
if exist "%SRC%\.git\rebase-apply" rmdir /s /q "%SRC%\.git\rebase-apply"
rem -f: files changed by hand in src\ (a copy of someone's changes) do not stop the checkout; the patches are what is built.
git checkout -f -B rb4-work 39e61201 || exit /b 22
rem Files a previous build's patches added and git no longer tracks would stop "git am": remove them.
git reset -q --hard || exit /b 24
git clean -fdq || exit /b 24
for /f "delims=" %%p in ('dir /b /on "%ROOT%patches\*.patch"') do (
  git -c user.name="Claude" -c user.email="noreply@anthropic.com" am "%ROOT%patches\%%p" || (git am --abort & exit /b 23)
)
git log --oneline -3
git submodule update --init --recursive --depth 1 || exit /b 25
rem Put back any file missing from the submodules (a copy of this folder can leave some out).
git submodule foreach --quiet --recursive "git checkout -q -- ." || exit /b 27
rem OpenAL Soft takes the address of std::unique_ptr::operator*, which Visual Studio 18's library no longer allows:
rem the same with a lambda (done once; nothing else of the submodule is changed).
powershell -NoProfile -Command "$f = '%SRC%\externals\openal-soft\alc\alc.cpp'; $t = [IO.File]::ReadAllText($f); $n = $t.Replace('std::views::transform(&ContextBase::EffectSlotCluster::operator*)', 'std::views::transform([](ContextBase::EffectSlotCluster &cluster) -> auto& { return *cluster; })'); if ($n -ne $t) { [IO.File]::WriteAllText($f, $n); 'OpenAL fix applied' }" || exit /b 26

rem No part of Rock Band 4 is built into the executable: the package is shared without the game. The launcher
rem installs the player's copy, and RB4Recomp.exe builds its code into RB4Game.dll on the player's PC.
cmake -S . -B "%ROOT%build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DENABLE_DISCORD_RPC=OFF || exit /b 30
cmake --build "%ROOT%build" --parallel || exit /b 31
if not exist "%ROOT%build\shadPS4.exe" (echo ERROR: the emulator was not produced. & exit /b 32)
echo OUTPUT: the emulator, "%ROOT%build" (shipped as RB4Recomp.exe)
exit /b 0
