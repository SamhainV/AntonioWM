/* Test-only Linux/x86-64 CPU sampler and Xlib request counters. No X requests
 * are added. Never use instrumented timings as benchmark timings. */
#define _GNU_SOURCE
#include <X11/Xlib.h>
#include <dlfcn.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#define LIMIT 200000U
static struct { uint64_t ns; uintptr_t pc; } samples[LIMIT];
static volatile sig_atomic_t used;
static const char *path;
static int time_requests;
static struct sigaction previous;
static struct itimerval previous_timer;
static uint64_t clock_ns(clockid_t id) { struct timespec t;clock_gettime(id,&t);return (uint64_t)t.tv_sec*1000000000ULL+(uint64_t)t.tv_nsec; }
static void sample(int sig,siginfo_t *info,void *context)
{
 (void)sig;(void)info;
 unsigned int i=(unsigned int)used;
 if(i<LIMIT){samples[i].ns=clock_ns(CLOCK_MONOTONIC);samples[i].pc=(uintptr_t)((ucontext_t*)context)->uc_mcontext.gregs[REG_RIP];used=(sig_atomic_t)(i+1U);}
}
typedef struct { const char *name; uint64_t calls,wall_ns,cpu_ns; } Metric;
static Metric metrics[]={{"XSync",0,0,0},{"XQueryTree",0,0,0},{"XGetWindowProperty",0,0,0},{"XGetWindowAttributes",0,0,0},{"XGetInputFocus",0,0,0},{"XInternAtom",0,0,0},{"XChangeProperty",0,0,0},{"XRestackWindows",0,0,0},{"XSetInputFocus",0,0,0},{"XGrabServer",0,0,0},{"XUngrabServer",0,0,0}};
static void resolve(void *where,const char *name,size_t n){void *p=dlsym(RTLD_NEXT,name);if(!p)abort();memcpy(where,&p,n);}
#define BEGIN(index,name,args) static __typeof__(&name) real; if(!real)resolve(&real,#name,sizeof(real));Metric *m=&metrics[index];++m->calls;if(!time_requests)return real args;uint64_t w0=clock_ns(CLOCK_MONOTONIC),c0=clock_ns(CLOCK_THREAD_CPUTIME_ID);__typeof__(real args) result=real args;m->wall_ns+=clock_ns(CLOCK_MONOTONIC)-w0;m->cpu_ns+=clock_ns(CLOCK_THREAD_CPUTIME_ID)-c0;return result
int XSync(Display*d,Bool discard){BEGIN(0,XSync,(d,discard));}
Status XQueryTree(Display*d,Window w,Window*r,Window*p,Window**children,unsigned int*n){BEGIN(1,XQueryTree,(d,w,r,p,children,n));}
int XGetWindowProperty(Display*d,Window w,Atom a,long o,long n,Bool remove,Atom requested,Atom*t,int*f,unsigned long*count,unsigned long*after,unsigned char**data){BEGIN(2,XGetWindowProperty,(d,w,a,o,n,remove,requested,t,f,count,after,data));}
Status XGetWindowAttributes(Display*d,Window w,XWindowAttributes*a){BEGIN(3,XGetWindowAttributes,(d,w,a));}
int XGetInputFocus(Display*d,Window*w,int*r){BEGIN(4,XGetInputFocus,(d,w,r));}
Atom XInternAtom(Display*d,const char*n,Bool only){BEGIN(5,XInternAtom,(d,n,only));}
int XChangeProperty(Display*d,Window w,Atom p,Atom t,int f,int mode,const unsigned char*data,int n){BEGIN(6,XChangeProperty,(d,w,p,t,f,mode,data,n));}
int XRestackWindows(Display*d,Window*w,int n){BEGIN(7,XRestackWindows,(d,w,n));}
int XSetInputFocus(Display*d,Window w,int revert,Time t){BEGIN(8,XSetInputFocus,(d,w,revert,t));}
int XGrabServer(Display*d){BEGIN(9,XGrabServer,(d));}
int XUngrabServer(Display*d){BEGIN(10,XUngrabServer,(d));}
__attribute__((constructor)) static void start_profile(void)
{
 path=getenv("AWM_CPU_PROFILE");if(!path)return;
 time_requests=getenv("AWM_PROFILE_REQUEST_TIMES")!=NULL;
 struct sigaction action={0};action.sa_sigaction=sample;action.sa_flags=SA_SIGINFO|SA_RESTART;sigemptyset(&action.sa_mask);
 if(sigaction(SIGPROF,&action,&previous)!=0)abort();
 struct itimerval timer={{0,1000},{0,1000}};if(setitimer(ITIMER_PROF,&timer,&previous_timer)!=0)abort();
}
__attribute__((destructor)) static void finish_profile(void)
{
 if(!path)return;
 struct itimerval off={0};setitimer(ITIMER_PROF,&off,NULL);sigaction(SIGPROF,&previous,NULL);
 FILE *f=fopen(path,"wx");if(!f)abort();
 fputs("monotonic_ns,object,offset,symbol\n",f);
 for(unsigned int i=0;i<(unsigned int)used;++i){Dl_info info={0};dladdr((void*)samples[i].pc,&info);fprintf(f,"%llu,%s,0x%lx,%s\n",(unsigned long long)samples[i].ns,info.dli_fname?info.dli_fname:"?",(unsigned long)(samples[i].pc-(uintptr_t)info.dli_fbase),info.dli_sname?info.dli_sname:"?");}
 fclose(f);
 char *other=malloc(strlen(path)+16);if(!other)abort();sprintf(other,"%s.requests.csv",path);f=fopen(other,"wx");if(!f)abort();fputs("function,calls,wall_ns,cpu_ns\n",f);for(size_t i=0;i<sizeof(metrics)/sizeof(metrics[0]);++i)fprintf(f,"%s,%llu,%llu,%llu\n",metrics[i].name,(unsigned long long)metrics[i].calls,(unsigned long long)metrics[i].wall_ns,(unsigned long long)metrics[i].cpu_ns);fclose(f);free(other);
 setitimer(ITIMER_PROF,&previous_timer,NULL);
}
