# Builds the helper with Visual Studio's C++ tools, like the Qt that Tsuki ships.
# build.ps1 in the top folder calls this.
param([Parameter(Mandatory)][string]$Qt, [Parameter(Mandatory)][string]$Tsuki, [Parameter(Mandatory)][string]$Msys2, [Parameter(Mandatory)][string]$Work, [Parameter(Mandatory)][string]$Out)
$ErrorActionPreference = 'Stop'
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'The C++ tools of Visual Studio were not found' }
$root = (Resolve-Path "$PSScriptRoot\..\..\..").Path
New-Item -ItemType Directory $Work, $Out -Force | Out-Null
$include = $PSScriptRoot, "$PSScriptRoot\fork", "$root\common", "$root\plugins\controllers", "$Tsuki\sdk\client\include", "$Msys2\ucrt64\include\SDL2", "$Qt\include" + ('QtCore', 'QtGui', 'QtQml', 'QtQmlIntegration', 'QtNetwork', 'QtQuick' | ForEach-Object { "$Qt\include\$_" }) | ForEach-Object { "/I`"$_`"" }
$flags = "/nologo /c /std:c++17 /EHsc /O2 /MD /W3 /wd4005 /wd4244 /wd4267 /wd4996 /MP /utf-8 /Zc:__cplusplus /permissive- /DUNICODE /DNOMINMAX /DSDL_MAIN_HANDLED /DQT_NO_DEBUG /DQT_NO_KEYWORDS /I. $include"
$libraries = "/LIBPATH:`"$Qt\lib`" Qt6Core.lib Qt6Gui.lib Qt6Qml.lib Qt6Quick.lib SDL2.lib delayimp.lib user32.lib /DELAYLOAD:SDL2.dll"
$fork = 'blurredimageprovider', 'gradientimageprovider', 'dither'
Push-Location $Work
try {
    & "$Qt\bin\moc.exe" "$PSScriptRoot\helper.h" -o moc_helper.cpp
    & "$Qt\bin\moc.exe" "$PSScriptRoot\plugin.cpp" "-I$Qt\include" "-I$Qt\include\QtQml" "-I$Qt\include\QtCore" -o plugin.moc
    Set-Content build.cmd @"
@call "$vs\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1 || exit /b 1
@lib /nologo /def:"$PSScriptRoot\sdl2.def" /machine:x64 /out:SDL2.lib >nul || exit /b 1
@cl $flags /FI"$PSScriptRoot\sdl_msvc.h" "$PSScriptRoot\helper.cpp" "$PSScriptRoot\plugin.cpp" "$PSScriptRoot\test\test_helper.cpp" moc_helper.cpp $(($fork | ForEach-Object { "`"$PSScriptRoot\fork\$_.cpp`"" }) -join ' ') || exit /b 1
@link /nologo /DLL /OUT:xanderfrangos-gamepad.dll helper.obj plugin.obj moc_helper.obj $(($fork | ForEach-Object { "$_.obj" }) -join ' ') $libraries || exit /b 1
@link /nologo /OUT:helper-test.exe test_helper.obj $libraries || exit /b 1
"@
    & cmd /c .\build.cmd
    if ($LASTEXITCODE) { throw 'The helper of the Gamepad UI did not build' }
    Copy-Item xanderfrangos-gamepad.dll, "$PSScriptRoot\qmldir" $Out
} finally { Pop-Location }
