#define _POSIX_C_SOURCE 200809L
#include "../native/clap_minimal.h"
#include <X11/Xlib.h>
#include <dlfcn.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef struct { const clap_event_header_t *event; } in_ctx_t;
typedef struct { unsigned char data[512]; size_t size, pos; } mem_t;
typedef struct { uint16_t type[16]; clap_id id[16]; double value[16]; uint32_t count; } capture_t;
static _Atomic int flush_count=0;

static void nap(long ms){struct timespec t={ms/1000,(ms%1000)*1000000L};nanosleep(&t,NULL);}
static void host_noop(const clap_host_t *h){(void)h;}
static void rescan(const clap_host_t *h,clap_param_rescan_flags f){(void)h;(void)f;}
static void clearp(const clap_host_t *h,clap_id i,clap_param_clear_flags f){(void)h;(void)i;(void)f;}
static void request_flush(const clap_host_t *h){(void)h;atomic_fetch_add(&flush_count,1);}
static const clap_host_params_t host_params={rescan,clearp,request_flush};
static const void *host_ext(const clap_host_t *h,const char *id){(void)h;return id&&strcmp(id,CLAP_EXT_PARAMS)==0?&host_params:NULL;}

static uint32_t in_size(const clap_input_events_t *l){in_ctx_t *c=(in_ctx_t*)l->ctx;return c&&c->event?1u:0u;}
static const clap_event_header_t *in_get(const clap_input_events_t *l,uint32_t i){in_ctx_t *c=(in_ctx_t*)l->ctx;return c&&c->event&&i==0?c->event:NULL;}
static clap_input_events_t in_list(in_ctx_t *c){clap_input_events_t l={c,in_size,in_get};return l;}
static clap_event_param_value_t param_event(clap_id id,uint32_t time,double value){
    clap_event_param_value_t e;memset(&e,0,sizeof e);e.header.size=sizeof e;e.header.time=time;e.header.space_id=CLAP_CORE_EVENT_SPACE_ID;e.header.type=CLAP_EVENT_PARAM_VALUE;
    e.param_id=id;e.note_id=-1;e.port_index=-1;e.channel=-1;e.key=-1;e.value=value;return e;
}
static int64_t wr(const clap_ostream_t *s,const void *b,uint64_t n){mem_t*m=s->ctx;if(!m||m->size+n>sizeof m->data)return-1;memcpy(m->data+m->size,b,(size_t)n);m->size+=(size_t)n;return(int64_t)n;}
static int64_t rd(const clap_istream_t *s,void *b,uint64_t n){mem_t*m=s->ctx;if(!m||m->pos+n>m->size)return 0;memcpy(b,m->data+m->pos,(size_t)n);m->pos+=(size_t)n;return(int64_t)n;}
static bool push(const clap_output_events_t *l,const clap_event_header_t *e){
    capture_t*c=l->ctx;if(!c||!e||c->count>=16)return false;uint32_t i=c->count++;c->type[i]=e->type;c->id[i]=0;c->value[i]=0;
    if(e->type==CLAP_EVENT_PARAM_VALUE){const clap_event_param_value_t*v=(const void*)e;c->id[i]=v->param_id;c->value[i]=v->value;}
    else if(e->type==CLAP_EVENT_PARAM_GESTURE_BEGIN||e->type==CLAP_EVENT_PARAM_GESTURE_END){const clap_event_param_gesture_t*g=(const void*)e;c->id[i]=g->param_id;}
    return true;
}
static int send_click(Display*d,Window w,int x,int y){
    XEvent e;memset(&e,0,sizeof e);e.xbutton.display=d;e.xbutton.window=w;e.xbutton.root=DefaultRootWindow(d);e.xbutton.x=x;e.xbutton.y=y;e.xbutton.x_root=x;e.xbutton.y_root=y;e.xbutton.button=Button1;e.xbutton.same_screen=True;
    e.xbutton.type=ButtonPress;int a=XSendEvent(d,w,False,ButtonPressMask,&e);e.xbutton.type=ButtonRelease;int b=XSendEvent(d,w,False,ButtonReleaseMask,&e);XFlush(d);return a&&b;
}

