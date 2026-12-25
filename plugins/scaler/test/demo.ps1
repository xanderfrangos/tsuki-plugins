# Plays Tsuki's demo clips in the test copy, once with each scaler, and saves a
# picture of the window for each. Opens a window about 7 seconds per scaler.
# Run test-copy.ps1 and install.ps1 first.
#   -Clip 4k       the 4K 60 FPS clip, scaled down on a 1440p screen
#   -Clip 720p     the 720p 120 FPS clip, scaled up. Needs a VRR screen
param([ValidateSet('4k', '720p')][string]$Clip = '4k', [string[]]$Only, [int]$Seconds = 7,
      [string]$Tsuki = "$PSScriptRoot\..\..\..\build\tsuki", [string]$Out = "$PSScriptRoot\..\..\..\build\pictures")
. "$PSScriptRoot\..\..\..\common\demo-clip.ps1"
$runs = if ($Clip -eq '4k') {
    [ordered]@{ tsuki = '{"enabled":false}'; bicubic = '{"downscaler":"Bicubic"}'; mitchell = '{"downscaler":"Mitchell"}'; lanczos = '{"downscaler":"Lanczos"}'
        effects = '{"debanding":"Medium","grain":"Strong"}' }
} else {
    [ordered]@{ tsuki = '{"enabled":false}'; fsr1 = '{"upscaler":"FSR1"}'; mako = '{"upscaler":"MAKO"}'; ls1 = '{"upscaler":"LS1"}' }
}
$options = if ($Clip -eq '4k') { '--presentation=borderless,1,1', '--vrr=0,1000,9950,120,500,1', '--stats' }
           else { '--pacing-sweep', '--presentation=borderless,1,1', '--vrr=1,1000,9950,120,500,1', '--stats' }
try {
    foreach ($name in $runs.Keys) {
        if ($Only -and $name -notin $Only) { continue }
        Set-Plugin core.video-draw.xanderfrangos.scaler $runs[$name]
        Set-Plugin core.video-filter.xanderfrangos.scaler $(if ($name -eq 'tsuki') { '{"enabled":false}' } else { '{}' })
        $log = Start-Clip "$Clip-$name" $options $Seconds
        Write-Host "== $name"
        $log | Where-Object { $_ -match '^\[scaler\]|\[video rate\]|draw.*(off|error)|picture effect|\[timestamp\] \d' } | Select-Object -Last 4 | ForEach-Object { "   $_" }
    }
} finally { Set-Plugin core.video-draw.xanderfrangos.scaler '{}'; Set-Plugin core.video-filter.xanderfrangos.scaler '{}' }
