# Runs the launcher's tests without opening a window, or with -Pictures opens
# it for a few seconds and saves pictures of each page to build\pictures.
param([Parameter(Mandatory)][string]$Qt, [Parameter(Mandatory)][string]$Tsuki, [switch]$Pictures)
$out = New-Item -ItemType Directory -Force "$PSScriptRoot\..\..\..\build\pictures"
$env:PATH = "$Qt\bin;$env:PATH"
$env:QT_QUICK_CONTROLS_STYLE = 'Basic'
$env:QT_FORCE_STDERR_LOGGING = '1'
if (!$Pictures) { $env:QT_QPA_PLATFORM = 'offscreen'; $env:QT_QUICK_BACKEND = 'software'; $env:QT_QPA_FONTDIR = "$env:WINDIR\Fonts" }
Push-Location $out
& "$Qt\bin\qmltestrunner.exe" -import "$Tsuki\sdk\client\qml" -input "$PSScriptRoot\$(if ($Pictures) { 'pictures.qml' } else { 'tst_gamepad.qml' })" 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -notmatch '^PASS|^QINFO' }
$code = $LASTEXITCODE
Pop-Location
exit $code
