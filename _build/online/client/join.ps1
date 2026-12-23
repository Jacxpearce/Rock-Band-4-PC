# Joins a friend's game with the invitation they sent (client/package.mjs makes it), then plays (play.ps1).
# Only the account and Valve's file are taken out of the zip. Any program comes from this installation.
param([string]$Invitation, [switch]$NoStart)
$ErrorActionPreference = 'Stop'
$Game = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$Folder = Join-Path $Game 'userdata\online\friend'
$playerFile = Join-Path $Folder 'player.json'
$Hidden = $env:RB4_ONLINE_HIDDEN -eq '1' # run by the launcher, without a window
if ($Hidden) { . (Join-Path $PSScriptRoot 'ask.ps1') }
function Stop-With($Message) { Write-Host "`n$Message" -ForegroundColor Yellow; exit 1 }

if (-not $Invitation -and (Test-Path -LiteralPath $playerFile)) {
    $known = [IO.File]::ReadAllText($playerFile) | ConvertFrom-Json
    if ($Hidden) {
        $ask = -not (Ask-YesNo "Join the same friend as last time, as $($known.online_id)?`n`nNo: choose another invitation.")
    } else {
        $answer = Read-Host "Press Enter to join the same friend as last time, as $($known.online_id), or type N for another invitation"
        $ask = $answer.Trim() -ieq 'n'
    }
} else {
    $ask = -not $Invitation
}
if ($ask) {
    Add-Type -AssemblyName System.Windows.Forms
    $dialog = New-Object System.Windows.Forms.OpenFileDialog
    $dialog.Title = 'Choose the invitation your friend sent you'
    $dialog.Filter = 'Invitations (RB4PC Online*.zip)|RB4PC Online*.zip|Zip files (*.zip)|*.zip'
    $dialog.InitialDirectory = Join-Path $env:USERPROFILE 'Downloads'
    $owner = New-Object System.Windows.Forms.Form -Property @{ TopMost = $true }
    if ($dialog.ShowDialog($owner) -ne 'OK') { exit 0 }
    $Invitation = $dialog.FileName
}

if ($Invitation) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = [IO.Compression.ZipFile]::OpenRead($Invitation)
    try {
        $entries = @{}
        foreach ($entry in $zip.Entries) { $entries[$entry.FullName -replace '^\./', ''] = $entry }
        $account = $entries['player.json']
        if (-not $account -or $account.Length -gt 4096) { Stop-With 'This is not an invitation to play online.' }
        $reader = New-Object IO.StreamReader($account.Open())
        try { $read = $reader.ReadToEnd() | ConvertFrom-Json } finally { $reader.Dispose() }
        if ("$($read.online_id)" -notmatch '^[A-Za-z][A-Za-z0-9_-]{2,15}$' -or -not $read.password -or
            "$($read.server)" -notmatch '^\d{1,3}(\.\d{1,3}){3}$') { Stop-With 'This invitation cannot be read. Ask your friend for a new one.' }
        $dll = Join-Path $Game 'online\steam\build\steam_api64.dll'
        if ($read.steam -and -not (Test-Path -LiteralPath $dll)) {
            $packed = $entries['steam_api64.dll']
            if (-not $packed) { Stop-With 'The invitation has no steam_api64.dll. Ask your friend for a new one.' }
            $taken = "$dll.new.dll"
            [IO.Compression.ZipFileExtensions]::ExtractToFile($packed, $taken, $true)
            $signature = Get-AuthenticodeSignature -LiteralPath $taken
            if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'O=Valve Corp') {
                Remove-Item -LiteralPath $taken -Force
                Stop-With "The invitation's steam_api64.dll is not signed by Valve, so it was not used."
            }
            Move-Item -LiteralPath $taken -Destination $dll -Force
        }
    } finally {
        $zip.Dispose()
    }
    New-Item -ItemType Directory -Force $Folder | Out-Null
    $player = [ordered]@{ online_id = $read.online_id; password = $read.password; server = $read.server; steam = [bool]$read.steam }
    [IO.File]::WriteAllText($playerFile, (ConvertTo-Json $player))
}
& (Join-Path $PSScriptRoot 'play.ps1') -Folder $Folder -NoStart:$NoStart
exit $LASTEXITCODE
