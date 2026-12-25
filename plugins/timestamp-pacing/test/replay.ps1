# Replays two of the fork's recorded sessions through Tsuki's pacing plugin, with
# and without Timestamp Pacing. Takes a few seconds. Run test-copy.ps1 first.
param([string]$Fork = "$PSScriptRoot\..\..\..\..\moonlight-qt-cui")
$ErrorActionPreference = 'Stop'
$build = (Resolve-Path "$PSScriptRoot\..\..\..\build").Path
$fork = (Resolve-Path $Fork).Path
# The loader only finds Tsuki's DLLs beside the program.
$exe = "$build\tsuki\timestamp-replay.exe"
Copy-Item "$build\cmake\plugins\timestamp-pacing\timestamp-replay.exe" $exe
$sessions = @(
    @{ Name = 'Windows'; Fps = 110; File = "$fork\build\timestamp-pacing-captures\moonlight-pacing-20261007-184523-089.csv" }
    @{ Name = 'Steam Deck'; Fps = 60; File = "$fork\build\review-gamescope-latest\Moonlight.vrrtrace.pacing.csv" })

$sessions | ForEach-Object -Parallel {
    if (!(Test-Path $_.File)) { return "$($_.Name): skipped, the recording is not there" }
    $out = & $using:exe "$using:build\tsuki\core-plugins\core.vrr.dll" "$using:build\plugins\timestamp-pacing\core.vrr.xanderfrangos.timestamp.dll" $_.Fps $_.File 2>&1
    if ($LASTEXITCODE) { "$($_.Name): FAILED"; $out | Select-Object -Last 3; return }
    "$($_.Name): " + (($out | Where-Object { "$_" -notmatch '^\[' }) -join "`n")
} | Tee-Object -Variable lines
if ($lines -match 'FAILED') { exit 1 }
