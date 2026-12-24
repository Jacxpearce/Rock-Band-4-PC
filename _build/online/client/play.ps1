# Plays Rock Band 4 on an RB4PC Online server, from a folder of its own: this one's "user" folder has
# the settings, account and saves, so nothing of the normal game changes. Deleting the folder undoes it.
# player.json has the account and the server's address.
param(
    [string]$Folder,
    [string]$Server,     # this PC's own server, started by host.mjs
    [string]$OnlineId,   # another name than player.json's, for the friend who is joined
    [switch]$NoStart     # only prepare the folder; asks nothing
)
$ErrorActionPreference = 'Stop'
$Game = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent # the folder with game_code
$IdentityPort = 31313
$WebApiPort = 31315
$ApiPort = 8460
$ExeName = 'RB4.exe'
$SteamQuitEvent = 'Local\rb4pc_steam_join_quit' # steam/src/join.cpp
# Hosts the game is built to contact. The server answers for all of them, so it contacts no one else.
$GameHosts = 'rb-rivals-prod-p16.hmxservices.com', 'rb-rivals-dev.hmxservices.com',
    'rb-cdn-dev.hmxservices.com', 'rb4-activityfeed.s3.amazonaws.com'

# Run by the launcher, without a window: what is said goes to its Online tab, what is asked gets a box of its own, and
# its Stop button makes this file.
$Hidden = $env:RB4_ONLINE_HIDDEN -eq '1'
$StopFile = Join-Path $Game 'userdata\online\stop'
if ($Hidden) { . (Join-Path $PSScriptRoot 'ask.ps1') }
# Before the game runs: stopped, or the launcher closed, which leaves nobody to see this wait.
function Test-Stop {
    if (-not $Hidden) { return }
    $gone = $env:RB4_LAUNCHER_PID -and -not (Get-Process -Id $env:RB4_LAUNCHER_PID -ErrorAction SilentlyContinue)
    if ($gone -or (Test-Path -LiteralPath $StopFile)) { Stop-Steam; Write-Host 'Stopped.'; exit 0 }
}

function Read-Json($Path) { [IO.File]::ReadAllText($Path) | ConvertFrom-Json }
function Write-Json($Path, $Value) { [IO.File]::WriteAllText($Path, (ConvertTo-Json $Value -Depth 50)) }
function Set-Value($Object, $Name, $Value) { $Object | Add-Member -NotePropertyName $Name -NotePropertyValue $Value -Force }
function Stop-With($Message) { Stop-Steam; Write-Host "`n$Message" -ForegroundColor Yellow; exit 1 }

# Playing through Steam: a program in its own window gives this PC the server's ports.
$script:steam = $null
function Start-Steam {
    if ($script:steam -and -not $script:steam.HasExited) { return }
    $build = Join-Path (Split-Path $PSScriptRoot -Parent) 'steam\build'
    $script:steam = Start-Process -FilePath (Join-Path $build 'steam_join.exe') -ArgumentList "--listen=$($player.server)" -WorkingDirectory $build -PassThru -NoNewWindow:$Hidden
}
function Stop-Steam {
    if (-not $script:steam -or $script:steam.HasExited) { return }
    try { [void][Threading.EventWaitHandle]::OpenExisting($SteamQuitEvent).Set() } catch { }
    if (-not $script:steam.WaitForExit(3000)) { $script:steam.Kill() }
}

# The server greets every connection with a 3. Another program on the port would not.
function Test-Server($Address) {
    $client = New-Object Net.Sockets.TcpClient
    try {
        if (-not $client.ConnectAsync($Address, $IdentityPort).Wait(5000)) { return $false }
        $stream = $client.GetStream()
        $stream.ReadTimeout = 3000
        return $stream.ReadByte() -eq 3
    } catch {
        return $false
    } finally {
        $client.Close()
    }
}

$playerFile = Join-Path $Folder 'player.json'
if (-not (Test-Path -LiteralPath $playerFile)) { Stop-With "There is no player in $Folder." }
$player = Read-Json $playerFile

if (-not (Test-Path -LiteralPath (Join-Path $Game 'game_code\eboot.bin'))) { Stop-With 'Rock Band 4 is not installed here yet. Install it with Rock Band 4 Launcher first.' }
if ($Server) { Set-Value $player 'server' $Server }

$exe = Join-Path $Game $ExeName
if (-not (Test-Path -LiteralPath $exe)) { Stop-With "$ExeName is missing. If Windows Security removed it, see its Protection history." }

$user = Join-Path $Folder 'user'
if (-not (Test-Path -LiteralPath (Join-Path $user 'users.json'))) {
    # Where the normal game keeps its own, only ever read.
    $base = Join-Path $Game 'user'
    if (-not (Test-Path -LiteralPath $base)) { $base = Join-Path $env:APPDATA 'RB4Recomp' }
    foreach ($name in 'config.json', 'users.json') {
        if (-not (Test-Path -LiteralPath (Join-Path $base $name))) { Stop-With 'Start the normal game once from Rock Band 4 Launcher, close it, then start this again.' }
    }
    New-Item -ItemType Directory -Force $user | Out-Null
    foreach ($name in 'cache', 'input_config', 'keys.json', 'config.json', 'users.json') {
        $from = Join-Path $base $name
        if (Test-Path -LiteralPath $from) { Copy-Item -LiteralPath $from -Destination $user -Recurse -Force }
    }
}

