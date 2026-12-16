@echo off
setlocal
cd /d "%~dp0"
set "COMMON=-Os -s -Wall -Wextra -Werror -DUNICODE -D_UNICODE -finput-charset=UTF-8 -fno-ident"
set "CFLAGS=-specs=manifest.specs -std=c11 %COMMON%"
set "LIBS=-lcomctl32 -lwtsapi32 -lshell32 -ladvapi32 -lgdiplus -lgdi32 -limm32 -lcomdlg32 -lversion"
set "EXE=..\abox.exe"
if /i "%~3"=="stage" set "EXE=..\abox.next.exe"
windres -c 65001 app.rc -O coff -o app.res || exit /b 1
g++ %COMMON% -std=c++17 -fno-exceptions -fno-rtti -c rest.cpp -o rest.o || exit /b 1
gcc %CFLAGS% -municode -mwindows main.c ui.c options.c input.c input_ui.c rules.c engine.c hook.c rest.o app.res -o "%EXE%" %LIBS% || exit /b 1
if /i not "%~1"=="test" exit /b 0
g++ %COMMON% -std=c++17 -fno-exceptions -fno-rtti -c preview.cpp -o preview.o || exit /b 1
gcc %CFLAGS% test.c engine.c rules.c ui.c input_test.c input_ui.c preview.o app.res -o test.exe %LIBS% || exit /b 1
test.exe %2 || exit /b 1
gcc %CFLAGS% smoke.c -o smoke.exe -lpsapi || exit /b 1
smoke.exe "%EXE%"
exit /b %errorlevel%
