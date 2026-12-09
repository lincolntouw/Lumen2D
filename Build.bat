@echo off
rem Double-click for a menu, or run e.g.  Build.bat release run   (see tools\build.ps1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\build.ps1" %*
exit /b %errorlevel%
