#include <assert.h>
#include <stdio.h>
#include "ui.h"
#include <imm.h>
#include "input.h"

static HWND foreground;
static int openState, conversion, writes;
static const HKL zh=(HKL)0x8040804, en=(HKL)0x4090409;
static HKL simulatedLayout;
static BOOL englishInstalled;
static int fakeLayouts(int size,HKL *out) {
    assert(size>=2);
    out[0]=zh;
    out[1]=en;
    return englishInstalled?2:1;
}
static LRESULT imeMessage(HWND h,UINT m,WPARAM w,LPARAM l,UINT flags,UINT ms,DWORD_PTR *out) {
    (void)flags;
    assert(h && m==WM_IME_CONTROL && ms<100);
    if (w==1) *out=conversion;
    if (w==2) { conversion=(int)l; writes++; }
    if (w==5) *out=openState;
    if (w==6) { openState=(int)l; writes++; }
    return 1;
}
static BOOL message(HWND h,UINT m,WPARAM w,LPARAM l) {
    if (m==WM_INPUTLANGCHANGEREQUEST) { simulatedLayout=(HKL)l; return TRUE; }
    return PostMessageW(h,m,w,l);
}
#define GetForegroundWindow() foreground
#define GetKeyboardLayout(t) ((void)(t),simulatedLayout)
#define GetKeyboardLayoutList fakeLayouts
#define ImmGetDefaultIMEWnd(h) (h)
#define SendMessageTimeoutW imeMessage
#define PostMessageW message
#include "input.c"
#undef GetForegroundWindow
#undef GetKeyboardLayout
#undef GetKeyboardLayoutList
#undef ImmGetDefaultIMEWnd
#undef SendMessageTimeoutW
#undef PostMessageW

void inputTests(void) {
    WCHAR dir[MAX_PATH];
    assert(GetTempPathW(MAX_PATH,dir) && GetTempFileNameW(dir,L"IM",0,filename));
    assert(DeleteFileW(filename));
    assert(loadInputs(filename,&inputs) && inputs.count==1 && inputs.enabled);
    assert(appIndex(&inputs,L"CODE.EXE")==0 && appIndex(&inputs,L"Other.exe")==-1);
    assert(validExe(L"编辑.exe") && !validExe(L"abc.exe.txt") && !validExe(L"C:\\abc.exe"));
    AppRule *r=&inputs.rows[0];
    assert(!r->follow && preferred(r)==ENGLISH);
    owner=CreateWindowW(L"STATIC",L"test",WS_POPUP,0,0,0,0,NULL,NULL,instance,NULL);
    assert(owner);
    active=foreground=owner;
    simulatedLayout=zh;
    currentApp=0;
    openState=1;
    conversion=1025;
    assert(applyMode(preferred(r)) && openState==0 && conversion==1024);
    assert(applyMode(CHINESE) && openState==1 && conversion==1025);
    remember(CHINESE);
    assert(preferred(r)==ENGLISH);
    r->follow=TRUE;
    remember(CHINESE);
    assert(preferred(r)==CHINESE && dirty);
    remember(UNKNOWN);
    assert(preferred(r)==CHINESE);
    foreground=NULL;
    int before=writes;
    assert(!applyMode(ENGLISH) && writes==before);
    foreground=owner;
    englishInstalled=TRUE;
    assert(!applyMode(ENGLISH) && simulatedLayout==en && applyMode(ENGLISH));
    assert(!applyMode(LATIN_IME) && simulatedLayout==zh && applyMode(LATIN_IME));
    leave();
    assert(!dirty);
    InputRules saved={0};
    assert(loadInputs(filename,&saved) && preferred(&saved.rows[0])==CHINESE);
    assert(!lstrcmpW(saved.rows[0].label,L"VS Code 代码编辑器"));
    assert(DeleteFileW(filename));
    r->last=UNKNOWN;
    r->follow=FALSE;
    foreground=NULL;
    refreshWatcher();
    assert(inputRunning());
    puts("OK IME rules, layout fallback, conversion flags, focus race, follow memory and UTF-8 persistence");
}

void finishInputTests(void) {
    inputShutdown();
    assert(!inputRunning());
    DestroyWindow(owner);
}
