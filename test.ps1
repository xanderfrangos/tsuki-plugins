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

Write-Host '== Test programs'
& "$Msys2\ucrt64\bin\ctest.exe" --test-dir "$PSScriptRoot\build\cmake" -j 8 --output-on-failure | Where-Object { $_ -match 'Passed|Failed|FAILED|tests passed' }
if ($LASTEXITCODE) { $failed += 'test programs' }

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
            & pwsh -NoProfile -File "$PSScriptRoot\plugins\$name\test\run.ps1" -Qt $Qt -Tsuki (Resolve-Path $Tsuki) | Where-Object { $_ -match 'FAIL|Totals' }
            if ($LASTEXITCODE) { $failed += "$name tests" }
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

    # Settings saved under the names from before the rename
    $store = "$copy\data\plugins\core-settings-v1.json"
    $was = if (Test-Path $store) { Get-Content $store -Raw }
    New-Item -ItemType Directory (Split-Path $store) -Force | Out-Null
    Set-Content $store '{"core.audio-output.buffer":{"backend":"DirectSound"},"core.video-draw.scaler":{"enabled":false,"upscaler":"MAKO","gone":1}}' -NoNewline
    & "$PSScriptRoot\install.ps1" -Tsuki $copy 6>$null
    $now = Get-Content $store -Raw | ConvertFrom-Json
    $ok = $now.'core.audio-output.xanderfrangos.buffer'.backend -eq 'DirectSound' -and $now.'core.video-draw.xanderfrangos.scaler'.upscaler -eq 'MAKO' -and $now.'core.video-draw.xanderfrangos.scaler'.enabled -eq $false
    Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) saved settings move to the new names"
    if (!$ok) { $failed += 'moving settings' }
    & "$PSScriptRoot\install.ps1" -Tsuki $copy -Remove 6>$null
    if ($was) { Set-Content $store $was -NoNewline } else { Remove-Item $store }

    if ($Play) {
        Write-Host "`n== Playing with everything installed"
        & "$PSScriptRoot\install.ps1" -Tsuki $copy 6>$null
        $log = "$PSScriptRoot\build\play.log"
        & .\moonlight-7.exe demo-video --presentation=borderless,1,1 --vrr=0,1000,9950,120,500,1 --stats *> $log
        $ok = !$LASTEXITCODE
        Write-Host "$(if ($ok) { 'ok    ' } else { 'FAILED' }) demo clip, see $log"
        if (!$ok) { $failed += 'demo clip' }
    }
} finally { Pop-Location; & "$PSScriptRoot\install.ps1" -Tsuki $copy 6>$null }
if ($failed) { Write-Host "`nFAILED: $($failed -join ', ')"; exit 1 }
Write-Host "`nEverything passed."
