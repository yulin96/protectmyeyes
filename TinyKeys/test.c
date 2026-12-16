#include "ui.h"
#include <assert.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// No SendInput or global hook installation in the unit tests.
static UINT mockSend(UINT, INPUT *, int);
#define SendInput mockSend
#include "hook.c"
#undef SendInput

// The auto-start switch must never touch the user's registry during tests.
static WCHAR runValue[MAX_PATH];
static LSTATUS readRun(WCHAR *value) {
    if (!*runValue) return ERROR_FILE_NOT_FOUND;
    lstrcpyW(value,runValue);
    return ERROR_SUCCESS;
}
#define RegGetValueW(root,key,name,mask,type,value,size) ((void)(size),readRun(value))
#define RegSetKeyValueW(root,key,name,type,value,size) (lstrcpyW(runValue,value),ERROR_SUCCESS)
#define RegDeleteKeyValueW(root,key,name) (runValue[0]=0,ERROR_SUCCESS)
#include "options.c"
#undef RegGetValueW
#undef RegSetKeyValueW
#undef RegDeleteKeyValueW

static void preferencesTest(void) {
    assert(!startupEnabled() && setStartup(TRUE) && startupEnabled());
    assert(runValue[0]=='"' && wcsstr(runValue,L"\" /startup"));
    assert(setStartup(FALSE) && !startupEnabled());
    WCHAR dir[MAX_PATH];
    assert(GetTempPathW(MAX_PATH,dir) && GetTempFileNameW(dir,L"YT",0,file));
    Options v={1,0,32,19,7,4,8,45};
    for (int i=0;i<4;i++) {
        v.eyes=i&1;
        v.keys=(i>>1)&1;
        assert(storeOptions(&v));
        readOptions();
        assert(!memcmp(&options,&v,sizeof(v)));
    }
    v.work=0;
    assert(!storeOptions(&v));
    assert(DeleteFileW(file));
    puts("OK auto-start command (mock registry), four switch states and custom timing");
}

HINSTANCE instance;
HWND parent;
Rules current;
BOOL paused;
static Engine state;
static int checks;
static const BYTE ctrl = VK_LCONTROL, tab = VK_TAB, a = VK_LMENU,
                  sh = VK_LSHIFT, cap = VK_CAPITAL, ra = VK_RMENU;

static void expect(int key, const int *events, unsigned n) {
    Batch b;
    handleKey(&state, (BYTE)abs(key), key < 0, &b);
    assert(n == b.n);
    for (unsigned i = 0; i < n; i++)
        assert(events[i] == (b.v[i].up ? -1 : 1) * b.v[i].key);
    checks++;
}
#define step(k,...) expect(k,(int[]){0, __VA_ARGS__}+1,sizeof((int[]){0, __VA_ARGS__})/sizeof(int)-1)

static void sequences(void) {
    initEngine(&state, &defaults);
    step(ctrl,ctrl); step(tab,-ctrl,a,tab); step(-tab,-tab);
    step(ctrl); step(sh,sh); step(tab,tab); step(tab,tab);
    step(-sh,-sh); step(-ctrl,-tab,-a); step(tab); step(-tab);
    step(ctrl,ctrl); step(tab,-ctrl,a,tab); step(-tab,-tab);
    step(VK_ESCAPE,VK_ESCAPE,-a,ctrl); step(-VK_ESCAPE,-VK_ESCAPE); step(-ctrl,-ctrl);
    step(ctrl,ctrl); step(tab,-ctrl,a,tab); step(-tab,-tab);
    step('X',-a,ctrl,'X'); step(-'X',-'X'); step(-ctrl,-ctrl);
    step(cap,sh); step(cap); step('A','A'); step(-'A',-'A'); step(-cap,-sh);
    step(sh,sh); step(cap); step(-sh); step(-cap,-sh);
    step(cap,sh); step(sh); step(-cap); step(-sh,-sh);
    step(ra,cap); step(ra); step(-ra,-cap);
    step(ctrl,ctrl); step(ra,ra); step(tab,tab); step(-tab,-tab); step(-ra,-ra); step(-ctrl,-ctrl);
    step(VK_RCONTROL,VK_RCONTROL); step(tab,tab); step(-tab,-tab); step(-VK_RCONTROL,-VK_RCONTROL);
    step(a,a); step('C',0xe8,-0xe8,-a,ctrl,'C');
    step(-'C',-'C',-ctrl,a,0xe8,-0xe8); step(-a,-a);
    step(a,a); step('C',0xe8,-0xe8,-a,ctrl,'C');
    step(-a,-'C',-ctrl); step('C'); step(-'C');
    step(a,a); step(sh,sh); step('C','C'); step(-sh,-sh); step(-'C',-'C'); step(-a,-a);
    step(VK_LWIN,VK_LWIN); step(ctrl,ctrl); step(tab,tab); step(-tab,-tab);
    step(-ctrl,-ctrl); step(-VK_LWIN,-VK_LWIN);
    step(cap,sh); step(ctrl,ctrl); step(tab,-ctrl,a,tab); step(-tab,-tab);
    step(-ctrl,-a); step(-cap,-sh);
    Rules swaps = { 4, {{0,'X',0,'Y'}, {0,'Y',0,'X'}, {ctrl,'B',ctrl,'F'}, {0,cap,0,ctrl}} };
    initEngine(&state, &swaps);
    step('X','Y'); step('Y','X'); step(-'X',-'Y'); step(-'Y',-'X');
    step(cap,ctrl); step('B','F'); step(-cap,-'F',-ctrl); step(-'B');
    printf("OK %d exact event batches\n", checks);
}

