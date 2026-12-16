#include "hook.h"
#include "ui.h"
#include <shellapi.h>
#include <wtsapi32.h>

#define WM_TRAY (WM_APP + 1)
#define WM_SHOW_SETTINGS (WM_APP + 2)
#define CLASSNAME L"TinyKeys.Tray.1"
HINSTANCE instance;
HWND tray;
Rules current;
BOOL paused;
static WCHAR path[MAX_PATH];
static NOTIFYICONDATAW icon;
static HICON icons[2];
static UINT taskbar;
static BOOL locked, asleep;

static HICON trayIcon(BOOL off) {
    static const WORD arrows[16] = {
        0,0,0x0020,0x0030,0x1ff8,0x1ffc,0x0038,0x0030,
        0x0c00,0x1c00,0x3ff8,0x1ff8,0x0c00,0x0400,0,0
    };
    DWORD pixels[256];
    WORD mask[16] = {0};
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            int dx = x < 8 ? x : 15-x, dy = y < 8 ? y : 15-y;
            DWORD color = off ? 0xff646b77 : 0xff007c72;
            if (off ? (x == 5 || x == 6 || x == 9 || x == 10) && y >= 4 && y <= 11 :
                      (arrows[y] & (0x8000 >> x))) color = 0xffffffff;
            pixels[y*16+x] = dx + dy < 2 ? 0 : color;
        }
    }
    return CreateIcon(instance, 16, 16, 1, 32, (BYTE *)mask, (BYTE *)pixels);
}

static BOOL updateTray(DWORD action) {
    icon.hIcon = icons[!!paused];
    lstrcpyW(icon.szTip, paused ? L"轻键 · 已暂停" : L"轻键 · 映射已启用");
    refreshStatus();
    return Shell_NotifyIconW(action, &icon);
}

static void synchronize(void) {
    if (!applyRules(paused || locked || asleep || !current.count ? NULL : &current)) {
        paused = TRUE;
        MessageBoxW(tray, L"无法启用键盘映射，请尝试恢复映射或重新启动。", L"轻键", MB_ICONERROR);
    }
    updateTray(NIM_MODIFY);
}

void togglePause(void) {
    paused = !paused;
    synchronize();
}

BOOL saveConfig(HWND dlg, const Rules *rules) {
    if (!writeRules(path, rules)) {
        MessageBoxW(dlg, L"无法保存到本地配置目录。请检查目录权限或磁盘空间。", L"轻键", MB_ICONERROR);
        return FALSE;
    }
    current = *rules;
    synchronize();
    return TRUE;
}

static BOOL loadConfig(BOOL startup) {
    int error = readRules(path, &current);
    if (!error) return TRUE;
    if (startup && error == -1) {
        current = defaults;
        return FALSE;
    }
    WCHAR msg[512];
    if (error > 0)
        wsprintfW(msg, L"第 %d 行规则无效或重复，未加载新配置。\n%s", error, path);
    else wsprintfW(msg, L"无法读取配置。\n%s", path);
    if (startup) paused = TRUE;
    MessageBoxW(tray, msg, L"轻键", MB_ICONWARNING);
    return FALSE;
}

static void menu(void) {
    if (settings) { showSettings(tray); return; }
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, ID_SHOW, L"映射设置…");
    AppendMenuW(m, MF_STRING, ID_PAUSE, paused ? L"恢复映射" : L"暂停映射");
    AppendMenuW(m, MF_STRING, ID_RELOAD, L"重新加载配置");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_EXIT, L"退出轻键");
    SetMenuDefaultItem(m, ID_SHOW, FALSE);
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(tray);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, tray, NULL);
    DestroyMenu(m);
    PostMessageW(tray, WM_NULL, 0, 0);
    switch (cmd) {
    case ID_SHOW: showSettings(tray); break;
    case ID_PAUSE: togglePause(); break;
    case ID_RELOAD: if (loadConfig(FALSE)) synchronize(); break;
    case ID_EXIT: PostQuitMessage(0); break;
    }
}

