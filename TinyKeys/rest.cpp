#include "tools.h"
#include "resource.h"
#include <windowsx.h>
#include <gdiplus.h>
#include "landscape.h"

using namespace Gdiplus;
using landscape::ink;

namespace {
const WCHAR viewClass[] = L"abox.Rest";
HWND owner;
ULONG_PTR token;
enum Mode { Idle, Work, Pause, Rest } mode;
ULONGLONG due, duration;
int completed;
bool away;

struct View {
    View *next;
    HWND hwnd;
    HDC scene;
    HBITMAP image;
    HGDIOBJ old;
    float scale, mid, y;
    RECT dial, buttons[2];
    int hover, focus, pressed;
};
View *views;

bool longBreak() { return completed+1 >= options.every; }
DWORD remaining() {
    ULONGLONG now = GetTickCount64();
    return now < due ? (DWORD)(due-now) : 0;
}

RECT box(float x, float y, float w, float h) {
    return {LONG(x-w/2),LONG(y-h/2),LONG(x+w/2+.5f),LONG(y+h/2+.5f)};
}
void label(Graphics &g, const WCHAR *text, float x, float y, float size, UINT rgb, bool bold=false) {
    Font font(L"Microsoft YaHei UI",size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    StringFormat fmt;
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    SolidBrush brush(ink(rgb));
    g.DrawString(text,-1,&font,PointF(x,y),&fmt,&brush);
}

bool background(View &v,int w,int h) {
    HDC dc=GetDC(v.hwnd);
    v.scene=CreateCompatibleDC(dc);
    v.image=CreateCompatibleBitmap(dc,w,h);
    ReleaseDC(v.hwnd,dc);
    if (!v.scene || !v.image) return false;
    v.old=SelectObject(v.scene,v.image);
    float s=v.scale=std::min(w/620.f,h/820.f);
    v.mid=w*.5f;
    v.y=h*.43f;
    v.dial=box(v.mid,v.y-75*s,144*s,144*s);
    v.buttons[0]=box(v.mid-88*s,h-74*s,162*s,44*s);
    v.buttons[1]=box(v.mid+88*s,h-74*s,162*s,44*s);
    {
        Graphics g(v.scene);
        landscape::paint(g,w,h);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        label(g,L"abox",89*s,43*s,18*s,0xd0ede1,true);
        label(g,longBreak()?L"起来走走吧":L"看看远方",v.mid,v.y+55*s,44*s,0xf3faef,true);
        label(g,longBreak()?L"离开屏幕，放下手机，看看远处":L"望向 6 米以外的物体，轻轻眨眨眼",
              v.mid,v.y+112*s,20*s,0xdaeee4);
    }
    HICON logo=(HICON)GetClassLongPtrW(owner,GCLP_HICON);
    DrawIconEx(v.scene,int(31*s),int(30*s),logo,int(28*s),int(28*s),0,NULL,DI_NORMAL);
    return true;
}

void dial(Graphics &g, View &v) {
    float s=v.scale,x=v.mid,y=v.y-75*s,r=66*s;
    Pen track(Color(52,189,233,212),3*s), arc(ink(0xa1ebc9),3*s);
    arc.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
    g.DrawEllipse(&track,x-r,y-r,2*r,2*r);
    DWORD ms=remaining();
    g.DrawArc(&arc,x-r,y-r,2*r,2*r,-90.f,360.f*ms/duration);
    DWORD sec=(ms+999)/1000;
    WCHAR text[32];
    if (longBreak() || sec>=60) wsprintfW(text,L"%lu:%02lu",sec/60,sec%60);
    else wsprintfW(text,L"%lu",sec);
    int len=lstrlenW(text);
    label(g,text,x,y-10*s,(len>4?32:len>2?40:52)*s,0xecfbf0);
    label(g,longBreak()?L"长休息":sec>=60?L"短休息":L"秒",x,y+30*s,15*s,0xbddeD0);
}

void button(Graphics &g, View &v,int i) {
    RECT b=v.buttons[i];
    int d=b.bottom-b.top-3;
    GraphicsPath shape;
    shape.AddArc(b.left+1,b.top+1,d,d,90.f,180.f);
    shape.AddArc(b.right-d-2,b.top+1,d,d,-90.f,180.f);
    shape.CloseFigure();
    bool active=v.hover==i || v.focus==i;
    SolidBrush fill(active?ink(0xc5ecd7):Color(216,13,44,46));
    Pen border(Color(115,188,224,209),1.f);
    g.FillPath(&fill,&shape);
    g.DrawPath(&border,&shape);
    WCHAR text[48];
    wsprintfW(text,L"%d 分钟后提醒",options.later);
    label(g,i?L"跳过本次  Esc":text,(b.left+b.right)*.5f,(b.top+b.bottom)*.5f,
          15*v.scale,active?0x0d2f2c:0xd6ebe2);
}

// Copy only the damaged rectangle into a temporary surface to prevent flicker.
void paint(View &v) {
    PAINTSTRUCT ps;
    HDC dc=BeginPaint(v.hwnd,&ps);
    RECT rc=ps.rcPaint, intersect;
    int w=rc.right-rc.left,h=rc.bottom-rc.top;
    HDC mem=CreateCompatibleDC(dc);
    HBITMAP buffer=CreateCompatibleBitmap(dc,w,h);
    HGDIOBJ old=SelectObject(mem,buffer);
    BitBlt(mem,0,0,w,h,v.scene,rc.left,rc.top,SRCCOPY);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.TranslateTransform(-rc.left,-rc.top);
        if (IntersectRect(&intersect,&rc,&v.dial)) dial(g,v);
        for (int i=0;i<2;i++)
            if (IntersectRect(&intersect,&rc,&v.buttons[i])) button(g,v,i);
    }
    BitBlt(dc,rc.left,rc.top,w,h,mem,0,0,SRCCOPY);
    SelectObject(mem,old);
    DeleteObject(buffer);
    DeleteDC(mem);
    EndPaint(v.hwnd,&ps);
}

int hit(View &v,LPARAM l) {
    POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
    for (int i=0;i<2;i++) if (PtInRect(&v.buttons[i],p)) return i;
    return -1;
}
void redrawButtons(View &v) {
    for (auto &b:v.buttons) InvalidateRect(v.hwnd,&b,FALSE);
}
void finish(int index) { PostMessageW(owner,index==0?WM_REST_LATER:WM_REST_SKIP,0,0); }

LRESULT CALLBACK viewProc(HWND h,UINT m,WPARAM w,LPARAM l) {
    auto v=(View*)GetWindowLongPtrW(h,GWLP_USERDATA);
    if (!v) return DefWindowProcW(h,m,w,l);
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: paint(*v); return 0;
    case WM_CLOSE: finish(1); return 0;
    case WM_KEYDOWN:
        if (w==VK_ESCAPE) finish(1);
        if (w==VK_TAB || w==VK_RIGHT || w==VK_LEFT) {
            v->focus=v->focus==0?1:0;
            redrawButtons(*v);
        }
        if ((w==VK_RETURN || w==VK_SPACE) && v->focus>=0) finish(v->focus);
        return 0;
    case WM_MOUSEMOVE: {
        int i=hit(*v,l);
        if (i>=0) SetCursor(LoadCursorW(NULL,IDC_HAND));
        if (i!=v->hover) {
            v->hover=i;
            TRACKMOUSEEVENT te={sizeof(te),TME_LEAVE,h,0};
            TrackMouseEvent(&te);
            redrawButtons(*v);
        }
        return 0;
    }
    case WM_MOUSELEAVE: v->hover=-1; redrawButtons(*v); return 0;
    case WM_LBUTTONDOWN:
        v->pressed=hit(*v,l);
        if (v->pressed>=0) SetCapture(h);
        return 0;
    case WM_LBUTTONUP: {
        int i=v->pressed;
        ReleaseCapture();
        v->pressed=-1;
        if (i>=0 && i==hit(*v,l)) finish(i);
        return 0;
    }
    case WM_CAPTURECHANGED: v->pressed=-1; return 0;
    }
    return DefWindowProcW(h,m,w,l);
}

