#Requires -Version 7
# Copies built plugins into a Tsuki folder on Windows, or removes them again.
#   .\install.ps1 C:\Tsuki                              all built plugins
#   .\install.ps1 C:\Tsuki timestamp-pacing scaler      only these
#   .\install.ps1 C:\Tsuki -Remove                      take out everything this script can install
#   .\install.ps1 C:\Tsuki -Launcher gamepad            start Tsuki with the Gamepad UI from now on
#   .\install.ps1 C:\Tsuki -Launcher tsuki              start it with Tsuki's launcher
# The folder is the one with tsuki.exe, and can't be a signed Tsuki. Installing gamepad-ui doesn't switch to it. Settings
# that a plugin no longer has are cleared. Timestamp Pacing gets picked over Tsuki's pacing, unless
# you picked one before. Tsuki can't use the scaler and picture-effects together. So unless you name
# one, you keep the one you have. At first that is the scaler, or picture-effects while Tsuki's sandbox
# for core plugins is on, where the scaler needs a graphics card that only you can give it. The plugins
# come from the "out" folder next to this script, as in a download, or else from the build folder.
# -Build is for another one.
param([Parameter(Mandatory, Position = 0)][string]$Tsuki, [Parameter(Position = 1, ValueFromRemainingArguments)][string[]]$Plugin, [switch]$Remove, [ValidateSet('gamepad', 'tsuki')][string]$Launcher, [string]$Build = $((Test-Path "$PSScriptRoot\out") ? $PSScriptRoot : "$PSScriptRoot\build"))
$ErrorActionPreference = 'Stop'
$built = "$Build\out"
if (!(Test-Path "$Tsuki\tsuki.exe")) { throw "There is no Tsuki in $Tsuki" }
$Tsuki = (Resolve-Path $Tsuki).Path
# A signed Tsuki starts from a checked copy of the files it came with, in a folder named "image". It ignores plugins that are
# added, and may not start with another launcher. Removing them still works, for a Tsuki that had plugins before an update.
$signed = @("$Tsuki\generation.v1") + @(if ((Split-Path $Tsuki -Leaf) -eq 'image') { "$(Split-Path $Tsuki)\generation.v1" })
if (!$Remove -and ($signed | Where-Object { Test-Path -LiteralPath $_ })) { throw "The Tsuki in $Tsuki is signed, so it only uses the files it came with. These plugins can't be installed there. Nothing was changed. See `"Signed versions of Tsuki`" in the README." }
if (!(Test-Path $built)) { throw "There are no built plugins in $built" }
$onlyLauncher = $Launcher -and !$Plugin -and !$Remove
# Whether the scaler can run with Tsuki's settings. Without a saved one, the sandbox is on.
function Test-Scaler {
    $saved = Get-ItemProperty 'HKCU:\Software\Tsuki\Tsuki\launcher\v1' -ErrorAction SilentlyContinue
    $sandbox = $env:STREAMING_CORE_SANDBOX ? $env:STREAMING_CORE_SANDBOX -ne 'off' : $saved.sandboxCorePlugins -ne 'false'
    !$sandbox -or "$($saved.drawGpu)" -match '(^|,)core\.video-draw\.xanderfrangos\.scaler[@=]' # its graphics card
}
$left = @()
if ($onlyLauncher) { $Plugin = 'gamepad-ui' } elseif (!$Plugin) {
    $Plugin = (Get-ChildItem $built -Directory).Name
    if (!$Remove) {
        # One that is already there still gets updated, or Tsuki couldn't load it. The other then stays out.
        $there = @{ scaler = Test-Path "$Tsuki\core-plugins\core.video-draw.xanderfrangos.scaler.dll"; 'picture-effects' = Test-Path "$Tsuki\core-plugins\core.video-draw.xanderfrangos.picture.dll" }
        $fits, $other = (Test-Scaler) ? ('scaler', 'picture-effects') : ('picture-effects', 'scaler')
        $left = @(if (!$there[$other]) { $other } elseif (!$there[$fits]) { $fits }) | Where-Object { $_ -in $Plugin }
        $Plugin = @($Plugin | Where-Object { $_ -notin $left })
    }
}
foreach ($name in $Plugin) { if (!(Test-Path "$built\$name")) { throw "$name is not built" } }
if (Get-Process | Where-Object { "$($_.Path)".StartsWith("$Tsuki\", 'OrdinalIgnoreCase') }) { throw "Close Tsuki first. It is running from $Tsuki." }
$ui = "$Tsuki\UI\core-plugins"

function Get-Saved {
    $data = if (Test-Path "$Tsuki\portable.dat") { "$Tsuki\data\plugins" } else { "$env:LOCALAPPDATA\tsuki\plugins" }
    if (Test-Path "$data\core-settings-v1.json") { Get-Content "$data\core-settings-v1.json" -Raw | ConvertFrom-Json -AsHashtable }
}
function Get-State { (& "$Tsuki\tsuki.exe" plugins manage state 2>$null | Select-Object -Last 1 | ConvertFrom-Json).state }
function Get-Page([string]$id) { (Get-State).settings.pages | Where-Object id -eq $id }
# Quotes have to survive PowerShell versions that don't escape them for programs
function Save-Page($page, [hashtable]$values) { & "$Tsuki\tsuki.exe" plugins manage save-settings $page.id $page.revision (ConvertTo-Json $values -Compress) 2>$null | Select-Object -Last 1 | ConvertFrom-Json }

# Older versions of Tsuki don't start while a setting is saved that its plugin no longer has. The others stay.
function Clear-RemovedSettings {
    $saved = Get-Saved
    if (!$saved) { return }
    $ids = $Plugin | ForEach-Object { Get-ChildItem "$built\$_\core-plugins\*.json" -ErrorAction SilentlyContinue } | ForEach-Object { (Get-Content $_ -Raw | ConvertFrom-Json).id } | Select-Object -Unique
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

# Tsuki runs one pacing plugin. With a second one installed, it runs none until one of them is picked. It
# goes back to core.vrr when the picked one is removed.
function Set-Pacing {
    $id = 'core.vrr.xanderfrangos.timestamp'
    if (!((Get-State).choices | Where-Object { $_.claim -eq 'video-pacing' -and $_.needed })) { return }
    $reply = & "$Tsuki\tsuki.exe" plugins manage choose video-pacing $id 2>$null | Select-Object -Last 1 | ConvertFrom-Json
    if (!$reply.ok) { Write-Warning "Could not pick $id for pacing: $($reply.message)" }
}

# Tsuki starts the launcher that launcher-ui.json names. Its file is kept next to it, to put back.
function Get-Launcher { if ((Get-Content "$ui\launcher-ui.json" -Raw | ConvertFrom-Json).id -eq 'core.launcher-ui.xanderfrangos.gamepad') { 'gamepad' } else { 'tsuki' } }
function Set-Launcher([string]$which) {
    $active = Get-Launcher
    if ($which -eq 'tsuki' -and $active -eq 'gamepad') { Move-Item -LiteralPath "$ui\launcher-ui.json.tsuki" -Destination "$ui\launcher-ui.json" -Force }
    if ($which -eq 'gamepad') {
        if ($active -eq 'tsuki') { Copy-Item -LiteralPath "$ui\launcher-ui.json" -Destination "$ui\launcher-ui.json.tsuki" -Force }
        Copy-Item "$built\gamepad-ui\UI\core-plugins\launcher-ui.json" -Destination $ui
    }
}

foreach ($name in $Plugin) {
    if ($name -eq 'gamepad-ui' -and $Remove) { Set-Launcher tsuki }
    $from = (Resolve-Path "$built\$name").Path
    foreach ($file in Get-ChildItem $from -File -Recurse | Where-Object Name -ne 'launcher-ui.json') { # which is Set-Launcher's
        $target = "$Tsuki\$([IO.Path]::GetRelativePath($from, $file.FullName))"
        if (!$Remove) { New-Item -ItemType Directory (Split-Path $target) -Force | Out-Null; Copy-Item -LiteralPath $file.FullName -Destination $target }
        elseif (Test-Path $target) { Remove-Item -LiteralPath $target }
    }
    if ($name -eq 'gamepad-ui') {
        if (!$Remove -and (Get-Launcher) -eq 'gamepad') { Set-Launcher gamepad } # with a newer version number
        if ($Remove) {
            Remove-Item "$ui\launcher-ui.json.tsuki" -ErrorAction SilentlyContinue
            foreach ($folder in "$Tsuki\UI\qml\XanderFrangos\Gamepad", "$Tsuki\UI\qml\XanderFrangos") { if ((Test-Path $folder) -and !(Get-ChildItem $folder)) { Remove-Item -LiteralPath $folder } }
        }
    }
    Write-Host "$(if ($Remove) { 'Removed' } else { 'Installed' }) $name"
}
if (!$Remove) {
    Clear-RemovedSettings
    if ($Plugin -contains 'timestamp-pacing') { Set-Pacing }
    if ($Launcher) { Set-Launcher $Launcher }
    if ($Launcher -or $Plugin -contains 'gamepad-ui') {
        Write-Host $(if ((Get-Launcher) -eq 'gamepad') { 'Tsuki starts with the Gamepad UI. -Launcher tsuki switches back.' } else { "Tsuki starts with the Tsuki launcher. -Launcher gamepad switches to the Gamepad UI." })
    }
    if ($left -contains 'scaler') { Write-Host "Left out the scaler, since Tsuki can't use it together with picture-effects. To switch, remove picture-effects and install the scaler by name." }
    if ($left -contains 'picture-effects') { Write-Host "Left out picture-effects, since Tsuki can't use it together with the scaler." }
    if ($Plugin -contains 'scaler' -and !(Test-Scaler)) { Write-Host "In Tsuki's sandbox, the scaler stays off until you give it a graphics card. That is `"GPU for custom shaders`" on Tsuki's plugin page." }
}
