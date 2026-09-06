#include "omega_fet76_internal.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define GUI_W 980u
#define GUI_H 430u
#define PI 3.14159265358979323846

typedef struct { uint32_t param; int x, y, r; const char *label; } knob_t;
static const knob_t knobs[] = {
    {0u,100,305,43,"INPUT"}, {1u,225,305,43,"OUTPUT"},
    {5u,490,345,28,"MIX"}, {2u,755,305,43,"ATTACK"},
    {3u,880,305,43,"RELEASE"}
};

struct omega_gui {
    omega_plugin_t *owner;
    Display *dpy;
    int screen;
    Window win, parent;
    GC gc;
    XFontStruct *small, *bold, *title;
    unsigned long bg, shell, surface, surface2, text, muted, faint;
    unsigned long accent, accent2, cream, meter_ink, red, green, border, shadow, highlight;
    unsigned long metal0, metal1, metal2, metal3, metal4, chrome, engrave, brass, glass, lamp;
    pthread_t thread;
    bool started, mapped;
    _Atomic bool stop, visible;
    int drag_param, drag_y;
    double drag_value;
};

static unsigned long color(omega_gui_t *g, const char *name, unsigned long fallback) {
    XColor c, exact;
    return XAllocNamedColor(g->dpy, DefaultColormap(g->dpy,g->screen), name, &c, &exact) ? c.pixel : fallback;
}

static XFontStruct *font(Display *dpy, const char *name) {
    XFontStruct *f = XLoadQueryFont(dpy, name);
    return f ? f : XLoadQueryFont(dpy, "fixed");
}

static XFontStruct *pick_font(omega_gui_t *g, bool strong, bool heading) {
    if (heading && g->title) return g->title;
    return strong ? g->bold : g->small;
}

static int tw_kind(omega_gui_t *g, const char *s, bool strong, bool heading) {
    XFontStruct *f = pick_font(g,strong,heading);
    return f ? XTextWidth(f,s,(int)strlen(s)) : (int)strlen(s)*7;
}

static void text_kind(omega_gui_t *g, int x, int y, const char *s, unsigned long c, bool strong, bool heading) {
    XFontStruct *f = pick_font(g,strong,heading);
    XSetForeground(g->dpy,g->gc,c);
    if (f) XSetFont(g->dpy,g->gc,f->fid);
    XDrawString(g->dpy,g->win,g->gc,x,y,s,(int)strlen(s));
}

static void text(omega_gui_t *g, int x, int y, const char *s, unsigned long c, bool strong) {
    text_kind(g,x,y,s,c,strong,false);
}

static void centered(omega_gui_t *g, int x, int y, const char *s, unsigned long c, bool strong) {
    text(g,x-tw_kind(g,s,strong,false)/2,y,s,c,strong);
}

static void engraved(omega_gui_t *g, int x, int y, const char *s, bool strong) {
    text(g,x+1,y+1,s,g->highlight,strong);
    text(g,x,y,s,g->engrave,strong);
}

static void centered_engraved(omega_gui_t *g, int x, int y, const char *s, bool strong) {
    int w=tw_kind(g,s,strong,false);
    engraved(g,x-w/2,y,s,strong);
}

static void brushed_face(omega_gui_t *g) {
    XSetForeground(g->dpy,g->gc,g->metal2);
    XFillRectangle(g->dpy,g->win,g->gc,0,0,GUI_W,GUI_H);
    for (int y=0;y<(int)GUI_H;y++) {
        unsigned long c=0;
        if ((y%19)==0) c=g->metal4;
        else if ((y%11)==0) c=g->metal1;
        else if ((y%7)==0) c=g->metal3;
        else if ((y%5)==0) c=g->metal1;
        if (c) {
            XSetForeground(g->dpy,g->gc,c);
            XDrawLine(g->dpy,g->win,g->gc,0,y,(int)GUI_W,y);
        }
    }
    XSetForeground(g->dpy,g->gc,g->highlight);
    XDrawLine(g->dpy,g->win,g->gc,0,78,(int)GUI_W,78);
    XSetForeground(g->dpy,g->gc,g->metal0);
    XDrawLine(g->dpy,g->win,g->gc,0,80,(int)GUI_W,80);
    XDrawLine(g->dpy,g->win,g->gc,0,399,(int)GUI_W,399);
}