void dispose(View *v) {
    if (v->hwnd) DestroyWindow(v->hwnd);
    if (v->old) SelectObject(v->scene,v->old);
    if (v->image) DeleteObject(v->image);
    if (v->scene) DeleteDC(v->scene);
    free(v);
}
void closeViews() {
    while (views) {
        View *v=views;
        views=v->next;
        dispose(v);
    }
}
BOOL CALLBACK createView(HMONITOR,HDC,LPRECT rc,LPARAM) {
    View *v=(View*)calloc(1,sizeof(View));
    if (!v) return TRUE;
    int w=rc->right-rc->left,h=rc->bottom-rc->top;
    v->hover=v->pressed=v->focus=-1;
    v->hwnd=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,viewClass,
        longBreak()?L"abox · 长休息":L"abox · 短休息",WS_POPUP,rc->left,rc->top,w,h,
        NULL,NULL,GetModuleHandleW(NULL),NULL);
    if (!v->hwnd || !background(*v,w,h)) { dispose(v); return TRUE; }
    SetWindowLongPtrW(v->hwnd,GWLP_USERDATA,(LONG_PTR)v);
    v->next=views;
    views=v;
    return TRUE;
}

void schedule(Mode next, DWORD delay) {
    KillTimer(owner,TIMER_REST);
    closeViews();
    mode=next;
    due=GetTickCount64()+delay;
    if (!away && next!=Idle) SetTimer(owner,TIMER_REST,std::max(1UL,delay),NULL);
    PostMessageW(owner,WM_REST_CHANGED,0,0);
}
void work() { schedule(options.eyes?Work:Idle,options.work*60000); }
void showViews() {
    EnumDisplayMonitors(NULL,NULL,createView,0);
    if (!views) { work(); return; }
    POINT cursor;
    GetCursorPos(&cursor);
    HWND active=views->hwnd;
    for (View *v=views;v;v=v->next) {
        RECT rc;
        GetWindowRect(v->hwnd,&rc);
        if (PtInRect(&rc,cursor)) active=v->hwnd;
        ShowWindow(v->hwnd,SW_SHOWNOACTIVATE);
    }
    SetForegroundWindow(active);
}
}

