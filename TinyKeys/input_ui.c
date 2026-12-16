#include "ui.h"
#include "input.h"
#include <commctrl.h>
#include <commdlg.h>
#include <winver.h>

static InputRules draft;
static int editing;
static HWND page;
static const WCHAR *modes[]={L"",L"英文键盘",L"中文",L"英文（中文输入法）"};
static const struct { const WCHAR *exe,*name; } aliases[]={
    {L"Code.exe",L"VS Code 代码编辑器"}, {L"Code - Insiders.exe",L"VS Code 预览版"},
    {L"chrome.exe",L"谷歌浏览器"}, {L"msedge.exe",L"微软 Edge 浏览器"},
    {L"firefox.exe",L"火狐浏览器"}, {L"explorer.exe",L"文件资源管理器"},
    {L"notepad.exe",L"记事本"}, {L"cmd.exe",L"命令提示符"},
    {L"Taskmgr.exe",L"任务管理器"}, {L"WindowsTerminal.exe",L"Windows 终端"},
    {L"WindowsTerminalPreview.exe",L"Windows 终端预览版"},
    {L"powershell.exe",L"PowerShell 终端"}, {L"pwsh.exe",L"PowerShell 终端"},
    {L"Weixin.exe",L"微信"}, {L"WeChat.exe",L"微信"}, {L"WXWork.exe",L"企业微信"},
    {L"QQ.exe",L"腾讯 QQ"}, {L"Feishu.exe",L"飞书"}, {L"DingTalk.exe",L"钉钉"},
    {L"WINWORD.EXE",L"Word 文档"}, {L"EXCEL.EXE",L"Excel 电子表格"},
    {L"POWERPNT.EXE",L"PowerPoint 演示文稿"}, {L"ONENOTE.EXE",L"OneNote 笔记"},
    {L"Cursor.exe",L"Cursor 代码编辑器"}, {L"devenv.exe",L"Visual Studio 开发环境"},
    {L"Codex.exe",L"Codex 编程助手"}, {L"Raycast.exe",L"Raycast 启动器"},
    {L"SearchHost.exe",L"Windows 搜索"}, {L"SystemSettings.exe",L"Windows 设置"},
    {L"mstsc.exe",L"远程桌面连接"}, {L"Photoshop.exe",L"Photoshop 图像编辑器"},
    {L"SnippingTool.exe",L"截图工具"}, {L"mspaint.exe",L"画图"}
};

static void describeApp(AppRule *r,const WCHAR *path) {
    r->label[0]=0;
    for (unsigned i=0;i<ARRAYSIZE(aliases);i++) {
        if (!lstrcmpiW(aliases[i].exe,r->exe)) {
            lstrcpyW(r->label,aliases[i].name);
            return;
        }
    }
    if (!path) return;
    DWORD size=GetFileVersionInfoSizeW(path,NULL);
    if (!size || size>1024*1024) return;
    void *info=malloc(size);
    if (!info) return;
    struct Translation { WORD lang,cp; } *languages=NULL;
    UINT bytes;
    if (GetFileVersionInfoW(path,0,size,info) &&
        VerQueryValueW(info,L"\\VarFileInfo\\Translation",(void**)&languages,&bytes)) {
        for (int pass=0;pass<2 && !r->label[0];pass++) {
            for (UINT j=0;j<bytes/sizeof(*languages);j++) {
                if (!pass && PRIMARYLANGID(languages[j].lang)!=LANG_CHINESE) continue;
                WCHAR key[96],*desc;
                UINT n;
                wsprintfW(key,L"\\StringFileInfo\\%04x%04x\\FileDescription",languages[j].lang,languages[j].cp);
                if (VerQueryValueW(info,key,(void**)&desc,&n) && n>1 && *desc) {
                    lstrcpynW(r->label,desc,APP_LABEL);
                    r->label[wcscspn(r->label,L"\t\r\n")]=0;
                    break;
                }
            }
        }
    }
    free(info);
}

static void displayName(WCHAR *buf,const AppRule *r) {
    if (*r->label) wsprintfW(buf,L"%s（%s）",r->exe,r->label);
    else lstrcpyW(buf,r->exe);
}

static InputRules running;
static BOOL CALLBACK enumerate(HWND w,LPARAM param) {
    if (!IsWindowVisible(w) || (GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_TOOLWINDOW) ||
        !GetWindowTextLengthW(w)) return TRUE;
    WCHAR path[1024],text[400];
    AppRule *r=&running.rows[running.count];
    if (!windowExe(w,r->exe,path) || appIndex(&running,r->exe)>=0) return TRUE;
    describeApp(r,path);
    displayName(text,r);
    HWND combo=(HWND)param;
    int pos=(int)SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)text);
    if (pos>=0) SendMessageW(combo,CB_SETITEMDATA,pos,running.count++);
    return running.count<MAX_APPS;
}

static void refresh(HWND dlg) {
    HWND combo=GetDlgItem(dlg,ID_EXE);
    WCHAR text[400];
    GetWindowTextW(combo,text,ARRAYSIZE(text));
    SendMessageW(combo,CB_RESETCONTENT,0,0);
    running.count=0;
    EnumWindows(enumerate,(LPARAM)combo);
    SetWindowTextW(combo,text);
}