static void fill_round(omega_gui_t *g, int x, int y, int w, int h, int r, unsigned long c) {
    if (w<=0 || h<=0) return;
    if (r<1) {
        XSetForeground(g->dpy,g->gc,c);
        XFillRectangle(g->dpy,g->win,g->gc,x,y,(unsigned)w,(unsigned)h);
        return;
    }
    if (r*2>w) r=w/2;
    if (r*2>h) r=h/2;
    XSetForeground(g->dpy,g->gc,c);
    XFillRectangle(g->dpy,g->win,g->gc,x+r,y,(unsigned)(w-2*r),(unsigned)h);
    XFillRectangle(g->dpy,g->win,g->gc,x,y+r,(unsigned)w,(unsigned)(h-2*r));
    XFillArc(g->dpy,g->win,g->gc,x,y,(unsigned)(2*r),(unsigned)(2*r),90*64,90*64);
    XFillArc(g->dpy,g->win,g->gc,x+w-2*r,y,(unsigned)(2*r),(unsigned)(2*r),0,90*64);
    XFillArc(g->dpy,g->win,g->gc,x,y+h-2*r,(unsigned)(2*r),(unsigned)(2*r),180*64,90*64);
    XFillArc(g->dpy,g->win,g->gc,x+w-2*r,y+h-2*r,(unsigned)(2*r),(unsigned)(2*r),270*64,90*64);
}

static void stroke_round(omega_gui_t *g, int x, int y, int w, int h, int r, unsigned long c) {
    if (w<=0 || h<=0) return;
    if (r<1) {
        XSetForeground(g->dpy,g->gc,c);
        XDrawRectangle(g->dpy,g->win,g->gc,x,y,(unsigned)(w-1),(unsigned)(h-1));
        return;
    }
    if (r*2>w) r=w/2;
    if (r*2>h) r=h/2;
    XSetForeground(g->dpy,g->gc,c);
    XDrawLine(g->dpy,g->win,g->gc,x+r,y,x+w-r,y);
    XDrawLine(g->dpy,g->win,g->gc,x+r,y+h-1,x+w-r,y+h-1);
    XDrawLine(g->dpy,g->win,g->gc,x,y+r,x,y+h-r);
    XDrawLine(g->dpy,g->win,g->gc,x+w-1,y+r,x+w-1,y+h-r);
    XDrawArc(g->dpy,g->win,g->gc,x,y,(unsigned)(2*r),(unsigned)(2*r),90*64,90*64);
    XDrawArc(g->dpy,g->win,g->gc,x+w-2*r-1,y,(unsigned)(2*r),(unsigned)(2*r),0,90*64);
    XDrawArc(g->dpy,g->win,g->gc,x,y+h-2*r-1,(unsigned)(2*r),(unsigned)(2*r),180*64,90*64);
    XDrawArc(g->dpy,g->win,g->gc,x+w-2*r-1,y+h-2*r-1,(unsigned)(2*r),(unsigned)(2*r),270*64,90*64);
}

static void screw(omega_gui_t *g, int x, int y) {
    XSetForeground(g->dpy,g->gc,g->shadow);
    XFillArc(g->dpy,g->win,g->gc,x-7,y-5,14,14,0,360*64);
    XSetForeground(g->dpy,g->gc,g->chrome);
    XFillArc(g->dpy,g->win,g->gc,x-6,y-6,12,12,0,360*64);
    XSetForeground(g->dpy,g->gc,g->metal4);
    XDrawArc(g->dpy,g->win,g->gc,x-5,y-5,10,10,35*64,145*64);
    XSetForeground(g->dpy,g->gc,g->metal0);
    XDrawArc(g->dpy,g->win,g->gc,x-5,y-5,10,10,215*64,145*64);
    XSetLineAttributes(g->dpy,g->gc,2,LineSolid,CapRound,JoinRound);
    XSetForeground(g->dpy,g->gc,g->engrave);
    XDrawLine(g->dpy,g->win,g->gc,x-3,y+2,x+3,y-2);
    XSetLineAttributes(g->dpy,g->gc,1,LineSolid,CapButt,JoinMiter);
}

