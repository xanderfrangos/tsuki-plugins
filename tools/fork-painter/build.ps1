# Builds the fork's overlay painter from ..\moonlight-qt-cui and draws the reference
# pictures that tools\compare.py puts next to ours. Needs Visual Studio's C++ tools and Qt.
param([string]$Fork = "$PSScriptRoot\..\..\..\moonlight-qt-cui", [string]$Qt = "$HOME\sources\.tools\Qt\6.11.1\msvc2022_64")
$ErrorActionPreference = 'Stop'
$Fork = (Resolve-Path $Fork).Path
$out = "$PSScriptRoot\..\..\build\fork-painter"
New-Item -ItemType Directory $out, "$PSScriptRoot\..\..\build\pictures" -Force | Out-Null
$out = (Resolve-Path $out).Path; $pictures = (Resolve-Path "$PSScriptRoot\..\..\build\pictures").Path
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'The C++ tools of Visual Studio were not found' }
$include = "$PSScriptRoot\shim", "$PSScriptRoot", "$Fork\app", "$Fork\app\streaming\video", "$Fork\moonlight-common-c\moonlight-common-c\src", "$Fork\libs\windows\include\x64\SDL2", "$Qt\include", "$Qt\include\QtCore", "$Qt\include\QtGui" | ForEach-Object { "/I`"$_`"" }
$sdl = Get-ChildItem "$Fork\libs\windows" -Recurse -Filter SDL2.lib | Where-Object FullName -match 'x64' | Select-Object -First 1
$arguments = "/nologo /std:c++17 /EHsc /O2 /MD /utf-8 /Zc:__cplusplus /permissive- /DUNICODE $include `"$PSScriptRoot\main.cpp`" `"$Fork\app\streaming\video\overlaypainter.cpp`" /Fe:fork-painter.exe /link /LIBPATH:`"$Qt\lib`" Qt6Core.lib Qt6Gui.lib `"$($sdl.FullName)`""
Push-Location $out
try {
    Set-Content build.cmd "@call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul`r`n@cl $arguments"
    & cmd /c .\build.cmd
    if ($LASTEXITCODE) { throw 'The build failed' }
    $env:PATH = "$Qt\bin;$((Get-ChildItem "$Fork\libs\windows" -Recurse -Filter SDL2.dll | Where-Object FullName -match 'x64' | Select-Object -First 1).DirectoryName);$env:PATH"
    $env:QT_PLUGIN_PATH = "$Qt\plugins"
    & .\fork-painter.exe "$Fork\app\res\fonts" $pictures
    if ($LASTEXITCODE) { throw 'Drawing failed' }
} finally { Pop-Location }
