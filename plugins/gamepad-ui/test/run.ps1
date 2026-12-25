# Runs the launcher's tests without opening a window, or with -Pictures opens
# it for a few seconds and saves pictures of each page to build\pictures.
param([Parameter(Mandatory)][string]$Qt, [Parameter(Mandatory)][string]$Tsuki, [switch]$Pictures, [switch]$NoHelper)
$out = New-Item -ItemType Directory -Force "$PSScriptRoot\..\..\..\build\pictures"
$env:PATH = "$Qt\bin;$env:PATH"
$env:QT_QUICK_CONTROLS_STYLE = 'Basic'
$env:QT_FORCE_STDERR_LOGGING = '1'
if (!$Pictures) { $env:QT_QPA_PLATFORM = 'offscreen'; $env:QT_QUICK_BACKEND = 'software'; $env:QT_QPA_FONTDIR = "$env:WINDIR\Fonts" }
$env:QML_XHR_ALLOW_FILE_READ = '1' # the test's plugin store reads the plugins' settings files
# The helper keeps files next to Tsuki, so it gets an empty folder with only SDL2.dll
$place = New-Item -ItemType Directory -Force "$PSScriptRoot\..\..\..\build\cmake\plugins\gamepad-ui\test-tsuki$(if ($NoHelper) { '-2' } elseif ($Pictures) { '-3' })"
Copy-Item "$PSScriptRoot\..\..\..\build\tsuki\SDL2.dll" $place; Set-Content "$place\portable.dat" ''; Remove-Item "$place\data" -Recurse -ErrorAction SilentlyContinue
$env:GAMEPAD_UI_TEST_TSUKI = $place
foreach ($driver in 'XINPUT_ENABLED', 'DIRECTINPUT_ENABLED', 'JOYSTICK_HIDAPI', 'JOYSTICK_RAWINPUT', 'JOYSTICK_WGI') { Set-Item "env:SDL_$driver" 0 } # no real controllers
$modules = "$PSScriptRoot\..\..\..\build\plugins\gamepad-ui\qml"
Push-Location $out
& "$Qt\bin\qmltestrunner.exe" -import "$Tsuki\sdk\client\qml" $(if (!$NoHelper) { '-import'; $modules }) -input "$PSScriptRoot\$(if ($Pictures) { 'pictures.qml' } else { 'tst_gamepad.qml' })" 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -notmatch '^PASS|^QINFO' }
$code = $LASTEXITCODE
Pop-Location
exit $code