static void section(omega_gui_t *g, int x, int y, int w, int h, const char *name) {
    XSetForeground(g->dpy,g->gc,g->metal0);
    XDrawRectangle(g->dpy,g->win,g->gc,x,y,(unsigned)(w-1),(unsigned)(h-1));
    XSetForeground(g->dpy,g->gc,g->metal4);
    XDrawLine(g->dpy,g->win,g->gc,x+1,y+1,x+w-2,y+1);
    XDrawLine(g->dpy,g->win,g->gc,x+1,y+1,x+1,y+h-2);
    XSetForeground(g->dpy,g->gc,g->metal1);
    XDrawLine(g->dpy,g->win,g->gc,x+1,y+h-2,x+w-2,y+h-2);
    XDrawLine(g->dpy,g->win,g->gc,x+w-2,y+1,x+w-2,y+h-2);
    centered_engraved(g,x+w/2,y+20,name,true);
}

static double norm(omega_plugin_t *p, uint32_t i) {
    const omega_param_spec_t *s = omega_get_param_spec(i);
    if (!s || s->max_value <= s->min_value) return 0.0;
    double n = (omega_get_param_value(p,i)-s->min_value)/(s->max_value-s->min_value);
    return n < 0.0 ? 0.0 : n > 1.0 ? 1.0 : n;
}

static void value_text(uint32_t i, double v, char *out, size_t n) {
    if (i==0u || i==1u) snprintf(out,n,"%+.1f dB",v);
    else if (i==2u) snprintf(out,n,"%.3f ms",v);
    else if (i==3u) snprintf(out,n,"%.0f ms",v);
    else if (i==5u) snprintf(out,n,"%.0f%%",v);
    else snprintf(out,n,"%.2f",v);
}

static void knob(omega_gui_t *g, const knob_t *k) {
    const int r=k->r;
    XSetForeground(g->dpy,g->gc,g->shadow);
    XFillArc(g->dpy,g->win,g->gc,k->x-r-8,k->y-r-4,(unsigned)(2*r+16),(unsigned)(2*r+16),0,360*64);
    XSetForeground(g->dpy,g->gc,g->metal0);
    XFillArc(g->dpy,g->win,g->gc,k->x-r-8,k->y-r-8,(unsigned)(2*r+16),(unsigned)(2*r+16),0,360*64);
    XSetForeground(g->dpy,g->gc,g->chrome);
    XFillArc(g->dpy,g->win,g->gc,k->x-r-6,k->y-r-6,(unsigned)(2*r+12),(unsigned)(2*r+12),0,360*64);
    XSetForeground(g->dpy,g->gc,g->metal4);
    XDrawArc(g->dpy,g->win,g->gc,k->x-r-5,k->y-r-5,(unsigned)(2*r+10),(unsigned)(2*r+10),35*64,145*64);
    XSetForeground(g->dpy,g->gc,g->metal0);
    XDrawArc(g->dpy,g->win,g->gc,k->x-r-5,k->y-r-5,(unsigned)(2*r+10),(unsigned)(2*r+10),215*64,145*64);

    for (int i=0;i<28;i++) {
        double a=(double)i/28.0*2.0*PI;
        int x1=k->x+(int)(cos(a)*(r+1)), y1=k->y-(int)(sin(a)*(r+1));
        int x2=k->x+(int)(cos(a)*(r+5)), y2=k->y-(int)(sin(a)*(r+5));
        XSetForeground(g->dpy,g->gc,(i%2)?g->metal0:g->metal3);
        XDrawLine(g->dpy,g->win,g->gc,x1,y1,x2,y2);
    }

    XSetForeground(g->dpy,g->gc,g->shell);
    XFillArc(g->dpy,g->win,g->gc,k->x-r,k->y-r,(unsigned)(2*r),(unsigned)(2*r),0,360*64);
    XSetForeground(g->dpy,g->gc,g->surface2);
    XDrawArc(g->dpy,g->win,g->gc,k->x-r+2,k->y-r+2,(unsigned)(2*r-4),(unsigned)(2*r-4),30*64,150*64);
    XSetForeground(g->dpy,g->gc,g->shadow);
    XDrawArc(g->dpy,g->win,g->gc,k->x-r+2,k->y-r+2,(unsigned)(2*r-4),(unsigned)(2*r-4),210*64,150*64);

    for (int i=0;i<=10;i++) {
        double a=(225.0-(double)i*27.0)*PI/180.0;
        int x1=k->x+(int)(cos(a)*(r+10)), y1=k->y-(int)(sin(a)*(r+10));
        int x2=k->x+(int)(cos(a)*(r+16)), y2=k->y-(int)(sin(a)*(r+16));
        XSetLineAttributes(g->dpy,g->gc,(i==0||i==5||i==10)?2:1,LineSolid,CapRound,JoinRound);
        XSetForeground(g->dpy,g->gc,(i==0||i==5||i==10)?g->engrave:g->muted);
        XDrawLine(g->dpy,g->win,g->gc,x1,y1,x2,y2);
    }
    XSetLineAttributes(g->dpy,g->gc,1,LineSolid,CapButt,JoinMiter);

    double a=(225.0-norm(g->owner,k->param)*270.0)*PI/180.0;
    int px=k->x+(int)(cos(a)*(r-12)), py=k->y-(int)(sin(a)*(r-12));
    int bx=k->x+(int)(cos(a)*7.0), by=k->y-(int)(sin(a)*7.0);
    XSetLineAttributes(g->dpy,g->gc,5,LineSolid,CapRound,JoinRound);
    XSetForeground(g->dpy,g->gc,g->brass);
    XDrawLine(g->dpy,g->win,g->gc,bx,by,px,py);
    XSetLineAttributes(g->dpy,g->gc,1,LineSolid,CapButt,JoinMiter);
    XSetForeground(g->dpy,g->gc,g->chrome);
    XFillArc(g->dpy,g->win,g->gc,k->x-4,k->y-4,8,8,0,360*64);
    XSetForeground(g->dpy,g->gc,g->highlight);
    XFillArc(g->dpy,g->win,g->gc,k->x-2,k->y-3,3,3,0,360*64);

    centered_engraved(g,k->x,k->y-r-24,k->label,true);
    char b[32]; value_text(k->param,omega_get_param_value(g->owner,k->param),b,sizeof b);
    fill_round(g,k->x-40,k->y+r+10,80,22,4,g->metal1);
    stroke_round(g,k->x-40,k->y+r+10,80,22,4,g->metal0);
    centered(g,k->x,k->y+r+26,b,g->engrave,true);
}

