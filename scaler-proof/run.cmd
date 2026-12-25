@echo off
rem Builds and tests the proof plugin. Set MSYS2 first if it is not in C:\msys64.
if not defined MSYS2 set "MSYS2=C:\msys64"
set MSYSTEM=UCRT64
set "PATH=%MSYS2%\ucrt64\bin;%MSYS2%\usr\bin;%PATH%"
"%MSYS2%\usr\bin\bash.exe" "%~dp0build.sh"