static const AppRule *chosen(HWND dlg) {
    HWND combo=GetDlgItem(dlg,ID_EXE);
    int pos=(int)SendMessageW(combo,CB_GETCURSEL,0,0);
    if (pos<0) return NULL;
    int i=(int)SendMessageW(combo,CB_GETITEMDATA,pos,0);
    return i>=0 && i<running.count?&running.rows[i]:NULL;
}

static void browse(HWND dlg) {
    WCHAR path[1024]=L"";
    OPENFILENAMEW of={0};
    of.lStructSize=sizeof(of);
    of.hwndOwner=dlg;
    of.lpstrFilter=L"应用程序 (*.exe)\0*.exe\0";
    of.lpstrFile=path;
    of.nMaxFile=ARRAYSIZE(path);
    of.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT;
    if (!GetOpenFileNameW(&of) || !validExe(path+of.nFileOffset)) return;
    AppRule selected={0};
    lstrcpyW(selected.exe,path+of.nFileOffset);
    describeApp(&selected,path);
    SendDlgItemMessageW(dlg,ID_EXE,CB_SETCURSEL,-1,0);
    SetDlgItemTextW(dlg,ID_EXE,selected.exe);
    SetDlgItemTextW(dlg,ID_NAME,selected.label);
}

static INT_PTR CALLBACK editor(HWND dlg,UINT msg,WPARAM w,LPARAM l) {
    (void)l;
    if (msg==WM_INITDIALOG) {
        SendMessageW(dlg,WM_SETICON,ICON_SMALL,(LPARAM)LoadIconW(instance,MAKEINTRESOURCEW(IDI_APP)));
        SendDlgItemMessageW(dlg,ID_NAME,EM_SETLIMITTEXT,APP_LABEL-1,0);
        SendDlgItemMessageW(dlg,ID_EXE,CB_LIMITTEXT,399,0);
        refresh(dlg);
        for (int i=1;i<=3;i++) SendDlgItemMessageW(dlg,ID_MODE,CB_ADDSTRING,0,(LPARAM)modes[i]);
        SendDlgItemMessageW(dlg,ID_MODE,CB_SETCURSEL,0,0);
        if (editing>=0) {
            const AppRule *r=&draft.rows[editing];
            SetWindowTextW(dlg,L"编辑程序");
            SetDlgItemTextW(dlg,ID_EXE,r->exe);
            SetDlgItemTextW(dlg,ID_NAME,r->label);
            SendDlgItemMessageW(dlg,ID_MODE,CB_SETCURSEL,r->mode-1,0);
            CheckDlgButton(dlg,ID_FOLLOW,r->follow);
        }
        return TRUE;
    }
    if (msg!=WM_COMMAND) return FALSE;
    switch (LOWORD(w)) {
    case ID_REFRESH: refresh(dlg); return TRUE;
    case ID_BROWSE: browse(dlg); return TRUE;
    case ID_EXE:
        if (HIWORD(w)==CBN_SELCHANGE) {
            const AppRule *r=chosen(dlg);
            if (r) SetDlgItemTextW(dlg,ID_NAME,r->label);
        } else if (HIWORD(w)==CBN_EDITCHANGE) SetDlgItemTextW(dlg,ID_NAME,L"");
        return TRUE;
    case IDCANCEL: EndDialog(dlg,0); return TRUE;
    case IDOK: break;
    default: return FALSE;
    }
    AppRule rule={0};
    WCHAR text[400];
    GetDlgItemTextW(dlg,ID_EXE,text,ARRAYSIZE(text));
    const AppRule *selected=chosen(dlg);
    if (selected) lstrcpyW(text,selected->exe);
    else {
        WCHAR *suffix=wcsstr(text,L"（");
        if (suffix && !validExe(text)) *suffix=0;
    }
    if (!validExe(text)) {
        MessageBoxW(dlg,L"请选择一个程序或输入文件名，例如 Code.exe。",L"abox",MB_ICONWARNING);
        return TRUE;
    }
    lstrcpyW(rule.exe,text);
    int existing=appIndex(&draft,rule.exe);
    if (existing>=0 && existing!=editing) {
        MessageBoxW(dlg,L"该程序已经在列表中，请双击原规则编辑。",L"abox",MB_ICONWARNING);
        return TRUE;
    }
    GetDlgItemTextW(dlg,ID_NAME,rule.label,APP_LABEL);
    rule.label[wcscspn(rule.label,L"\t\r\n")]=0;
    if (!*rule.label) describeApp(&rule,NULL);
    rule.mode=(InputMode)(1+SendDlgItemMessageW(dlg,ID_MODE,CB_GETCURSEL,0,0));
    rule.follow=IsDlgButtonChecked(dlg,ID_FOLLOW)==BST_CHECKED;
    if (existing>=0 && rule.follow && draft.rows[existing].follow && draft.rows[existing].mode==rule.mode)
        rule.last=draft.rows[existing].last;
    if (editing<0) editing=draft.count++;
    draft.rows[editing]=rule;
    EndDialog(dlg,1);
    return TRUE;
}