static void meter(omega_gui_t *g) {
    const int x=315,y=112,w=350,h=124,px=x+w/2,py=y+h-13;
    static const int marks[]={20,10,7,5,3,1,0};
    const int count=(int)(sizeof(marks)/sizeof(marks[0]));

    fill_round(g,x-13,y-13,w+26,h+26,10,g->shadow);
    fill_round(g,x-11,y-11,w+22,h+22,10,g->metal0);
    fill_round(g,x-8,y-8,w+16,h+16,8,g->chrome);
    fill_round(g,x-4,y-4,w+8,h+8,6,g->shell);
    fill_round(g,x,y,w,h,4,g->cream);
    XSetForeground(g->dpy,g->gc,g->glass);
    XFillRectangle(g->dpy,g->win,g->gc,x+5,y+5,(unsigned)(w-10),4);
    XSetForeground(g->dpy,g->gc,g->highlight);
    XDrawLine(g->dpy,g->win,g->gc,x+10,y+10,x+w-11,y+10);

    centered(g,px,y+20,"GAIN REDUCTION",g->meter_ink,true);
    centered(g,px,y+36,"dB",g->meter_ink,false);

    for (int i=0;i<count;i++) {
        double f=(double)i/(double)(count-1);
        double a=(155.0-f*130.0)*PI/180.0;
        int x1=px+(int)(cos(a)*64.0), y1=py-(int)(sin(a)*64.0);
        int x2=px+(int)(cos(a)*88.0), y2=py-(int)(sin(a)*88.0);
        XSetLineAttributes(g->dpy,g->gc,(i==0||i==count-1)?2:1,LineSolid,CapRound,JoinRound);
        XSetForeground(g->dpy,g->gc,g->meter_ink);
        XDrawLine(g->dpy,g->win,g->gc,x1,y1,x2,y2);
        char b[8]; snprintf(b,sizeof b,"%d",marks[i]);
        text(g,px+(int)(cos(a)*51.0)-tw_kind(g,b,false,false)/2,py-(int)(sin(a)*51.0)+5,b,g->meter_ink,false);
    }
    XSetLineAttributes(g->dpy,g->gc,1,LineSolid,CapButt,JoinMiter);

    double gr=omega_get_meter_value(g->owner), drawgr=gr>20.0?20.0:gr;
    double a=(25.0+drawgr/20.0*130.0)*PI/180.0;
    XSetLineAttributes(g->dpy,g->gc,3,LineSolid,CapRound,JoinRound);
    XSetForeground(g->dpy,g->gc,g->red);
    XDrawLine(g->dpy,g->win,g->gc,px,py,px+(int)(cos(a)*97.0),py-(int)(sin(a)*97.0));
    XSetForeground(g->dpy,g->gc,g->meter_ink);
    XFillArc(g->dpy,g->win,g->gc,px-8,py-8,16,16,0,360*64);
    XSetForeground(g->dpy,g->gc,g->brass);
    XFillArc(g->dpy,g->win,g->gc,px-4,py-4,8,8,0,360*64);
    XSetLineAttributes(g->dpy,g->gc,1,LineSolid,CapButt,JoinMiter);
}

