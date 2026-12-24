# Builds Rock Band 4 PC in one go and shows how far it is while it works:
#   1. the Visual Studio tools (with the "C++ Clang Compiler for Windows" component)
#   2. the source: the fork at its release commit, then this project's patches (patches\*.patch)
#   3. RB4.exe, compiled (its output is also in build.log)
#   4. the launcher and online play's programs, compiled (also in launcher\launcher_build.log)
#   5. the package, staged in build\package (not kept anywhere else)
#   6. the release: ..\Releases\RB4PC-<version> and RB4PC-<version>.zip
# Every build is a new version, one more than the last: 0.1.5 -> 0.1.6, 0.1.9 -> 0.2.0. After 0.9.9
# comes 0.9.91, then 0.9.92 and on: never 1.0.0 by itself. It is written
# to launcher\res\version.h and README.md's "Latest version" line before compiling, and put back if the build fails.
# A summary goes to build_all.log. Double-click build_all.bat to run it, or run this file from PowerShell.
# -Version builds that version instead of the next one ("1.0.4", or "1.0.4-beta.1" for a beta), and -LibForge says where
# the LibForge fork is: both for the release workflow (.github\workflows\release.yml).
#
# No part of Rock Band 4 is built into anything here: the package is shared without the game. The launcher installs
# the player's own copy, and RB4.exe runs its code.

param(
    [ValidatePattern('^(\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?)?$')]
    [string]$Version = '',
    [string]$LibForge = 'D:\LibForge-RE\LibForge'
)

$ErrorActionPreference = 'Stop'
$Root = $PSScriptRoot
Set-Location -LiteralPath $Root
$AllLog = Join-Path $Root 'build_all.log'
$BuildLog = Join-Path $Root 'build.log'
$LauncherDir = Join-Path $Root 'launcher'
$LauncherLog = Join-Path $LauncherDir 'launcher_build.log'
$Src = Join-Path $Root 'src'
$Started = Get-Date
$Steps = 6
$Host.UI.RawUI.WindowTitle = 'Building Rock Band 4 PC'

Set-Content -LiteralPath $AllLog -Value "started $Started"
Set-Content -LiteralPath $BuildLog -Value "started $Started"
Set-Content -LiteralPath $LauncherLog -Value "started $Started"

function Say([string]$Text, [string]$Color = 'Gray') {
    Write-Host $Text -ForegroundColor $Color
    Add-Content -LiteralPath $AllLog -Value $Text
}

function Step([int]$Number, [string]$Text) {
    $elapsed = (Get-Date) - $Started
    Write-Host ''
    Say ('[{0}/{1}] {2}   ({3:mm\:ss} so far)' -f $Number, $Steps, $Text, $elapsed) 'Yellow'
    $Host.UI.RawUI.WindowTitle = "Building Rock Band 4 PC: step $Number of ${Steps}: $Text"
}

function Finish([int]$Code, [string]$Text) {
    $elapsed = (Get-Date) - $Started
    Write-Host ''
    if ($Code -eq 0) {
        Say ('{0} ({1:hh\:mm\:ss})' -f $Text, $elapsed) 'Green'
    } else {
        Say ('FAILED: {0} ({1:hh\:mm\:ss})' -f $Text, $elapsed) 'Red'
    }
    if ($Code -ne 0 -and $null -ne $VersionBefore) {
        # A failed build is not a version: the files go back as they were, and the next build gets the same number.
        [IO.File]::WriteAllText($VersionFile, $VersionBefore, $Utf8)
        if ($null -ne $ReadmeBefore) { [IO.File]::WriteAllText($ReadmeFile, $ReadmeBefore, $Utf8) }
        Say "the version is back to $VersionWas" 'Red'
    }
    Add-Content -LiteralPath $AllLog -Value "finished $(Get-Date) exit code $Code"
    $Host.UI.RawUI.WindowTitle = if ($Code -eq 0) { 'Rock Band 4 PC: built' } else { 'Rock Band 4 PC: build FAILED' }
    if ($Host.Name -eq 'ConsoleHost' -and -not $env:CI) { Read-Host 'Press Enter to close' | Out-Null }
    exit $Code
}

