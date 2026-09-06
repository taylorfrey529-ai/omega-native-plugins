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
    XFillArc(g->dpy,g->win,g->gc,x-6,y-5,12,12,0,360*64);
    XSetForeground(g->dpy,g->gc,g->border);
    XFillArc(g->dpy,g->win,g->gc,x-5,y-6,10,10,0,360*64);
    XSetForeground(g->dpy,g->gc,g->highlight);
    XDrawArc(g->dpy,g->win,g->gc,x-4,y-5,8,8,35*64,140*64);
    XSetForeground(g->dpy,g->gc,g->faint);
    XDrawLine(g->dpy,g->win,g->gc,x-3,y-1,x+3,y-1);
}

static void section(omega_gui_t *g, int x, int y, int w, int h, const char *name) {
    fill_round(g,x+2,y+3,w,h,8,g->shadow);
    fill_round(g,x,y,w,h,8,g->surface);
    stroke_round(g,x,y,w,h,8,g->border);
    XSetForeground(g->dpy,g->gc,g->surface2);
    XFillRectangle(g->dpy,g->win,g->gc,x+1,y+1,(unsigned)(w-2),26);
    text(g,x+14,y+19,name,g->muted,true);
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
    const int shadow_y=4;

    XSetForeground(g->dpy,g->gc,g->shadow);
    XFillArc(g->dpy,g->win,g->gc,k->x-r-6,k->y-r-4+shadow_y,(unsigned)(2*r+12),(unsigned)(2*r+12),0,360*64);
    XSetForeground(g->dpy,g->gc,g->border);
    XFillArc(g->dpy,g->win,g->gc,k->x-r-5,k->y-r-5,(unsigned)(2*r+10),(unsigned)(2*r+10),0,360*64);
    XSetForeground(g->dpy,g->gc,g->surface2);
    XFillArc(g->dpy,g->win,g->gc,k->x-r,k->y-r,(unsigned)(2*r),(unsigned)(2*r),0,360*64);
    XSetForeground(g->dpy,g->gc,g->highlight);
    XDrawArc(g->dpy,g->win,g->gc,k->x-r+3,k->y-r+3,(unsigned)(2*r-6),(unsigned)(2*r-6),35*64,145*64);
    XSetForeground(g->dpy,g->gc,g->faint);
    XDrawArc(g->dpy,g->win,g->gc,k->x-r+3,k->y-r+3,(unsigned)(2*r-6),(unsigned)(2*r-6),215*64,145*64);

    for (int i=0;i<=10;i++) {
        double a=(225.0-(double)i*27.0)*PI/180.0;
        int x1=k->x+(int)(cos(a)*(r+8)), y1=k->y-(int)(sin(a)*(r+8));
        int x2=k->x+(int)(cos(a)*(r+13)), y2=k->y-(int)(sin(a)*(r+13));
        XSetLineAttributes(g->dpy,g->gc,(i==0||i==5||i==10)?2:1,LineSolid,CapRound,JoinRound);
        XSetForeground(g->dpy,g->gc,(i==0||i==5||i==10)?g->text:g->faint);
        XDrawLine(g->dpy,g->win,g->gc,x1,y1,x2,y2);
    }
    XSetLineAttributes(g->dpy,g->gc,1,LineSolid,CapButt,JoinMiter);

    double a=(225.0-norm(g->owner,k->param)*270.0)*PI/180.0;
    int px=k->x+(int)(cos(a)*(r-12)), py=k->y-(int)(sin(a)*(r-12));
    int bx=k->x+(int)(cos(a)*7.0), by=k->y-(int)(sin(a)*7.0);
    XSetLineAttributes(g->dpy,g->gc,5,LineSolid,CapRound,JoinRound);
    XSetForeground(g->dpy,g->gc,g->accent);
    XDrawLine(g->dpy,g->win,g->gc,bx,by,px,py);
    XSetLineAttributes(g->dpy,g->gc,1,LineSolid,CapButt,JoinMiter);
    XSetForeground(g->dpy,g->gc,g->accent2);
    XFillArc(g->dpy,g->win,g->gc,k->x-3,k->y-3,6,6,0,360*64);

    centered(g,k->x,k->y-r-23,k->label,g->text,true);
    char b[32]; value_text(k->param,omega_get_param_value(g->owner,k->param),b,sizeof b);
    fill_round(g,k->x-38,k->y+r+9,76,22,7,g->shell);
    centered(g,k->x,k->y+r+25,b,g->muted,false);
}