static void ratios(omega_gui_t *g) {
    static const char *labels[]={"4","8","12","20","ALL"};
    int selected=(int)lround(omega_get_param_value(g->owner,4u));
    engraved(g,342,250,"RATIO",true);
    engraved(g,387,250,"SELECT",false);
    for (int i=0;i<5;i++) {
        int x=342+i*60;
        bool active=i==selected;
        fill_round(g,x+2,261,50,30,4,g->shadow);
        fill_round(g,x,258,50,30,4,g->metal0);
        fill_round(g,x+2,260,46,26,3,active?g->brass:g->shell);
        XSetForeground(g->dpy,g->gc,active?g->lamp:g->metal3);
        XDrawLine(g->dpy,g->win,g->gc,x+6,261,x+44,261);
        centered(g,x+25,278,labels[i],active?g->engrave:g->text,true);
    }
}

static void bypass(omega_gui_t *g) {
    bool off=omega_get_param_value(g->owner,6u)>=0.5;
    engraved(g,600,318,"PROCESS",true);
    fill_round(g,600,326,74,38,19,g->shadow);
    fill_round(g,600,324,74,38,19,g->metal0);
    fill_round(g,603,327,68,32,16,g->shell);
    XSetForeground(g->dpy,g->gc,off?g->red:g->green);
    XFillArc(g->dpy,g->win,g->gc,off?608:649,331,24,24,0,360*64);
    XSetForeground(g->dpy,g->gc,g->highlight);
    XDrawArc(g->dpy,g->win,g->gc,off?610:651,333,20,20,30*64,150*64);
    centered_engraved(g,637,382,off?"BYPASS":"ACTIVE",true);
}

static void header(omega_gui_t *g) {
    XSetForeground(g->dpy,g->gc,g->metal0);
    XFillRectangle(g->dpy,g->win,g->gc,18,16,944,58);
    XSetForeground(g->dpy,g->gc,g->metal4);
    XDrawLine(g->dpy,g->win,g->gc,19,17,960,17);
    XDrawLine(g->dpy,g->win,g->gc,19,17,19,72);
    XSetForeground(g->dpy,g->gc,g->shadow);
    XDrawLine(g->dpy,g->win,g->gc,19,73,960,73);

    fill_round(g,32,26,101,38,4,g->shell);
    text_kind(g,43,52,"OMEGA",g->metal4,true,true);
    fill_round(g,145,28,91,34,4,g->brass);
    centered(g,190,51,"FET-76",g->engrave,true);
    engraved(g,255,49,"FAST FET DYNAMICS",true);

    fill_round(g,721,28,220,32,4,g->shell);
    XSetForeground(g->dpy,g->gc,g->green);
    XFillArc(g->dpy,g->win,g->gc,735,38,10,10,0,360*64);
    text(g,755,49,"NATIVE AOT / CLAP",g->metal4,true);
    text(g,890,49,"LINUX",g->metal3,false);
}

static void footer_mark(omega_gui_t *g) {
    centered_engraved(g,490,414,"OMEGA NATIVE PLUGINS  /  FET DYNAMICS  /  REV.2 METAL  /  PARALLEL MIX",false);
}

