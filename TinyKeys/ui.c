#include "ui.h"
#include <commctrl.h>

HWND settings;
static Rules draft;
static int editing;

static void fillCombo(HWND dlg, int id, BYTE initial, BOOL mods) {
    HWND combo = GetDlgItem(dlg, id);
    if (mods) {
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)L"无（单键）");
        SendMessageW(combo, CB_SETCURSEL, 0, 0);
    }
    for (int k = 1; k < 256; k++) {
        char name[32];
        if ((mods && !modifier(k)) || !keyName((BYTE)k, name)) continue;
        int idx = (int)SendMessageA(combo, CB_ADDSTRING, 0, (LPARAM)name);
        SendMessageW(combo, CB_SETITEMDATA, idx, k);
        if (initial == k) SendMessageW(combo, CB_SETCURSEL, idx, 0);
    }
}

static BYTE selected(HWND dlg, int id) {
    LRESULT i = SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
    if (i < 0) return 0;
    return (BYTE)SendDlgItemMessageW(dlg, id, CB_GETITEMDATA, i, 0);
}

static void warn(HWND dlg, const WCHAR *msg) {
    MessageBoxW(dlg, msg, L"轻键", MB_ICONWARNING);
}

static INT_PTR CALLBACK editRule(HWND dlg, UINT msg, WPARAM w, LPARAM l) {
    (void)l;
    if (msg == WM_INITDIALOG) {
        Rule r = {0};
        if (editing >= 0) r = draft.row[editing];
        else SetWindowTextW(dlg, L"添加映射");
        fillCombo(dlg, ID_MOD, r.mod, TRUE);
        fillCombo(dlg, ID_TOMOD, r.toMod, TRUE);
        fillCombo(dlg, ID_KEY, r.key, FALSE);
        fillCombo(dlg, ID_TOKEY, r.toKey, FALSE);
        return TRUE;
    }
    if (msg != WM_COMMAND) return FALSE;
    if (LOWORD(w) == IDCANCEL) { EndDialog(dlg, 0); return TRUE; }
    if (LOWORD(w) != IDOK) return FALSE;
    Rule r = {selected(dlg, ID_MOD), selected(dlg, ID_KEY),
              selected(dlg, ID_TOMOD), selected(dlg, ID_TOKEY)};
    Rule rev = {r.toMod, r.toKey, r.mod, r.key};
    BOOL swap = IsDlgButtonChecked(dlg, ID_SWAP) == BST_CHECKED;
    if (!validRule(r)) {
        warn(dlg, L"请选择两个不同的单键，或两个“修饰键 + 普通键”组合。");
    } else if (duplicate(&draft, r, editing) || (swap && duplicate(&draft, rev, editing))) {
        warn(dlg, L"原按键已被使用，请先编辑或删除冲突的规则。");
    } else if (draft.count + (editing < 0) + swap > MAX_RULES) {
        warn(dlg, L"最多可以设置 32 条映射。");
    } else {
        if (editing < 0) editing = (int)draft.count++;
        draft.row[editing] = r;
        if (swap) draft.row[draft.count++] = rev;
        EndDialog(dlg, 1);
    }
    return TRUE;
}

static int selection(HWND list) {
    return ListView_GetNextItem(list, -1, LVNI_SELECTED);
}

static void buttons(HWND dlg) {
    BOOL has = selection(GetDlgItem(dlg, ID_LIST)) >= 0;
    EnableWindow(GetDlgItem(dlg, ID_CHANGE), has);
    EnableWindow(GetDlgItem(dlg, ID_REMOVE), has);
}

static void renderList(HWND dlg, int index) {
    HWND list = GetDlgItem(dlg, ID_LIST);
    ListView_DeleteAllItems(list);
    for (int i = 0; i < (int)draft.count; i++) {
        Rule r = draft.row[i];
        char from[48], to[48];
        describe(from, r.mod, r.key);
        describe(to, r.toMod, r.toKey);
        LVITEMA item = {0};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.pszText = from;
        SendMessageA(list, LVM_INSERTITEMA, 0, (LPARAM)&item);
        item.iSubItem = 1;
        item.pszText = to;
        SendMessageA(list, LVM_SETITEMTEXTA, i, (LPARAM)&item);
    }
    if (index >= (int)draft.count) index = (int)draft.count - 1;
    if (index >= 0) {
        ListView_SetItemState(list, index, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(list, index, FALSE);
    }
    buttons(dlg);
}

void refreshStatus(void) {
    if (!settings) return;
    SetDlgItemTextW(settings, ID_STATUS, paused ? L"已暂停" : L"映射已启用");
    SetDlgItemTextW(settings, ID_PAUSE, paused ? L"恢复映射" : L"暂停映射");
}

static INT_PTR CALLBACK mainDialog(HWND dlg, UINT msg, WPARAM w, LPARAM l) {
    HWND list = GetDlgItem(dlg, ID_LIST);
    if (msg == WM_INITDIALOG) {
        settings = dlg;
        HWND owner = GetWindow(dlg, GW_OWNER);
        if (owner) SendMessageW(dlg, WM_SETICON, ICON_SMALL, GetClassLongPtrW(owner, GCLP_HICON));
        draft = current;
        ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        RECT rect;
        GetClientRect(list, &rect);
        LVCOLUMNW col = {0};
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.cx = (rect.right - GetSystemMetrics(SM_CXVSCROLL)) / 2;
        col.pszText = L"原按键";
        ListView_InsertColumn(list, 0, &col);
        col.pszText = L"映射到";
        ListView_InsertColumn(list, 1, &col);
        renderList(dlg, 0);
        refreshStatus();
        return TRUE;
    }
    if (msg == WM_DESTROY) { settings = NULL; return FALSE; }
    if (msg == WM_NOTIFY && ((NMHDR *)l)->idFrom == ID_LIST) {
        if (((NMHDR *)l)->code == LVN_ITEMCHANGED) buttons(dlg);
        if (((NMHDR *)l)->code == NM_DBLCLK && selection(list) >= 0)
            SendMessageW(dlg, WM_COMMAND, ID_CHANGE, 0);
        return FALSE;
    }
    if (msg != WM_COMMAND) return FALSE;
    int index = selection(list);
    switch (LOWORD(w)) {
    case ID_ADD:
    case ID_CHANGE:
        editing = LOWORD(w) == ID_ADD ? -1 : index;
        if (DialogBoxW(instance, MAKEINTRESOURCEW(ID_EDIT), dlg, editRule) == 1)
            renderList(dlg, editing);
        break;
    case ID_REMOVE:
        if (index >= 0) {
            for (int i = index; i + 1 < (int)draft.count; i++) draft.row[i] = draft.row[i+1];
            draft.count--;
            renderList(dlg, index);
        }
        break;
    case ID_DEFAULTS: draft = defaults; renderList(dlg, 0); break;
    case ID_PAUSE: togglePause(); break;
    case IDOK:
        if (saveConfig(dlg, &draft)) EndDialog(dlg, 1);
        break;
    case IDCANCEL: EndDialog(dlg, 0); break;
    default: return FALSE;
    }
    return TRUE;
}

void showSettings(HWND parent) {
    if (settings) {
        SetForegroundWindow(GetLastActivePopup(settings));
        return;
    }
    INITCOMMONCONTROLSEX cc = {sizeof(cc), ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&cc);
    if (DialogBoxW(instance, MAKEINTRESOURCEW(ID_MAIN), parent, mainDialog) == -1)
        warn(parent, L"无法打开映射设置。");
}
