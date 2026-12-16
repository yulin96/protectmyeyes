#include "input.h"
#include "tools.h"
#include <imm.h>
#include <stdio.h>
#include <errno.h>

// These WM_IME_CONTROL commands are omitted by some MinGW versions.
#ifndef IMC_GETOPENSTATUS
#define IMC_GETCONVERSIONMODE 0x0001
#define IMC_SETCONVERSIONMODE 0x0002
#define IMC_GETOPENSTATUS 0x0005
#define IMC_SETOPENSTATUS 0x0006
#endif

InputRules inputs;
static WCHAR filename[MAX_PATH];
static HWND owner, active;
static HWINEVENTHOOK watcher;
static BOOL suspended, dirty;
static int currentApp = -1;
static unsigned attempts;
static DWORD activationInput;
static DWORD activeThread;
static HWND lastIme;

int appIndex(const InputRules *rules, const WCHAR *exe) {
    for (int i=0; i<rules->count; i++)
        if (!lstrcmpiW(exe,rules->rows[i].exe)) return i;
    return -1;
}

BOOL validExe(const WCHAR *exe) {
    size_t len=wcslen(exe);
    return len>4 && len<MAX_PATH && !lstrcmpiW(exe+len-4,L".exe") &&
           !wcspbrk(exe,L"\\/:*?\"<>|\t\r\n") && *exe!=L' ';
}

InputMode preferred(const AppRule *rule) {
    return rule->follow && rule->last!=UNKNOWN ? rule->last : rule->mode;
}

// UTF-8: enable flag, then mode, follow, last, executable and optional display name.
BOOL loadInputs(const WCHAR *file, InputRules *rules) {
    FILE *f=_wfopen(file,L"rb");
    if (!f) {
        if (errno!=ENOENT) return FALSE;
        *rules=(InputRules){TRUE,1,{{L"Code.exe",L"VS Code 代码编辑器",ENGLISH,UNKNOWN,FALSE}}};
        return TRUE;
    }
    InputRules tmp={0};
    char buf[2048];
    BOOL ok=FALSE;
    if (!fgets(buf,sizeof(buf),f) || (strcmp(buf,"1\n") && strcmp(buf,"0\n"))) goto done;
    tmp.enabled=buf[0]=='1';
    while (fgets(buf,sizeof(buf),f)) {
        WCHAR line[512];
        if (tmp.count>=MAX_APPS || (!strchr(buf,'\n') && !feof(f))) goto done;
        buf[strcspn(buf,"\r\n")]=0;
        if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,buf,-1,line,ARRAYSIZE(line)) ||
            wcslen(line)<9 || line[1]!='\t' || line[3]!='\t' || line[5]!='\t' ||
            line[0]<'1' || line[0]>'3' || line[2]<'0' || line[2]>'1' ||
            line[4]<'0' || line[4]>'3') goto done;
        WCHAR *name=line+6, *label=wcschr(name,L'\t');
        if (!label) goto done;
        *label++=0;
        if (!validExe(name) || appIndex(&tmp,name)>=0 || wcslen(label)>=APP_LABEL ||
            wcschr(label,L'\t')) goto done;
        AppRule *r=&tmp.rows[tmp.count++];
        lstrcpyW(r->exe,name);
        lstrcpyW(r->label,label);
        r->mode=line[0]-'0';
        r->follow=line[2]=='1';
        r->last=r->follow?(InputMode)(line[4]-'0'):UNKNOWN;
    }
    if (!ferror(f)) { *rules=tmp; ok=TRUE; }
done:
    fclose(f);
    return ok;
}

