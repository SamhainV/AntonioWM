#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static Display*d;static Window root,windows[500];static int errors;
static int xerror(Display*display,XErrorEvent*e){(void)display;++errors;fprintf(stderr,"test X error=%d resource=%lx\n",e->error_code,e->resourceid);return 0;}
static Atom atom(const char*s){return XInternAtom(d,s,False);}
static uint64_t now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000ULL+(uint64_t)t.tv_nsec;}
static void pause_ms(void){struct timespec t={0,1000000};nanosleep(&t,NULL);}
static unsigned long value(Window w,const char*s){Atom t;int f;unsigned long n,a,v=0;unsigned char*p=NULL;XGetWindowProperty(d,w,atom(s),0,1,False,AnyPropertyType,&t,&f,&n,&a,&p);if(f==32&&n&&p)v=*(unsigned long*)p&0xffffffffUL;XFree(p);return v;}
static void wait_value(Window w,const char*s,unsigned long wanted){uint64_t until=now()+10000000000ULL;while(value(w,s)!=wanted){if(now()>=until){fprintf(stderr,"timeout window=%lx property=%s wanted=%lu observed=%lu\n",w,s,wanted,value(w,s));exit(2);}pause_ms();}}
static void message(Window w,const char*s,long a,long b){XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=w;e.xclient.message_type=atom(s);e.xclient.format=32;e.xclient.data.l[0]=a;e.xclient.data.l[1]=b;XSendEvent(d,root,False,SubstructureRedirectMask|SubstructureNotifyMask,&e);XFlush(d);}
static unsigned long list(const char*s,Window*out){Atom t;int f;unsigned long n,a;unsigned char*p=NULL;XGetWindowProperty(d,root,atom(s),0,1024,False,XA_WINDOW,&t,&f,&n,&a,&p);if(p&&out)memcpy(out,p,n*sizeof(Window));XFree(p);return n;}
static void verify(int n){Window order[500],frames[500],expected[500],r,p,*children=NULL;unsigned int count=0;assert(list("_NET_CLIENT_LIST",order)==(unsigned long)n&&!memcmp(order,windows,(size_t)n*sizeof(Window)));
 for(int i=0;i<n;++i){Window*unused=NULL;unsigned int nc;assert(XQueryTree(d,windows[i],&r,&frames[i],&unused,&nc));XFree(unused);}
 assert(XQueryTree(d,root,&r,&p,&children,&count));size_t used=0;for(unsigned int j=0;j<count;++j)for(int i=0;i<n;++i)if(children[j]==frames[i])expected[used++]=windows[i];XFree(children);assert(used==(size_t)n);assert(list("_NET_CLIENT_LIST_STACKING",order)==used&&!memcmp(order,expected,used*sizeof(Window)));}
int main(void){d=XOpenDisplay(NULL);assert(d);XSetErrorHandler(xerror);root=DefaultRootWindow(d);int n=500;for(int i=0;i<n;++i){windows[i]=XCreateSimpleWindow(d,root,40+i%10*8,40+i%10*8,160,100,0,0,0x3456ab);XStoreName(d,windows[i],"Desktop EWMH validation");if(i==7)XSetTransientForHint(d,windows[i],windows[0]);XMapWindow(d,windows[i]);}XFlush(d);uint64_t until=now()+120000000000ULL;while(list("_NET_CLIENT_LIST",NULL)!=(unsigned long)n){assert(now()<until);pause_ms();}
 puts("STEP activation");fflush(stdout);message(windows[30],"_NET_ACTIVE_WINDOW",2,0);wait_value(root,"_NET_ACTIVE_WINDOW",windows[30]);verify(n);
 Window before[500],after[500];assert(list("_NET_CLIENT_LIST_STACKING",before)==(unsigned long)n);message(root,"_NET_CURRENT_DESKTOP",2,0);wait_value(root,"_NET_CURRENT_DESKTOP",2);message(root,"_NET_CURRENT_DESKTOP",0,0);wait_value(root,"_NET_CURRENT_DESKTOP",0);verify(n);assert(list("_NET_CLIENT_LIST_STACKING",after)==(unsigned long)n&&!memcmp(before,after,(size_t)n*sizeof(Window)));
 puts("STEP minimize/sticky/desktop");fflush(stdout);message(windows[5],"WM_CHANGE_STATE",IconicState,0);wait_value(windows[5],"WM_STATE",IconicState);message(windows[6],"_NET_WM_DESKTOP",-1,0);wait_value(windows[6],"_NET_WM_DESKTOP",0xffffffffUL);message(windows[8],"_NET_WM_DESKTOP",1,0);wait_value(windows[8],"_NET_WM_DESKTOP",1);
 for(int i=0;i<8;++i){message(root,"_NET_CURRENT_DESKTOP",i%2,0);wait_value(root,"_NET_CURRENT_DESKTOP",(unsigned long)(i%2));verify(n);assert(value(windows[5],"WM_STATE")==IconicState);XWindowAttributes a;assert(XGetWindowAttributes(d,windows[6],&a)&&a.map_state==IsViewable);}
 for(int i=0;i<n;++i){XDestroyWindow(d,windows[i]);}
 XFlush(d);until=now()+120000000000ULL;while(list("_NET_CLIENT_LIST",NULL)!=0){assert(now()<until);pause_ms();}XSync(d,False);assert(errors==0);XCloseDisplay(d);puts("PASS EWMH mapping order/actual stacking including unmapped frames; 500-window desktops, sticky, minimized, transient and destruction");return 0;}