# Runs a program: its output shown here as it comes, and added to `Log`. Returns its exit code.
function Run([string]$Log, [string]$Exe, [string[]]$Arguments) {
    $saved = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'  # a program's messages on stderr are not errors of this script
    try {
        & $Exe @Arguments 2>&1 | ForEach-Object {
            $text = if ($_ -is [System.Management.Automation.ErrorRecord]) { $_.Exception.Message } else { "$_" }
            Write-Host $text
            Add-Content -LiteralPath $Log -Value $text
        }
        return $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $saved
    }
}

# --- The version: -Version, or one more than the last build's ---
$VersionFile = Join-Path $LauncherDir 'res\version.h'
$ReadmeFile = [IO.Path]::GetFullPath((Join-Path $Root '..\README.md'))
$Utf8 = New-Object System.Text.UTF8Encoding($false)
$current = [IO.File]::ReadAllText($VersionFile)
$match = [regex]::Match($current, 'RECOMP_VERSION_STR\s+"(\d+)\.(\d+)\.(\d+)"')
if (-not $match.Success) { Finish 2 "no version (RECOMP_VERSION_STR \"x.y.z\") found in $VersionFile" }
$VersionWas = '{0}.{1}.{2}' -f $match.Groups[1].Value, $match.Groups[2].Value, $match.Groups[3].Value
$major = [int]$match.Groups[1].Value
$minor = [int]$match.Groups[2].Value
$patch = [int]$match.Groups[3].Value + 1
if ($major -eq 0 -and $minor -eq 9) {
    if ($patch -eq 10) { $patch = 91 }  # 0.9.9 -> 0.9.91, never 1.0.0 by itself
} else {
    if ($patch -gt 9) { $patch = 0; $minor++ }
    if ($minor -gt 9) { $minor = 0; $major++ }
}
# PowerShell's names have no case: $version is the -Version parameter.
if ($Version) {
    $major, $minor, $patch = $Version.Split('-')[0].Split('.')
} else {
    $Version = "$major.$minor.$patch"
}
$text = [regex]::Replace($current, '(#define\s+RECOMP_VERSION\s+)[^\r\n]*', "`${1}$major, $minor, $patch, 0")
$text = [regex]::Replace($text, '(RECOMP_VERSION_STR\s+")[^"]*', "`${1}$version")
$readme = if (Test-Path -LiteralPath $ReadmeFile) { [IO.File]::ReadAllText($ReadmeFile) } else { $null }
$ReadmeBefore = $readme
$VersionBefore = $current
[IO.File]::WriteAllText($VersionFile, $text, $Utf8)
if ($null -ne $readme) {
    [IO.File]::WriteAllText($ReadmeFile, [regex]::Replace($readme, '\*\*Latest version: [^*\r\n]+\*\*', "**Latest version: $version**"), $Utf8)
}
Say "building version $version (the last was $VersionWas)" 'Cyan'

# --- 1. Visual Studio's tools ---
Step 1 'Finding Visual Studio and its Clang compiler'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) { Finish 10 'the Visual Studio Installer was not found' }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Llvm.Clang -property installationPath
if (-not $vs) { Finish 11 'no Visual Studio install has the "C++ Clang Compiler for Windows" component' }
Say "Visual Studio: $vs"
# vcvars64.bat's environment, taken into this script.
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$env:RB4_VCVARS = $vcvars
cmd /c 'call "%RB4_VCVARS%" >nul && set' | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
}
$env:PATH = (Join-Path $vs 'VC\Tools\Llvm\x64\bin') + ';' + $env:PATH
foreach ($tool in 'git', 'cmake', 'ninja', 'clang-cl') {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) { Finish 13 "$tool was not found" }
}
Say ((& clang-cl --version | Select-Object -First 1) + '; ' + (& cmake --version | Select-Object -First 1))

