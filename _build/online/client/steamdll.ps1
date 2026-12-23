# Finds Valve's steam_api64.dll on this PC and copies it to -To: most Steam games come with one. It has to be new
# enough for steam/src/steam.cpp, and signed by Valve. Nothing is changed in the games.
param([Parameter(Mandatory)][string]$To, [string[]]$Libraries)
$ErrorActionPreference = 'Stop'
$needed = 'SteamAPI_ISteamNetworkingSockets_ConnectP2P', 'SteamAPI_ManualDispatch_Init'

if (-not $Libraries) {
    $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
    if (-not $steam) { exit 1 }
    $Libraries = @($steam)
    $list = Join-Path $steam 'steamapps\libraryfolders.vdf'
    if (Test-Path -LiteralPath $list) {
        foreach ($found in [regex]::Matches([IO.File]::ReadAllText($list), '"path"\s+"([^"]+)"')) {
            $Libraries += $found.Groups[1].Value -replace '\\\\', '\'
        }
    }
}
$games = $Libraries | ForEach-Object { Join-Path $_ 'steamapps\common' } | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -Unique
Write-Host 'Looking for a file of Valve''s (steam_api64.dll) in your Steam games. This happens once.'
$files = $games | ForEach-Object { Get-ChildItem -LiteralPath $_ -Filter 'steam_api64.dll' -Recurse -Depth 7 -File -ErrorAction SilentlyContinue }
foreach ($file in $files | Sort-Object LastWriteTime -Descending) {
    if ($file.Length -gt 4MB) { continue }
    $text = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($file.FullName))
    if ($needed | Where-Object { -not $text.Contains($_) }) { continue }
    $signature = Get-AuthenticodeSignature -LiteralPath $file.FullName
    if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'O=Valve Corp') { continue }
    Copy-Item -LiteralPath $file.FullName -Destination $To -Force
    Write-Host "Using the one of $($file.FullName)"
    exit 0
}
exit 1