static void paint(omega_gui_t *g) {
    brushed_face(g);
    XSetForeground(g->dpy,g->gc,g->metal0);
    XFillRectangle(g->dpy,g->win,g->gc,0,0,GUI_W,5);
    XSetForeground(g->dpy,g->gc,g->metal4);
    XDrawLine(g->dpy,g->win,g->gc,0,5,(int)GUI_W,5);

    header(g);
    section(g,24,84,248,312,"DRIVE / LEVEL");
    section(g,289,84,402,312,"DETECTOR / CONTROL");
    section(g,708,84,248,312,"TIMING");

    meter(g);
    ratios(g);
    bypass(g);
    for (size_t i=0;i<sizeof(knobs)/sizeof(knobs[0]);i++) knob(g,&knobs[i]);

    screw(g,12,12); screw(g,968,12); screw(g,12,418); screw(g,968,418);
    footer_mark(g);
    XFlush(g->dpy);
}

static const knob_t *hit_knob(int x,int y) {
    for (size_t i=0;i<sizeof(knobs)/sizeof(knobs[0]);i++) {
        int dx=x-knobs[i].x,dy=y-knobs[i].y,r=knobs[i].r+15;
        if (dx*dx+dy*dy<=r*r) return &knobs[i];
    }
    return NULL;
}

static int hit_ratio(int x,int y) {
    if (y<258||y>288) return -1;
    for (int i=0;i<5;i++) { int bx=342+i*60; if (x>=bx&&x<=bx+50) return i; }
    return -1;
}

static void one_shot(omega_gui_t *g,uint32_t p,double v) {
    omega_gui_gesture_begin(g->owner,p); omega_gui_set_value(g->owner,p,v); omega_gui_gesture_end(g->owner,p);
}

static void press(omega_gui_t *g,const XButtonEvent *e) {
    int r=hit_ratio(e->x,e->y);
    if (e->button==Button1&&r>=0) { one_shot(g,4u,(double)r); return; }
    if (e->button==Button1&&e->x>=600&&e->x<=674&&e->y>=324&&e->y<=362) {
        one_shot(g,6u,omega_get_param_value(g->owner,6u)>=0.5?0.0:1.0); return;
    }
    const knob_t *k=hit_knob(e->x,e->y); if (!k) return;
    const omega_param_spec_t *s=omega_get_param_spec(k->param); if (!s) return;
    if (e->button==Button4||e->button==Button5) {
        double step=(s->max_value-s->min_value)/100.0;
        one_shot(g,k->param,omega_get_param_value(g->owner,k->param)+(e->button==Button4?step:-step)); return;
    }
    if (e->button!=Button1) return;
    g->drag_param=(int)k->param; g->drag_y=e->y_root; g->drag_value=omega_get_param_value(g->owner,k->param);
    omega_gui_gesture_begin(g->owner,k->param);
    XGrabPointer(g->dpy,g->win,True,PointerMotionMask|ButtonReleaseMask,GrabModeAsync,GrabModeAsync,None,None,CurrentTime);
}

static void motion(omega_gui_t *g,const XMotionEvent *e) {
    if (g->drag_param<0) return;
    const omega_param_spec_t *s=omega_get_param_spec((uint32_t)g->drag_param); if (!s) return;
    double v=g->drag_value+(double)(g->drag_y-e->y_root)/220.0*(s->max_value-s->min_value);
    omega_gui_set_value(g->owner,(uint32_t)g->drag_param,v);
}

static void release(omega_gui_t *g,const XButtonEvent *e) {
    if (e->button!=Button1||g->drag_param<0) return;
    uint32_t p=(uint32_t)g->drag_param; g->drag_param=-1; XUngrabPointer(g->dpy,CurrentTime); omega_gui_gesture_end(g->owner,p);
}

static void dispatch(omega_gui_t *g,const XEvent *e) {
    if (e->type==Expose&&e->xexpose.count==0) paint(g);
    else if (e->type==ButtonPress) press(g,&e->xbutton);
    else if (e->type==MotionNotify) motion(g,&e->xmotion);
    else if (e->type==ButtonRelease) release(g,&e->xbutton);
}