int main(int argc,char**argv){
    if(argc!=2){fprintf(stderr,"usage: %s OmegaFet76.clap\n",argv[0]);return 64;}
    void*lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);if(!lib){fprintf(stderr,"dlopen: %s\n",dlerror());return 1;}
    const clap_plugin_entry_t*entry=(const void*)dlsym(lib,"clap_entry");if(!entry||!entry->init(argv[1]))return 2;
    const clap_plugin_factory_t*f=entry->get_factory(CLAP_PLUGIN_FACTORY_ID);if(!f||f->get_plugin_count(f)!=1)return 3;
    const clap_plugin_descriptor_t*d=f->get_plugin_descriptor(f,0);if(!d)return 4;printf("plugin=%s id=%s\n",d->name,d->id);
    clap_host_t host={CLAP_VERSION_INIT,NULL,"Omega Probe","Omega Native Plugins","","0.1.0",host_ext,host_noop,host_noop,host_noop};
    const clap_plugin_t*p=f->create_plugin(f,&host,d->id);if(!p||!p->init(p))return 5;
    const clap_plugin_params_t*params=p->get_extension(p,CLAP_EXT_PARAMS);const clap_plugin_state_t*state=p->get_extension(p,CLAP_EXT_STATE);
    const clap_plugin_audio_ports_t*ports=p->get_extension(p,CLAP_EXT_AUDIO_PORTS);const clap_plugin_gui_t*gui=p->get_extension(p,CLAP_EXT_GUI);
    if(!params||!state||!ports||!gui||params->count(p)!=7||ports->count(p,true)!=1||ports->count(p,false)!=1)return 6;
    if(!p->activate(p,48000.0,1,512)||!p->start_processing(p))return 7;

    enum{N=256};float il[N],ir[N],ol[N],or_[N],al[N],ar[N];for(int i=0;i<N;i++){il[i]=.92f*sinf((float)i*.09f);ir[i]=.88f*sinf((float)i*.091f);ol[i]=or_[i]=al[i]=ar[i]=0;}
    float*ic[2]={il,ir},*oc[2]={ol,or_};clap_audio_buffer_t ib={ic,NULL,2,0,0},ob={oc,NULL,2,0,0};
    clap_process_t proc={0,N,NULL,&ib,&ob,1,1,NULL,NULL};if(p->process(p,&proc)!=CLAP_PROCESS_CONTINUE)return 8;
    double sum=0;for(int i=0;i<N;i++){if(!isfinite(ol[i])||!isfinite(or_[i]))return 9;sum+=fabs(ol[i])+fabs(or_[i]);}if(sum<=1)return 10;printf("audio_checksum=%.6f\n",sum);
    clap_param_info_t info;memset(&info,0,sizeof info);if(!params->get_info(p,0,&info))return 11;
    clap_event_param_value_t pe=param_event(info.id,N/2,info.max_value);in_ctx_t ictx={&pe.header};clap_input_events_t events=in_list(&ictx);float*ac[2]={al,ar};clap_audio_buffer_t ab={ac,NULL,2,0,0};
    p->reset(p);proc.audio_outputs=&ab;proc.in_events=&events;if(p->process(p,&proc)!=CLAP_PROCESS_CONTINUE)return 12;
    double pre=0,post=0;for(int i=0;i<N;i++){double q=fabs(al[i]-ol[i])+fabs(ar[i]-or_[i]);if(i<N/2)pre+=q;else post+=q;}if(pre>1e-5||post<=1e-5)return 13;printf("automation_before=%.9f after=%.6f\n",pre,post);

    mem_t mem={0};clap_ostream_t os={&mem,wr};if(!state->save(p,&os)||!mem.size)return 14;clap_event_param_value_t mut=param_event(info.id,0,info.min_value);in_ctx_t mctx={&mut.header};clap_input_events_t ml=in_list(&mctx);params->flush(p,&ml,NULL);
    mem.pos=0;clap_istream_t is={&mem,rd};if(!state->load(p,&is))return 15;double restored=0;if(!params->get_value(p,info.id,&restored)||fabs(restored-info.max_value)>1e-9)return 16;printf("state_bytes=%zu restored_input=%.2f\n",mem.size,restored);

    Display*xd=XOpenDisplay(NULL);if(!xd){fprintf(stderr,"DISPLAY is required for GUI probe\n");return 17;}int screen=DefaultScreen(xd);Window parent=XCreateSimpleWindow(xd,RootWindow(xd,screen),0,0,980,430,0,0,0);XMapWindow(xd,parent);XFlush(xd);
    if(!gui->is_api_supported(p,CLAP_WINDOW_API_X11,false)||!gui->create(p,CLAP_WINDOW_API_X11,false))return 18;uint32_t w=0,h=0;if(!gui->get_size(p,&w,&h)||w!=980||h!=430)return 19;
    clap_window_t pw={.api=CLAP_WINDOW_API_X11,.x11=parent};if(!gui->set_parent(p,&pw)||!gui->show(p))return 20;nap(200);
    Window rr,pr,*ch=NULL;unsigned int n=0;if(!XQueryTree(xd,parent,&rr,&pr,&ch,&n)||n<1)return 21;Window child=ch[0];if(ch)XFree(ch);printf("gui_size=%ux%u child=0x%lx\n",w,h,(unsigned long)child);
    double before=0;if(!params->get_value(p,5,&before)||!send_click(xd,child,342+3*60+25,273))return 22;nap(100);double after=0;if(!params->get_value(p,5,&after)||fabs(after-3.0)>1e-9)return 23;
    capture_t cap={0};clap_output_events_t oe={&cap,push};params->flush(p,NULL,&oe);bool saw=false;for(uint32_t i=0;i<cap.count;i++)if(cap.type[i]==CLAP_EVENT_PARAM_VALUE&&cap.id[i]==5&&fabs(cap.value[i]-3.0)<1e-9)saw=true;
    if(!saw||atomic_load(&flush_count)<1)return 24;printf("gui_ratio_before=%.0f after=%.0f host_events=%u flush_requests=%d\n",before,after,cap.count,atomic_load(&flush_count));
    gui->hide(p);nap(30);gui->destroy(p);XDestroyWindow(xd,parent);XCloseDisplay(xd);p->stop_processing(p);p->deactivate(p);p->destroy(p);entry->deinit();dlclose(lib);puts("probe=PASS");return 0;
}