# --- 2. The source ---
Step 2 'Preparing the source and applying the patches'
# Drives such as exFAT do not record file owners, so git calls the repositories "dubious": trusted for this script
# only (the global git config is not changed). git also needs a name for the commits "git am" makes.
$env:GIT_CONFIG_COUNT = '1'
$env:GIT_CONFIG_KEY_0 = 'safe.directory'
$env:GIT_CONFIG_VALUE_0 = '*'
$env:GIT_COMMITTER_NAME = 'Claude'
$env:GIT_COMMITTER_EMAIL = 'noreply@anthropic.com'
$env:GIT_AUTHOR_NAME = 'Claude'
$env:GIT_AUTHOR_EMAIL = 'noreply@anthropic.com'
if (-not (Test-Path -LiteralPath (Join-Path $Src '.git'))) {
    Say 'Downloading the source (first build only)...'
    if ((Run $BuildLog 'git' @('clone', '--branch', 'rb4dx', 'https://github.com/mothership-q/shadPS4-rb4.git', $Src)) -ne 0) {
        Finish 20 'the source could not be downloaded (see build.log)'
    }
}
Set-Location -LiteralPath $Src
cmd /c 'git am --abort >nul 2>&1'
$rebase = Join-Path $Src '.git\rebase-apply'
if (Test-Path -LiteralPath $rebase) { Remove-Item -LiteralPath $rebase -Recurse -Force }
# -f: files changed by hand in src\ (a copy of someone's changes) do not stop the checkout; the patches are what is
# built. Then files a previous build's patches added, which git no longer tracks, are removed.
if ((Run $BuildLog 'git' @('checkout', '-q', '-f', '-B', 'rb4-work', '39e61201')) -ne 0) { Finish 22 'git checkout failed (see build.log)' }
if ((Run $BuildLog 'git' @('reset', '-q', '--hard')) -ne 0) { Finish 24 'git reset failed (see build.log)' }
if ((Run $BuildLog 'git' @('clean', '-fdq')) -ne 0) { Finish 24 'git clean failed (see build.log)' }
$patches = Get-ChildItem -LiteralPath (Join-Path $Root 'patches') -Filter '*.patch' | Sort-Object Name
$i = 0
foreach ($patch in $patches) {
    $i++
    Write-Progress -Activity 'Applying the patches' -Status $patch.Name -PercentComplete ($i * 100 / $patches.Count)
    Say ('  {0,3}/{1}  {2}' -f $i, $patches.Count, $patch.Name)
    if ((Run $BuildLog 'git' @('am', '-q', $patch.FullName)) -ne 0) {
        cmd /c 'git am --abort >nul 2>&1'
        Write-Progress -Activity 'Applying the patches' -Completed
        Finish 23 "$($patch.Name) did not apply (see build.log)"
    }
}
Write-Progress -Activity 'Applying the patches' -Completed
Say 'Updating the submodules...'
if ((Run $BuildLog 'git' @('submodule', 'update', '--init', '--recursive', '--depth', '1')) -ne 0) { Finish 25 'the submodules could not be updated (see build.log)' }
# Put back any file missing from the submodules (a copy of this folder can leave some out).
if ((Run $BuildLog 'git' @('submodule', 'foreach', '--quiet', '--recursive', 'git checkout -q -- .')) -ne 0) { Finish 27 'the submodules could not be restored (see build.log)' }
# OpenAL Soft takes the address of std::unique_ptr::operator*, which Visual Studio 18's library no longer allows:
# the same with a lambda (done once; nothing else of the submodule is changed).
$alc = Join-Path $Src 'externals\openal-soft\alc\alc.cpp'
$text = [IO.File]::ReadAllText($alc)
$fixed = $text.Replace('std::views::transform(&ContextBase::EffectSlotCluster::operator*)',
    'std::views::transform([](ContextBase::EffectSlotCluster &cluster) -> auto& { return *cluster; })')
if ($fixed -ne $text) { [IO.File]::WriteAllText($alc, $fixed); Say 'OpenAL fix applied' }

# --- 3. RB4.exe ---
Step 3 'Compiling RB4.exe (20-60 minutes the first time, less after)'
$build = Join-Path $Root 'build'
if ((Run $BuildLog 'cmake' @('-S', '.', '-B', $build, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
            '-DCMAKE_C_COMPILER=clang-cl', '-DCMAKE_CXX_COMPILER=clang-cl', '-DENABLE_DISCORD_RPC=OFF')) -ne 0) {
    Finish 30 'the game could not be configured (see build.log)'
}
# RB4.exe alone (the RB4Native target): the game's own code run natively, with the renderer. It also installs the game.
if ((Run $BuildLog 'cmake' @('--build', $build, '--parallel', '--target', 'RB4Native')) -ne 0) { Finish 31 'the game did not compile (see build.log)' }
$native = Join-Path $build 'RB4.exe'
if (-not (Test-Path -LiteralPath $native)) { Finish 32 'RB4.exe was not produced (see build.log)' }
Say 'RB4.exe built' 'Green'

