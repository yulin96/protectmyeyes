#pragma once
// The original night scene is rendered once per screen at native resolution.
namespace landscape {
using namespace Gdiplus;

static Color ink(UINT rgb) { return Color(0xff000000 | rgb); }
static unsigned seed;
static float randomUnit() {
    seed = 1664525*seed + 1013904223;
    return (seed >> 8)/16777216.f;
}
static void pine(Graphics &g, Brush &b, float x, float y, float s) {
    if (s < 2) return;
    g.FillRectangle(&b,x-.012f*s,y-.87f*s,.024f*s,.88f*s);
    for (int i=0;i<7;i++) {
        float top=y-s*(1-.103f*i), r=s*(.04f+.017f*i), bottom=top+s*(.23f+.012f*i);
        PointF p[]={{x,top},{x-.56f*r,bottom-.066f*s},{x-r,bottom},{x,bottom-.022f*s},
                    {x+r,bottom},{x+.56f*r,bottom-.06f*s}};
        g.FillPolygon(&b,p,6);
    }
}
static void ridge(Graphics &g,float w,float h,UINT rgb,const float (&heights)[11]) {
    PointF points[803];
    float noise=0;
    for (int i=0;i<=800;i++) {
        float x=i/80.f;
        int k=i==800?9:(int)x;
        noise=noise*.94f+(randomUnit()-.5f)*.008f;
        points[i]=PointF(w*i/800.f,h*(heights[k]+(x-k)*(heights[k+1]-heights[k])+noise));
    }
    points[801]=PointF(w,h);
    points[802]=PointF(0,h);
    SolidBrush brush(ink(rgb));
    g.FillPolygon(&brush,points,803);
}

static void paint(Graphics &g, int w, int h) {
    seed=71;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    float u=(w<h?w:h)/900.f;
    int shore=int(h*.741f);
    Color colors[]={ink(0x071f2b),ink(0x133945),ink(0x285754),ink(0x79a390)};
    float steps[]={0,.52f,.83f,1};
    LinearGradientBrush sky(Rect(0,0,w,shore+1),colors[0],colors[3],LinearGradientModeVertical);
    sky.SetInterpolationColors(colors,steps,4);
    g.FillRectangle(&sky,0,0,w,shore+1);
    for (int i=0;i<160;i++) {
        float x=randomUnit(),y=randomUnit()*.59f;
        if (x>.34f && x<.66f && y>.11f) continue;
        float size=(randomUnit()*1.9f+.45f)*u;
        SolidBrush star(Color(BYTE(40+randomUnit()*114),226,248,215));
        g.FillEllipse(&star,x*w,y*h,size,size);
    }
    float mx=w*.202f,my=h*.359f,r=36*u;
    GraphicsPath halo;
    halo.AddEllipse(mx-7*r,my-7*r,14*r,14*r);
    PathGradientBrush glow(&halo);
    glow.SetCenterColor(Color(80,255,233,164));
    Color rim(0,255,233,164);
    int count=1;
    glow.SetSurroundColors(&rim,&count);
    float blend[]={0,.13f,.48f,1};
    glow.SetBlend(blend,steps,4);
    g.FillPath(&glow,&halo);
    SolidBrush moon(ink(0xf8ebc0));
    g.FillEllipse(&moon,mx-r,my-r,r*2,r*2);
    Pen bird(ink(0x0b2d33),1.7f*u);
    for (int i=0;i<3;i++) {
        float x=w*.75f+i*u*27,y=h*.42f+(i==1?-16:i*3)*u,s=u*(i==1?10:7);
        g.DrawBezier(&bird,x-s,y-s*.55f,x-s/2,y-s*.55f,x-2,y,x,y+2);
        g.DrawBezier(&bird,x,y+2,x+1,y-2,x+s/2,y-s*.7f,x+s,y-s*.8f);
    }
    ridge(g,w,h,0x416e68,{.56f,.52f,.60f,.57f,.67f,.69f,.68f,.61f,.49f,.55f,.45f});
    ridge(g,w,h,0x305c59,{.49f,.57f,.59f,.65f,.68f,.72f,.69f,.65f,.58f,.52f,.57f});
    ridge(g,w,h,0x1f4749,{.56f,.62f,.67f,.69f,.73f,.75f,.71f,.67f,.64f,.57f,.50f});
    ridge(g,w,h,0x12383c,{.59f,.66f,.69f,.73f,.75f,.76f,.75f,.71f,.69f,.64f,.61f});
    LinearGradientBrush lake(Rect(0,shore,w,h-shore+1),ink(0x48766d),ink(0x071f25),LinearGradientModeVertical);
    g.FillRectangle(&lake,0,shore,w,h-shore+1);
    for (int i=0;i<420;i++) {
        float t=randomUnit(),y=shore+t*(h-shore);
        bool light=i<130;
        float x=light?mx+(randomUnit()-.5f)*(80+t*150)*u:randomUnit()*w;
        Pen line(Color((UINT(12+randomUnit()*(light?85:33))<<24)|(light?0xfff2be:0x97cbb3)),u);
        g.DrawLine(&line,x,y,x+(3+randomUnit()*41)*u,y);
    }
    for (int side=0;side<2;side++) {
        if (side) { g.TranslateTransform(w,0); g.ScaleTransform(-1,1); }
        float end=w*(side?.42f:.33f);
        SolidBrush trees(ink(0x0b2c31)), nearTrees(ink(0x061d23));
        PointF shoreLine[]={{0,h*.676f},{end,h*.761f},{0,h*.781f}};
        g.FillPolygon(&trees,shoreLine,3);
        for (int i=0;i<240;i++) {
            float t=randomUnit();
            pine(g,trees,end*t,h*(.688f+.074f*t),(.99f-t)*(18+randomUnit()*61)*u);
        }
        PointF edge[]={{-w*.05f,h*.78f},{w*.16f,h*.88f},{w*.39f,h*1.02f},{0,h*1.09f}};
        g.FillClosedCurve(&nearTrees,edge,4);
        for (int i=0;i<52;i++) {
            float t=randomUnit();
            pine(g,nearTrees,w*.27f*t,h*(.85f+.136f*t),(1-t)*(45+randomUnit()*150)*u);
        }
        pine(g,nearTrees,.058f*w,.87f*h,(side?298:232)*u);
        g.ResetTransform();
    }
}
}
