#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <assert.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>
static Display *d;static Window root;static FILE *output;
static volatile sig_atomic_t stopped;
static uint64_t ns(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000U+t.tv_nsec;}
static void stop(int sig){(void)sig;stopped=1;}
static void delay(long us){struct timespec t={us/1000000,us%1000000*1000};nanosleep(&t,NULL);}
static Atom atom(const char *s){return XInternAtom(d,s,False);}
static unsigned long value(Window w,const char *name){Atom type;int format;unsigned long n,after,v=0;unsigned char *p=NULL;XGetWindowProperty(d,w,atom(name),0,1,False,AnyPropertyType,&type,&format,&n,&after,&p);if(format==32&&n&&p)v=*(unsigned long*)p;XFree(p);return v;}
static void sample(const char *kind,uint64_t start){fprintf(output,"%s,%llu,%llu\n",kind,(unsigned long long)start,(unsigned long long)(ns()-start));}
static void key(KeySym s,Bool down){XTestFakeKeyEvent(d,XKeysymToKeycode(d,s),down,CurrentTime);XFlush(d);}
static void button(Bool down,unsigned int number){XTestFakeButtonEvent(d,number,down,CurrentTime);XFlush(d);}
static void active(Window w){XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=w;e.xclient.message_type=atom("_NET_ACTIVE_WINDOW");e.xclient.format=32;e.xclient.data.l[0]=2;XSendEvent(d,root,False,SubstructureRedirectMask|SubstructureNotifyMask,&e);XFlush(d);}
static void wait_value(Window w,const char *name,unsigned long wanted){uint64_t until=ns()+5000000000ULL;while(value(w,name)!=wanted){if(ns()>=until){fprintf(stderr,"wait timeout %s wanted=%lu actual=%lu window=0x%lx\n",name,wanted,value(w,name),w);abort();}delay(100);}}
static XWindowAttributes geometry(Window w){XWindowAttributes a;Window child;assert(XGetWindowAttributes(d,w,&a));XTranslateCoordinates(d,w,root,0,0,&a.x,&a.y,&child);return a;}
static Window named(const char *name){Window r,p,*children=NULL,result=None;unsigned int n;XQueryTree(d,root,&r,&p,&children,&n);for(unsigned int i=0;i<n;i++){char *s=NULL;if(XFetchName(d,children[i],&s)&&s){if(!strcmp(name,s))result=children[i];XFree(s);}}XFree(children);return result;}
static void wait_mapped(Window *window,bool wanted){uint64_t until=ns()+5000000000ULL;for(;;){if(*window==None)*window=named("AntonioWM Alt-Tab");XWindowAttributes a;bool mapped=*window!=None&&XGetWindowAttributes(d,*window,&a)&&a.map_state==IsViewable;if(mapped==wanted)return;assert(ns()<until);delay(100);}}
static void drag(Window w,bool resize){const char *configured=getenv("LATENCY_POINTER_STEP");int step=configured?atoi(configured):4;assert(step>=1&&step<=4);active(w);wait_value(root,"_NET_ACTIVE_WINDOW",w);XWindowAttributes a=geometry(w);int px=a.x+a.width-20,py=a.y+a.height-20;XTestFakeMotionEvent(d,-1,px,py,CurrentTime);key(XK_Alt_L,True);button(True,resize?3U:1U);XSync(d,False);delay(2000);for(int i=1;i<=120;i++){uint64_t t=ns();XTestFakeMotionEvent(d,-1,px+step*i,py+(resize?step*i:0),CurrentTime);XFlush(d);uint64_t until=ns()+5000000000ULL;for(;;){XWindowAttributes b=geometry(w);if(resize?(b.width==a.width+step*i&&b.height==a.height+step*i):(b.x==a.x+step*i))break;if(ns()>=until){Window rr,cc;int rx,ry,wx,wy;unsigned int mask;XQueryPointer(d,root,&rr,&cc,&rx,&ry,&wx,&wy,&mask);fprintf(stderr,"pointer actual=%d,%d requested=%d,%d mask=0x%x\n",rx,ry,px+step*i,py+(resize?step*i:0),mask);fprintf(stderr,"drag timeout resize=%d step=%d start=%d,%d %dx%d actual=%d,%d %dx%d\n",resize,i,a.x,a.y,a.width,a.height,b.x,b.y,b.width,b.height);abort();}delay(100);}sample(resize?"resize":"move",t);}button(False,resize?3U:1U);key(XK_Alt_L,False);XSync(d,False);delay(2000);}
int main(int argc,char **argv){assert(argc>=3);d=XOpenDisplay(NULL);assert(d);root=DefaultRootWindow(d);output=fopen(argv[2],"w");assert(output);setvbuf(output,NULL,_IOLBF,0);signal(SIGTERM,stop);signal(SIGINT,stop);
    if(!strcmp(argv[1],"probe")){while(!stopped){uint64_t t=ns();XNoOp(d);XSync(d,False);sample("heartbeat",t);delay(1000);}fclose(output);XCloseDisplay(d);return 0;}
    int n=atoi(argv[1]);assert(n>=2&&n<=120);bool large=argc>3&&!strcmp(argv[3],"large");Window windows[120];
    for(int i=0;i<n;i++){windows[i]=XCreateSimpleWindow(d,root,large?20:80+(i%4)*30,large?20:80+(i%4)*30,large?1000:240,large?700:180,0,0,0x3456ab);XSelectInput(d,windows[i],KeyPressMask|KeyReleaseMask);XStoreName(d,windows[i],"Latency fixture");unsigned long icon[1026];icon[0]=icon[1]=32;for(int j=2;j<1026;j++)icon[j]=i?0xff6799abUL:0xff13f76cUL;XChangeProperty(d,windows[i],atom("_NET_WM_ICON"),XA_CARDINAL,32,PropModeReplace,(unsigned char*)icon,1026);XMapWindow(d,windows[i]);}
    XSync(d,False);for(int i=0;i<n;i++)wait_value(windows[i],"WM_STATE",NormalState);active(windows[0]);wait_value(root,"_NET_ACTIVE_WINDOW",windows[0]);delay(100000);
    pid_t worker=-1;if(argc>3&&!strcmp(argv[3],"stress")){worker=fork();assert(worker>=0);if(!worker){close(ConnectionNumber(d));d=XOpenDisplay(NULL);assert(d);signal(SIGTERM,stop);for(unsigned int k=0;!stopped;k++){char title[80];snprintf(title,sizeof(title),"Title stress %u",k);XStoreName(d,windows[1+k%(unsigned int)(n-1)],title);XFlush(d);delay(10000);}XCloseDisplay(d);_exit(0);}}
    for(int i=0;i<200;i++){uint64_t t=ns();key(XK_F6,True);key(XK_F6,False);XEvent event;uint64_t until=ns()+5000000000ULL;while(!XCheckTypedWindowEvent(d,windows[0],KeyPress,&event)){assert(ns()<until);delay(100);}assert(event.xkey.keycode==XKeysymToKeycode(d,XK_F6));sample("keyboard",t);}
    if(!large){drag(windows[0],false);drag(windows[0],true);}
    Window selector=None;for(int i=0;i<101;i++){uint64_t t=ns();key(XK_Alt_L,True);key(XK_Tab,True);key(XK_Tab,False);wait_mapped(&selector,true);
        uint64_t until=ns()+5000000000ULL;
        for(;;){XImage *pixel=XGetImage(d,selector,120,100,1,1,AllPlanes,ZPixmap);assert(pixel);unsigned long color=XGetPixel(pixel,0,0);XDestroyImage(pixel);if(color==0x3456abUL)break;assert(ns()<until);delay(100);}
        if(i)sample("alt_tab",t);
        key(XK_Escape,True);key(XK_Escape,False);wait_mapped(&selector,false);key(XK_Alt_L,False);wait_value(root,"_NET_ACTIVE_WINDOW",windows[0]);delay(2000);}
    Window panel=named("AntonioWM Panel");assert(panel);XWindowAttributes a=geometry(panel);XImage *im=XGetImage(d,panel,0,0,(unsigned)a.width,(unsigned)a.height,AllPlanes,ZPixmap);assert(im);int icon_x=-1;for(int x=0;x<a.width;x++)if(XGetPixel(im,x,a.height/2)==0x13f76cUL){icon_x=x;break;}if(icon_x<0){
        active(windows[1]);wait_value(root,"_NET_ACTIVE_WINDOW",windows[1]);delay(10000);
        XImage *other=XGetImage(d,panel,0,0,(unsigned)a.width,(unsigned)a.height,AllPlanes,ZPixmap);assert(other);
        for(int x=0;x<a.width;x++)if(XGetPixel(im,x,a.height/2)!=XGetPixel(other,x,a.height/2)){icon_x=x;break;}
        XDestroyImage(other);active(windows[0]);wait_value(root,"_NET_ACTIVE_WINDOW",windows[0]);delay(10000);
    }
    XDestroyImage(im);assert(icon_x>=0);XTestFakeMotionEvent(d,-1,a.x+icon_x+5,a.y+a.height/2,CurrentTime);XSync(d,False);
    for(int i=0;i<100;i++){uint64_t t=ns();button(True,1);button(False,1);wait_value(windows[0],"WM_STATE",IconicState);sample("taskbar_minimize",t);t=ns();button(True,1);button(False,1);wait_value(windows[0],"WM_STATE",NormalState);wait_value(root,"_NET_ACTIVE_WINDOW",windows[0]);sample("taskbar_restore",t);}
    if(worker>0){kill(worker,SIGTERM);waitpid(worker,NULL,0);}for(int i=0;i<n;i++)XDestroyWindow(d,windows[i]);XSync(d,False);delay(100000);fclose(output);XCloseDisplay(d);return 0;}
