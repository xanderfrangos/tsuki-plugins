#Requires -Version 7
# Loads each built plugin in a copy of your Tsuki on Windows. ctest has the tests that don't need Tsuki.
#   .\test.ps1 C:\Tsuki          loads and removes each plugin, with Tsuki's sandbox on and off
#   .\test.ps1 C:\Tsuki -Play    also plays Tsuki's demo clip, with the plugins that go together
# The copy is build\tsuki. It keeps its settings in that folder, so your Tsuki isn't touched.
# Afterwards it has all the plugins that go together installed, for the demo.ps1 scripts and for trying things.
param([Parameter(Mandatory, Position = 0)][string]$Tsuki, [switch]$Play, [string]$Build = "$PSScriptRoot\build")
$ErrorActionPreference = 'Stop'
$failed = @()
$copy = "$PSScriptRoot\build\tsuki"
if (!(Test-Path "$Tsuki\tsuki.exe")) { throw "There is no Tsuki in $Tsuki" }
if (!(Test-Path "$Build\out")) { throw "There are no built plugins in $Build" }
$Build = (Resolve-Path $Build).Path; $built = "$Build\out"
$plugins = (Get-ChildItem $built -Directory).Name
$python = (Get-Command python -ErrorAction SilentlyContinue).Source
if (Test-Path "$copy\data") { Remove-Item -LiteralPath "$copy\data" -Recurse }
& robocopy (Resolve-Path $Tsuki).Path $copy /MIR /XF portable.dat /XD (Join-Path (Resolve-Path $Tsuki).Path data) /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw 'Could not copy Tsuki' }
New-Item -ItemType File -Path "$copy\portable.dat" -Force | Out-Null
$to = @{Tsuki = $copy; Build = $Build}