static LRESULT CALLBACK windowProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == taskbar && taskbar) { updateTray(NIM_ADD); return 0; }
    switch (msg) {
    case WM_SHOW_SETTINGS: showSettings(h); return 0;
    case WM_TRAY:
        if (l == WM_LBUTTONUP || l == NIN_KEYSELECT) showSettings(h);
        if (l == WM_RBUTTONUP || l == WM_CONTEXTMENU) menu();
        return 0;
    case WM_INPUT_FAILED:
        paused = TRUE;
        applyRules(NULL);
        updateTray(NIM_MODIFY);
        icon.uFlags |= NIF_INFO;
        lstrcpyW(icon.szInfoTitle, L"轻键已暂停");
        lstrcpyW(icon.szInfo, L"Windows 拒绝了模拟按键。请松开按键，切回普通权限的窗口后从托盘恢复。");
        Shell_NotifyIconW(NIM_MODIFY, &icon);
        icon.uFlags &= ~NIF_INFO;
        return 0;
    case WM_WTSSESSION_CHANGE:
        if (w == WTS_SESSION_LOCK || w == WTS_SESSION_UNLOCK ||
            w == WTS_CONSOLE_DISCONNECT || w == WTS_CONSOLE_CONNECT ||
            w == WTS_REMOTE_DISCONNECT || w == WTS_REMOTE_CONNECT) {
            locked = w == WTS_SESSION_LOCK || w == WTS_CONSOLE_DISCONNECT || w == WTS_REMOTE_DISCONNECT;
            synchronize();
        }
        return 0;
    case WM_POWERBROADCAST:
        if (w == PBT_APMSUSPEND || w == PBT_APMRESUMEAUTOMATIC || w == PBT_APMRESUMESUSPEND) {
            asleep = w == PBT_APMSUSPEND;
            synchronize();
        }
        return TRUE;
    case WM_ENDSESSION: if (w) applyRules(NULL); return 0;
    case WM_CLOSE: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

int WINAPI wWinMain(HINSTANCE app, HINSTANCE prev, PWSTR args, int show) {
    (void)prev; (void)args; (void)show;
    instance = app;
    HANDLE mutex = CreateMutexW(NULL, FALSE, L"Local\\TinyKeys.Tray.1");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(CLASSNAME, NULL);
        if (existing) {
            DWORD pid;
            GetWindowThreadProcessId(existing, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(existing, WM_SHOW_SETTINGS, 0, 0);
        }
        return 0;
    }
    DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH);
    if (!len || len > MAX_PATH - 24) goto fail;
    lstrcatW(path, L"\\TinyKeys");
    if (!CreateDirectoryW(path, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) goto fail;
    lstrcatW(path, L"\\rules.txt");
    WNDCLASSW cls = {0};
    cls.hInstance = app;
    cls.lpfnWndProc = windowProc;
    cls.lpszClassName = CLASSNAME;
    icons[0] = cls.hIcon = trayIcon(FALSE);
    icons[1] = trayIcon(TRUE);
    RegisterClassW(&cls);
    tray = CreateWindowW(CLASSNAME, L"轻键", WS_POPUP, 0,0,0,0, NULL, NULL, app, NULL);
    if (!tray || !startWorker(tray)) goto fail;
    taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    icon.cbSize = sizeof(icon);
    icon.hWnd = tray;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    icon.uCallbackMessage = WM_TRAY;
    if (!updateTray(NIM_ADD)) { stopWorker(); goto fail; }
    WTSRegisterSessionNotification(tray, NOTIFY_FOR_THIS_SESSION);
    BOOL loaded = loadConfig(TRUE);
    synchronize();
    if (!loaded) PostMessageW(tray, WM_SHOW_SETTINGS, 0, 0);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    stopWorker();
    WTSUnRegisterSessionNotification(tray);
    Shell_NotifyIconW(NIM_DELETE, &icon);
    DestroyWindow(tray);
    DestroyIcon(icons[0]);
    DestroyIcon(icons[1]);
    CloseHandle(mutex);
    return 0;
fail:
    MessageBoxW(NULL, L"启动失败。请检查本地配置目录权限和系统托盘是否可用。", L"轻键", MB_ICONERROR);
    return 1;
}