# --- 4. The launcher ---
Step 4 'Compiling the launcher'
Set-Location -LiteralPath $LauncherDir
if ((Run $LauncherLog 'cmake' @('-S', '.', '-B', 'launcher_build', '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
            '-DCMAKE_C_COMPILER=clang-cl', '-DCMAKE_CXX_COMPILER=clang-cl')) -ne 0) {
    Finish 40 'the launcher could not be configured (see launcher\launcher_build.log)'
}
if ((Run $LauncherLog 'cmake' @('--build', 'launcher_build', '--target', 'rb4_launcher', 'rb4native_stub')) -ne 0) { Finish 41 'the launcher did not compile (see launcher\launcher_build.log)' }
$launcher = Join-Path $LauncherDir 'launcher_build\Rock Band 4 Launcher.exe'
if (-not (Test-Path -LiteralPath $launcher)) { Finish 42 'the launcher was not produced (see launcher\launcher_build.log)' }
$stub = Join-Path $LauncherDir 'launcher_build\RB4Native.exe'
if (-not (Test-Path -LiteralPath $stub)) { Finish 43 'the RB4Native.exe stand-in was not produced (see launcher\launcher_build.log)' }
# The launcher itself since RecompLauncher 4.0: gxnova.dll, which "Rock Band 4 Launcher.exe" opens.
$gxnova = Join-Path $LauncherDir 'launcher_build\gxnova.dll'
if (-not (Test-Path -LiteralPath $gxnova)) { Finish 44 'gxnova.dll was not produced (see launcher\launcher_build.log)' }
Say 'launcher built' 'Green'
# Online play (online\): the game server, and the two programs that carry a friend's connection through Steam.
$Online = Join-Path $Root 'online'
$onlinePrograms = @('somp\build\somp_server.exe', 'steam\build\steam_host.exe', 'steam\build\steam_join.exe')
foreach ($part in 'somp', 'steam') {
    $at = Join-Path $Online $part
    if ((Run $LauncherLog 'cmake' @('-S', $at, '-B', (Join-Path $at 'build'), '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_CXX_COMPILER=clang-cl')) -ne 0 -or
        (Run $LauncherLog 'cmake' @('--build', (Join-Path $at 'build'))) -ne 0) { Finish 46 "online play's $part did not compile (see launcher\launcher_build.log)" }
}
foreach ($program in $onlinePrograms) { if (-not (Test-Path -LiteralPath (Join-Path $Online $program))) { Finish 47 "$program was not produced (see launcher\launcher_build.log)" } }
Say 'online play built' 'Green'
# RB4.exe needs Microsoft's C++ runtime, which a new Windows does not have ("0xC0000135"): its files go next to it, from
# Visual Studio's folder of what may be shipped.
$runtime = @(Get-ChildItem -Path (Join-Path $vs 'VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT') -Directory -ErrorAction SilentlyContinue |
    Sort-Object { [version]$_.Parent.Parent.Name } | Select-Object -Last 1 |
    ForEach-Object { foreach ($file in 'msvcp140.dll', 'msvcp140_atomic_wait.dll', 'vcruntime140.dll', 'vcruntime140_1.dll') { Join-Path $_.FullName $file } })
if ($runtime.Count -ne 4 -or ($runtime | Where-Object { -not (Test-Path -LiteralPath $_) })) { Finish 45 "Visual Studio's C++ runtime (VC\Redist\MSVC) was not found" }
Set-Location -LiteralPath $Root

