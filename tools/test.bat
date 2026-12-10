@echo off
rem Builds Debug and runs every test (tests\*.cpp). Extra arguments go to ctest,
rem e.g.  tools\test.bat -R physics      (only tests whose name contains "physics")
rem       tools\test.bat -V              (show every check, not just failures)
setlocal
cd /d "%~dp0.."
call Build.bat debug || exit /b 1
ctest --test-dir build -C Debug --output-on-failure %*