if ($player.steam -and -not $NoStart) {
    Start-Steam
    if ($Hidden) { Write-Host 'Waiting for the connection to your friend.' }
    else { Write-Host 'Waiting for the connection to your friend. The Steam window says how it goes.' }
    while (-not (Test-Server $player.server)) {
        Test-Stop
        if ($script:steam.HasExited) {
            if ($Hidden) { Stop-With 'There is no connection through Steam. The line above says why.' }
            [void](Read-Host 'The Steam window was closed. Press Enter to try again')
            Start-Steam
        }
        Start-Sleep 1
    }
}
# This PC's own server ($Server) has answered client/host.mjs just before: not asked again.
while (-not $NoStart -and -not $Server -and -not (Test-Server $player.server)) {
    Test-Stop
    if ($Hidden) {
        if (Ask-YesNo ("The server at $($player.server) does not answer. Check that your friend is hosting (their launcher's Online tab), " +
                "and that both of you are connected to the same VPN network.`n`nTry again?")) { continue }
        Stop-With "The server at $($player.server) does not answer."
    }
    Write-Host "`nThe server at $($player.server) does not answer. Check that:" -ForegroundColor Yellow
    Write-Host '  - your friend is hosting (their launcher''s Online tab), and the server window is open'
    Write-Host '  - both of you are connected to the same VPN network'
    $answer = Read-Host 'Press Enter to try again, or type another address'
    if ($answer.Trim()) { Set-Value $player 'server' $answer.Trim() }
}
# Through Steam the host's server knows a player it has not seen by the name and password they bring, and makes
# the account (server/api.mjs, #join). Nobody has to be invited.
while ($player.steam -and -not $NoStart) {
    $answer = $null
    try {
        $answer = Invoke-RestMethod -Method Post -Uri "http://$($player.server):$ApiPort/rb4pc/join" -ContentType 'application/json' `
            -Body (ConvertTo-Json @{ online_id = $player.online_id; password = $player.password }) -TimeoutSec 15
    } catch { } # an older server: it knows only who was invited
    if (-not $answer -or $answer.result -eq 'ok') { break }
    $question = "The name $($player.online_id) is taken on your friend's server. Another one (3 to 16 letters, digits, - or _)"
    if ($Hidden) {
        $name = Ask-Text $question
        if (-not $name) { Stop-With "The name $($player.online_id) is taken on your friend's server." }
    } else {
        $name = (Read-Host $question).Trim()
    }
    if ($name -match '^[A-Za-z][A-Za-z0-9_-]{2,15}$') { Set-Value $player 'online_id' $name }
}
Write-Json $playerFile $player

$configFile = Join-Path $user 'config.json'
$config = Read-Json $configFile
if (-not $config.Network) { Set-Value $config 'Network' (New-Object PSObject) }
Set-Value $config.Network 'connected_to_network' $true
Set-Value $config.Network 'shad_net_enabled' $true
Set-Value $config.Network 'shadnet_server' "$($player.server):$IdentityPort"
Set-Value $config.Network 'shadnet_webapi_server' "http://$($player.server):$WebApiPort"
Set-Value $config.Network 'enable_upnp' $false
Write-Json $configFile $config

# The emulator signs in with what is in this file, so the password is in it as plain text.
$usersFile = Join-Path $user 'users.json'
$users = Read-Json $usersFile
if (-not $OnlineId) { $OnlineId = $player.online_id }
foreach ($entry in $users.Users.user) {
    $first = $entry.player_index -eq 1
    Set-Value $entry 'shadnet_enabled' $first
    if ($first) {
        Set-Value $entry 'user_name' $OnlineId
        Set-Value $entry 'shadnet_npid' $OnlineId
        Set-Value $entry 'shadnet_password' $player.password
    }
}
Write-Json $usersFile $users

$overrides = [ordered]@{}
foreach ($name in $GameHosts) { $overrides[$name] = "http://$($player.server):$ApiPort" }
Write-Json (Join-Path $user 'host_overrides.json') $overrides

if ($NoStart) { exit 0 }
Write-Host "Starting Rock Band 4 as $($player.online_id). This can take a minute."
$env:RB4_USER_DIR = $user # RB4.exe takes this folder in place of its own user\
$process = Start-Process -FilePath $exe -WorkingDirectory $Game -PassThru
if ($process.WaitForExit(20000)) {
    Stop-With "The game closed again. Its logs are in $(Join-Path $Folder 'logs')."
}
if ($Hidden) {
    # Everything ends with the game. Stopped before that, the game stays open, without its connection.
    while (-not $process.WaitForExit(1000)) {
        if (Test-Path -LiteralPath $StopFile) { break }
        # Hosting ends with the launcher too (host.mjs).
        if ($Server -and $env:RB4_LAUNCHER_PID -and -not (Get-Process -Id $env:RB4_LAUNCHER_PID -ErrorAction SilentlyContinue)) { break }
    }
    Stop-Steam
    Write-Host 'Online play has ended.'
    exit 0
}
if ($player.steam) {
    Write-Host 'Leave this window and the Steam window open while you play. Both close with the game.'
    $process.WaitForExit()
    Stop-Steam
}
