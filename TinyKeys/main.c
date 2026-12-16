#include "hook.h"
#include "ui.h"
#include "input.h"
#include <shellapi.h>
#include <wtsapi32.h>

#define WM_TRAY (WM_APP + 1)
#define WM_SHOW_SETTINGS (WM_APP + 2)
#define CLASSNAME L"TinyKeys.Tray.1"
HINSTANCE instance;
HWND tray;
Rules current;
BOOL paused;
static NOTIFYICONDATAW icon;
static UINT taskbar;
static BOOL locked, asleep, silent, registered, invalidRules;
static HMENU popup;
static int retries;

static void updateTray(void) {
    WCHAR status[80];
    restTip(status);
    wsprintfW(icon.szTip,L"abox · %s\n按键映射%s · 输入法%s",status,
        !options.keys ? L"已关闭" : paused ? L"已暂停" : !current.count ? L"无规则" : L"已开启",
        !inputs.enabled ? L"已关闭" : !inputs.count ? L"无规则" : inputRunning()?L"已开启":L"已暂停");
    refreshStatus();
    if (Shell_NotifyIconW(registered ? NIM_MODIFY : NIM_ADD,&icon)) {
        registered = TRUE;
        retries = 0;
        KillTimer(tray,TIMER_TRAY);
    } else {
        registered = FALSE;
        if (++retries < 60) SetTimer(tray,TIMER_TRAY,1500,NULL);
        else {
            KillTimer(tray,TIMER_TRAY);
            PostQuitMessage(1);
        }
    }
}

static void synchronize(void) {
    if (!applyRules(!options.keys || paused || locked || asleep || !current.count ? NULL : &current)) {
        paused = TRUE;
        if (!silent) MessageBoxW(tray,L"无法启用键盘映射，请从托盘重试。",L"abox",MB_ICONWARNING);
    }
    updateTray();
}

static void applyOptions(const Options *next) {
    Options before = options;
    options = *next;
    if (before.eyes != options.eyes || before.work != options.work || before.every != options.every ||
        before.seconds != options.seconds || before.minutes != options.minutes || before.pause != options.pause)
        restReset(locked || asleep);
}

static BOOL loadConfig(BOOL initial) {
    int error = readRules(rulesPath, &current);
    if (!error || (initial && error == -1)) {
        if (error) current = defaults;
        paused = invalidRules = FALSE;
        return TRUE;
    }
    WCHAR msg[512];
    if (error > 0) wsprintfW(msg,L"映射文件第 %d 行无效或重复，未加载新规则。\n%s",error,rulesPath);
    else wsprintfW(msg,L"无法读取映射文件。\n%s",rulesPath);
    if (initial) paused = invalidRules = TRUE;
    if (!silent) MessageBoxW(tray,msg,L"abox",MB_ICONWARNING);
    return FALSE;
}

BOOL saveConfig(HWND dlg, const Rules *rules, const Options *next, BOOL startup) {
    BOOL changed = rules->count != current.count ||
        memcmp(rules->row,current.row,current.count*sizeof(Rule)) != 0;
    BOOL original = startupEnabled();
    if (original != startup && !setStartup(startup)) {
        MessageBoxW(dlg,L"无法修改当前用户的自启项，请检查程序路径和注册表权限。",L"abox",MB_ICONERROR);
        return FALSE;
    }
    BOOL write = changed || (!invalidRules && GetFileAttributesW(rulesPath)==INVALID_FILE_ATTRIBUTES);
    if (!storeOptions(next) || (write && !writeRules(rulesPath,rules))) {
        if (original != startup) setStartup(original);
        storeOptions(&options);
        MessageBoxW(dlg,L"无法保存设置，请检查本地配置目录权限和磁盘空间。",L"abox",MB_ICONERROR);
        return FALSE;
    }
    BOOL keysChanged = changed || options.keys != next->keys || paused;
    if (changed) invalidRules = FALSE;
    paused = invalidRules;
    current = *rules;
    applyOptions(next);
    if (keysChanged) synchronize();
    else updateTray();
    return TRUE;
}

static void menuStatus(void) {
    if (!popup) return;
    WCHAR label[80];
    restStatus(label);
    ModifyMenuW(popup,ID_REST_STATUS,MF_BYCOMMAND|MF_STRING|MF_GRAYED,ID_REST_STATUS,label);
}