static void buttons(HWND dlg) {
    int i=ListView_GetNextItem(GetDlgItem(dlg,ID_INPUT_LIST),-1,LVNI_SELECTED);
    EnableWindow(GetDlgItem(dlg,ID_CHANGE),i>=0);
    EnableWindow(GetDlgItem(dlg,ID_REMOVE),i>=0);
    EnableWindow(GetDlgItem(dlg,ID_ADD),draft.count<MAX_APPS);
}

static void drawList(HWND dlg,int index) {
    HWND list=GetDlgItem(dlg,ID_INPUT_LIST);
    ListView_DeleteAllItems(list);
    for (int i=0;i<draft.count;i++) {
        const AppRule *r=&draft.rows[i];
        WCHAR label[400];
        displayName(label,r);
        LVITEMW item={0};
        item.mask=LVIF_TEXT;
        item.iItem=i;
        item.pszText=label;
        ListView_InsertItem(list,&item);
        ListView_SetItemText(list,i,1,(WCHAR*)modes[r->mode]);
        ListView_SetItemText(list,i,2,(r->follow?L"是":L"否"));
    }
    if (index>=draft.count) index=draft.count-1;
    if (index>=0) {
        ListView_SetItemState(list,index,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        ListView_EnsureVisible(list,index,FALSE);
    }
    buttons(dlg);
}

static INT_PTR CALLBACK inputDialog(HWND dlg,UINT msg,WPARAM w,LPARAM l) {
    HWND list=GetDlgItem(dlg,ID_INPUT_LIST);
    if (msg==WM_INITDIALOG) {
        page=dlg;
        draft=inputs;
        CheckDlgButton(dlg,ID_INPUT_ENABLE,draft.enabled);
        SendMessageW(dlg,WM_SETICON,ICON_SMALL,(LPARAM)LoadIconW(instance,MAKEINTRESOURCEW(IDI_APP)));
        ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
        RECT rect;
        GetClientRect(list,&rect);
        int widths[]={53,30,17};
        WCHAR *labels[]={L"程序",L"默认输入法",L"跟随上次"};
        for (int i=0;i<3;i++) {
            LVCOLUMNW col={0};
            col.mask=LVCF_TEXT|LVCF_WIDTH;
            col.pszText=labels[i];
            col.cx=(rect.right-GetSystemMetrics(SM_CXVSCROLL))*widths[i]/100;
            ListView_InsertColumn(list,i,&col);
        }
        drawList(dlg,0);
        return TRUE;
    }
    if (msg==WM_DESTROY) { page=NULL; return FALSE; }
    if (msg==WM_NOTIFY && ((NMHDR*)l)->idFrom==ID_INPUT_LIST) {
        if (((NMHDR*)l)->code==LVN_ITEMCHANGED) buttons(dlg);
        if (((NMHDR*)l)->code==NM_DBLCLK) SendMessageW(dlg,WM_COMMAND,ID_CHANGE,0);
        return FALSE;
    }
    if (msg!=WM_COMMAND) return FALSE;
    int i=ListView_GetNextItem(list,-1,LVNI_SELECTED);
    switch (LOWORD(w)) {
    case ID_ADD: case ID_CHANGE:
        editing=LOWORD(w)==ID_ADD?-1:i;
        if ((LOWORD(w)==ID_CHANGE && i<0) || (editing==-1 && draft.count>=MAX_APPS)) break;
        if (DialogBoxW(instance,MAKEINTRESOURCEW(ID_INPUT_EDIT),dlg,editor)==1) drawList(dlg,editing);
        break;
    case ID_REMOVE:
        if (i>=0) {
            draft.count--;
            memmove(&draft.rows[i],&draft.rows[i+1],(draft.count-i)*sizeof(AppRule));
            drawList(dlg,i);
        }
        break;
    case IDOK:
        draft.enabled=IsDlgButtonChecked(dlg,ID_INPUT_ENABLE)==BST_CHECKED;
        // The user may have switched applications while the dialog was open.
        for (int k=0;k<draft.count;k++) {
            AppRule *r=&draft.rows[k];
            int original=appIndex(&inputs,r->exe);
            if (original>=0 && r->follow && inputs.rows[original].follow &&
                r->mode==inputs.rows[original].mode) r->last=inputs.rows[original].last;
        }
        if (inputCommit(dlg,&draft)) EndDialog(dlg,1);
        break;
    case IDCANCEL: EndDialog(dlg,0); break;
    default: return FALSE;
    }
    return TRUE;
}

void showInputSettings(HWND parent) {
    if (page) { SetForegroundWindow(GetLastActivePopup(page)); return; }
    INITCOMMONCONTROLSEX cc={sizeof(cc),ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&cc);
    if (DialogBoxW(instance,MAKEINTRESOURCEW(ID_INPUT),parent,inputDialog)==-1)
        MessageBoxW(parent,L"无法打开输入法设置。",L"abox",MB_ICONERROR);
    refreshStatus();
}
