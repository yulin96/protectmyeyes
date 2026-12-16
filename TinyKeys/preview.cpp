// Included in the test build only, allowing the real renderer to run at
// repeatable sizes independently of the connected monitors.
#include "rest.cpp"
#include "resource.h"
#include <cassert>

namespace {
void saveImage(HBITMAP bitmap,const WCHAR *file) {
    CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    Bitmap result(bitmap,NULL);
    assert(result.Save(file,&png,NULL)==Ok);
}
}

extern "C" void settingsPreview(HWND dlg) {
    RECT bounds;
    GetWindowRect(dlg,&bounds);
    int w=bounds.right-bounds.left,h=bounds.bottom-bounds.top;
    HDC dc=GetDC(dlg), mem=CreateCompatibleDC(dc);
    HBITMAP image=CreateCompatibleBitmap(dc,w,h);
    HGDIOBJ old=SelectObject(mem,image);
    assert(PrintWindow(dlg,mem,2));
    SelectObject(mem,old);
    GdiplusStartupInput input;
    ULONG_PTR session;
    assert(GdiplusStartup(&session,&input,NULL)==Ok);
    saveImage(image,GetDlgItem(dlg,ID_INPUT_LIST)?L"../input.png":GetDlgItem(dlg,ID_EXE)?L"../input-edit.png":L"../settings.png");
    GdiplusShutdown(session);
    DeleteObject(image);
    DeleteDC(mem);
    ReleaseDC(dlg,dc);
}

extern "C" void restPreviews(void) {
    GdiplusStartupInput input;
    assert(GdiplusStartup(&token,&input,NULL)==Ok);
    for (int i=0;i<2;i++) {
        completed=i?2:0;
        duration=i?300000:20000;
        View v={};
        v.hwnd=owner;
        v.hover=v.focus=-1;
        assert(background(v,1440,900));
        due=GetTickCount64()+(i?300000:14000);
        {
            Graphics g(v.scene);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            dial(g,v);
            button(g,v,0);
            button(g,v,1);
        }
        SelectObject(v.scene,v.old);
        saveImage(v.image,i?L"../long-break.png":L"../preview.png");
        DeleteObject(v.image);
        DeleteDC(v.scene);
    }
    completed=0;
}