static void menu(void) {
    if (settings) { showSettings(tray); return; }
    if (popup) return;
    popup = CreatePopupMenu();
    AppendMenuW(popup,MF_STRING,ID_SHOW,L"abox 设置…");
    AppendMenuW(popup,MF_SEPARATOR,0,NULL);
    AppendMenuW(popup,MF_STRING|MF_GRAYED,ID_REST_STATUS,L"");
    menuStatus();
    AppendMenuW(popup,options.eyes ? MF_CHECKED : 0,ID_EYES,L"启用远眺提醒");
    if (options.eyes) {
        WCHAR label[48];
        wsprintfW(label,L"暂停 %d 分钟",options.pause);
        AppendMenuW(popup,resting() ? MF_GRAYED : 0,ID_NOW,L"立即休息");
        AppendMenuW(popup,MF_STRING,ID_PAUSE,restPaused() ? L"恢复计时" : label);
    }
    AppendMenuW(popup,MF_SEPARATOR,0,NULL);
    AppendMenuW(popup,options.keys && !paused ? MF_CHECKED : 0,ID_KEYS,
                paused && options.keys ? L"恢复按键映射" : L"启用按键映射");
    AppendMenuW(popup,MF_STRING,ID_RELOAD,L"重新加载映射");
    AppendMenuW(popup,MF_SEPARATOR,0,NULL);
    AppendMenuW(popup,inputs.enabled ? MF_CHECKED : 0,ID_INPUT_ENABLE,L"自动切换输入法");
    AppendMenuW(popup,MF_STRING,ID_INPUT,L"应用输入法设置…");
    AppendMenuW(popup,MF_SEPARATOR,0,NULL);
    AppendMenuW(popup,startupEnabled() ? MF_CHECKED : 0,ID_STARTUP,L"开机自启");
    AppendMenuW(popup,MF_STRING,ID_EXIT,L"退出 abox");
    SetMenuDefaultItem(popup,ID_SHOW,FALSE);
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(tray);
    if (options.eyes) SetTimer(tray,TIMER_MENU,1000,NULL);
    int cmd = TrackPopupMenu(popup,TPM_RETURNCMD | TPM_RIGHTBUTTON,pt.x,pt.y,0,tray,NULL);
    KillTimer(tray,TIMER_MENU);
    DestroyMenu(popup);
    popup = NULL;
    PostMessageW(tray,WM_NULL,0,0);
    Options next = options;
    switch (cmd) {
    case ID_SHOW: showSettings(tray); break;
    case ID_INPUT: showInputSettings(tray); break;
    case ID_INPUT_ENABLE: {
        InputRules changes=inputs;
        changes.enabled=!changes.enabled;
        if (inputCommit(tray,&changes)) updateTray();
        break;
    }
    case ID_NOW: restNow(); break;
    case ID_PAUSE: restPause(); break;
    case ID_EYES:
    case ID_KEYS:
        if (cmd == ID_EYES) next.eyes = !next.eyes;
        else if (paused && options.keys) {
            if (!invalidRules || loadConfig(FALSE)) { paused = FALSE; synchronize(); }
            break;
        } else next.keys = !next.keys;
        if (storeOptions(&next)) {
            applyOptions(&next);
            if (cmd == ID_KEYS) synchronize();
            else updateTray();
        } else MessageBoxW(tray,L"无法保存设置。",L"abox",MB_ICONERROR);
        break;
    case ID_RELOAD: if (loadConfig(FALSE)) synchronize(); break;
    case ID_STARTUP:
        if (!setStartup(!startupEnabled())) MessageBoxW(tray,L"无法更改自启项。",L"abox",MB_ICONERROR);
        break;
    case ID_EXIT: PostQuitMessage(0); break;
    }
}

