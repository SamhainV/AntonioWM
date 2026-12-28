#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static Display *d; static Window root; static FILE *out;
static uint64_t now(void) { struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000U+(uint64_t)t.tv_nsec; }
static void pause_ms(long ms) {struct timespec t={ms/1000,(ms%1000)*1000000};nanosleep(&t,NULL);}
static Atom atom(const char *s) {return XInternAtom(d,s,False);}
static unsigned long value(Window w,const char *s) {Atom type;int f;unsigned long n,a,v=0;unsigned char *p=NULL;XGetWindowProperty(d,w,atom(s),0,1,False,AnyPropertyType,&type,&f,&n,&a,&p);if(f==32&&n&&p)v=*(unsigned long*)p;XFree(p);return v;}
static unsigned long clients(void) {Atom type;int f;unsigned long n,a;unsigned char *p=NULL;XGetWindowProperty(d,root,atom("_NET_CLIENT_LIST"),0,1024,False,XA_WINDOW,&type,&f,&n,&a,&p);XFree(p);return n;}
static void wait_count(unsigned long expected) {uint64_t deadline=now()+120000000000ULL;while(clients()!=expected){assert(now()<deadline);pause_ms(1);}}
static void message(Window w,const char *name,long a,long b,long c) {XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=w;e.xclient.format=32;e.xclient.message_type=atom(name);e.xclient.data.l[0]=a;e.xclient.data.l[1]=b;e.xclient.data.l[2]=c;XSendEvent(d,root,False,SubstructureRedirectMask|SubstructureNotifyMask,&e);XFlush(d);}
/* The outer worker deadline also bounds synchronous Xlib calls. Keep the
 * response budget unchanged and retain the failing predicate as evidence. */
static void wait_value(Window w,const char *name,unsigned long wanted)
{
 uint64_t start=now(),until=start+10000000000ULL;
 unsigned long observed;unsigned long polls=0;
 while((observed=value(w,name))!=wanted){
  ++polls;
  uint64_t elapsed=now();
  if(elapsed>=until){
   fprintf(stderr,"wait_value timeout: window=0x%lx property=%s wanted=%lu observed=%lu elapsed_ns=%llu budget_ns=10000000000 polls=%lu\n",w,name,wanted,observed,(unsigned long long)(elapsed-start),polls);
   fflush(stderr);exit(2);
  }
  pause_ms(1);
 }
}
static void sample(const char *kind,uint64_t start) {fprintf(out,"%s,%llu,%llu\n",kind,(unsigned long long)start,(unsigned long long)(now()-start));fflush(out);}
int main(int argc,char **argv)
{
 assert(argc==4);int n=atoi(argv[1]);unsigned int seed=(unsigned int)strtoul(argv[3],NULL,10);assert(n>=2&&n<=500);
 d=XOpenDisplay(NULL);assert(d);root=DefaultRootWindow(d);out=fopen(argv[2],"w");assert(out);Window windows[500];
 uint64_t start=now();
 for(int i=0;i<n;++i){windows[i]=XCreateSimpleWindow(d,root,30+(i%10)*8,30+(i%10)*8,100,80,0,0,0x3456ab);XStoreName(d,windows[i],"Isolated scale/soak fixture");XMapWindow(d,windows[i]);}
 XFlush(d);wait_count((unsigned long)n);sample("map_batch",start);
 for(int i=0;i<50;++i){seed=seed*1664525U+1013904223U;Window w=windows[seed%(unsigned int)n];start=now();message(w,"_NET_ACTIVE_WINDOW",2,0,0);wait_value(root,"_NET_ACTIVE_WINDOW",w);sample("activate",start);}
 for(int i=0;i<10;++i){Window w=windows[i%n];start=now();message(w,"WM_CHANGE_STATE",IconicState,0,0);wait_value(w,"WM_STATE",IconicState);sample("minimize",start);start=now();message(w,"_NET_ACTIVE_WINDOW",2,0,0);wait_value(w,"WM_STATE",NormalState);sample("restore",start);}
 for(int i=0;i<8;++i){start=now();message(root,"_NET_CURRENT_DESKTOP",i%4,0,0);wait_value(root,"_NET_CURRENT_DESKTOP",(unsigned long)(i%4));sample("desktop",start);}
 message(root,"_NET_CURRENT_DESKTOP",0,0,0);wait_value(root,"_NET_CURRENT_DESKTOP",0);
 /* Exercise selector lifecycle and full-screen messages, then title floods. */
 XTestFakeKeyEvent(d,XKeysymToKeycode(d,XK_Alt_L),True,CurrentTime);XTestFakeKeyEvent(d,XKeysymToKeycode(d,XK_Tab),True,CurrentTime);XTestFakeKeyEvent(d,XKeysymToKeycode(d,XK_Tab),False,CurrentTime);XFlush(d);pause_ms(20);
 XTestFakeKeyEvent(d,XKeysymToKeycode(d,XK_Escape),True,CurrentTime);XTestFakeKeyEvent(d,XKeysymToKeycode(d,XK_Escape),False,CurrentTime);XTestFakeKeyEvent(d,XKeysymToKeycode(d,XK_Alt_L),False,CurrentTime);XSync(d,False);
 for(int i=0;i<100;++i)XStoreName(d,windows[i%n],"Controlled property churn");
 message(windows[0],"_NET_WM_STATE",1,(long)atom("_NET_WM_STATE_FULLSCREEN"),0);XSync(d,False);message(windows[0],"_NET_WM_STATE",0,(long)atom("_NET_WM_STATE_FULLSCREEN"),0);
 start=now();for(int i=0;i<n;++i)XDestroyWindow(d,windows[i]);XFlush(d);wait_count(0);sample("destroy_batch",start);
 XCloseDisplay(d);fclose(out);puts("PASS scale/soak batch, focus/state/desktop and clean retirement");return 0;
}
