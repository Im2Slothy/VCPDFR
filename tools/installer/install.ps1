# VCPDFR installer: copies everything in this zip's mods folder into the game's mods folder. Your settings, career and
# keys (vcpdfr.ini) are never touched.
#   install.bat                      finds or asks for the mods folder
#   install.ps1 -ModsDir <folder>    or names it
param([string]$ModsDir)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$from = Join-Path $here 'mods'
if (-not (Test-Path (Join-Path $from 'VCPDFR.asi'))) { Write-Host 'Unpack the whole zip first, then run install.bat from the unpacked folder.'; exit 1 }

function Find-ModsDir {
    # The launchers' own places (with several, the one played last), the folder this was unpacked in, else one the player picks.
    $known = foreach ($n in 'vodka-continued', 'tequila-n') {
        $d = Join-Path $env:LOCALAPPDATA "$n\mods"
        if (Test-Path (Join-Path $d 'ViceHook.dll')) {
            $log = Get-Item (Join-Path $d 'ViceHook.log') -ErrorAction SilentlyContinue
            [pscustomobject]@{ Dir = $d; Played = $(if ($log) { $log.LastWriteTime } else { [datetime]::MinValue }) }
        }
    }
    if ($known) { return ($known | Sort-Object Played -Descending | Select-Object -First 1).Dir }
    $d = Split-Path $here -Parent
    if ($d -and (Test-Path (Join-Path $d 'ViceHook.dll'))) { return $d }
    Add-Type -AssemblyName System.Windows.Forms
    $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
    $dlg.Description = 'Pick the game''s mods folder (where ViceHook.dll and .asi mods go)'
    if ($dlg.ShowDialog() -eq 'OK') { return $dlg.SelectedPath }
    return $null
}

if (-not $ModsDir) { $ModsDir = Find-ModsDir }
if (-not $ModsDir -or -not (Test-Path $ModsDir -PathType Container)) { Write-Host 'No mods folder: nothing installed.'; exit 1 }
Write-Host "Mods folder: $ModsDir"

# Nothing half copied: a file the running game holds stops it before anything has changed.
$asi = Join-Path $ModsDir 'VCPDFR.asi'
if (Test-Path $asi) {
    try { [IO.File]::Open($asi, 'Open', 'ReadWrite', 'None').Dispose() }
    catch { Write-Host 'The game is running. Close it and run this again: nothing was changed.'; exit 1 }
}
Copy-Item (Join-Path $from '*') $ModsDir -Recurse -Force
Write-Host 'VCPDFR and VCLS (lights and sirens) are installed.'

# VCPDFR stays off while LPDFR is there. It's put aside, not deleted.
$old = Join-Path $ModsDir 'LPDFR.asi'
if (Test-Path $old) {
    $aside = Join-Path $ModsDir 'LPDFR-backup'
    New-Item -ItemType Directory -Force $aside | Out-Null
    Move-Item $old (Join-Path $aside 'LPDFR.asi.off') -Force
    Write-Host 'LPDFR.asi was moved to the LPDFR-backup folder: the two can''t run together. Your career and settings come along.'
}

if (Test-Path (Join-Path $ModsDir 'ViceHook.dll')) {
    Write-Host 'Make sure ViceHook is 0.36.0 or newer: https://github.com/0x000NULL/vicehook/releases/latest'
} else {
    Write-Host 'ONE MORE THING: VCPDFR needs ViceHook. Get the newest from https://github.com/0x000NULL/vicehook/releases/latest'
    Write-Host 'and copy bin\ViceHook.dll from it into the mods folder above.'
}
Write-Host 'Done. Start the game and load story mode: VCPDFR starts by itself. Press M.'
