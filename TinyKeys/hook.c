#include "hook.h"

#define WM_CONFIGURE (WM_APP + 9)
#define OUR_INPUT ((ULONG_PTR)0x544B5931)

static HHOOK hook;
static Engine engine;
static BOOL visible[256];
static HWND worker, owner;
static HANDLE thread, ready;

static INPUT inputFor(Stroke s) {
    INPUT i = {0};
    i.type = INPUT_KEYBOARD;
    i.ki.wVk = s.key;
    i.ki.wScan = (WORD)MapVirtualKeyW(s.key, MAPVK_VK_TO_VSC);
    i.ki.dwExtraInfo = OUR_INPUT;
    if (s.up) i.ki.dwFlags |= KEYEVENTF_KEYUP;
    if (s.key == VK_RMENU || s.key == VK_RCONTROL || win(s.key) ||
        (s.key >= VK_PRIOR && s.key <= VK_DOWN) || s.key == VK_INSERT ||
        s.key == VK_DELETE || s.key == VK_DIVIDE || s.key == VK_NUMLOCK)
        i.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    return i;
}

// Only release outputs for which a native key-up is not forthcoming.
static void releaseOutputs(void) {
    for (int k = 1; k < 256; k++) {
        if (!visible[k] || engine.held[k] == k) continue;
        INPUT i = inputFor((Stroke){(BYTE)k, TRUE});
        if (SendInput(1, &i, sizeof(i))) visible[k] = FALSE;
    }
}

static BYTE side(const KBDLLHOOKSTRUCT *key) {
    BOOL right = key->flags & LLKHF_EXTENDED;
    switch (key->vkCode) {
    case VK_CONTROL: return right ? VK_RCONTROL : VK_LCONTROL;
    case VK_MENU: return right ? VK_RMENU : VK_LMENU;
    case VK_SHIFT: return (key->scanCode & 255) == 0x36 ? VK_RSHIFT : VK_LSHIFT;
    default: return (BYTE)key->vkCode;
    }
}

static LRESULT CALLBACK keyboard(int code, WPARAM w, LPARAM l) {
    const KBDLLHOOKSTRUCT *key = (const KBDLLHOOKSTRUCT *)l;
    if (code != HC_ACTION || key->vkCode == 0 || key->vkCode >= 255 ||
        (key->flags & LLKHF_INJECTED) || key->dwExtraInfo == OUR_INPUT)
        return CallNextHookEx(NULL, code, w, l);
    BYTE k = side(key);
    BOOL up = !!(key->flags & LLKHF_UP);
    Batch b;
    handleKey(&engine, k, up, &b);
    if (b.n == 1 && b.v[0].key == k && b.v[0].up == up) {
        visible[k] = !up;
        return CallNextHookEx(NULL, code, w, l);
    }
    if (b.n) {
        INPUT in[ARRAYSIZE(b.v)];
        for (unsigned i = 0; i < b.n; i++) in[i] = inputFor(b.v[i]);
        UINT sent = SendInput(b.n, in, sizeof(INPUT));
        for (unsigned i = 0; i < sent; i++) visible[b.v[i].key] = !b.v[i].up;
        if (sent != b.n) {
            // Do not eat typing after a rejected injection (e.g. elevated app).
            UnhookWindowsHookEx(hook);
            hook = NULL;
            releaseOutputs();
            PostMessageW(owner, WM_INPUT_FAILED, 0, 0);
            if (!sent) return CallNextHookEx(NULL, code, w, l);
        }
    }
    return 1;
}

static LRESULT CALLBACK control(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_CONFIGURE) {
        if (hook) UnhookWindowsHookEx(hook);
        hook = NULL;
        releaseOutputs();
        if (!l) return TRUE;
        initEngine(&engine, (const Rules *)l);
        ZeroMemory(visible, sizeof(visible));
        hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard, GetModuleHandleW(NULL), 0);
        if (!hook) return FALSE;
        // Keys held before startup or reload must retain their native key-up.
        for (int k = VK_BACK; k < 255; k++) {
            if (k == VK_SHIFT || k == VK_MENU || k == VK_CONTROL) continue;
            if (GetAsyncKeyState(k) & 0x8000) {
                engine.held[k] = (BYTE)k;
                engine.refs[k] = 1;
                visible[k] = TRUE;
            }
        }
        return TRUE;
    }
    if (msg == WM_CLOSE) {
        DestroyWindow(hwnd);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, w, l);
}

// Keep disk access, dialogs and shell operations off the hook thread.
static DWORD WINAPI runWorker(void *arg) {
    (void)arg;
    WNDCLASSW cls = {0};
    cls.lpfnWndProc = control;
    cls.lpszClassName = L"TinyKeys.Input";
    cls.hInstance = GetModuleHandleW(NULL);
    RegisterClassW(&cls);
    worker = CreateWindowW(cls.lpszClassName, L"", 0, 0, 0, 0, 0,
                           HWND_MESSAGE, NULL, cls.hInstance, NULL);
    SetEvent(ready);
    if (!worker) return 1;
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) DispatchMessageW(&m);
    return 0;
}

BOOL startWorker(HWND parent) {
    owner = parent;
    ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!ready) return FALSE;
    thread = CreateThread(NULL, 0, runWorker, NULL, 0, NULL);
    if (thread) WaitForSingleObject(ready, INFINITE);
    CloseHandle(ready);
    return worker != NULL;
}

BOOL applyRules(const Rules *rules) {
    return (BOOL)SendMessageW(worker, WM_CONFIGURE, 0, (LPARAM)rules);
}

void stopWorker(void) {
    applyRules(NULL);
    PostMessageW(worker, WM_CLOSE, 0, 0);
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
}