static void randomSequences(const Rules *rules) {
    BYTE keys[] = {ctrl,tab,a,sh,cap,ra,'C','X',VK_RSHIFT,VK_RCONTROL,
                   VK_ESCAPE,VK_LWIN,VK_LEFT,'A','B','Y'};
    initEngine(&state, rules);
    int shown[256] = {0}, heldKeys[256] = {0};
    for (int i = 0; i < 250000 + (int)ARRAYSIZE(keys); i++) {
        BYTE k = i < 250000 ? keys[rand()%ARRAYSIZE(keys)] : keys[i-250000];
        BOOL up = heldKeys[k] && (i >= 250000 || rand()%3);
        if (i >= 250000 && !heldKeys[k]) continue;
        heldKeys[k] = !up;
        Batch b;
        handleKey(&state, k, up, &b);
        assert(b.n <= ARRAYSIZE(b.v));
        for (unsigned j = 0; j < b.n; j++) shown[b.v[j].key] = !b.v[j].up;
        for (unsigned j = 0; j < ARRAYSIZE(keys); j++) {
            BYTE out = keys[j];
            int wanted = state.refs[out] > 0;
            if (state.active) {
                if (out == state.active->mod) wanted = 0;
                if (out == state.active->toMod) wanted = 1;
            }
            assert(shown[out] == wanted);
        }
    }
    for (int k = 0; k < 256; k++) assert(!shown[k] && !state.held[k] && !state.refs[k] && !state.cancelled[k]);
    assert(!state.active);
}

static unsigned sentCount;
static INPUT last;
static UINT mockSend(UINT n, INPUT *in, int size) {
    assert(size == sizeof(INPUT) && n);
    sentCount += n;
    last = in[n-1];
    return n;
}

static void nativeEvents(void) {
    initEngine(&engine, &defaults);
    KBDLLHOOKSTRUCT event = {.vkCode = VK_MENU, .flags = LLKHF_EXTENDED};
    assert(side(&event) == ra);
    assert(keyboard(HC_ACTION, WM_SYSKEYDOWN, (LPARAM)&event) == 1);
    assert(sentCount == 1 && last.ki.wVk == cap && last.ki.dwExtraInfo == OUR_INPUT);
    event.flags |= LLKHF_UP;
    keyboard(HC_ACTION, WM_SYSKEYUP, (LPARAM)&event);
    assert(sentCount == 2 && last.ki.dwFlags == KEYEVENTF_KEYUP);
    event.vkCode = cap;
    event.flags = LLKHF_INJECTED;
    keyboard(HC_ACTION, WM_KEYDOWN, (LPARAM)&event);
    assert(sentCount == 2);
    event.flags = 0;
    keyboard(HC_ACTION, WM_KEYDOWN, (LPARAM)&event);
    assert(sentCount == 3 && last.ki.wVk == sh);
    releaseOutputs();
    assert(sentCount == 4 && last.ki.wVk == sh && last.ki.dwFlags == KEYEVENTF_KEYUP);
    assert(inputFor((Stroke){VK_RCONTROL,1}).ki.dwFlags == (KEYEVENTF_EXTENDEDKEY|KEYEVENTF_KEYUP));
    puts("OK hook adapter, injected event exclusion and cleanup (mock output)");
}