static void *loop(void *opaque) {
    omega_gui_t *g=(omega_gui_t *)opaque; const struct timespec nap={0,16*1000*1000};
    while (!atomic_load_explicit(&g->stop,memory_order_acquire)) {
        bool want=atomic_load_explicit(&g->visible,memory_order_acquire);
        if (want&&!g->mapped) { XMapWindow(g->dpy,g->win); XFlush(g->dpy); g->mapped=true; }
        else if (!want&&g->mapped) { XUnmapWindow(g->dpy,g->win); XFlush(g->dpy); g->mapped=false; }
        while (XPending(g->dpy)>0) { XEvent e; XNextEvent(g->dpy,&e); dispatch(g,&e); }
        if (g->mapped) paint(g);
        nanosleep(&nap,NULL);
    }
    if (g->mapped) XUnmapWindow(g->dpy,g->win);
    return NULL;
}

static bool api_supported(const clap_plugin_t *p,const char *api,bool floating) {
    (void)p; return !floating&&api&&strcmp(api,CLAP_WINDOW_API_X11)==0;
}
static bool preferred(const clap_plugin_t *p,const char **api,bool *floating) {
    (void)p; if (!api||!floating) return false; *api=CLAP_WINDOW_API_X11; *floating=false; return true;
}

static bool create_gui(const clap_plugin_t *plugin,const char *api,bool floating) {
    omega_plugin_t *p=omega_from_plugin(plugin); if (!p||p->gui||!api_supported(plugin,api,floating)) return false;
    omega_gui_t *g=calloc(1,sizeof *g); if (!g) return false;
    g->owner=p; g->drag_param=-1; atomic_init(&g->stop,false); atomic_init(&g->visible,false);
    g->dpy=XOpenDisplay(NULL); if (!g->dpy) { free(g); return false; }
    g->screen=DefaultScreen(g->dpy); Window root=RootWindow(g->dpy,g->screen);
    g->win=XCreateSimpleWindow(g->dpy,root,0,0,GUI_W,GUI_H,0,BlackPixel(g->dpy,g->screen),BlackPixel(g->dpy,g->screen));
    if (!g->win) { XCloseDisplay(g->dpy); free(g); return false; }
    XSelectInput(g->dpy,g->win,ExposureMask|ButtonPressMask|ButtonReleaseMask|PointerMotionMask|StructureNotifyMask);
    XStoreName(g->dpy,g->win,"Omega FET-76");
    Atom xe=XInternAtom(g->dpy,"_XEMBED_INFO",False); unsigned long info[2]={0ul,1ul};
    XChangeProperty(g->dpy,g->win,xe,XA_CARDINAL,32,PropModeReplace,(const unsigned char *)info,2);
    g->gc=XCreateGC(g->dpy,g->win,0,NULL); if (!g->gc) { XDestroyWindow(g->dpy,g->win); XCloseDisplay(g->dpy); free(g); return false; }

    g->small=font(g->dpy,"-adobe-helvetica-medium-r-normal--12-120-75-75-p-67-iso8859-1");
    g->bold=font(g->dpy,"-adobe-helvetica-bold-r-normal--12-120-75-75-p-70-iso8859-1");
    g->title=font(g->dpy,"-adobe-helvetica-bold-r-normal--18-180-75-75-p-103-iso8859-1");

    unsigned long black=BlackPixel(g->dpy,g->screen),white=WhitePixel(g->dpy,g->screen);
    g->bg=color(g,"#9b9b96",white); g->shell=color(g,"#161719",black);
    g->surface=color(g,"#2b2c2f",black); g->surface2=color(g,"#3b3d40",black);
    g->text=color(g,"#f2f0e9",white); g->muted=color(g,"#5f6060",black); g->faint=color(g,"#777874",black);
    g->accent=color(g,"#c28a3a",white); g->accent2=color(g,"#ebc06e",white);
    g->cream=color(g,"#e8dfbd",white); g->meter_ink=color(g,"#28271f",black);
    g->red=color(g,"#a83d2f",white); g->green=color(g,"#5b7e4c",white);
    g->border=color(g,"#686966",black); g->shadow=color(g,"#101112",black); g->highlight=color(g,"#f4f4ef",white);
    g->metal0=color(g,"#737674",black); g->metal1=color(g,"#9da09e",white);
    g->metal2=color(g,"#b3b6b4",white); g->metal3=color(g,"#c4c7c5",white); g->metal4=color(g,"#d9dcda",white);
    g->chrome=color(g,"#bfc1bf",white); g->engrave=color(g,"#242523",black); g->brass=color(g,"#b8893e",white);
    g->glass=color(g,"#f7f0d7",white); g->lamp=color(g,"#ffd27a",white);
    p->gui=g; XFlush(g->dpy); return true;
}

