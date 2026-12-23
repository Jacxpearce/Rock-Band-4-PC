# Questions in boxes of their own. The launcher runs these scripts without a window (RB4_ONLINE_HIDDEN).
#     ask.ps1 -Question "..."   asks yes or no: the exit code is 0 for yes
param([string]$Question)
Add-Type -AssemblyName System.Windows.Forms, Microsoft.VisualBasic
function Ask-YesNo($Text) {
    $owner = New-Object System.Windows.Forms.Form -Property @{ TopMost = $true } # or the box opens behind the launcher
    try { return [System.Windows.Forms.MessageBox]::Show($owner, $Text, 'Rock Band 4 online', 'YesNo', 'Question') -eq 'Yes' }
    finally { $owner.Dispose() }
}
function Ask-Text($Text) { return [Microsoft.VisualBasic.Interaction]::InputBox($Text, 'Rock Band 4 online').Trim() }
if ($Question) { if (Ask-YesNo $Question) { exit 0 } else { exit 1 } }