& "$PSScriptRoot\install.ps1" @to -Remove 6>$null
function Get-Listing { Get-ChildItem "$copy\core-plugins", "$copy\UI\core-plugins" -File -ErrorAction SilentlyContinue | Get-FileHash | ForEach-Object { "$($_.Path) $($_.Hash)" } }
$before = Get-Listing
$sandbox = $env:STREAMING_CORE_SANDBOX
Push-Location $copy
try {
    foreach ($mode in 'on', 'off') { foreach ($name in $plugins) {
        $env:STREAMING_CORE_SANDBOX = $mode # only for the programs started here
        $launcher = if ($name -eq 'gamepad-ui') { @{Launcher = 'gamepad'} } else { @{} }
        & "$PSScriptRoot\install.ps1" -Plugin $name @to @launcher 6>$null
        $ids = Get-ChildItem "$built\$name\*.json" -Recurse | ForEach-Object { Get-Content $_ -Raw | ConvertFrom-Json } | Where-Object id
        $said = 'check-pacing', 'check-media' | ForEach-Object { & .\tsuki.exe plugins $_ 2>&1 } | Out-String
        foreach ($id in $ids | Where-Object contract -ne 'launcher-ui/1') {
            # A client-protocol plugin has no DLL to load. Tsuki lists it if it accepts the file.
            $from = if ($id.contract -eq 'client-protocol/1') { & .\tsuki.exe plugins list 2>&1 | Out-String } else { $said }
            $ok = $from -match "(?m)^(\[pacing\] loaded )?$([regex]::Escape($id.id))\s"
            Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) $($id.id), sandbox $mode"
            if (!$ok) { $failed += $id.id }
        }
        # A launcher is loaded by Tsuki's launcher program, without showing a window
        if ($ids.contract -eq 'launcher-ui/1') {
            $saved = $env:QT_QPA_PLATFORM, $env:QT_QUICK_BACKEND, $env:QT_FORCE_STDERR_LOGGING
            $env:QT_QPA_PLATFORM, $env:QT_QUICK_BACKEND, $env:QT_FORCE_STDERR_LOGGING = 'offscreen', 'software', '1'
            $said = & .\UI\Tsuki.exe $(if ($mode -eq 'on') { '--smoke-test' } else { '--smoke-test-native' }) 2>&1 | Out-String
            $ok = !$LASTEXITCODE -and $said -match "$(if ($mode -eq 'on') { 'isolated external' } else { 'loaded' }) $([regex]::Escape($ids.id)) "
            $env:QT_QPA_PLATFORM, $env:QT_QUICK_BACKEND, $env:QT_FORCE_STDERR_LOGGING = $saved
            Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) $($ids.id), sandbox $mode"
            if (!$ok) { $failed += $ids.id }
        }
        # Checks that need the plugin inside a running Tsuki
        foreach ($script in Get-ChildItem "$PSScriptRoot\plugins\$name\test\worker.py" -ErrorAction SilentlyContinue) {
            if (!$python) { Write-Host "SKIPPED $name in Tsuki's worker, since there is no Python"; continue }
            & $python $script $copy | Out-Null
            Write-Host "$(if ($LASTEXITCODE) { 'FAILED' } else { 'ok    ' }) $name in Tsuki's worker, sandbox $mode"
            if ($LASTEXITCODE) { $failed += "$name worker" }
        }
        & "$PSScriptRoot\install.ps1" -Plugin $name @to -Remove 6>$null
        if ($name -eq 'timestamp-pacing') {
            $ok = (& .\tsuki.exe plugins check-pacing 2>&1 | Out-String) -match '(?m)^(\[pacing\] loaded )?core\.vrr\s'
            Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) Tsuki's pacing is back after removing it"
            if (!$ok) { $failed += "Tsuki's pacing" }
        }
    } }
    $same = !(Compare-Object @($before) @(Get-Listing))
    Write-Host "$(if ($same) { 'ok    ' } else { 'FAILED' }) removing the plugins leaves Tsuki as it was"
    if (!$same) { $failed += 'removal' }

    # Saved settings, and one that is gone
    $store = "$copy\data\plugins\core-settings-v1.json"
    $was = if (Test-Path $store) { Get-Content $store -Raw }
    New-Item -ItemType Directory (Split-Path $store) -Force | Out-Null
    Set-Content $store '{"core.controller-source.xanderfrangos.pads":{"enabled":false,"steam":false}}' -NoNewline
    & "$PSScriptRoot\install.ps1" @to 6>$null
    $now = Get-Content $store -Raw | ConvertFrom-Json
    $pads = $now.'core.controller-source.xanderfrangos.pads'
    $ok = $pads.enabled -eq $false -and !$pads.PSObject.Properties['steam']
    Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) settings that no longer exist are cleared, and the others stay"
    if (!$ok) { $failed += 'clearing settings' }
    & "$PSScriptRoot\install.ps1" @to -Remove 6>$null
    if ($was) { Set-Content $store $was -NoNewline } else { Remove-Item $store }

    if ($Play) { foreach ($mode in 'on', 'off') {
        $env:STREAMING_CORE_SANDBOX = $mode
        & "$PSScriptRoot\install.ps1" @to -Remove 6>$null
        & "$PSScriptRoot\install.ps1" @to 6>$null # with the scaler or picture-effects, whichever fits
        $log = "$Build\play-$mode.log"
        & .\tsuki.exe demo-video --presentation=borderless,1,1 --vrr=0,8ms,9950,120,500,1 --stats *> $log
        $ok = !$LASTEXITCODE -and ($plugins -notcontains 'timestamp-pacing' -or (Get-Content $log -Raw) -match 'loaded core\.vrr\.xanderfrangos\.timestamp')
        Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) demo clip, sandbox $mode, see $log"
        if (!$ok) { $failed += 'demo clip' }
    } }
} finally { Pop-Location; $env:STREAMING_CORE_SANDBOX = $sandbox; & "$PSScriptRoot\install.ps1" @to -Remove 6>$null; & "$PSScriptRoot\install.ps1" @to 6>$null }
if ($failed) { Write-Host "`nFAILED: $($failed -join ', ')"; exit 1 }
Write-Host "`nEverything passed."
