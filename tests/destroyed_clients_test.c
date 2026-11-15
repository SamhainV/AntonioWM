#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dlfcn.h>
#include <xcb/xcb.h>
static Display *d;
static Window root;
static long long max_roundtrip_us;
static Atom atom(const char *name) { return XInternAtom(d,name,False); }
static void pause_ms(long ms)
{
    struct timespec t={ms/1000,ms%1000*1000000},before,after;
    clock_gettime(CLOCK_MONOTONIC,&before);XSync(d,False);clock_gettime(CLOCK_MONOTONIC,&after);
    long long us=(after.tv_sec-before.tv_sec)*1000000LL+(after.tv_nsec-before.tv_nsec)/1000;
    if(us>max_roundtrip_us)max_roundtrip_us=us;
    nanosleep(&t,NULL);
}
static unsigned long value(Window w,const char *name)
{
    Atom type;int format;unsigned long n,after,result=0;unsigned char *data=NULL;
    XGetWindowProperty(d,w,atom(name),0,1,False,AnyPropertyType,&type,&format,&n,&after,&data);
    if(format==32 && n && data)result=*(unsigned long *)data;
    XFree(data);return result;
}
static void wait_active(Window w)
{
    for(int i=0;i<200;i++){if(value(root,"_NET_ACTIVE_WINDOW")==w)return;pause_ms(10);}
    fprintf(stderr,"active expected=%lx actual=%lx\n",w,value(root,"_NET_ACTIVE_WINDOW"));abort();
}
static Window create(Window parent)
{
    Window w=XCreateSimpleWindow(d,root,70,70,280,160,0,0,0x3456ab);
    XStoreName(d,w,"Temporary destruction regression");
    if(parent)XSetTransientForHint(d,w,parent);
    XMapWindow(d,w);return w;
}
static void activate(Window w)
{
    XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=w;e.xclient.format=32;
    e.xclient.message_type=atom("_NET_ACTIVE_WINDOW");e.xclient.data.l[0]=2;
    XSendEvent(d,root,False,SubstructureRedirectMask|SubstructureNotifyMask,&e);pause_ms(50);
}
static void key(KeySym s,Bool down)
{
    XTestFakeKeyEvent(d,XKeysymToKeycode(d,s),down,CurrentTime);pause_ms(40);
}
static void batch(int variant)
{
    Window windows[30],anchor=None;
    for(int i=0;i<30;i++)windows[i]=create(i && variant==3?windows[0]:None);
    pause_ms(300);activate(windows[29]);wait_active(windows[29]);
    if(variant==1){anchor=create(None);pause_ms(150);activate(windows[29]);}
    if(variant==2){key(XK_Alt_L,True);key(XK_Tab,True);key(XK_Tab,False);}
    XGrabServer(d);
    for(int step=0;step<30;step++){
        int i=variant==0?step:29-step;
        /* Obsolete properties queued ahead of DestroyNotify are deliberate. */
        if(variant==3){XStoreName(d,windows[i],"Obsolete property before destruction");}
        XDestroyWindow(d,windows[i]);
    }
    XSync(d,False);XUngrabServer(d);pause_ms(300);
    if(variant==2){key(XK_Alt_L,False);pause_ms(100);}
    wait_active(anchor);
    if(anchor){assert(value(anchor,"WM_STATE")==NormalState);XDestroyWindow(d,anchor);pause_ms(150);}
    printf("PASS batch=30 variant=%d active/focus recovery\n",variant);fflush(stdout);
}
typedef struct { Atom type; unsigned int count; } ResourceType;
static void resources(unsigned long *count,unsigned long *bytes)
{
    static void *library;
    if(!library)library=dlopen(getenv("AWM_XRES_LIBRARY")?getenv("AWM_XRES_LIBRARY"):"libXRes.so.1",RTLD_NOW);
    assert(library);
    int (*query)(Display *,XID,int *,ResourceType **);
    int (*pixmaps)(Display *,XID,unsigned long *);
    void *symbol=dlsym(library,"XResQueryClientResources");memcpy(&query,&symbol,sizeof(query));
    symbol=dlsym(library,"XResQueryClientPixmapBytes");memcpy(&pixmaps,&symbol,sizeof(pixmaps));
    assert(query && pixmaps);
    int n;ResourceType *types=NULL;XID owner=value(root,"_NET_SUPPORTING_WM_CHECK");
    assert(query(d,owner,&n,&types));*count=0;
    for(int i=0;i<n;i++)*count+=types[i].count;
    XFree(types);assert(pixmaps(d,owner,bytes));
    /* Xlib retains extension callbacks until XCloseDisplay. */
}

static void early_death(void)
{
    XGrabServer(d);
    for(int i=0;i<30;i++){
        Window w=create(None);
        XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=w;
        e.xclient.message_type=atom("_NET_REQUEST_FRAME_EXTENTS");e.xclient.format=32;
        XSendEvent(d,root,False,SubstructureRedirectMask|SubstructureNotifyMask,&e);
        XDestroyWindow(d,w);
    }
    XSync(d,False);XUngrabServer(d);pause_ms(200);wait_active(None);
    puts("PASS destroyed before MapRequest/frame-extents dispatch");
}