# --- 5. The package ---
Step 5 'Staging the package'
function Folder([string]$Path) { if (-not (Test-Path -LiteralPath $Path)) { New-Item -ItemType Directory -Path $Path | Out-Null }; $Path }
function CopyFiles([string]$From, [string]$Filter, [string]$To) {
    Folder $To | Out-Null
    Get-ChildItem -Path $From -Filter $Filter -File | Copy-Item -Destination $To -Force
}
function CopyTree([string]$From, [string]$To) {
    Folder $To | Out-Null
    Copy-Item -Path (Join-Path $From '*') -Destination $To -Recurse -Force
}
# Staged in the build tree, then copied into the release: no package folder is left next to Releases.
$Out = Join-Path $Root 'build\package'
if (Test-Path -LiteralPath $Out) { Remove-Item -LiteralPath $Out -Recurse -Force }
Folder $Out | Out-Null
Copy-Item -LiteralPath $native -Destination $Out -Force
# RB4Native.exe is now only a stand-in that starts RB4.exe (for the launchers of releases up to 0.7.2, whose updater
# wants a file of that name); RB4Recomp.exe (the stand-in for launchers up to 0.1.3) and RB4Game.dll are no longer shipped.
Copy-Item -LiteralPath $stub -Destination $Out -Force
foreach ($old in @('RB4Game.dll', 'RB4Recomp.exe')) {
    $path = Join-Path $Out $old
    if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force; Say "removed the old $old" }
}
Copy-Item -LiteralPath $launcher -Destination $Out -Force
Copy-Item -LiteralPath $gxnova -Destination $Out -Force
Copy-Item -LiteralPath (Join-Path $Src 'LICENSE') -Destination (Join-Path $Out 'LICENSE.txt') -Force
CopyFiles (Join-Path $Src 'LICENSES') '*' (Join-Path $Out 'licenses')
Copy-Item -LiteralPath (Join-Path $LauncherDir 'recomp_launcher\LICENSE') -Destination (Join-Path $Out 'licenses\RecompLauncher-MIT.txt') -Force
Copy-Item -LiteralPath (Join-Path $LauncherDir 'recomp_launcher\THIRD_PARTY_NOTICES.md') -Destination (Join-Path $Out 'licenses\RecompLauncher-THIRD_PARTY_NOTICES.md') -Force
foreach ($file in $runtime) { Copy-Item -LiteralPath $file -Destination $Out -Force }
Copy-Item -LiteralPath (Join-Path $Root 'README_package.txt') -Destination (Join-Path $Out 'README.txt') -Force
# The launcher's button glyphs (Xelu's free controller prompts, CC0) and fonts (SIL OFL) are inside gxnova.dll
# (launcher\res\launcher.rc), where RB4.exe's quit prompt reads them too: here their licenses.
CopyFiles (Join-Path $LauncherDir 'recomp_launcher\fonts') 'OFL-*.txt' (Join-Path $Out 'licenses')
# The native renderer's shader headers (RB4Recomp's own, NativeRenderer\shaders\include): RB4.exe compiles the game's
# material shaders against them, from the player's archives (the emulator's rb4/native_materials_source.h).
CopyTree (Join-Path $Root '..\NativeRenderer\shaders\include') (Join-Path $Out 'native_shaders\include')
# Online play: the scripts, the server and the built programs. No accounts: those are made in userdata\online\.
$onlineOut = Folder (Join-Path $Out 'online')
CopyFiles $Online '*.cmd' $onlineOut
CopyFiles $Online 'README.md' $onlineOut
foreach ($part in 'client', 'server') { CopyTree (Join-Path $Online $part) (Join-Path $onlineOut $part) }
CopyFiles (Join-Path $Online 'steam') 'valve.mjs' (Join-Path $onlineOut 'steam')
foreach ($program in $onlinePrograms) {
    Copy-Item -LiteralPath (Join-Path $Online $program) -Destination (Folder (Split-Path (Join-Path $onlineOut $program) -Parent)) -Force
}
# Node.js (MIT), which the server runs on: its own node.exe, in online\node\. Downloaded once into cache\, and used only
# when it is signed by the OpenJS Foundation, who make it.
$NodeVersion = 'v24.24.0'
$NodeExe = Join-Path (Folder (Join-Path $Root 'cache')) "node-$NodeVersion-win-x64.exe"
if (-not (Test-Path -LiteralPath $NodeExe)) {
    try {
        Say "downloading Node.js $NodeVersion"
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $ProgressPreference = 'SilentlyContinue'  # its bar makes a download many times slower
        Invoke-WebRequest -UseBasicParsing -Uri "https://nodejs.org/dist/$NodeVersion/win-x64/node.exe" -OutFile "$NodeExe.part"
        Move-Item -LiteralPath "$NodeExe.part" -Destination $NodeExe -Force
    } catch {
        Remove-Item -LiteralPath "$NodeExe.part" -Force -ErrorAction SilentlyContinue
        Finish 48 "Node.js could not be downloaded: $_"
    }
}
$signature = Get-AuthenticodeSignature -LiteralPath $NodeExe
if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'O="?OpenJS Foundation' -or (& $NodeExe --version) -ne $NodeVersion) {
    Finish 49 "$NodeExe is not Node.js $NodeVersion signed by the OpenJS Foundation: delete it and build again"
}
Copy-Item -LiteralPath $NodeExe -Destination (Join-Path (Folder (Join-Path $onlineOut 'node')) 'node.exe') -Force
Copy-Item -LiteralPath (Join-Path $Online 'third_party\node\LICENSE') -Destination (Join-Path $Out 'licenses\Node.js.txt') -Force
Say "Node.js $NodeVersion copied into online\node\"
Copy-Item -LiteralPath (Join-Path $Online 'third_party\raknet\LICENSE') -Destination (Join-Path $Out 'licenses\RakNet-BSD.txt') -Force
Copy-Item -LiteralPath (Join-Path $Online 'third_party\raknet\PATENTS') -Destination (Join-Path $Out 'licenses\RakNet-PATENTS.txt') -Force
# ForgeTool, the LibForge fork's command line (LGPL 2.1, in -LibForge): the Convert tab's converter, in
# forgetool\ next to the launcher. Built there with its build.ps1; skipped with a warning when it is not built.
$ForgeTool = Join-Path $LibForge 'LibForge\ForgeTool\bin\Release'
if (Test-Path -LiteralPath (Join-Path $ForgeTool 'ForgeTool.exe')) {
    CopyTree $ForgeTool (Join-Path $Out 'forgetool')
    Get-ChildItem -LiteralPath (Join-Path $Out 'forgetool') -Recurse -File | Where-Object { $_.Extension -in '.pdb', '.xml' } | Remove-Item -Force  # for developers
    Copy-Item -LiteralPath (Join-Path $LibForge 'LICENSE.txt') -Destination (Join-Path $Out 'licenses\LibForge-LGPL.txt') -Force
    Say "ForgeTool copied from $ForgeTool"
} else {
    Say "WARNING: ForgeTool is not built in ${ForgeTool}: no Convert tab converter" 'DarkYellow'
}
# Onyx (GPL v3, github.com/mtolly/onyx), its command line: Clone Hero songs are made into Rock Band 3 packages by it,
# then into add-ons by ForgeTool. Downloaded once into cache\ (its pinned release), copied into onyx\ next to the launcher.
$OnyxTag = '20261016'
$OnyxZip = Join-Path (Folder (Join-Path $Root 'cache')) "onyx-command-line-$OnyxTag-windows-x64.zip"
if (-not (Test-Path -LiteralPath $OnyxZip)) {
    try {
        Say "downloading Onyx $OnyxTag"
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        Invoke-WebRequest -UseBasicParsing -Uri "https://github.com/mtolly/onyx/releases/download/$OnyxTag/onyx-command-line-$OnyxTag-windows-x64.zip" -OutFile "$OnyxZip.part"
        Move-Item -LiteralPath "$OnyxZip.part" -Destination $OnyxZip -Force
    } catch {
        Remove-Item -LiteralPath "$OnyxZip.part" -Force -ErrorAction SilentlyContinue
        Say "WARNING: Onyx could not be downloaded ($_): Clone Hero songs will not convert" 'DarkYellow'
    }
}
if (Test-Path -LiteralPath $OnyxZip) {
    $onyxOut = Join-Path $Out 'onyx'
    if (Test-Path -LiteralPath $onyxOut) { Remove-Item -LiteralPath $onyxOut -Recurse -Force }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::ExtractToDirectory($OnyxZip, $onyxOut)
    # What only other games, its previews and its manual use: a Clone Hero song made into a Rock Band 3 package reads none
    # of it (tried without them on 2026-12-22, with this release of Onyx; try again with another).
    $resources = Join-Path $onyxOut "onyx-command-line-$OnyxTag-windows-x64\onyx-resources"
    foreach ($part in 'rb3-updates', 'magma-v1', 'makefsb4', 'xma2encode.exe', 'power-gig', 'player', 'readme-images', 'README.html',
        'models', 'textures', 'shaders', 'fonts', 'sfx', 'pkg-contents', 'raps', 'packed_codebooks_aoTuV_603.bin', '3d-config.yml',
        'reaper-preview.py', 'reaper-preview.eel') {
        Remove-Item -LiteralPath (Join-Path $resources $part) -Recurse -Force
    }
    Set-Content -LiteralPath (Join-Path $onyxOut 'SOURCE.txt') -Value "Onyx $OnyxTag (GNU GPL v3), without the resources of other games: source at https://github.com/mtolly/onyx/tree/$OnyxTag"
    Say "Onyx $OnyxTag copied into onyx\"
}
Say "package staged in $Out" 'Green'