void restInit(HWND h) {
    owner=h;
    WNDCLASSW cls={};
    cls.lpszClassName=viewClass;
    cls.hInstance=GetModuleHandleW(NULL);
    cls.lpfnWndProc=viewProc;
    cls.hCursor=LoadCursorW(NULL,IDC_ARROW);
    RegisterClassW(&cls);
    work();
}

void restShutdown() {
    KillTimer(owner,TIMER_REST);
    closeViews();
    if (token) GdiplusShutdown(token);
    token=0;
}
BOOL resting() { return mode==Rest; }
BOOL restPaused() { return mode==Pause; }

void restReset(BOOL isAway) {
    bool wasAway=away;
    away=isAway;
    completed=0;
    if (options.eyes && (away || wasAway) && restPaused() && remaining()) schedule(Pause,remaining());
    else work();
}
void restPause() {
    if (!options.eyes || away) return;
    completed=0;
    if (restPaused()) work();
    else schedule(Pause,options.pause*60000);
}
void restNow() {
    if (!options.eyes || away || resting()) return;
    if (!token) {
        GdiplusStartupInput input;
        if (GdiplusStartup(&token,&input,NULL)!=Ok) { work(); return; }
    }
    KillTimer(owner,TIMER_REST);
    mode=Rest;
    duration=longBreak()?options.minutes*60000:options.seconds*1000;
    due=GetTickCount64()+duration;
    showViews();
    if (!views) return;
    due=GetTickCount64()+duration;
    SetTimer(owner,TIMER_REST,duration>60000?80:30,NULL);
    PostMessageW(owner,WM_REST_CHANGED,0,0);
}
void restFinish(BOOL later) {
    if (!resting()) return;
    if (later) schedule(Work,options.later*60000);
    else {
        completed=longBreak()?0:completed+1;
        work();
    }
}
void restDisplays() {
    if (!resting()) return;
    closeViews();
    showViews();
}
void restTick() {
    if (away || mode==Idle) return;
    DWORD left=remaining();
    if (resting()) {
        if (!left) restFinish(FALSE);
        else for (View *v=views;v;v=v->next) InvalidateRect(v->hwnd,&v->dial,FALSE);
    } else if (left) SetTimer(owner,TIMER_REST,left,NULL);
    else if (restPaused()) work();
    else restNow();
}
void restStatus(WCHAR *out) {
    if (mode==Idle) { lstrcpyW(out,L"提醒已关闭"); return; }
    DWORD sec=(remaining()+999)/1000;
    const WCHAR *name=longBreak()?L"长休息":L"短休息";
    wsprintfW(out,L"%s%s %02lu:%02lu",restPaused()?L"恢复计时":resting()?L"":L"距离",
              restPaused()?L"":name,sec/60,sec%60);
}

// Tray tooltips are static while the menu is closed. Show a clock time,
// and reserve the live countdown for the open menu.
void restTip(WCHAR *out) {
    if (mode==Idle) { restStatus(out); return; }
    SYSTEMTIME time;
    GetLocalTime(&time);
    DWORD minutes=(time.wHour*60+time.wMinute+(time.wSecond*1000+time.wMilliseconds+remaining())/60000)%1440;
    const WCHAR *action=restPaused()?L"恢复计时":resting()?L"休息结束":longBreak()?L"长休息":L"短休息";
    wsprintfW(out,L"%s %02lu:%02lu",action,minutes/60,minutes%60);
}