static LRESULT CALLBACK windowProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == taskbar && taskbar) { registered = FALSE; updateTray(); return 0; }
    switch (msg) {
    case WM_SHOW_SETTINGS: showSettings(h); return 0;
    case WM_TRAY:
        if (l == WM_LBUTTONUP || l == NIN_KEYSELECT) showSettings(h);
        if (l == WM_RBUTTONUP || l == WM_CONTEXTMENU) menu();
        return 0;
    case WM_TIMER:
        if (w == TIMER_REST) restTick();
        else if (w == TIMER_TRAY) updateTray();
        else if (w == TIMER_MENU) menuStatus();
        else if (w == TIMER_INPUT) inputTimer();
        return 0;
    case WM_INPUT_APP: inputForeground(); return 0;
    case WM_INPUT_CHANGED: updateTray(); return 0;
    case WM_REST_CHANGED:
        if (popup) EndMenu();
        updateTray();
        return 0;
    case WM_REST_SKIP: case WM_REST_LATER: restFinish(msg == WM_REST_LATER); return 0;
    case WM_DISPLAYCHANGE: restDisplays(); return 0;
    case WM_TIMECHANGE: updateTray(); return 0;
    case WM_INPUT_FAILED:
        paused = TRUE;
        applyRules(NULL);
        updateTray();
        icon.uFlags |= NIF_INFO;
        lstrcpyW(icon.szInfoTitle,L"按键映射已暂停");
        lstrcpyW(icon.szInfo,L"请松开按键并切回普通权限窗口，从托盘恢复映射。远眺提醒不受影响。");
        Shell_NotifyIconW(NIM_MODIFY,&icon);
        icon.uFlags &= ~NIF_INFO;
        return 0;
    case WM_WTSSESSION_CHANGE:
        if (w == WTS_SESSION_LOCK || w == WTS_SESSION_UNLOCK ||
            w == WTS_CONSOLE_DISCONNECT || w == WTS_CONSOLE_CONNECT ||
            w == WTS_REMOTE_DISCONNECT || w == WTS_REMOTE_CONNECT) {
            locked = w == WTS_SESSION_LOCK || w == WTS_CONSOLE_DISCONNECT || w == WTS_REMOTE_DISCONNECT;
            inputSuspend(locked || asleep);
            restReset(locked || asleep);
            synchronize();
        }
        return 0;
    case WM_POWERBROADCAST:
        if (w == PBT_APMSUSPEND || w == PBT_APMRESUMEAUTOMATIC || w == PBT_APMRESUMESUSPEND) {
            asleep = w == PBT_APMSUSPEND;
            inputSuspend(locked || asleep);
            restReset(locked || asleep);
            synchronize();
        }
        return TRUE;
    case WM_ENDSESSION: if (w) { inputShutdown(); applyRules(NULL); } return 0;
    case WM_CLOSE: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}

int WINAPI wWinMain(HINSTANCE app, HINSTANCE prev, PWSTR args, int show) {
    (void)prev; (void)show;
    silent = !lstrcmpiW(args,L"/startup");
    instance = app;
    WCHAR desktop[128], mutexName[180]=L"Local\\TinyKeys.Tray.1";
    DWORD bytes;
    if (GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,desktop,sizeof(desktop),&bytes)
        && lstrcmpiW(desktop,L"Default"))
        wsprintfW(mutexName,L"Local\\TinyKeys.Tray.1.%s",desktop);
    HANDLE mutex = CreateMutexW(NULL,FALSE,mutexName);
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(CLASSNAME,NULL);
        if (existing && !silent) {
            DWORD pid;
            GetWindowThreadProcessId(existing,&pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(existing,WM_SHOW_SETTINGS,0,0);
        }
        return 0;
    }
    if (!initPaths()) goto fail;
    readOptions();
    WNDCLASSW cls = {0};
    cls.hInstance = app;
    cls.lpfnWndProc = windowProc;
    cls.lpszClassName = CLASSNAME;
    cls.hIcon = LoadIconW(app,MAKEINTRESOURCEW(IDI_APP));
    RegisterClassW(&cls);
    tray = CreateWindowW(CLASSNAME,L"abox",WS_POPUP,0,0,0,0,NULL,NULL,app,NULL);
    if (!tray || !startWorker(tray)) goto fail;
    taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    icon.cbSize = sizeof(icon);
    icon.hWnd = tray;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    icon.uCallbackMessage = WM_TRAY;
    icon.hIcon = LoadImageW(app,MAKEINTRESOURCEW(IDI_APP),IMAGE_ICON,
                           GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    WTSRegisterSessionNotification(tray,NOTIFY_FOR_THIS_SESSION);
    loadConfig(TRUE);
    inputInit(tray);
    restInit(tray);
    synchronize();
    if (!silent) PostMessageW(tray,WM_SHOW_SETTINGS,0,0);
    silent = FALSE;
    MSG m;
    while (GetMessageW(&m,NULL,0,0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    inputShutdown();
    restShutdown();
    stopWorker();
    WTSUnRegisterSessionNotification(tray);
    Shell_NotifyIconW(NIM_DELETE,&icon);
    DestroyWindow(tray);
    CloseHandle(mutex);
    return 0;
fail:
    if (!silent) MessageBoxW(NULL,L"启动失败。请检查本地配置目录权限和系统托盘。",L"abox",MB_ICONERROR);
    return 1;
}
