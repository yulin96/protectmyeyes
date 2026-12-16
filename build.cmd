@echo off
setlocal
cd /d "%~dp0TinyKeys"
call build.cmd %*
exit /b %errorlevel%