static void files(void) {
    WCHAR tmp[MAX_PATH], path[MAX_PATH];
    assert(GetTempPathW(MAX_PATH,tmp) && GetTempFileNameW(tmp,L"TK",0,path));
    assert(writeRules(path, &defaults));
    Rules r = {0};
    assert(!readRules(path,&r) && memcmp(&r,&defaults,sizeof(r)) == 0);
    FILE *f = _wfopen(path,L"wb");
    assert(f);
    fputs("A=B\r\na=c\r\n", f);
    fclose(f);
    assert(readRules(path,&r) == 2 && !memcmp(&r,&defaults,sizeof(r)));
    f = _wfopen(path,L"wb");
    assert(f);
    fputs("\xEF\xBB\xBF# test\n RShift + F12 = LAlt + F2\n Esc = CapsLock\n",f);
    fclose(f);
    assert(!readRules(path,&r) && r.count == 2 && r.row[0].key == VK_F12 && r.row[1].toKey == cap);
    assert(!validRule((Rule){ctrl,sh,a,'X'}));
    assert(!validRule((Rule){0,'A',0,'A'}));
    assert(DeleteFileW(path));
    puts("OK atomic save, load, UTF-8 BOM, invalid and duplicate rules");
}

BOOL saveConfig(HWND dlg, const Rules *rules, const Options *next, BOOL startup) {
    (void)dlg;
    assert(startup && next->eyes && !next->keys && next->work==42);
    current = *rules;
    return TRUE;
}

static int phase;
static BOOL previews;
void settingsPreview(HWND dlg);
void restPreviews(void);
void inputTests(void);
void finishInputTests(void);
static HWND inputPage;
static void CALLBACK drive(HWND hwnd, UINT msg, UINT_PTR id, DWORD tick) {
    (void)hwnd; (void)msg; (void)id; (void)tick;
    assert(settings);
    HWND list = GetDlgItem(settings, ID_LIST);
    if (phase == 0) {
        if (previews) settingsPreview(settings);
        assert(ListView_GetItemCount(list) == 4);
        WCHAR title[64];
        GetWindowTextW(settings, title, ARRAYSIZE(title));
        assert(!lstrcmpW(title,L"abox  ·  桌面工具"));
        WCHAR text[64];
        ListView_GetItemText(list, 0, 1, text, ARRAYSIZE(text));
        assert(!lstrcmpW(text,L"LAlt+Tab"));
        assert(GetDlgItemInt(settings, ID_WORK, NULL, FALSE)==20);
        assert(GetDlgItemInt(settings, ID_EVERY, NULL, FALSE)==3);
        CheckDlgButton(settings, ID_KEYS, 0);
        CheckDlgButton(settings, ID_STARTUP, 1);
        SetDlgItemInt(settings, ID_WORK, 42, FALSE);
        phase++;
        PostMessageW(settings, WM_COMMAND, ID_ADD, 0);
    } else if (phase == 1) {
        HWND edit = GetLastActivePopup(settings);
        assert(edit != settings);
        assert(SendDlgItemMessageW(edit, ID_KEY, CB_SELECTSTRING,-1,(LPARAM)L"X") != CB_ERR);
        assert(SendDlgItemMessageW(edit, ID_TOKEY, CB_SELECTSTRING,-1,(LPARAM)L"Y") != CB_ERR);
        CheckDlgButton(edit,ID_SWAP,BST_CHECKED);
        phase++;
        SendMessageW(edit, WM_COMMAND, IDOK, 0);
    } else if (phase == 2) {
        assert(ListView_GetItemCount(list) == 6);
        phase++;
        PostMessageW(settings,WM_COMMAND,ID_INPUT,0);
    } else if (phase == 3) {
        inputPage=GetLastActivePopup(settings);
        assert(inputPage!=settings && IsDlgButtonChecked(inputPage,ID_INPUT_ENABLE));
        HWND apps=GetDlgItem(inputPage,ID_INPUT_LIST);
        assert(ListView_GetItemCount(apps)==1);
        WCHAR text[80];
        ListView_GetItemText(apps,0,0,text,80);
        assert(wcsstr(text,L"Code.exe（VS Code 代码编辑器）"));
        if (previews) settingsPreview(inputPage);
        phase++;
        PostMessageW(inputPage,WM_COMMAND,ID_CHANGE,0);
    } else if (phase == 4) {
        HWND edit=GetLastActivePopup(settings);
        assert(edit!=inputPage && GetDlgItem(edit,ID_EXE));
        assert(!IsDlgButtonChecked(edit,ID_FOLLOW));
        assert(SendDlgItemMessageW(edit,ID_MODE,CB_GETCURSEL,0,0)==0);
        if (previews) settingsPreview(edit);
        CheckDlgButton(edit,ID_FOLLOW,1);
        phase++;
        SendMessageW(edit,WM_COMMAND,IDOK,0);
    } else if (phase == 5) {
        WCHAR text[16];
        ListView_GetItemText(GetDlgItem(inputPage,ID_INPUT_LIST),0,2,text,16);
        assert(!lstrcmpW(text,L"是"));
        phase++;
        SendMessageW(inputPage,WM_COMMAND,IDCANCEL,0);
    } else {
        phase++;
        SendMessageW(settings, WM_COMMAND, IDOK, 0);
    }
}

