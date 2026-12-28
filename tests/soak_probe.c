#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <assert.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
static Display *d;static Window root;
static uint64_t now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000U+(uint64_t)t.tv_nsec;}
static void pause_ms(void){struct timespec t={0,1000000};nanosleep(&t,NULL);}
static Atom atom(const char*s){return XInternAtom(d,s,False);}
static unsigned long value(Window w,const char*s){Atom t;int f;unsigned long n,a,v=0;unsigned char*p=NULL;XGetWindowProperty(d,w,atom(s),0,1,False,AnyPropertyType,&t,&f,&n,&a,&p);if(f==32&&n&&p)v=*(unsigned long*)p;XFree(p);return v;}
static void wait_value(Window w,const char*s,unsigned long wanted){uint64_t until=now()+3000000000ULL;while(value(w,s)!=wanted){assert(now()<until);pause_ms();}}
typedef struct{Atom type;unsigned int count;}ResourceType;
int main(int argc,char **argv)
{
 setvbuf(stdout,NULL,_IOLBF,0);d=XOpenDisplay(NULL);assert(d);root=DefaultRootWindow(d);uint64_t start=now();XNoOp(d);XSync(d,False);printf("server_ns=%llu\n",(unsigned long long)(now()-start));
 if(argc>1&&!strcmp(argv[1],"server")){XCloseDisplay(d);return 0;}
 unsigned long resources=0,bytes=0;int n;ResourceType *types=NULL;void*lib=dlopen("libXRes.so.1",RTLD_NOW);assert(lib);int(*query)(Display*,XID,int*,ResourceType**);int(*pixmaps)(Display*,XID,unsigned long*);void*symbol=dlsym(lib,"XResQueryClientResources");memcpy(&query,&symbol,sizeof(query));symbol=dlsym(lib,"XResQueryClientPixmapBytes");memcpy(&pixmaps,&symbol,sizeof(pixmaps));assert(query&&pixmaps);XID owner=value(root,"_NET_SUPPORTING_WM_CHECK");assert(owner&&query(d,owner,&n,&types));for(int i=0;i<n;++i)resources+=types[i].count;XFree(types);assert(pixmaps(d,owner,&bytes));printf("xresources=%lu\npixmap_bytes=%lu\n",resources,bytes);
 Window w=XCreateSimpleWindow(d,root,100,100,120,100,0,0,0);XSelectInput(d,w,KeyPressMask|ButtonPressMask);start=now();XMapWindow(d,w);XFlush(d);wait_value(w,"WM_STATE",NormalState);printf("wm_map_ns=%llu\n",(unsigned long long)(now()-start));
 XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=w;e.xclient.message_type=atom("_NET_ACTIVE_WINDOW");e.xclient.format=32;e.xclient.data.l[0]=2;XSendEvent(d,root,False,SubstructureRedirectMask|SubstructureNotifyMask,&e);XFlush(d);wait_value(root,"_NET_ACTIVE_WINDOW",w);
 start=now();XTestFakeKeyEvent(d,XKeysymToKeycode(d,XK_F6),True,CurrentTime);XTestFakeKeyEvent(d,XKeysymToKeycode(d,XK_F6),False,CurrentTime);XFlush(d);uint64_t until=now()+3000000000ULL;while(!XCheckTypedWindowEvent(d,w,KeyPress,&e)){assert(now()<until);pause_ms();}printf("keyboard_ns=%llu\n",(unsigned long long)(now()-start));
 Window child;int x,y;XTranslateCoordinates(d,w,root,20,20,&x,&y,&child);XTestFakeMotionEvent(d,-1,x,y,CurrentTime);XSync(d,False);start=now();XTestFakeButtonEvent(d,1,True,CurrentTime);XTestFakeButtonEvent(d,1,False,CurrentTime);XFlush(d);until=now()+3000000000ULL;while(!XCheckTypedWindowEvent(d,w,ButtonPress,&e)){assert(now()<until);pause_ms();}printf("mouse_ns=%llu\n",(unsigned long long)(now()-start));XDestroyWindow(d,w);XSync(d,False);XCloseDisplay(d);dlclose(lib);return 0;
}
