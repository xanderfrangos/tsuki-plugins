# Builds the plugins into build\plugins. Name one or more folders under plugins\ to build only those.
#   .\build.ps1                     everything, with the test programs
#   .\build.ps1 timestamp-pacing    one plugin
# Qt 6 is only needed for gamepad-ui, which is left out without it.
param([Parameter(Position = 0, ValueFromRemainingArguments)][string[]]$Plugin, [string]$Tsuki = "$PSScriptRoot\..\Tsuki", [string]$Msys2 = 'C:\msys64', [string]$Qt = "$HOME\sources\.tools\Qt\6.11.1\msvc2022_64")
$ErrorActionPreference = 'Stop'
$ucrt = "$Msys2\ucrt64\bin"
if (!(Test-Path "$ucrt\g++.exe")) { throw "MSYS2 UCRT64 GCC was not found in $ucrt. Pass -Msys2 with its folder." }
$path = $env:PATH
try {
    $env:PATH = "$ucrt;$env:PATH"
    $build = "$PSScriptRoot\build\cmake"
    & cmake -S $PSScriptRoot -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DTSUKI=$((Resolve-Path $Tsuki).Path -replace '\\', '/')" "-DQT=$($Qt -replace '\\', '/')" | Out-Null
    if ($LASTEXITCODE) { throw 'Could not configure the build. Run cmake by hand to see why.' }
    $targets = @()
    foreach ($name in $Plugin) {
        if (!(Test-Path "$PSScriptRoot\plugins\$name\CMakeLists.txt")) { throw "There is no plugin named $name" }
        $targets += "plugins/$name/all"
    }
    & cmake --build $build $(if ($targets) { '--target'; $targets })
    if ($LASTEXITCODE) { throw 'The build failed' }
} finally { $env:PATH = $path }
Write-Host "Built into $PSScriptRoot\build\plugins"
