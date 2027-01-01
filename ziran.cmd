@echo off
if /i "%~1" == "modules" goto modules
if exist "%~dp0build\ziran-compile.exe" goto run
echo Ziran is not built yet. Run "make compiler-windows" in %~dp0 1>&2
exit /b 1
:run
"%~dp0build\ziran-compile.exe" %*
exit /b %errorlevel%
:modules
python -B "%~dp0tools\packages\sdk_modules.py" %*
exit /b %errorlevel%