# --- 6. The release ---
Step 6 'Writing the release folder and its zip'
# The package as it is shared, without anything of an install (no game, RB4Game.dll, add-ons or user data).
$name = "RB4PC-$version"
$Releases = [IO.Path]::GetFullPath((Join-Path $Root '..\Releases'))
Folder $Releases | Out-Null
$dist = Join-Path $Releases $name
if (Test-Path -LiteralPath $dist) { Remove-Item -LiteralPath $dist -Recurse -Force }
Folder $dist | Out-Null
foreach ($file in @('RB4.exe', 'RB4Native.exe', 'Rock Band 4 Launcher.exe', 'gxnova.dll', 'LICENSE.txt', 'README.txt') + ($runtime | Split-Path -Leaf)) {
    $path = Join-Path $Out $file
    if (Test-Path -LiteralPath $path) { Copy-Item -LiteralPath $path -Destination $dist -Force }
}
CopyTree (Join-Path $Out 'licenses') (Join-Path $dist 'licenses')
CopyTree (Join-Path $Out 'native_shaders') (Join-Path $dist 'native_shaders')
CopyTree (Join-Path $Out 'online') (Join-Path $dist 'online')
if (Test-Path -LiteralPath (Join-Path $Out 'onyx')) { CopyTree (Join-Path $Out 'onyx') (Join-Path $dist 'onyx') }
if (Test-Path -LiteralPath (Join-Path $Out 'forgetool\ForgeTool.exe')) {
    CopyTree (Join-Path $Out 'forgetool') (Join-Path $dist 'forgetool')
    # Its source: where it is on GitHub when this commit has been pushed, else with the release.
    $commit = & git -C $LibForge rev-parse HEAD
    if (& git -C $LibForge branch -r --contains $commit) {
        Set-Content -LiteralPath (Join-Path $dist 'forgetool\SOURCE.txt') -Value "ForgeTool (GNU LGPL v2.1): source at https://github.com/Jacxpearce/LibForge/tree/$commit"
    } else {
        Say "WARNING: LibForge's last commit is not on GitHub: its source goes into the release (2 MB)" 'DarkYellow'
        Run $AllLog 'git' @('-C', $LibForge, 'archive', '--format=zip', '-o', (Join-Path $dist 'forgetool\source.zip'), 'HEAD') | Out-Null
    }
}
# The zip with '/' between folders (Compress-Archive of Windows PowerShell 5.1 writes '\', which the launcher's
# updater would not take): .NET's ZipFile, the files at the archive's top.
$zip = Join-Path $Releases "$name.zip"
if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[AppContext]::SetSwitch('Switch.System.IO.Compression.ZipFile.UseBackslash', $false)  # PowerShell 5.1's default is '\'
[IO.Compression.ZipFile]::CreateFromDirectory($dist, $zip)
Say "release written to $dist (and $name.zip)" 'Green'

Finish 0 "Rock Band 4 PC $version is built: ..\Releases\$name to play, ..\Releases\$name.zip to share"
