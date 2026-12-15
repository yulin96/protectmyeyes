@echo off
setlocal
cd /d "%~dp0"
set "csc=%SystemRoot%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
set "flags=/nologo /codepage:65001 /optimize+ /win32icon:Yuantiao.ico /win32manifest:app.manifest /r:System.Windows.Forms.dll /r:System.Drawing.dll"
if /i "%~1"=="test" goto test
"%csc%" %flags% /target:winexe /out:Yuantiao.exe Program.cs BreakWindow.cs Landscape.cs
exit /b %errorlevel%
:test
"%csc%" %flags% /target:exe /main:SmokeTest /out:SmokeTest.exe Program.cs BreakWindow.cs Landscape.cs SmokeTest.cs
if errorlevel 1 exit /b 1
SmokeTest.exe %2
exit /b %errorlevel%