static void xid_lifetimes(void)
{
    int screen_number;
    xcb_connection_t *connection=xcb_connect(NULL,&screen_number);
    assert(connection && !xcb_connection_has_error(connection));
    xcb_screen_iterator_t screens=xcb_setup_roots_iterator(xcb_get_setup(connection));
    while(screen_number-->0)xcb_screen_next(&screens);
    xcb_window_t w=xcb_generate_id(connection);
    uint32_t background=0x3456ab;
    xcb_create_window(connection,XCB_COPY_FROM_PARENT,w,screens.data->root,80,80,280,160,
                      0,XCB_WINDOW_CLASS_INPUT_OUTPUT,screens.data->root_visual,XCB_CW_BACK_PIXEL,&background);
    xcb_map_window(connection,w);xcb_flush(connection);pause_ms(150);wait_active(w);
    /* A synthetic notification is not proof of server-side destruction. */
    XEvent fake={0};fake.xdestroywindow.type=DestroyNotify;
    fake.xdestroywindow.event=root;fake.xdestroywindow.window=w;
    XSendEvent(d,root,False,SubstructureNotifyMask,&fake);pause_ms(150);
    assert(value(w,"WM_STATE")==NormalState);wait_active(w);
    xcb_grab_server(connection);
    xcb_destroy_window(connection,w);
    xcb_create_window(connection,XCB_COPY_FROM_PARENT,w,screens.data->root,80,80,420,180,
                      0,XCB_WINDOW_CLASS_INPUT_OUTPUT,screens.data->root_visual,XCB_CW_BACK_PIXEL,&background);
    xcb_map_window(connection,w);xcb_ungrab_server(connection);xcb_flush(connection);
    pause_ms(200);wait_active(w);
    assert(value(w,"WM_STATE")==NormalState);
    XWindowAttributes attributes;assert(XGetWindowAttributes(d,w,&attributes));
    assert(attributes.width==420 && attributes.height==180);
    xcb_destroy_window(connection,w);xcb_flush(connection);pause_ms(150);wait_active(None);
    xcb_disconnect(connection);
    puts("PASS synthetic DestroyNotify ignored; immediate XID reuse maps the new lifetime");
}

static void close_connection(void)
{
    int screen_number;
    xcb_connection_t *connection=xcb_connect(NULL,&screen_number);
    assert(connection && !xcb_connection_has_error(connection));
    xcb_screen_iterator_t screens=xcb_setup_roots_iterator(xcb_get_setup(connection));
    while(screen_number-->0)xcb_screen_next(&screens);
    xcb_window_t windows[3];
    for(int i=0;i<3;i++){
        windows[i]=xcb_generate_id(connection);
        xcb_create_window(connection,XCB_COPY_FROM_PARENT,windows[i],screens.data->root,
                          80,80,280,160,0,XCB_WINDOW_CLASS_INPUT_OUTPUT,screens.data->root_visual,0,NULL);
        xcb_map_window(connection,windows[i]);
    }
    xcb_flush(connection);pause_ms(150);wait_active(windows[2]);
    XEvent close={0};close.xclient.type=ClientMessage;close.xclient.window=windows[2];
    close.xclient.message_type=atom("_NET_CLOSE_WINDOW");close.xclient.format=32;
    XSendEvent(d,root,False,SubstructureRedirectMask|SubstructureNotifyMask,&close);
    pause_ms(200);wait_active(None);xcb_disconnect(connection);
    puts("PASS WM XKillClient fallback retires every window of the connection");
}

static void withdrawal(void)
{
    Window w=create(None);pause_ms(150);activate(w);
    XUnmapWindow(d,w);pause_ms(150);
    XWindowAttributes attributes;Window r,parent,*children=NULL;unsigned int n;
    assert(XGetWindowAttributes(d,w,&attributes));
    assert(XQueryTree(d,w,&r,&parent,&children,&n));XFree(children);
    assert(parent==root && value(w,"WM_STATE")==0);
    XMapWindow(d,w);pause_ms(150);activate(w);
    assert(value(w,"WM_STATE")==NormalState);wait_active(w);
    XDestroyWindow(d,w);pause_ms(150);wait_active(None);
    puts("PASS live withdrawal/remap remains distinct from destruction");
}

/* Independent client requests race naturally against the WM's round trips. */
static void churn(void)
{
    for(int i=0;i<60;i++){
        Window w=create(None);pause_ms(10);
        XStoreName(d,w,"Racing property mutation");
        XWMHints hints={0};hints.flags=InputHint;hints.input=True;
        XSetWMHints(d,w,&hints);XFlush(d);
        if(i%2==0){XUnmapWindow(d,w);XFlush(d);}
        XDestroyWindow(d,w);XFlush(d);
    }
    pause_ms(250);wait_active(None);puts("PASS asynchronous property/unmap/destroy churn");
}

int main(int argc,char **argv)
{
    d=XOpenDisplay(NULL);assert(d);root=DefaultRootWindow(d);
    int cycles=argc>1?atoi(argv[1]):1;
    int only=argc>2?atoi(argv[2]):-1;
    unsigned long before=0,after=0,before_bytes=0,after_bytes=0;
    for(int i=0;i<cycles;i++){
        for(int variant=0;variant<5;variant++)if(only<0 || only==variant)batch(variant);
        if(only<0){early_death();churn();withdrawal();xid_lifetimes();close_connection();}
        if(only<0 && i==0)resources(&before,&before_bytes);
    }
    if(only<0){
        resources(&after,&after_bytes);
        printf("XRes destruction warm=%lu/%lu bytes after=%lu/%lu bytes\n",before,before_bytes,after,after_bytes);
        assert(after<=before+2 && after_bytes<=before_bytes+4096);
    }
    printf("Max observed X11 roundtrip=%lld us\n",max_roundtrip_us);
    assert(max_roundtrip_us<2000000LL);
    XCloseDisplay(d);return 0;
}
