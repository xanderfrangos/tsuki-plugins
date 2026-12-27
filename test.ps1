# Runs every check that needs no host PC, in about a minute.
#   .\test.ps1          the test programs, then loads each plugin in the test copy
#   .\test.ps1 -Play    also plays Tsuki's demo clip with every plugin installed
# Run build.ps1 first. It makes the test copy of Tsuki if there is none.
param([switch]$Play, [string]$Msys2 = 'C:\msys64', [string]$Tsuki = "$PSScriptRoot\..\Tsuki", [string]$Qt = "$HOME\sources\.tools\Qt\6.11.1\msvc2022_64")
$ErrorActionPreference = 'Stop'
$failed = @()
$copy = "$PSScriptRoot\build\tsuki"
$plugins = (Get-ChildItem "$PSScriptRoot\build\plugins" -Directory).Name
if (!(Test-Path "$copy\moonlight-7.exe")) { & "$PSScriptRoot\test-copy.ps1" | Out-Null }

# The one that measures the graphics card runs alone. The rest don't use the
# test copy, so they run while the plugins are loaded there.
$ctest = "$Msys2\ucrt64\bin\ctest.exe"
$programs = { param($ctest, $folder, $pick) & $ctest --test-dir $folder -j 8 --output-on-failure @pick 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -match 'Passed|Failed|FAILED|tests passed' }; "exit $LASTEXITCODE" }
$first = & $programs $ctest "$PSScriptRoot\build\cmake" @('-R', '^scaler-cost$')
$rest = Start-ThreadJob $programs -ArgumentList $ctest, "$PSScriptRoot\build\cmake", @('-E', '^scaler-cost$')