BOOL writeInputs(const WCHAR *file, const InputRules *rules) {
    WCHAR tmp[MAX_PATH+8];
    wsprintfW(tmp,L"%s.tmp",file);
    FILE *f=_wfopen(tmp,L"wb");
    if (!f) return FALSE;
    BOOL ok=fputs(rules->enabled?"1\n":"0\n",f)>=0;
    for (int i=0; ok && i<rules->count; i++) {
        const AppRule *r=&rules->rows[i];
        WCHAR line[512];
        char out[2048];
        wsprintfW(line,L"%d\t%d\t%d\t%s\t%s\n",r->mode,!!r->follow,r->last,r->exe,r->label);
        ok=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,line,-1,out,sizeof(out),NULL,NULL) &&
           fputs(out,f)>=0;
    }
    if (fclose(f)) ok=FALSE;
    if (ok && MoveFileExW(tmp,file,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return TRUE;
    DeleteFileW(tmp);
    return FALSE;
}

static BOOL CALLBACK findCore(HWND child,LPARAM data) {
    WCHAR cls[64];
    if (GetClassNameW(child,cls,64) && !lstrcmpW(cls,L"Windows.UI.Core.CoreWindow")) {
        *(HWND*)data=child;
        return FALSE;
    }
    return TRUE;
}

BOOL windowExe(HWND window, WCHAR *exe, WCHAR *path) {
    WCHAR cls[64];
    if (GetClassNameW(window,cls,64) && !lstrcmpW(cls,L"ApplicationFrameWindow"))
        EnumChildWindows(window,findCore,(LPARAM)&window);
    DWORD pid=0, size=1024;
    if (!GetWindowThreadProcessId(window,&pid) || pid==GetCurrentProcessId()) return FALSE;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!process) return FALSE;
    BOOL ok=QueryFullProcessImageNameW(process,0,path,&size);
    CloseHandle(process);
    if (!ok) return FALSE;
    const WCHAR *name=wcsrchr(path,L'\\');
    if (!name || !validExe(++name) || !lstrcmpiW(name,L"ApplicationFrameHost.exe")) return FALSE;
    lstrcpyW(exe,name);
    return TRUE;
}

static int language(HKL layout) { return PRIMARYLANGID(LOWORD((ULONG_PTR)layout)); }

static HKL targetLayout(InputMode mode, HKL current) {
    HKL layouts[64], zh=NULL, en=NULL;
    int n=GetKeyboardLayoutList(ARRAYSIZE(layouts),layouts);
    for (int i=0;i<n;i++) {
        if (!zh && language(layouts[i])==LANG_CHINESE) zh=layouts[i];
        if (!en && language(layouts[i])==LANG_ENGLISH) en=layouts[i];
    }
    if (mode==ENGLISH && en) return language(current)==LANG_ENGLISH?current:en;
    return language(current)==LANG_CHINESE?current:zh;
}

static BOOL control(HWND ime, WPARAM command, LPARAM arg, DWORD_PTR *result) {
    DWORD_PTR ignored;
    return ime && SendMessageTimeoutW(ime,WM_IME_CONTROL,command,arg,
        SMTO_ABORTIFHUNG|SMTO_BLOCK|SMTO_ERRORONEXIT,40,result?result:&ignored);
}

static InputMode readMode(DWORD thread, HWND ime) {
    if (!thread) return UNKNOWN;
    int lang=language(GetKeyboardLayout(thread));
    if (lang==LANG_ENGLISH) return ENGLISH;
    DWORD_PTR open, conversion;
    if (lang!=LANG_CHINESE || !control(ime,IMC_GETOPENSTATUS,0,&open)) return UNKNOWN;
    if (!open) return LATIN_IME;
    if (!control(ime,IMC_GETCONVERSIONMODE,0,&conversion)) return UNKNOWN;
    return (conversion & IME_CMODE_NATIVE)?CHINESE:LATIN_IME;
}

static HWND focusWindow(void) {
    GUITHREADINFO info={.cbSize=sizeof(info)};
    DWORD thread=GetWindowThreadProcessId(active,NULL);
    HWND focus=thread && GetGUIThreadInfo(thread,&info)?info.hwndFocus:NULL;
    if (!focus || GetAncestor(focus,GA_ROOT)!=active) focus=active;
    activeThread=GetWindowThreadProcessId(focus,NULL);
    lastIme=ImmGetDefaultIMEWnd(focus);
    return focus;
}

static BOOL applyMode(InputMode mode) {
    HWND focus=focusWindow();
    if (!activeThread || GetForegroundWindow()!=active) return FALSE;
    HKL layout=GetKeyboardLayout(activeThread);
    HKL target=targetLayout(mode,layout);
    if (!target) return FALSE;
    if (target!=layout) {
        PostMessageW(focus,WM_INPUTLANGCHANGEREQUEST,0,(LPARAM)target);
        return FALSE;
    }
    if (language(target)==LANG_ENGLISH) return TRUE;
    InputMode wanted=mode==CHINESE?CHINESE:LATIN_IME;
    if (readMode(activeThread,lastIme)==wanted) return TRUE;
    DWORD_PTR flags;
    if (!control(lastIme,IMC_GETCONVERSIONMODE,0,&flags) || GetForegroundWindow()!=active) return FALSE;
    BOOL native=wanted==CHINESE;
    if (native) flags|=IME_CMODE_NATIVE;
    else flags&=~(DWORD_PTR)IME_CMODE_NATIVE;
    control(lastIme,IMC_SETCONVERSIONMODE,flags,NULL);
    if (GetForegroundWindow()!=active) return FALSE;
    control(lastIme,IMC_SETOPENSTATUS,native,NULL);
    return readMode(activeThread,lastIme)==wanted;
}

