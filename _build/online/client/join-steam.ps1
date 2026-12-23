# Joins a Steam friend who hosts, without an invitation: this PC makes up the player's name and password, and
# play.ps1 has the host's server make the account, once Steam connects the two.
$ErrorActionPreference = 'Stop'
$Game = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$Folder = Join-Path $Game 'userdata\online\friend'
$playerFile = Join-Path $Folder 'player.json'
$Hidden = $env:RB4_ONLINE_HIDDEN -eq '1' # run by the launcher, without a window
if ($Hidden) { . (Join-Path $PSScriptRoot 'ask.ps1') }

$dll = Join-Path $Game 'online\steam\build\steam_api64.dll'
if (-not (Test-Path -LiteralPath $dll)) {
    & (Join-Path $PSScriptRoot 'steamdll.ps1') -To $dll
    if (-not (Test-Path -LiteralPath $dll)) {
        Write-Host "`nPlaying through Steam needs a file of Valve's, steam_api64.dll, and none of your Steam games has one that" -ForegroundColor Yellow
        Write-Host 'is new enough. Install a newer one (a free game will do), or ask your friend for an invitation: it has the file.' -ForegroundColor Yellow
        exit 1
    }
}
$player = $null
if (Test-Path -LiteralPath $playerFile) { $player = [IO.File]::ReadAllText($playerFile) | ConvertFrom-Json }
if (-not $player -or -not $player.steam) {
    # The launcher's profile name, as far as it can be an online one (toOnlineId in player.mjs).
    $options = Join-Path $Game 'rb4_options.toml'
    $name = ''
    if ((Test-Path -LiteralPath $options) -and [IO.File]::ReadAllText($options) -match '(?m)^rb4_profile_name\s*=\s*"(.*)"') {
        $name = $Matches[1] -replace '[^A-Za-z0-9_-]', '' -replace '^[^A-Za-z]+', ''
        $name = $name.Substring(0, [Math]::Min(16, $name.Length))
    }
    while ($name -notmatch '^[A-Za-z][A-Za-z0-9_-]{2,15}$') {
        $question = 'Your name online (3 to 16 letters, digits, - or _, a letter first)'
        if ($Hidden) {
            $name = Ask-Text $question
            if (-not $name) { Write-Host 'No name was given, so nothing was started.'; exit 1 }
        } else {
            $name = (Read-Host $question).Trim()
        }
    }
    $random = New-Object byte[] 18
    $source = [Security.Cryptography.RandomNumberGenerator]::Create()
    $source.GetBytes($random)
    $source.Dispose()
    $player = [ordered]@{
        online_id = $name; password = [Convert]::ToBase64String($random).Replace('+', '-').Replace('/', '_')
        server = '127.0.0.1'; steam = $true
    }
    New-Item -ItemType Directory -Force $Folder | Out-Null
    [IO.File]::WriteAllText($playerFile, (ConvertTo-Json $player))
}
& (Join-Path $PSScriptRoot 'play.ps1') -Folder $Folder
exit $LASTEXITCODE
