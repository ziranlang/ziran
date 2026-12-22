@echo off
rem zx2exe PROJECT [-o PROGRAM.exe]
rem Build a Windows program from a project folder, source file or ZX image, with
rem the DLLs it needs beside it. Without arguments, build the current folder.
setlocal
if exist "%~dp0build\ziran-compile.exe" goto run
echo Ziran is not built yet. Run "make compiler-windows" in %~dp0 1>&2
exit /b 1
:run
set input=
if "%~1"=="" set input=.
"%~dp0build\ziran-compile.exe" build %input% %* --target windows