Write-Host "`n== Loading in Tsuki"
& "$PSScriptRoot\install.ps1" -Tsuki $copy -Remove 6>$null
function Get-Listing { Get-ChildItem "$copy\core-plugins", "$copy\UI\core-plugins" -File -ErrorAction SilentlyContinue | Get-FileHash | ForEach-Object { "$($_.Path) $($_.Hash)" } }
$before = Get-Listing
Push-Location $copy
try {
    foreach ($name in $plugins) {
        $launcher = if ($name -eq 'gamepad-ui') { @{Launcher = 'gamepad'} } else { @{} }
        & "$PSScriptRoot\install.ps1" $name -Tsuki $copy @launcher 6>$null
        $ids = Get-ChildItem "$PSScriptRoot\build\plugins\$name\*.json" | ForEach-Object { Get-Content $_ -Raw | ConvertFrom-Json } | Where-Object id
        $said = 'check-pacing', 'check-media' | ForEach-Object { & .\moonlight-7.exe plugins $_ 2>&1 } | Out-String
        foreach ($id in $ids | Where-Object contract -ne 'launcher-ui/1') {
            # A client-protocol plugin has no DLL to load. Tsuki lists it if it accepts the file.
            $from = if ($id.contract -eq 'client-protocol/1') { & .\moonlight-7.exe plugins list 2>&1 | Out-String } else { $said }
            $ok = $from -match "(?m)^(\[pacing\] loaded )?$([regex]::Escape($id.id))\s"
            Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) $($id.id)"
            if (!$ok) { $failed += $id.id }
        }
        # A launcher is loaded by Tsuki's launcher program, without showing a window
        if ($ids.contract -eq 'launcher-ui/1') {
            $saved = $env:QT_QPA_PLATFORM, $env:QT_QUICK_BACKEND, $env:QT_FORCE_STDERR_LOGGING
            $env:QT_QPA_PLATFORM, $env:QT_QUICK_BACKEND, $env:QT_FORCE_STDERR_LOGGING = 'offscreen', 'software', '1'
            $said = & .\UI\Moonlight7.exe --smoke-test 2>&1 | Out-String
            $ok = !$LASTEXITCODE -and $said -match "loaded $([regex]::Escape($ids.id)) "
            $env:QT_QPA_PLATFORM, $env:QT_QUICK_BACKEND, $env:QT_FORCE_STDERR_LOGGING = $saved
            Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) $($ids.id)"
            if (!$ok) { $failed += $ids.id }
            # Its tests, with and without the helper at the same time
            $runs = @{}, @{NoHelper = $true} | ForEach-Object { Start-ThreadJob { param($run, $qt, $tsuki, $how) & pwsh -NoProfile -File $run -Qt $qt -Tsuki $tsuki $(if ($how.NoHelper) { '-NoHelper' }) | Where-Object { $_ -match 'FAIL|Totals' }; "exit $LASTEXITCODE" } -ArgumentList "$PSScriptRoot\plugins\$name\test\run.ps1", $Qt, (Resolve-Path $Tsuki).Path, $_ }
            $told = @($runs | Receive-Job -Wait -AutoRemoveJob)
            $told | Where-Object { $_ -notmatch '^exit' } | Write-Host
            if (@($told -match '^exit 0$').Count -ne 2) { $failed += "$name tests" }
            $helper = "$PSScriptRoot\build\cmake\plugins\$name\helper\helper-test.exe"
            if (Test-Path $helper) {
                $path = $env:PATH; $env:PATH = "$Qt\bin;$path"
                & $helper "$PSScriptRoot\build\plugins\$name\qml" $copy | Where-Object { $_ -match 'FAILED|checks' }
                if ($LASTEXITCODE) { $failed += "$name helper" }
                $env:PATH = $path
            }
        }
        # Checks that need the plugin inside a running Tsuki
        foreach ($script in Get-ChildItem "$PSScriptRoot\plugins\$name\test\worker.py" -ErrorAction SilentlyContinue) {
            & "$Msys2\ucrt64\bin\python.exe" $script $copy | Out-Null
            Write-Host "$(if ($LASTEXITCODE) { 'FAILED' } else { 'ok    ' }) $name in Tsuki's worker"
            if ($LASTEXITCODE) { $failed += "$name worker" }
        }
        & "$PSScriptRoot\install.ps1" $name -Tsuki $copy -Remove 6>$null
    }
    $same = !(Compare-Object @($before) @(Get-Listing))
    Write-Host "$(if ($same) { 'ok    ' } else { 'FAILED' }) removing the plugins leaves Tsuki as it was"
    if (!$same) { $failed += 'removal' }

    # Settings saved under the names from before the rename, and one that is gone
    $store = "$copy\data\plugins\core-settings-v1.json"
    $was = if (Test-Path $store) { Get-Content $store -Raw }
    New-Item -ItemType Directory (Split-Path $store) -Force | Out-Null
    Set-Content $store '{"core.audio-output.buffer":{"backend":"DirectSound"},"core.video-draw.scaler":{"enabled":false,"upscaler":"MAKO","gone":1},"core.controller-source.xanderfrangos.pads":{"enabled":false,"steam":false}}' -NoNewline
    & "$PSScriptRoot\install.ps1" -Tsuki $copy 6>$null
    $now = Get-Content $store -Raw | ConvertFrom-Json
    $ok = $now.'core.audio-output.xanderfrangos.buffer'.backend -eq 'DirectSound' -and $now.'core.video-draw.xanderfrangos.scaler'.upscaler -eq 'MAKO' -and $now.'core.video-draw.xanderfrangos.scaler'.enabled -eq $false
    Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) saved settings move to the new names"
    if (!$ok) { $failed += 'moving settings' }
    $pads = $now.'core.controller-source.xanderfrangos.pads'
    $ok = $pads.enabled -eq $false -and !$pads.PSObject.Properties['steam']
    Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) settings that no longer exist are cleared, and the others stay"
    if (!$ok) { $failed += 'clearing settings' }
    & "$PSScriptRoot\install.ps1" -Tsuki $copy -Remove 6>$null
    if ($was) { Set-Content $store $was -NoNewline } else { Remove-Item $store }

    $said = @($first) + @($rest | Receive-Job -Wait)
    Write-Host "`n== Results of the test programs"
    $said | Where-Object { $_ -notmatch '^exit' } | Write-Host
    if (@($said) -match '^exit [^0]') { $failed += 'test programs' }

    if ($Play) {
        Write-Host "`n== Playing with everything installed"
        & "$PSScriptRoot\install.ps1" -Tsuki $copy 6>$null
        $log = "$PSScriptRoot\build\play.log"
        & .\moonlight-7.exe demo-video --presentation=borderless,1,1 --vrr=0,1000,9950,120,500,1 --stats *> $log
        $ok = !$LASTEXITCODE
        Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) demo clip, see $log"
        if (!$ok) { $failed += 'demo clip' }
    }
} finally { Pop-Location; $rest | Remove-Job -Force; & "$PSScriptRoot\install.ps1" -Tsuki $copy 6>$null }
if ($failed) { Write-Host "`nFAILED: $($failed -join ', ')"; exit 1 }
Write-Host "`nEverything passed."
