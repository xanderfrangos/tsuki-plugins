# Copies built plugins into a Tsuki folder, or removes them again.
#   .\install.ps1                              all built plugins, into ..\Tsuki\target\Tsuki
#   .\install.ps1 timestamp-pacing scaler      only these
#   .\install.ps1 -Remove                      take out everything this script can install
#   .\install.ps1 -Launcher gamepad            start Tsuki with the Gamepad UI from now on
#   .\install.ps1 -Launcher tsuki              start it with Tsuki's launcher
# Installing gamepad-ui doesn't switch to it. Settings from before the plugins were
# renamed move to the new names, and settings a plugin no longer has are cleared. Rebuilding Tsuki replaces its folder, so run this again afterwards.
param([Parameter(Position = 0, ValueFromRemainingArguments)][string[]]$Plugin, [string]$Tsuki = "$PSScriptRoot\..\Tsuki\target\Tsuki", [switch]$Remove, [ValidateSet('gamepad', 'tsuki')][string]$Launcher)
$ErrorActionPreference = 'Stop'
$built = "$PSScriptRoot\build\plugins"
if (!(Test-Path "$Tsuki\moonlight-7.exe")) { throw "There is no Tsuki in $Tsuki" }
$Tsuki = (Resolve-Path $Tsuki).Path
if (!(Test-Path $built)) { throw 'Run build.ps1 first' }
$onlyLauncher = $Launcher -and !$Plugin -and !$Remove
if ($onlyLauncher) { $Plugin = 'gamepad-ui' } elseif (!$Plugin) { $Plugin = (Get-ChildItem $built -Directory).Name }
foreach ($name in $Plugin) { if (!(Test-Path "$built\$name")) { throw "$name is not built" } }
if (Get-Process | Where-Object { "$($_.Path)".StartsWith("$Tsuki\", 'OrdinalIgnoreCase') }) { throw "Close Tsuki first. It is running from $Tsuki." }
$core = "$Tsuki\core-plugins"; $ui = "$Tsuki\UI\core-plugins"

# The names each plugin had before "xanderfrangos" was part of them
$renamed = @{
    'timestamp-pacing' = 'core.vrr.timestamp'
    'scaler' = 'core.video-draw.scaler', 'core.video-filter.scaler'
    'audio-buffer' = 'core.audio-output.buffer'
    'controllers' = 'core.controller-source.pads', 'core.desktop-input.moonlight-menu', 'core.video-draw.moonlight-menu'
    'graphs' = 'core.video-draw.graphs', 'core.session-hooks.graphs', 'core.client-protocol.graphs'
}
function Get-NewName([string]$old) { $parts = $old.Split('.'); "$($parts[0]).$($parts[1]).xanderfrangos.$($parts[2])" }
function Remove-Old([string]$name) {
    foreach ($id in $renamed[$name]) {
        $binding = ($id -replace '^core\.', '') -replace '^vrr\.', 'video-pacing.'
        Remove-Item "$core\$binding.json", "$core\$id.dll", "$core\$id.json" -ErrorAction SilentlyContinue
    }
}
function Get-Saved {
    $data = if (Test-Path "$Tsuki\portable.dat") { "$Tsuki\data\plugins" } else { "$env:LOCALAPPDATA\moonlight-7\plugins" }
    if (Test-Path "$data\core-settings-v1.json") { Get-Content "$data\core-settings-v1.json" -Raw | ConvertFrom-Json -AsHashtable }
}
function Get-Page([string]$id) {
    $state = & "$Tsuki\moonlight-7.exe" plugins manage state 2>$null | Select-Object -Last 1 | ConvertFrom-Json
    $state.state.settings.pages | Where-Object id -eq $id
}
# Quotes have to survive PowerShell versions that don't escape them for programs
function Save-Page($page, [hashtable]$values) { & "$Tsuki\moonlight-7.exe" plugins manage save-settings $page.id $page.revision (ConvertTo-Json $values -Compress) 2>$null | Select-Object -Last 1 | ConvertFrom-Json }

# A setting is only copied if the new plugin has it and nothing is saved for the new name yet.
function Move-Settings {
    $saved = Get-Saved
    if (!$saved) { return }
    foreach ($old in $renamed.Values | ForEach-Object { $_ }) {
        $new = Get-NewName $old
        if (!$saved[$old] -or $saved[$new]) { continue }
        $page = Get-Page $new
        if (!$page) { continue }
        $keep = @{}
        foreach ($key in $saved[$old].Keys) { if ($key -in $page.settings.key) { $keep[$key] = $saved[$old][$key] } }
        if (!$keep.Count) { continue }
        $reply = Save-Page $page $keep
        if ($reply.ok) { Write-Host "Moved the settings of $old" } else { Write-Warning "Could not move the settings of ${old}: $($reply.message)" }
    }
}
# Tsuki doesn't start while a setting is saved that its plugin no longer has. The others stay.
function Clear-RemovedSettings {
    $saved = Get-Saved
    if (!$saved) { return }
    $ids = $Plugin | ForEach-Object { Get-ChildItem "$built\$_\*.json" } | ForEach-Object { (Get-Content $_ -Raw | ConvertFrom-Json).id } | Select-Object -Unique
    foreach ($id in $ids | Where-Object { $saved[$_] }) {
        $page = Get-Page $id
        if (!$page) { continue }
        $gone = @($saved[$id].Keys | Where-Object { $_ -notin $page.settings.key })
        if (!$gone) { continue }
        $keep = @{}
        foreach ($key in $saved[$id].Keys) { if ($key -notin $gone) { $keep[$key] = $saved[$id][$key] } }
        $reply = Save-Page $page $keep
        if ($reply.ok) { Write-Host "Cleared settings that $id no longer has: $($gone -join ', ')" } else { Write-Warning "Could not clear old settings of ${id}: $($reply.message)" }
    }
}

# Tsuki starts the launcher that launcher-ui.json names. Its file is kept next to it, to put back.
$scene = (Get-ChildItem "$built\gamepad-ui\*.rcc" -ErrorAction SilentlyContinue).BaseName
function Get-Launcher { if ((Get-Content "$ui\launcher-ui.json" -Raw | ConvertFrom-Json).id -match '^core\.launcher-ui\.(xanderfrangos\.)?gamepad$') { 'gamepad' } else { 'tsuki' } }
function Set-Launcher([string]$which) {
    $active = Get-Launcher
    if ($which -eq 'tsuki' -and $active -eq 'gamepad') { Move-Item -LiteralPath "$ui\launcher-ui.json.tsuki" -Destination "$ui\launcher-ui.json" -Force }
    if ($which -eq 'gamepad') {
        if ($active -eq 'tsuki') { Copy-Item -LiteralPath "$ui\launcher-ui.json" -Destination "$ui\launcher-ui.json.tsuki" -Force }
        Copy-Item "$built\gamepad-ui\launcher-ui.json" -Destination $ui
    }
}

foreach ($name in $Plugin) {
    if ($name -eq 'gamepad-ui') {
        Remove-Item "$ui\core.launcher-ui.gamepad.rcc" -ErrorAction SilentlyContinue
        if ($Remove) {
            Set-Launcher tsuki
            Remove-Item "$ui\$scene.rcc", "$ui\launcher-ui.json.tsuki" -ErrorAction SilentlyContinue
            if (Test-Path "$Tsuki\UI\qml\XanderFrangos") { Remove-Item -LiteralPath "$Tsuki\UI\qml\XanderFrangos" -Recurse }
        } else {
            Copy-Item "$built\gamepad-ui\$scene.rcc" -Destination $ui
            if (Test-Path "$built\gamepad-ui\qml") { Copy-Item "$built\gamepad-ui\qml\*" -Destination "$Tsuki\UI\qml" -Recurse -Force }
            if ((Get-Launcher) -eq 'gamepad') { Set-Launcher gamepad } # it may still have the old name
        }
    } else {
        Remove-Old $name
        foreach ($file in Get-ChildItem "$built\$name" -File | Where-Object Extension -in '.dll', '.json') {
            $target = "$core\$($file.Name)"
            if ($Remove) { if (Test-Path $target) { Remove-Item -LiteralPath $target } }
            else { Copy-Item -LiteralPath $file.FullName -Destination $target }
        }
    }
    Write-Host "$(if ($Remove) { 'Removed' } else { 'Installed' }) $name"
}
if (!$Remove) {
    Move-Settings
    Clear-RemovedSettings
    if ($Launcher) { Set-Launcher $Launcher }
    if ($Launcher -or $Plugin -contains 'gamepad-ui') {
        Write-Host $(if ((Get-Launcher) -eq 'gamepad') { 'Tsuki starts with the Gamepad UI. -Launcher tsuki switches back.' } else { "Tsuki starts with the Tsuki launcher. -Launcher gamepad switches to the Gamepad UI." })
    }
}
