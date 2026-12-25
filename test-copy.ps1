# Makes build\tsuki, a disposable copy of a built Tsuki for tests. Its settings and
# plugins stay inside that folder, so your own Tsuki is not touched.
param([string]$Tsuki = "$PSScriptRoot\..\Tsuki\target\Tsuki")
$ErrorActionPreference = 'Stop'
$copy = "$PSScriptRoot\build\tsuki"
if (!(Test-Path "$Tsuki\moonlight-7.exe")) { throw "There is no built Tsuki in $Tsuki" }
if (Test-Path "$copy\data") { Remove-Item -LiteralPath "$copy\data" -Recurse }
& robocopy (Resolve-Path $Tsuki).Path $copy /MIR /XF portable.dat /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw 'Could not copy Tsuki' }
$global:LASTEXITCODE = 0
New-Item -ItemType File -Path "$copy\portable.dat" -Force | Out-Null
$copy
