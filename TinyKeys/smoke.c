#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <assert.h>
#include "resource.h"

static DWORD pid;
static WCHAR binary[MAX_PATH];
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

static HWND found;
static BOOL CALLBACK findDialog(HWND h,LPARAM id) {
    DWORD p;
    GetWindowThreadProcessId(h,&p);
    if (p==pid && IsWindowVisible(h) && IsWindowEnabled(h) && GetDlgItem(h,(int)id)) {
        found=h;
        return FALSE;
    }
    return TRUE;
}
static HWND popupWith(int id) {
    found=NULL;
    for (int i=0;i<60;i++) {
        EnumDesktopWindows(desk,findDialog,id);
        if (found) return found;
        Sleep(25);
    }
    return NULL;
}

static void checkRunningApp(void) {
    HWND sample=CreateWindowW(L"STATIC",L"abox test application",WS_POPUP|WS_VISIBLE,
        5,5,100,60,NULL,NULL,GetModuleHandleW(NULL),NULL);
    assert(sample);
    PostMessageW(dlg,WM_COMMAND,ID_INPUT,0);
    HWND page=popupWith(ID_INPUT_LIST);
    assert(page);
    PostMessageW(page,WM_COMMAND,ID_ADD,0);
    HWND edit=popupWith(ID_EXE);
    assert(edit);
    HWND combo=GetDlgItem(edit,ID_EXE);
    assert(SendMessageW(combo,CB_SELECTSTRING,-1,(LPARAM)L"smoke.exe")!=CB_ERR);
    SendMessageW(edit,WM_COMMAND,MAKEWPARAM(ID_EXE,CBN_SELCHANGE),(LPARAM)combo);
    SendDlgItemMessageW(edit,ID_NAME,WM_SETTEXT,0,(LPARAM)L"中文备注");
    CheckDlgButton(edit,ID_FOLLOW,BST_CHECKED);
    SendMessageW(edit,WM_COMMAND,IDOK,0);
    assert(popupWith(ID_INPUT_LIST)==page);
    SendMessageW(page,WM_COMMAND,IDOK,0);
    DestroyWindow(sample);
}

static BOOL runOnce(WCHAR *name, WCHAR *file, BOOL restart) {
    STARTUPINFOW si = {0};
    si.cb = sizeof(si);
    si.lpDesktop = name;
    PROCESS_INFORMATION pi = {0};
    top = dlg = NULL;
    WCHAR line[128];
    lstrcpyW(line,restart ? L"abox.exe /startup" : L"abox.exe");
    assert(CreateProcessW(binary, line, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi));
    pid = pi.dwProcessId;
    Sleep(1000);
    EnumDesktopWindows(desk, find, 0);
    BOOL ok = top && (restart ? !dlg : (dlg && GetDlgItem(dlg, ID_LIST)));
    if (ok) {
        if (!restart) {
            assert(IsDlgButtonChecked(dlg,ID_EYES) && IsDlgButtonChecked(dlg,ID_KEYS));
            checkRunningApp();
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

int main(int argc,char **argv) {
    assert(MultiByteToWideChar(CP_ACP,0,argc>1?argv[1]:"..\\abox.exe",-1,binary,MAX_PATH));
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
    wsprintfW(file,L"%s\\input.txt",sub);
    FILE *f=_wfopen(file,L"rb");
    if (!f) ok=FALSE;
    else {
        char text[1024]={0};
        fread(text,1,sizeof(text)-1,f);
        fclose(f);
        ok=ok && strstr(text,"1\t1\t0\tsmoke.exe\t中文备注")!=NULL;
        printf("running program, follow and Chinese label %s\n",ok?"OK":"FAILED");
        DeleteFileW(file);
    }
    RemoveDirectoryW(sub);
    RemoveDirectoryW(base);
    return !ok;
}
