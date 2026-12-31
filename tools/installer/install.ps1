# VCPDFR installer. You don't need it: copying everything in this zip's mods folder into the game's mods folder does the same
# (INSTALL.txt). Your settings, career and keys (vcpdfr.ini) are never touched. Nothing is downloaded.
#   install.bat                      finds the mods folder of the launchers on this PC, or asks for it
#   install.ps1 -ModsDir <folder>    or names it
param([string]$ModsDir, [string[]]$SearchRoot)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$from = Join-Path $here 'mods'
if (-not (Test-Path -LiteralPath (Join-Path $from 'VCPDFR.asi'))) { Write-Host 'Unpack the whole zip first, then run install.bat from the unpacked folder.'; exit 1 }

# Where launchers keep mods when it isn't next to the game's program. From docs/wiki/Installing.md: keep the two the same.
function Get-KnownDirs {
    $local, $roaming = $env:LOCALAPPDATA, $env:APPDATA
    if ($env:LARP_MODS_DIR) { $env:LARP_MODS_DIR }
    foreach ($n in 'Suspect', 'vodka-continued', 'tequila-n', 'larp-more-better', 'larp-more-better\bin', 'larp', 'darner', 'leonida', 'clancy',
                   'victory', 'VODKA', 'AmericasLauncher\sources\vodka\target\release', 'CNF-Larp-Community', 'CNF-Larp-AMD', 'minixs', 'revictory') {
        "$local\$n\mods"
    }
    foreach ($n in 'app.vglalala.vodka-rdna', 'app.kovak') { "$roaming\$n\mods" }
    if ($env:DARNER_HOME) { "$env:DARNER_HOME\mods" }
    if ($env:VICTORY_HOME) { "$env:VICTORY_HOME\mods" }
    Get-ChildItem "$local\VIctoryBogdy\launcher\versions" -Directory -ErrorAction SilentlyContinue | ForEach-Object { "$($_.FullName)\mods" }
}

# The mods folders next to the launchers' programs, looked for a few folders deep. Only looks, changes nothing.
function Find-BesidePrograms([string[]]$roots) {
    $programs = 'vodka-continued.exe', 'tequila.exe', 'larp.exe', 'leonida.exe', 'clancy.exe', 'darner.exe', 'vodka.exe', 'victory.exe',
                'victory-amd.exe', 'victory-nvidia.exe', 'victory-intel.exe'
    $skip = 'Windows', 'ProgramData', 'AppData', '$Recycle.Bin', 'System Volume Information', 'node_modules', '.git'
    $level = @($roots)
    for ($depth = 0; $depth -le 4 -and $level; $depth++) {
        $next = New-Object System.Collections.Generic.List[string]
        foreach ($d in $level) {
            foreach ($exe in $programs) {
                if ([IO.File]::Exists([IO.Path]::Combine($d, $exe))) {
                    [IO.Path]::Combine($d, 'mods')
                    if ((Split-Path $d -Leaf) -eq 'bin') { Join-Path (Split-Path $d -Parent) 'mods' }
                    break
                }
            }
            try { foreach ($sub in [IO.Directory]::GetDirectories($d)) { if ($skip -notcontains [IO.Path]::GetFileName($sub)) { $next.Add($sub) } } } catch { }
        }
        $level = $next.ToArray()
    }
}

function Select-Folder {
    Add-Type -AssemblyName System.Windows.Forms
    $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
    $dlg.Description = 'Pick the game''s mods folder (where ViceHook.dll and .asi mods go)'
    if ($dlg.ShowDialog() -eq 'OK') { Confirm-Folder $dlg.SelectedPath }
}

# A picked folder is easily one too high: then the game never finds the mod.
function Confirm-Folder([string]$dir) {
    if ((Split-Path $dir -Leaf) -eq 'mods' -or (Test-Path -LiteralPath (Join-Path $dir 'ViceHook.dll'))) { return $dir }
    $inside = Join-Path $dir 'mods'
    if (Test-Path -LiteralPath $inside -PathType Container) {
        Write-Host "There's a mods folder in the one you picked, so that one is used."
        return $inside
    }
    Write-Host "This doesn't look like a mods folder: it isn't called mods, and ViceHook.dll isn't in it."
    Write-Host "  $dir"
    if ("$(Read-Host 'Install there anyway? Y or N (Enter: N)')".Trim() -eq 'y') { return $dir }
}