static void remember(InputMode mode) {
    if (currentApp<0 || mode==UNKNOWN) return;
    AppRule *r=&inputs.rows[currentApp];
    if (r->follow && r->last!=mode) { r->last=mode; dirty=TRUE; }
}

static void leave(void) {
    KillTimer(owner,TIMER_INPUT);
    if (dirty && writeInputs(filename,&inputs)) dirty=FALSE;
    active=NULL;
    currentApp=-1;
    lastIme=NULL;
    activeThread=0;
    attempts=0;
}

void inputForeground(void) {
    HWND window=GetForegroundWindow();
    if (!watcher || window==active) return;
    leave();
    if (!window) return;
    active=window;
    WCHAR exe[MAX_PATH],path[1024];
    if (!windowExe(window,exe,path)) return;
    currentApp=appIndex(&inputs,exe);
    if (currentApp<0) return;
    LASTINPUTINFO info={.cbSize=sizeof(info)};
    activationInput=GetLastInputInfo(&info)?info.dwTime:0;
    // Allow the destination application to create or restore its input context.
    attempts=4;
    SetTimer(owner,TIMER_INPUT,45,NULL);
}

void inputTimer(void) {
    if (!watcher || currentApp<0) return;
    if (active!=GetForegroundWindow()) { inputForeground(); return; }
    AppRule *rule=&inputs.rows[currentApp];
    if (attempts) {
        KillTimer(owner,TIMER_INPUT);
        LASTINPUTINFO info={.cbSize=sizeof(info)};
        BOOL manual=attempts<4 && GetLastInputInfo(&info) && info.dwTime!=activationInput;
        if (!manual) {
            BOOL first=attempts==4;
            BOOL success=applyMode(preferred(rule));
            attempts--;
            // Some applications restore the editor's context after activation.
            // Verify once after initial focus settles, unless the user intervened.
            if (first || (!success && attempts)) {
                SetTimer(owner,TIMER_INPUT,success?165:80,NULL);
                return;
            }
            if (!success) return;
        }
        attempts=0;
        if (!rule->follow) return;
        SetTimer(owner,TIMER_INPUT,180,NULL);
    }
    // Read only while a matching "follow" application actually has focus.
    // After focus leaves, some IMEs always report closed, so use the last live sample.
    focusWindow();
    InputMode value=readMode(activeThread,lastIme);
    if (GetForegroundWindow()==active) remember(value);
}

static void CALLBACK foregroundEvent(HWINEVENTHOOK hook,DWORD event,HWND h,LONG obj,LONG child,DWORD thread,DWORD time) {
    (void)hook;(void)event;(void)h;(void)obj;(void)child;(void)thread;(void)time;
    PostMessageW(owner,WM_INPUT_APP,0,0);
}

static void refreshWatcher(void) {
    if (suspended || !inputs.enabled || !inputs.count) {
        if (watcher) UnhookWinEvent(watcher);
        watcher=NULL;
        leave();
        return;
    }
    if (!watcher) watcher=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,NULL,
                                          foregroundEvent,0,0,WINEVENT_OUTOFCONTEXT);
    if (watcher) inputForeground();
}

void inputInit(HWND window) {
    owner=window;
    lstrcpyW(filename,rulesPath);
    lstrcpyW(wcsrchr(filename,L'\\')+1,L"input.txt");
    if (!loadInputs(filename,&inputs)) ZeroMemory(&inputs,sizeof(inputs));
    refreshWatcher();
}

void inputSuspend(BOOL suspend) {
    suspended=suspend;
    refreshWatcher();
}

BOOL inputRunning(void) { return watcher!=NULL; }

void inputShutdown(void) { inputSuspend(TRUE); }

BOOL inputCommit(HWND dialog, const InputRules *next) {
    if (!writeInputs(filename,next)) {
        MessageBoxW(dialog,L"无法保存输入法规则，请检查配置目录。",L"abox",MB_ICONERROR);
        return FALSE;
    }
    dirty=FALSE;
    leave();
    inputs=*next;
    refreshWatcher();
    PostMessageW(owner,WM_INPUT_CHANGED,0,0);
    if (!suspended && inputs.enabled && inputs.count && !watcher)
        MessageBoxW(dialog,L"规则已保存，但无法监听窗口切换，请重新启用该功能。",L"abox",MB_ICONWARNING);
    return TRUE;
}
