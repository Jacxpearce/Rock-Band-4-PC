@echo off
rem Builds RB4Recomp in one go: the emulator (build.bat, build.log), the launcher (launcher\build_launcher.bat,
rem launcher\launcher_build.log), then the package folder ..\RB4Recomp. Its result is in build_all.log.
setlocal
cd /d "%~dp0"
set "LOG=%~dp0build_all.log"
echo started %date% %time% > "%LOG%"
call build.bat < nul
if errorlevel 1 (echo emulator build FAILED, see build.log>> "%LOG%" & exit /b 1)
echo emulator built>> "%LOG%"
call launcher\build_launcher.bat
if not exist "launcher\launcher_build\Rock Band 4 Launcher.exe" (echo launcher build FAILED, see launcher\launcher_build.log>> "%LOG%" & exit /b 2)
echo launcher built>> "%LOG%"

rem The package: the two executables, user\ (the emulator keeps its data there, apart from any other shadPS4), the
rem licenses, and this build's source (the patches over the emulator and the launcher).
set "OUT=%~dp0..\RB4Recomp"
if not exist "%OUT%" mkdir "%OUT%"
if not exist "%OUT%\user" mkdir "%OUT%\user"
copy /y "build\shadPS4.exe" "%OUT%\RB4Recomp.exe" > nul || (echo copy RB4Recomp.exe FAILED>> "%LOG%" & exit /b 3)
rem RB4Native.exe: the game's code on the native runtime with shadPS4's renderer (testing)
if exist "build\RB4Native.exe" copy /y "build\RB4Native.exe" "%OUT%\RB4Native.exe" > nul
copy /y "launcher\launcher_build\Rock Band 4 Launcher.exe" "%OUT%\" > nul || (echo copy launcher FAILED>> "%LOG%" & exit /b 4)
copy /y "src\LICENSE" "%OUT%\LICENSE.txt" > nul
if not exist "%OUT%\licenses" mkdir "%OUT%\licenses"
xcopy /y /q "src\LICENSES\*" "%OUT%\licenses\" > nul
copy /y "launcher\recomp_launcher\LICENSE" "%OUT%\licenses\RecompLauncher-MIT.txt" > nul
copy /y "launcher\recomp_launcher\THIRD_PARTY_NOTICES.md" "%OUT%\licenses\RecompLauncher-THIRD_PARTY_NOTICES.md" > nul
if not exist "%OUT%\source" mkdir "%OUT%\source"
xcopy /y /q "patches\*.patch" "%OUT%\source\emulator\" > nul
xcopy /y /q "launcher\*.patch" "%OUT%\source\launcher\" > nul
copy /y "README_package.txt" "%OUT%\README.txt" > nul
rem The launcher's button glyphs (Xelu's free controller prompts, CC0), in glyphs\ next to it.
if exist "launcher\glyphs" xcopy /y /q /i /e "launcher\glyphs" "%OUT%\glyphs" > nul
rem The launcher's fonts (Oswald, Source Sans 3; SIL OFL), which RB4Native.exe's quit prompt also uses.
if not exist "%OUT%\fonts" mkdir "%OUT%\fonts"
copy /y "launcher\recomp_launcher\fonts\Oswald-SemiBold.ttf" "%OUT%\fonts\" > nul
copy /y "launcher\recomp_launcher\fonts\SourceSans3-Regular.ttf" "%OUT%\fonts\" > nul
copy /y "launcher\recomp_launcher\fonts\SourceSans3-SemiBold.ttf" "%OUT%\fonts\" > nul
copy /y "launcher\recomp_launcher\fonts\OFL-*.txt" "%OUT%\fonts\" > nul
rem ForgeTool, the LibForge fork's command line (LGPL 2.1, D:\LibForge-RE\LibForge): the Convert tab's converter, in
rem forgetool\ next to the launcher. Built there with its build.ps1; skipped with a warning when it is not built.
set "LIBFORGE=D:\LibForge-RE\LibForge"
set "FORGETOOL=%LIBFORGE%\LibForge\ForgeTool\bin\Release"
if exist "%FORGETOOL%\ForgeTool.exe" (
  xcopy /y /q /i /e "%FORGETOOL%" "%OUT%\forgetool" > nul
  copy /y "%LIBFORGE%\LICENSE.txt" "%OUT%\licenses\LibForge-LGPL.txt" > nul
  echo ForgeTool copied from %FORGETOOL%>> "%LOG%"
) else (
  echo WARNING: ForgeTool is not built in %FORGETOOL%: no Convert tab converter>> "%LOG%"
)
echo package written to %OUT%>> "%LOG%"
rem The release: the package as it is shared, without anything of an install (no assets, RB4Game.dll, add-ons or
rem user data), in a new folder for each build: ..\Releases\RB4Recomp-<version>-build<N>, and a zip of it. The version
rem is the launcher's (launcher\res\version.h); N counts the builds (build_number.txt).
set "VER=0.0.0"
for /f "tokens=3" %%v in ('findstr /c:"RECOMP_VERSION_STR" "launcher\res\version.h"') do set "VER=%%~v"
set "BUILDNO=0"
if exist "build_number.txt" set /p BUILDNO=<"build_number.txt"
set /a BUILDNO+=1
>"build_number.txt" echo %BUILDNO%
set "NAME=RB4Recomp-%VER%-build%BUILDNO%"
set "DIST=%~dp0..\Releases\%NAME%"
if exist "%DIST%" rmdir /s /q "%DIST%"
mkdir "%DIST%"
copy /y "%OUT%\RB4Recomp.exe" "%DIST%\" > nul
if exist "%OUT%\RB4Native.exe" copy /y "%OUT%\RB4Native.exe" "%DIST%\" > nul
copy /y "%OUT%\Rock Band 4 Launcher.exe" "%DIST%\" > nul
copy /y "%OUT%\LICENSE.txt" "%DIST%\" > nul
copy /y "%OUT%\README.txt" "%DIST%\" > nul
xcopy /y /q /i "%OUT%\licenses" "%DIST%\licenses" > nul
if exist "%OUT%\glyphs" xcopy /y /q /i /e "%OUT%\glyphs" "%DIST%\glyphs" > nul
xcopy /y /q /i "%OUT%\fonts" "%DIST%\fonts" > nul
xcopy /y /q /i "patches\*.patch" "%DIST%\source\emulator\" > nul
xcopy /y /q /i "launcher\*.patch" "%DIST%\source\launcher\" > nul
if exist "%OUT%\forgetool\ForgeTool.exe" (
  xcopy /y /q /i /e "%OUT%\forgetool" "%DIST%\forgetool" > nul
  git -C "%LIBFORGE%" archive --format=zip -o "%DIST%\source\forgetool-src.zip" HEAD
)
powershell -NoProfile -Command "Compress-Archive -Force -Path '%DIST%\*' -DestinationPath '%~dp0..\Releases\%NAME%.zip'"
echo release written to %DIST% (and %NAME%.zip)>> "%LOG%"
echo finished %date% %time% exit code 0>> "%LOG%"
exit /b 0