function Find-ModsDirs {
    $near = Split-Path $here -Parent
    if ($near -and (Test-Path -LiteralPath (Join-Path $near 'ViceHook.dll'))) { return $near }  # unpacked in the mods folder itself
    Write-Host 'Looking for your mods folder...'
    if (-not $SearchRoot) { $SearchRoot = @([IO.DriveInfo]::GetDrives() | Where-Object { $_.DriveType -eq 'Fixed' -and $_.IsReady } | ForEach-Object { $_.Name }) }
    $seen = @{}
    $found = @(foreach ($d in @(Get-KnownDirs) + @(Find-BesidePrograms $SearchRoot)) {
        if (-not $d -or -not (Test-Path -LiteralPath $d -PathType Container)) { continue }
        $full = [IO.Path]::GetFullPath($d).TrimEnd('\')
        if ($seen[$full.ToLower()]) { continue }
        $seen[$full.ToLower()] = $true
        $log = Get-Item -LiteralPath (Join-Path $full 'ViceHook.log') -ErrorAction SilentlyContinue
        [pscustomobject]@{ Dir = $full; Hook = (Test-Path -LiteralPath (Join-Path $full 'ViceHook.dll'))
                           Played = $(if ($log) { $log.LastWriteTime } else { [datetime]::MinValue }) }
    })
    # Folders with ViceHook are the ones in use. The one played last comes first.
    if ($found | Where-Object Hook) { $found = @($found | Where-Object Hook) }
    $found = @($found | Sort-Object Played -Descending)
    if (-not $found) { Write-Host 'None found. Pick it yourself in the window that opens.'; return (Select-Folder) }
    if ($found.Count -eq 1 -and $found[0].Hook) { return $found[0].Dir }
    Write-Host ''
    for ($i = 0; $i -lt $found.Count; $i++) { Write-Host ("  {0}. {1}" -f ($i + 1), $found[$i].Dir) }
    $answer = "$(Read-Host 'Which one? A number, A for all, P to pick another folder (Enter: 1)')".Trim()
    if ($answer -eq '') { return $found[0].Dir }
    if ($answer -eq 'a') { return $found.Dir }
    if ($answer -eq 'p') { return (Select-Folder) }
    if ($answer -match '^\d{1,3}$' -and [int]$answer -ge 1 -and [int]$answer -le $found.Count) { return $found[[int]$answer - 1].Dir }
}

$targets = @(if ($ModsDir) { $ModsDir } else { Find-ModsDirs })
if (-not $targets -or ($targets | Where-Object { -not (Test-Path -LiteralPath $_ -PathType Container) })) {
    Write-Host 'No mods folder: nothing installed. INSTALL.txt says how to do it by hand.'; exit 1
}

# Nothing half copied: a file the running game holds stops it before anything has changed.
foreach ($ModsDir in $targets) {
    $asi = Join-Path $ModsDir 'VCPDFR.asi'
    if (Test-Path -LiteralPath $asi) {
        try { [IO.File]::Open($asi, 'Open', 'ReadWrite', 'None').Dispose() }
        catch { Write-Host 'The game is running. Close it and run this again: nothing was changed.'; exit 1 }
    }
}

foreach ($ModsDir in $targets) {
Write-Host "Mods folder: $ModsDir"
Get-ChildItem -LiteralPath $from -Force | Copy-Item -Destination $ModsDir -Recurse -Force
Write-Host 'VCPDFR and VCLS (lights and sirens) are installed.'

# VCPDFR stays off while LPDFR is there. It's put aside, not deleted.
$old = Join-Path $ModsDir 'LPDFR.asi'
if (Test-Path -LiteralPath $old) {
    $aside = Join-Path $ModsDir 'LPDFR-backup'
    New-Item -ItemType Directory -Force $aside | Out-Null
    Move-Item -LiteralPath $old (Join-Path $aside 'LPDFR.asi.off') -Force
    Write-Host 'LPDFR.asi was moved to the LPDFR-backup folder: two police mods can''t run together.'
}

if (Test-Path -LiteralPath (Join-Path $ModsDir 'ViceHook.dll')) {
    Write-Host 'Make sure ViceHook is 0.36.0 or newer: https://github.com/0x000NULL/vicehook/releases/latest'
} else {
    Write-Host 'ONE MORE THING: VCPDFR needs ViceHook. Get the newest from https://github.com/0x000NULL/vicehook/releases/latest'
    Write-Host 'and copy bin\ViceHook.dll from it into the mods folder above.'
}
}
Write-Host 'Done. Start the game and load story mode: VCPDFR starts by itself. Press M.'
