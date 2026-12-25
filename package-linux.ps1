# Builds the Gamepad UI and the plugins for Tsuki's AppImage in WSL, tests them and signs them.
# The result is build\linux\tsuki-plugins, and the same as a .tar.gz. linux\install.sh explains the rest.
#   .\new-signing-key.ps1     once, before the first package
#   .\package-linux.ps1
# Tsuki and the AppImage to test with come from WSL. The Qt there has to be the one in the AppImage.
param([string]$Distro = 'Debian-13', [string]$User = 'xander', [string]$Tsuki = '~/tsuki-build/Tsuki', [string]$Build = '~/tsuki-build/tsuki-plugins',
    [string]$AppImage = '~/tsuki-build/Tsuki/target/appimage/Tsuki-*-x86_64.AppImage', [string]$Key = "$HOME\.tsuki-plugins\signing-key.pem", [string]$Python = 'python')
$ErrorActionPreference = 'Stop'
if (!(Test-Path $Key)) { throw "There is no signing key in $Key. Run new-signing-key.ps1 once." }
$env:WSL_UTF8 = '1'
$here = '/mnt/' + $PSScriptRoot.Substring(0, 1).ToLower() + ($PSScriptRoot.Substring(2) -replace '\\', '/')
function Invoke-Wsl([string]$command) { & wsl -d $Distro -u $User -- bash -c $command; if ($LASTEXITCODE) { throw 'That did not work in WSL, see above' } }
Invoke-Wsl "bash '$here/linux/build.sh' $Tsuki $Build"

$out = "$PSScriptRoot\build\linux"; $package = "$out\tsuki-plugins"; $parts = "$out\parts"
Remove-Item $package, $parts, "$package.tar.gz" -Recurse -ErrorAction SilentlyContinue
New-Item -ItemType Directory $package, $parts | Out-Null
Invoke-Wsl "cp -r $Build/out/. '$here/build/linux/parts/' && cp $Tsuki/sdk/modules/publish.py $Tsuki/sdk/modules/pack-input.py '$here/build/linux/parts/'"
Copy-Item "$parts\qml" $package -Recurse
Copy-Item "$PSScriptRoot\linux\install.sh" $package

# Always higher than the version in the AppImage and than the last package
$now = Get-Date
$version = "100.$($now.ToString('yyyyMMdd')).$([int]$now.ToString('HHmmss'))"
$target = 'x86_64-unknown-linux-gnu'
& $Python -B "$parts\pack-input.py" "$parts\input.bin" --controller "$parts\controllers.so"
if ($LASTEXITCODE) { throw 'Could not pack the controller input' }
foreach ($one in @('core.launcher-ui', 'launcher-ui/1', 'launcher.rcc'), @('client.input', 'client-input/1', 'input.bin'),
    @('client.frame-repair', 'video-repair/1', 'timestamp.so'), @('client.audio', 'audio-output/1', 'audio.so')) {
    & $Python -B "$parts\publish.py" "$package\feed\$($one[0])" $Key "$parts\$($one[2])" $one[0] $one[1] $target $version
    if ($LASTEXITCODE) { throw "Could not sign $($one[0])" }
}
# Only the public half of the key goes along
$public = "$parts\public.der"
& openssl pkey -in $Key -pubout -outform der -out $public
if ($LASTEXITCODE) { throw 'Could not read the signing key' }
[IO.File]::WriteAllText("$package\key.txt", [Convert]::ToHexString([IO.File]::ReadAllBytes($public)[-32..-1]).ToLower() + "`n")
Invoke-Wsl "bash '$here/linux/test-package.sh' $AppImage '$here/build/linux/tsuki-plugins' $Build"
Invoke-Wsl "tar -C '$here/build/linux' -czf '$here/build/linux/tsuki-plugins.tar.gz' tsuki-plugins"
Remove-Item $parts -Recurse
Write-Host "Version $version is in $package and $package.tar.gz"