static void dialogTest(void) {
    WCHAR name[64];
    wsprintfW(name,L"TinyKeysTest%lu", GetCurrentProcessId());
    HDESK desktop = CreateDesktopW(name,NULL,NULL,0,GENERIC_ALL,NULL);
    assert(desktop && SetThreadDesktop(desktop));
    instance = GetModuleHandleW(NULL);
    inputTests();
    current = defaults;
    options = (Options){1,1,20,20,5,3,5,30};
    INITCOMMONCONTROLSEX cc = {sizeof(cc), ICC_LISTVIEW_CLASSES};
    assert(InitCommonControlsEx(&cc));
    UINT_PTR id = SetTimer(NULL,0,100,drive);
    assert(id);
    showSettings(NULL);
    KillTimer(NULL,id);
    finishInputTests();
    assert(phase == 7 && current.count == 6 && current.row[4].key == 'X' && current.row[5].key == 'Y');
    puts("OK settings: default options, switches, interval, swap, save (private desktop)");
}

static void restTest(void) {
    WNDCLASSW wc={0};
    wc.lpfnWndProc=DefWindowProcW;
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(IDI_APP));
    wc.hInstance=instance;
    wc.lpszClassName=L"abox.Test";
    assert(RegisterClassW(&wc));
    HWND h=CreateWindowW(wc.lpszClassName,L"test",WS_POPUP,0,0,0,0,NULL,NULL,instance,NULL);
    assert(h);
    restInit(h);
    if (previews) { restPreviews(); restReset(FALSE); }
    WCHAR label[80];
    restStatus(label);
    assert(wcsstr(label,L"20:00"));
    restPause();
    assert(restPaused());
    restReset(TRUE);
    restReset(FALSE);
    assert(restPaused());
    restPause();
    assert(!restPaused());
    options.eyes=0;
    restReset(FALSE);
    restNow();
    assert(!resting());
    options.eyes=1;
    options.seconds=1;
    options.minutes=4;
    options.later=7;
    options.pause=12;
    restReset(FALSE);
    restPause();
    restStatus(label);
    assert(wcsstr(label,L"12:00"));
    restPause();
    restNow();
    HWND view = FindWindowW(L"abox.Rest",L"abox · 短休息");
    assert(view && resting() && IsWindowVisible(view));
    UpdateWindow(view);
    restTick();
    UpdateWindow(view);
    Sleep(1050);
    restTick();
    assert(!resting() && !IsWindow(view));
    restNow();
    restFinish(FALSE);
    restNow();
    assert(FindWindowW(L"abox.Rest",L"abox · 长休息"));
    restStatus(label);
    assert(wcsstr(label,L"04:00"));
    restFinish(TRUE);
    restStatus(label);
    assert(wcsstr(label,L"07:00") && wcsstr(label,L"长休息"));
    restNow();
    restFinish(FALSE);
    restStatus(label);
    assert(wcsstr(label,L"短休息"));
    options.every=1;
    restReset(FALSE);
    restNow();
    assert(FindWindowW(L"abox.Rest",L"abox · 长休息"));
    restReset(TRUE);
    assert(!resting());
    restShutdown();
    DestroyWindow(h);
    puts("OK rest cycle, countdown, snooze, pause, disable, lock, every=1");
}

int main(int argc, char **argv) {
    previews = argc>1 && !strcmp(argv[1],"preview");
    setbuf(stdout,NULL);
    _set_error_mode(_OUT_TO_STDERR);
    sequences();
    randomSequences(&defaults);
    Rules custom = {6, {{0,cap,0,ctrl},{0,ra,0,sh},{ctrl,'C',sh,'A'},
                       {sh,tab,a,tab},{a,'B',a,'X'},{0,'Y',0,'C'}}};
    randomSequences(&custom);
    puts("OK 500000 randomized transitions, no keys left down");
    nativeEvents();
    files();
    preferencesTest();
    dialogTest();
    restTest();
    return 0;
}
