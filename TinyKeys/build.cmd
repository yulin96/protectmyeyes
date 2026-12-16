@echo off
setlocal
cd /d "%~dp0"
set "CFLAGS=-specs=manifest.specs -std=c11 -Os -s -Wall -Wextra -Werror -DUNICODE -D_UNICODE -finput-charset=UTF-8 -fno-ident"
windres -c 65001 app.rc -O coff -o app.res || exit /b 1
gcc %CFLAGS% -municode -mwindows main.c ui.c rules.c engine.c hook.c app.res -o TinyKeys.exe -lcomctl32 -lwtsapi32 -lshell32 || exit /b 1
if /i not "%~1"=="test" exit /b 0
gcc %CFLAGS% test.c engine.c rules.c ui.c app.res -o test.exe -lcomctl32 || exit /b 1
test.exe || exit /b 1
gcc %CFLAGS% smoke.c -o smoke.exe -lpsapi || exit /b 1
smoke.exe
exit /b %errorlevel%
