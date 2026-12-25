# Copies built plugins into a Tsuki folder, or removes them again.
#   .\install.ps1                              all built plugins, into ..\Tsuki\target\Tsuki
#   .\install.ps1 timestamp-pacing scaler      only these
#   .\install.ps1 -Remove                      take out everything this script can install
# Rebuilding Tsuki replaces its folder, so run this again afterwards.
param([Parameter(Position = 0, ValueFromRemainingArguments)][string[]]$Plugin, [string]$Tsuki = "$PSScriptRoot\..\Tsuki\target\Tsuki", [switch]$Remove)
$ErrorActionPreference = 'Stop'
$built = "$PSScriptRoot\build\plugins"
if (!(Test-Path "$Tsuki\moonlight-7.exe")) { throw "There is no Tsuki in $Tsuki" }
$Tsuki = (Resolve-Path $Tsuki).Path
if (!(Test-Path $built)) { throw 'Run build.ps1 first' }
if (!$Plugin) { $Plugin = (Get-ChildItem $built -Directory).Name }
if (Get-Process | Where-Object { "$($_.Path)".StartsWith("$Tsuki\", 'OrdinalIgnoreCase') }) { throw "Close Tsuki first. It is running from $Tsuki." }
foreach ($name in $Plugin) {
    if (!(Test-Path "$built\$name")) { throw "$name is not built" }
    # A launcher takes the place of Tsuki's. Tsuki's file is kept next to it, to put back.
    if ($scene = Get-ChildItem "$built\$name\*.rcc") {
        $ui = "$Tsuki\UI\core-plugins"
        $mine = (Get-Content "$ui\launcher-ui.json" -Raw | ConvertFrom-Json).id -eq $scene.BaseName
        if ($Remove) {
            if ($mine) { Move-Item -LiteralPath "$ui\launcher-ui.json.tsuki" -Destination "$ui\launcher-ui.json" -Force }
            Remove-Item "$ui\$($scene.Name)", "$ui\launcher-ui.json.tsuki" -ErrorAction SilentlyContinue
        } else {
            if (!$mine) { Copy-Item -LiteralPath "$ui\launcher-ui.json" -Destination "$ui\launcher-ui.json.tsuki" }
            Copy-Item "$built\$name\launcher-ui.json", $scene.FullName -Destination $ui
        }
        Write-Host "$(if ($Remove) { 'Removed' } else { 'Installed' }) $name"
        continue
    }
    foreach ($file in Get-ChildItem "$built\$name" -File | Where-Object Extension -in '.dll', '.json') {
        $target = "$Tsuki\core-plugins\$($file.Name)"
        if ($Remove) { if (Test-Path $target) { Remove-Item -LiteralPath $target } }
        else { Copy-Item -LiteralPath $file.FullName -Destination $target }
    }
    Write-Host "$(if ($Remove) { 'Removed' } else { 'Installed' }) $name"
}
