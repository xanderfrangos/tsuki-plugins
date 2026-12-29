# Plays Tsuki's demo clip in the test copy with and without Timestamp Pacing, in
# four display modes. Opens a fullscreen window twice per mode, about 10 seconds
# each. Run test.ps1 first, and compare.py afterwards.
param([string[]]$Mode = @('fixed', 'vsync', 'novsync', 'vrr'), [string]$Tsuki = "$PSScriptRoot\..\..\..\build\tsuki")
$ErrorActionPreference = 'Stop'
$Tsuki = (Resolve-Path $Tsuki).Path
if (!(Test-Path "$Tsuki\portable.dat")) { throw 'This changes plugin settings, so it only runs in the test copy' }
$exe = "$Tsuki\tsuki.exe"
$runs = "$Tsuki\runs"
if (!$env:STREAMING_CORE_SANDBOX) { $env:STREAMING_CORE_SANDBOX = 'on' } # as in Tsuki. Set it to off to compare

function Set-Plugin([string]$json) {
    $state = (& $exe plugins manage state 2>$null | Select-Object -Last 1 | ConvertFrom-Json).state
    $page = $state.settings.pages | Where-Object id -eq 'core.vrr.xanderfrangos.timestamp'
    if (!$page) { throw 'Timestamp Pacing is not installed in the test copy' }
    $reply = & $exe plugins manage save-settings core.vrr.xanderfrangos.timestamp $page.revision $json 2>$null | Select-Object -Last 1 | ConvertFrom-Json
    if (!$reply.ok) { throw "Could not save the settings: $($reply.message)" }
}
$modes = [ordered]@{
    # Without --vrr, demo-video turns VRR on by itself. With G-Sync on in the
    # driver, the screen can still follow the frames in 'vsync'. In 'fixed', a
    # small window on top keeps Windows composing at the full refresh rate.
    'fixed'   = @('--presentation=borderless,1,1', '--vrr=0,8ms,9950,120,500,1')
    'vsync'   = @('--presentation=borderless,1,1', '--vrr=0,8ms,9950,120,500,1')
    'novsync' = @('--presentation=borderless,0,1', '--vrr=1,8ms,9950,120,500,1')
    'vrr'     = @('--presentation=borderless,1,1', '--vrr=1,8ms,9950,120,500,1')
}
try {
    foreach ($who in 'timestamp', 'tsuki') {
        Set-Plugin $(if ($who -eq 'timestamp') { '{}' } else { '{"pacing":false}' })
        foreach ($m in $Mode) {
            $name = "$m-$who"
            if (Test-Path "$runs\$name*") { Remove-Item "$runs\$name*" -Recurse }
            New-Item -ItemType Directory "$runs\$name" | Out-Null
            $options = $modes[$m]
            $top = if ($m -eq 'fixed') { Start-Process pwsh "-NoProfile -WindowStyle Hidden -File `"$PSScriptRoot\on-top.ps1`"" -PassThru -WindowStyle Hidden }
            & $exe demo-video "--trace-dir=$runs\$name" "--timing-feed=$runs\$name.jsonl" @options *> "$runs\$name.log"
            if ($top) { Stop-Process $top }
            Write-Host "$name exit $LASTEXITCODE"
        }
    }
} finally { Set-Plugin '{}' }
