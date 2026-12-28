/* Diagnostic only: timestamp reserved synthetic input then neutralize it before
 * application handlers. No focus, device state, timestamps or worker requests
 * are changed. This measures delivery to the WM, not hardware-to-app latency. */
#define _GNU_SOURCE
#include <X11/Xlib.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define TAG 0x4157U
#define LIMIT 20000U
static struct {uint64_t time;unsigned int sequence;int type;} records[LIMIT];
static size_t used;
static uint64_t now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000ULL+(uint64_t)t.tv_nsec;}
int XNextEvent(Display*d,XEvent*event)
{
 static int(*real)(Display*,XEvent*);if(!real){void*p=dlsym(RTLD_NEXT,"XNextEvent");memcpy(&real,&p,sizeof(real));if(!real)abort();}
 int result=real(d,event);unsigned int state=0,sequence=0;
 if(event->type==KeyPress){state=event->xkey.state;sequence=(unsigned int)event->xkey.x;}
 if(event->type==MotionNotify){state=event->xmotion.state;sequence=(unsigned int)event->xmotion.x;}
 if(event->xany.send_event&&state==TAG&&(event->type==KeyPress||event->type==MotionNotify)){
  if(used==LIMIT){abort();}
  records[used].time=now();records[used].sequence=sequence;records[used].type=event->type;++used;event->type=0;
 }
 return result;
}
/* A motion coalescer peeks before consuming. It must not interpret a probe
 * payload as a drag coordinate; leave the real queued event for XNextEvent. */
int XPeekEvent(Display*d,XEvent*event)
{
 static int(*real)(Display*,XEvent*);
 if(!real){void*p=dlsym(RTLD_NEXT,"XPeekEvent");memcpy(&real,&p,sizeof(real));if(!real)abort();}
 int result=real(d,event);
 if(event->xany.send_event&&((event->type==KeyPress&&event->xkey.state==TAG)||
    (event->type==MotionNotify&&event->xmotion.state==TAG)))event->type=0;
 return result;
}
__attribute__((destructor)) static void dump(void){const char*p=getenv("AWM_INPUT_RECEIVE");if(!p)return;FILE*f=fopen(p,"wx");if(!f)abort();fputs("sequence,type,receive_ns\n",f);for(size_t i=0;i<used;++i)fprintf(f,"%u,%d,%llu\n",records[i].sequence,records[i].type,(unsigned long long)records[i].time);fclose(f);}
