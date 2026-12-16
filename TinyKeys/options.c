#include "tools.h"
#include <stdio.h>

Options options;
WCHAR rulesPath[MAX_PATH];
static WCHAR file[MAX_PATH];
static const WCHAR startupKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR startupName[] = L"abox";

BOOL initPaths(void) {
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", file, MAX_PATH);
    if (!n || n > MAX_PATH - 32) return FALSE;
    lstrcatW(file,L"\\TinyKeys");
    if (!CreateDirectoryW(file, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
    wsprintfW(rulesPath,L"%s\\rules.txt",file);
    lstrcatW(file,L"\\tools.ini");
    return TRUE;
}

BOOL validOptions(const Options *v) {
    return (v->eyes == 0 || v->eyes == 1) && (v->keys == 0 || v->keys == 1) &&
        v->work >= 1 && v->work <= 240 && v->seconds >= 1 && v->seconds <= 600 &&
        v->minutes >= 1 && v->minutes <= 60 && v->every >= 1 && v->every <= 99 &&
        v->later >= 1 && v->later <= 120 && v->pause >= 1 && v->pause <= 240;
}

void readOptions(void) {
    Options v = {1,1,20,20,5,3,5,30};
    #define READ(name) v.name = GetPrivateProfileIntW(L"Tools", L ## #name, v.name, file)
    READ(eyes);
    READ(keys);
    READ(work);
    READ(seconds);
    READ(minutes);
    READ(every);
    READ(later);
    READ(pause);
    #undef READ
    if (!validOptions(&v)) v = (Options){0,0,20,20,5,3,5,30};
    options = v;
}

BOOL storeOptions(const Options *v) {
    if (!validOptions(v)) return FALSE;
    WCHAR tmp[MAX_PATH];
    wsprintfW(tmp,L"%s.tmp",file);
    char data[256];
    wsprintfA(data,"[Tools]\r\neyes=%d\r\nkeys=%d\r\nwork=%d\r\nseconds=%d\r\n"
                   "minutes=%d\r\nevery=%d\r\nlater=%d\r\npause=%d\r\n",
                   v->eyes,v->keys,v->work,v->seconds,v->minutes,v->every,v->later,v->pause);
    FILE *f = _wfopen(tmp,L"wb");
    if (!f) return FALSE;
    BOOL ok = fputs(data,f) >= 0;
    if (fclose(f) || !ok || !MoveFileExW(tmp,file,MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp);
        return FALSE;
    }
    return TRUE;
}

static BOOL command(WCHAR *buf) {
    WCHAR exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL,exe,MAX_PATH);
    if (!n || n >= MAX_PATH || n + 12 >= MAX_PATH) return FALSE;
    wsprintfW(buf,L"\"%s\" /startup",exe);
    return TRUE;
}

BOOL startupEnabled(void) {
    WCHAR want[MAX_PATH], actual[MAX_PATH];
    DWORD bytes = sizeof(actual);
    return command(want) &&
        RegGetValueW(HKEY_CURRENT_USER,startupKey,startupName,RRF_RT_REG_SZ,NULL,actual,&bytes) == ERROR_SUCCESS &&
        !lstrcmpiW(actual,want);
}

BOOL setStartup(BOOL on) {
    WCHAR cmd[MAX_PATH];
    if (!command(cmd)) return FALSE;
    if (!on) {
        if (!startupEnabled()) return TRUE;
        return RegDeleteKeyValueW(HKEY_CURRENT_USER,startupKey,startupName) == ERROR_SUCCESS;
    }
    return RegSetKeyValueW(HKEY_CURRENT_USER,startupKey,startupName,REG_SZ,
                           cmd,(lstrlenW(cmd)+1)*sizeof(WCHAR)) == ERROR_SUCCESS;
}
