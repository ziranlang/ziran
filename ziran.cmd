@echo off
if exist "%~dp0build\ziran-compile.exe" goto run
echo Ziran is not built yet. Run "make compiler-windows" in %~dp0 1>&2
exit /b 1
:run
"%~dp0build\ziran-compile.exe" %*
