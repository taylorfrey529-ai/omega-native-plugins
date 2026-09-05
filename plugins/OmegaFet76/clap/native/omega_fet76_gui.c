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
    {0u,100,320,43,"INPUT"}, {1u,225,320,43,"OUTPUT"},
    {5u,490,350,36,"MIX"}, {2u,755,320,43,"ATTACK"},
    {3u,880,320,43,"RELEASE"}
};

struct omega_gui {
    omega_plugin_t *owner;
    Display *dpy;
    int screen;
    Window win, parent;
    GC gc;
    XFontStruct *small, *bold;
    unsigned long bg, panel, text, muted, accent, cream, red, green, border;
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

static int tw(omega_gui_t *g, const char *s, bool strong) {
    XFontStruct *f = strong ? g->bold : g->small;
    return f ? XTextWidth(f,s,(int)strlen(s)) : (int)strlen(s)*7;
}

static void text(omega_gui_t *g, int x, int y, const char *s, unsigned long c, bool strong) {
    XFontStruct *f = strong ? g->bold : g->small;
    XSetForeground(g->dpy,g->gc,c);
    if (f) XSetFont(g->dpy,g->gc,f->fid);
    XDrawString(g->dpy,g->win,g->gc,x,y,s,(int)strlen(s));
}

static void centered(omega_gui_t *g, int x, int y, const char *s, unsigned long c, bool strong) {
    text(g,x-tw(g,s,strong)/2,y,s,c,strong);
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
    XSetForeground(g->dpy,g->gc,g->border);
    XFillArc(g->dpy,g->win,g->gc,k->x-k->r-3,k->y-k->r-3,(unsigned)(2*k->r+6),(unsigned)(2*k->r+6),0,360*64);
    XSetForeground(g->dpy,g->gc,g->panel);
    XFillArc(g->dpy,g->win,g->gc,k->x-k->r,k->y-k->r,(unsigned)(2*k->r),(unsigned)(2*k->r),0,360*64);
    for (int i=0;i<=10;i++) {
        double a=(225.0-(double)i*27.0)*PI/180.0;
        int x1=k->x+(int)(cos(a)*(k->r+7)), y1=k->y-(int)(sin(a)*(k->r+7));
        int x2=k->x+(int)(cos(a)*(k->r+12)), y2=k->y-(int)(sin(a)*(k->r+12));
        XSetForeground(g->dpy,g->gc,(i==0||i==10)?g->text:g->muted);
        XDrawLine(g->dpy,g->win,g->gc,x1,y1,x2,y2);
    }
    double a=(225.0-norm(g->owner,k->param)*270.0)*PI/180.0;
    int px=k->x+(int)(cos(a)*(k->r-10)), py=k->y-(int)(sin(a)*(k->r-10));
    XSetLineAttributes(g->dpy,g->gc,4,LineSolid,CapRound,JoinRound);
    XSetForeground(g->dpy,g->gc,g->accent);
    XDrawLine(g->dpy,g->win,g->gc,k->x,k->y,px,py);
    XSetLineAttributes(g->dpy,g->gc,1,LineSolid,CapButt,JoinMiter);
    centered(g,k->x,k->y-k->r-22,k->label,g->text,true);
    char b[32]; value_text(k->param,omega_get_param_value(g->owner,k->param),b,sizeof b);
    centered(g,k->x,k->y+k->r+24,b,g->muted,false);
}

static void meter(omega_gui_t *g) {
    const int x=315,y=80,w=350,h=160,px=x+w/2,py=y+h-18;
    XSetForeground(g->dpy,g->gc,g->border); XFillRectangle(g->dpy,g->win,g->gc,x-5,y-5,w+10,h+10);
    XSetForeground(g->dpy,g->gc,g->cream); XFillRectangle(g->dpy,g->win,g->gc,x,y,w,h);
    centered(g,px,y+26,"GAIN REDUCTION",g->panel,true); centered(g,px,y+44,"dB",g->panel,false);
    for (int i=0;i<=4;i++) {
        double a=(25.0+(double)i/4.0*130.0)*PI/180.0;
        int x1=px+(int)(cos(a)*91.0), y1=py-(int)(sin(a)*91.0);
        int x2=px+(int)(cos(a)*103.0), y2=py-(int)(sin(a)*103.0);
        XSetForeground(g->dpy,g->gc,g->panel); XDrawLine(g->dpy,g->win,g->gc,x1,y1,x2,y2);
        char b[8]; snprintf(b,sizeof b,"%d",i*5);
        text(g,px+(int)(cos(a)*77.0)-tw(g,b,false)/2,py-(int)(sin(a)*77.0)+5,b,g->panel,false);
    }
    double gr=omega_get_meter_value(g->owner), drawgr=gr>20.0?20.0:gr;
    double a=(25.0+drawgr/20.0*130.0)*PI/180.0;
    XSetLineAttributes(g->dpy,g->gc,3,LineSolid,CapRound,JoinRound); XSetForeground(g->dpy,g->gc,g->red);
    XDrawLine(g->dpy,g->win,g->gc,px,py,px+(int)(cos(a)*112.0),py-(int)(sin(a)*112.0));
    XFillArc(g->dpy,g->win,g->gc,px-7,py-7,14,14,0,360*64); XSetLineAttributes(g->dpy,g->gc,1,LineSolid,CapButt,JoinMiter);
    char b[32]; if (gr>20.0) snprintf(b,sizeof b,"GR 20.0+ dB"); else snprintf(b,sizeof b,"GR %.1f dB",gr);
    centered(g,px,y+h-1,b,g->panel,true);
}

static void ratios(omega_gui_t *g) {
    static const char *labels[]={"4","8","12","20","ALL"};
    int selected=(int)lround(omega_get_param_value(g->owner,4u));
    centered(g,490,249,"RATIO",g->text,true);
    for (int i=0;i<5;i++) {
        int x=342+i*60;
        XSetForeground(g->dpy,g->gc,i==selected?g->accent:g->border); XFillRectangle(g->dpy,g->win,g->gc,x,258,50,30);
        centered(g,x+25,278,labels[i],i==selected?g->bg:g->text,true);
    }
}

static void bypass(omega_gui_t *g) {
    bool off=omega_get_param_value(g->owner,6u)>=0.5;
    XSetForeground(g->dpy,g->gc,off?g->red:g->green); XFillRectangle(g->dpy,g->win,g->gc,660,258,74,38);
    centered(g,697,282,off?"BYPASS":"ACTIVE",g->bg,true);
}

static void paint(omega_gui_t *g) {
    XSetForeground(g->dpy,g->gc,g->bg); XFillRectangle(g->dpy,g->win,g->gc,0,0,GUI_W,GUI_H);
    XSetForeground(g->dpy,g->gc,g->accent); XFillRectangle(g->dpy,g->win,g->gc,0,0,GUI_W,5);
    XSetForeground(g->dpy,g->gc,g->border); XDrawRectangle(g->dpy,g->win,g->gc,8,8,GUI_W-17,GUI_H-17);
    text(g,30,38,"OMEGA FET-76",g->text,true); text(g,30,58,"FAST FET LIMITING AMPLIFIER",g->muted,false);
    text(g,760,38,"NATIVE AOT / CLAP",g->muted,false); text(g,760,58,"OMEGA NATIVE PLUGINS",g->text,true);
    meter(g); ratios(g); bypass(g);
    for (size_t i=0;i<sizeof(knobs)/sizeof(knobs[0]);i++) knob(g,&knobs[i]);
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
    if (e->button==Button1&&e->x>=660&&e->x<=734&&e->y>=258&&e->y<=296) {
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
    g->small=font(g->dpy,"-misc-fixed-medium-r-normal--13-*-*-*-*-*-iso8859-1");
    g->bold=font(g->dpy,"-misc-fixed-bold-r-normal--14-*-*-*-*-*-iso8859-1");
    unsigned long black=BlackPixel(g->dpy,g->screen),white=WhitePixel(g->dpy,g->screen);
    g->bg=color(g,"#101214",black); g->panel=color(g,"#25292e",black); g->text=color(g,"#eee6d6",white);
    g->muted=color(g,"#9a9a94",white); g->accent=color(g,"#d58b3b",white); g->cream=color(g,"#d9cfaa",white);
    g->red=color(g,"#bd4a3c",white); g->green=color(g,"#7b9d63",white); g->border=color(g,"#4a4d50",white);
    p->gui=g; XFlush(g->dpy); return true;
}

static void destroy_instance(omega_plugin_t *p) {
    if (!p||!p->gui) return; omega_gui_t *g=p->gui; p->gui=NULL;
    atomic_store_explicit(&g->stop,true,memory_order_release); if (g->started) pthread_join(g->thread,NULL);
    if (g->small) XFreeFont(g->dpy,g->small); if (g->bold&&g->bold!=g->small) XFreeFont(g->dpy,g->bold);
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