static void meter(omega_gui_t *g) {
    const int x=315,y=116,w=350,h=118,px=x+w/2,py=y+h-12;
    static const int marks[]={20,10,7,5,3,1,0};
    const int count=(int)(sizeof(marks)/sizeof(marks[0]));

    fill_round(g,x-9,y-9,w+18,h+18,8,g->shadow);
    fill_round(g,x-7,y-7,w+14,h+14,8,g->border);
    fill_round(g,x,y,w,h,4,g->cream);
    XSetForeground(g->dpy,g->gc,g->highlight);
    XFillRectangle(g->dpy,g->win,g->gc,x+5,y+5,(unsigned)(w-10),3);

    centered(g,px,y+19,"GAIN REDUCTION",g->meter_ink,true);
    centered(g,px,y+35,"dB",g->meter_ink,false);

    for (int i=0;i<count;i++) {
        double f=(double)i/(double)(count-1);
        double a=(155.0-f*130.0)*PI/180.0;
        int x1=px+(int)(cos(a)*62.0), y1=py-(int)(sin(a)*62.0);
        int x2=px+(int)(cos(a)*86.0), y2=py-(int)(sin(a)*86.0);
        XSetLineAttributes(g->dpy,g->gc,(i==0||i==count-1)?2:1,LineSolid,CapRound,JoinRound);
        XSetForeground(g->dpy,g->gc,g->meter_ink);
        XDrawLine(g->dpy,g->win,g->gc,x1,y1,x2,y2);
        char b[8]; snprintf(b,sizeof b,"%d",marks[i]);
        text(g,px+(int)(cos(a)*50.0)-tw_kind(g,b,false,false)/2,py-(int)(sin(a)*50.0)+5,b,g->meter_ink,false);
    }
    XSetLineAttributes(g->dpy,g->gc,1,LineSolid,CapButt,JoinMiter);

    double gr=omega_get_meter_value(g->owner), drawgr=gr>20.0?20.0:gr;
    double a=(25.0+drawgr/20.0*130.0)*PI/180.0;
    XSetLineAttributes(g->dpy,g->gc,4,LineSolid,CapRound,JoinRound);
    XSetForeground(g->dpy,g->gc,g->red);
    XDrawLine(g->dpy,g->win,g->gc,px,py,px+(int)(cos(a)*95.0),py-(int)(sin(a)*95.0));
    XSetForeground(g->dpy,g->gc,g->meter_ink);
    XFillArc(g->dpy,g->win,g->gc,px-7,py-7,14,14,0,360*64);
    XSetForeground(g->dpy,g->gc,g->red);
    XFillArc(g->dpy,g->win,g->gc,px-4,py-4,8,8,0,360*64);
    XSetLineAttributes(g->dpy,g->gc,1,LineSolid,CapButt,JoinMiter);

    char b[32]; if (gr>20.0) snprintf(b,sizeof b,"20.0+ dB GR"); else snprintf(b,sizeof b,"%.1f dB GR",gr);
    fill_round(g,px-50,y+h-29,100,20,7,g->meter_ink);
    centered(g,px,y+h-14,b,g->cream,true);
}

static void ratios(omega_gui_t *g) {
    static const char *labels[]={"4","8","12","20","ALL"};
    int selected=(int)lround(omega_get_param_value(g->owner,4u));
    text(g,342,250,"RATIO",g->muted,true);
    text(g,387,250,"SELECT",g->faint,false);
    for (int i=0;i<5;i++) {
        int x=342+i*60;
        bool active=i==selected;
        fill_round(g,x+1,260,50,30,5,g->shadow);
        fill_round(g,x,258,50,30,5,active?g->accent:g->surface2);
        stroke_round(g,x,258,50,30,5,active?g->accent2:g->border);
        centered(g,x+25,278,labels[i],active?g->bg:g->text,true);
    }
}

static void bypass(omega_gui_t *g) {
    bool off=omega_get_param_value(g->owner,6u)>=0.5;
    text(g,600,318,"PROCESS",g->muted,true);
    fill_round(g,600,326,74,38,19,g->shadow);
    fill_round(g,600,324,74,38,19,off?g->surface2:g->green);
    stroke_round(g,600,324,74,38,19,off?g->border:g->highlight);
    XSetForeground(g->dpy,g->gc,off?g->red:g->cream);
    XFillArc(g->dpy,g->win,g->gc,off?607:651,332,22,22,0,360*64);
    centered(g,637,382,off?"BYPASS":"ACTIVE",off?g->muted:g->green,true);
}

static void header(omega_gui_t *g) {
    fill_round(g,18,17,944,57,8,g->shell);
    stroke_round(g,18,17,944,57,8,g->border);
    XSetForeground(g->dpy,g->gc,g->accent);
    XFillRectangle(g->dpy,g->win,g->gc,18,17,7,57);

    text_kind(g,43,48,"OMEGA",g->text,true,true);
    fill_round(g,143,28,84,29,5,g->accent);
    centered(g,185,49,"FET-76",g->bg,true);
    text(g,247,47,"FAST FET DYNAMICS",g->muted,true);

    fill_round(g,722,28,218,29,14,g->surface2);
    XSetForeground(g->dpy,g->gc,g->green);
    XFillArc(g->dpy,g->win,g->gc,737,37,10,10,0,360*64);
    text(g,757,48,"NATIVE AOT / CLAP",g->text,true);
    text(g,888,48,"LINUX",g->muted,false);
}

static void footer_mark(omega_gui_t *g) {
    centered(g,490,414,"OMEGA NATIVE PLUGINS  /  FET CHARACTER  /  PARALLEL MIX",g->faint,false);
}

static void paint(omega_gui_t *g) {
    XSetForeground(g->dpy,g->gc,g->bg);
    XFillRectangle(g->dpy,g->win,g->gc,0,0,GUI_W,GUI_H);
    XSetForeground(g->dpy,g->gc,g->accent);
    XFillRectangle(g->dpy,g->win,g->gc,0,0,GUI_W,4);
    XSetForeground(g->dpy,g->gc,g->shadow);
    XFillRectangle(g->dpy,g->win,g->gc,0,4,GUI_W,4);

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
    g->bg=color(g,"#0b0d0f",black); g->shell=color(g,"#15191d",black);
    g->surface=color(g,"#1c2126",black); g->surface2=color(g,"#2a3036",black);
    g->text=color(g,"#f2eee6",white); g->muted=color(g,"#a7adb2",white); g->faint=color(g,"#697078",white);
    g->accent=color(g,"#d8963e",white); g->accent2=color(g,"#f3bd6a",white);
    g->cream=color(g,"#ded5b4",white); g->meter_ink=color(g,"#282921",black);
    g->red=color(g,"#c95a4c",white); g->green=color(g,"#7fa16d",white);
    g->border=color(g,"#414850",white); g->shadow=color(g,"#050607",black); g->highlight=color(g,"#68717a",white);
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
