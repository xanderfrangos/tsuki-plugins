# Plays Tsuki's demo clip in the test copy with every graph on and saves a picture
# of the window in build\pictures. There is no stream, so only the network frame
# time and Timestamp Pacing's graph have numbers. Takes about 7 seconds.
param([string]$Tsuki = "$PSScriptRoot\..\..\..\build\tsuki", [string]$Out = "$PSScriptRoot\..\..\..\build\pictures")
. "$PSScriptRoot\..\..\..\common\demo-clip.ps1"
Set-Plugin core.video-draw.xanderfrangos.graphs '{"queue":true,"audio":true}'
try { Start-Clip 'graphs-demo' '--presentation=borderless,1,1', '--vrr=0,1000,9950,120,500,1', '--stats' | Where-Object { $_ -match 'draw|graphs|\[video rate\]|\[timestamp\] \d' } | Select-Object -Last 6 }
finally { Set-Plugin core.video-draw.xanderfrangos.graphs '{}' }