static void destroy_instance(omega_plugin_t *p) {
    if (!p||!p->gui) return; omega_gui_t *g=p->gui; p->gui=NULL;
    atomic_store_explicit(&g->stop,true,memory_order_release); if (g->started) pthread_join(g->thread,NULL);
    if (g->small) XFreeFont(g->dpy,g->small);
    if (g->bold&&g->bold!=g->small) XFreeFont(g->dpy,g->bold);
    if (g->title&&g->title!=g->small&&g->title!=g->bold) XFreeFont(g->dpy,g->title);
    if (g->gc) XFreeGC(g->dpy,g->gc); if (g->win) XDestroyWindow(g->dpy,g->win); if (g->dpy) XCloseDisplay(g->dpy); free(g);
}
void omega_gui_force_destroy(omega_plugin_t *p) { destroy_instance(p); }
static void destroy_gui(const clap_plugin_t *p) { destroy_instance(omega_from_plugin(p)); }
static bool scale_gui(const clap_plugin_t *p,double s) { (void)p;(void)s;return false; }
static bool size_gui(const clap_plugin_t *p,uint32_t *w,uint32_t *h) { omega_plugin_t *o=omega_from_plugin(p); if(!o||!o->gui||!w||!h)return false;*w=GUI_W;*h=GUI_H;return true; }
static bool can_resize(const clap_plugin_t *p) { (void)p;return false; }
static bool hints(const clap_plugin_t *p,clap_gui_resize_hints_t *h) { (void)p;(void)h;return false; }
static bool adjust(const clap_plugin_t *p,uint32_t *w,uint32_t *h) { (void)p;if(!w||!h)return false;*w=GUI_W;*h=GUI_H;return true; }
static bool set_size(const clap_plugin_t *p,uint32_t w,uint32_t h) { omega_plugin_t *o=omega_from_plugin(p);return o&&o->gui&&w==GUI_W&&h==GUI_H; }
static bool parent_gui(const clap_plugin_t *p,const clap_window_t *w) {
    omega_plugin_t *o=omega_from_plugin(p); if(!o||!o->gui||!w||!w->api||strcmp(w->api,CLAP_WINDOW_API_X11)||!w->x11||o->gui->started)return false;
    o->gui->parent=(Window)w->x11; XReparentWindow(o->gui->dpy,o->gui->win,o->gui->parent,0,0); XResizeWindow(o->gui->dpy,o->gui->win,GUI_W,GUI_H); XFlush(o->gui->dpy); return true;
}
static bool transient_gui(const clap_plugin_t *p,const clap_window_t *w) { (void)p;(void)w;return false; }
static void title_gui(const clap_plugin_t *p,const char *t) { (void)p;(void)t; }
static bool show_gui(const clap_plugin_t *p) {
    omega_plugin_t *o=omega_from_plugin(p); if(!o||!o->gui||!o->gui->parent)return false; omega_gui_t *g=o->gui;
    atomic_store_explicit(&g->visible,true,memory_order_release); if(!g->started){if(pthread_create(&g->thread,NULL,loop,g))return false;g->started=true;} return true;
}
static bool hide_gui(const clap_plugin_t *p) { omega_plugin_t *o=omega_from_plugin(p);if(!o||!o->gui)return false;atomic_store_explicit(&o->gui->visible,false,memory_order_release);return true; }

const clap_plugin_gui_t omega_gui_extension={
    .is_api_supported=api_supported,.get_preferred_api=preferred,.create=create_gui,.destroy=destroy_gui,
    .set_scale=scale_gui,.get_size=size_gui,.can_resize=can_resize,.get_resize_hints=hints,.adjust_size=adjust,
    .set_size=set_size,.set_parent=parent_gui,.set_transient=transient_gui,.suggest_title=title_gui,.show=show_gui,.hide=hide_gui
};
