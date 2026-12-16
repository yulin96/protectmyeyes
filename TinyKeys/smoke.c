#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <assert.h>
#include "resource.h"

static DWORD pid;
static HWND top, dlg;
static HDESK desk;
static LONG trayCalls;

// There is no Explorer on the private desktop. Acknowledge tray requests only.
static LRESULT CALLBACK shell(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_COPYDATA) {
        InterlockedIncrement(&trayCalls);
        return TRUE;
    }
    return DefWindowProcW(h,m,w,l);
}
static DWORD WINAPI trayFixture(void *event) {
    assert(SetThreadDesktop(desk));
    WNDCLASSW wc={0};
    wc.hInstance=GetModuleHandleW(NULL);
    wc.lpfnWndProc=shell;
    wc.lpszClassName=L"Shell_TrayWnd";
    assert(RegisterClassW(&wc));
    assert(CreateWindowW(wc.lpszClassName,L"",WS_POPUP,0,0,0,0,NULL,NULL,wc.hInstance,NULL));
    SetEvent(event);
    MSG m;
    while (GetMessageW(&m,NULL,0,0)>0) DispatchMessageW(&m);
    return 0;
}

static BOOL CALLBACK find(HWND h, LPARAM l) {
    (void)l;
    DWORD p;
    WCHAR cls[128];
    GetWindowThreadProcessId(h, &p);
    if (p != pid) return TRUE;
    GetClassNameW(h, cls, 128);
    if (!lstrcmpW(cls,L"TinyKeys.Tray.1")) top=h;
    if (!lstrcmpW(cls,L"#32770") && IsWindowVisible(h)) dlg=h;
    return TRUE;
}

static BOOL runOnce(WCHAR *name, WCHAR *file, BOOL restart) {
    STARTUPINFOW si = {0};
    si.cb = sizeof(si);
    si.lpDesktop = name;
    PROCESS_INFORMATION pi = {0};
    top = dlg = NULL;
    WCHAR line[128];
    lstrcpyW(line,restart ? L"abox.exe /startup" : L"abox.exe");
    assert(CreateProcessW(L"..\\abox.exe", line, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi));
    pid = pi.dwProcessId;
    Sleep(1000);
    EnumDesktopWindows(desk, find, 0);
    BOOL ok = top && (restart ? !dlg : (dlg && GetDlgItem(dlg, ID_LIST)));
    if (ok) {
        if (!restart) {
            assert(IsDlgButtonChecked(dlg,ID_EYES) && IsDlgButtonChecked(dlg,ID_KEYS));
            SendDlgItemMessageW(dlg,ID_WORK,WM_SETTEXT,0,(LPARAM)L"37");
            SendMessageW(dlg, WM_COMMAND, IDOK, 0);
        }
        Sleep(500);
        FILETIME creation, exitTime, kernel, user;
        assert(GetProcessTimes(pi.hProcess, &creation, &exitTime, &kernel, &user));
        DWORD start = kernel.dwLowDateTime + user.dwLowDateTime;
        Sleep(restart ? 5000 : 1000);
        assert(GetProcessTimes(pi.hProcess, &creation, &exitTime, &kernel, &user));
        PROCESS_MEMORY_COUNTERS_EX mi = {0};
        mi.cb = sizeof(mi);
        assert(GetProcessMemoryInfo(pi.hProcess, (PROCESS_MEMORY_COUNTERS*)&mi, sizeof(mi)));
        printf("%s CPU %.3f ms; working set %llu KiB; private commit %llu KiB\n",
               restart ? "restart (5s)" : "after save (1s)",
               (kernel.dwLowDateTime + user.dwLowDateTime - start)/10000.0,
               mi.WorkingSetSize/1024, mi.PrivateUsage/1024);
        ok = GetFileAttributesW(file) != INVALID_FILE_ATTRIBUTES;
        if (restart) {
            PostMessageW(top,WM_APP+2,0,0);
            Sleep(450);
            EnumDesktopWindows(desk,find,0);
            WCHAR value[64]={0};
            SendDlgItemMessageW(dlg,ID_WORK,WM_GETTEXT,64,(LPARAM)value);
            printf("reopen settings=%d work=%ls\n",!!dlg,value);
            ok = ok && dlg && !lstrcmpW(value,L"37");
            if (dlg) SendMessageW(dlg,WM_COMMAND,IDCANCEL,0);
        }
        PostMessageW(top, WM_CLOSE, 0, 0);
    }
    if (WaitForSingleObject(pi.hProcess, 4000) == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 3);
        WaitForSingleObject(pi.hProcess, 2000);
        ok = FALSE;
    }
    DWORD code;
    GetExitCodeProcess(pi.hProcess, &code);
    printf("EXE exit=%lu, tray calls=%ld\n", code, trayCalls);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return ok && code == 0;
}

int main(void) {
    setbuf(stdout, NULL);
    _set_error_mode(_OUT_TO_STDERR);
    WCHAR name[64], base[MAX_PATH+64], sub[MAX_PATH+96], file[MAX_PATH+128];
    wsprintfW(name, L"TinyKeysSmoke%lu", GetCurrentProcessId());
    desk = CreateDesktopW(name, NULL, NULL, 0, GENERIC_ALL, NULL);
    assert(desk && SetThreadDesktop(desk));
    HANDLE ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    assert(CreateThread(NULL, 0, trayFixture, ready, 0, NULL));
    assert(WaitForSingleObject(ready, 2000) == WAIT_OBJECT_0);
    DWORD len = GetTempPathW(MAX_PATH, base);
    assert(len && len < MAX_PATH);
    lstrcatW(base, name);
    assert(CreateDirectoryW(base, NULL));
    assert(SetEnvironmentVariableW(L"LOCALAPPDATA", base));
    wsprintfW(sub, L"%s\\TinyKeys", base);
    wsprintfW(file, L"%s\\rules.txt", sub);
    BOOL ok = runOnce(name, file, FALSE) && runOnce(name, file, TRUE);
    DeleteFileW(file);
    wsprintfW(file, L"%s\\tools.ini", sub);
    printf("ini work=%u\n",GetPrivateProfileIntW(L"Tools",L"work",0,file));
    DeleteFileW(file);
    RemoveDirectoryW(sub);
    RemoveDirectoryW(base);
    return !ok;
}
