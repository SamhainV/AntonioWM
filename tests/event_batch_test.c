#define _POSIX_C_SOURCE 200809L
#include "wm.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>
WM wm;
static XEvent queue[100];static unsigned int queued,dispatched,depth,begins,ends;static uint64_t time_ns,step_ns;static bool stop;
int fixture_clock_gettime(clockid_t id,struct timespec *t){(void)id;t->tv_sec=(time_t)(time_ns/1000000000ULL);t->tv_nsec=(long)(time_ns%1000000000ULL);return 0;}
void x11_transaction_begin(void){++depth;++begins;}
void x11_transaction_end(void){assert(depth);--depth;++ends;}
void events_dispatch(XEvent *e){(void)e;++dispatched;time_ns+=step_ns;if(stop)wm.running=false;}
int XPending(Display *d){(void)d;return (int)queued;}
int XPeekEvent(Display *d,XEvent *e){(void)d;assert(queued);*e=queue[0];return 0;}
int XNextEvent(Display *d,XEvent *e){(void)d;assert(queued);*e=queue[0];for(unsigned int i=1;i<queued;++i)queue[i-1]=queue[i];--queued;return 0;}
static void reset(void){queued=99;for(unsigned int i=0;i<queued;++i)queue[i]=(XEvent){.type=Expose};dispatched=depth=begins=ends=0;time_ns=step_ns=0;wm.running=true;stop=false;}
int main(void)
{
 XEvent e={.type=Expose};reset();assert(events_dispatch_batch(&e,256)==64&&dispatched==64&&queued==36&&depth==0&&begins==1&&ends==1);
 reset();assert(events_dispatch_batch(&e,7)==7&&dispatched==7&&queued==93);
 reset();step_ns=1000000;assert(events_dispatch_batch(&e,256)==2&&dispatched==2);
 reset();queue[0].type=ClientMessage;assert(events_dispatch_batch(&e,256)==1&&queued==99);
 reset();queue[0].type=DestroyNotify;assert(events_dispatch_batch(&e,256)==1&&queued==99);
 reset();e.type=KeyPress;assert(events_dispatch_batch(&e,256)==1&&begins==0&&queued==99);
 reset();e.type=ConfigureNotify;e.xconfigure.window=wm.root;assert(events_dispatch_batch(&e,256)==1&&begins==0);
 reset();e.type=Expose;stop=true;assert(events_dispatch_batch(&e,256)==1&&depth==0);
 reset();assert(events_dispatch_batch(&e,0)==0&&dispatched==0);
 puts("PASS 64-event/2-ms/remaining-budget limits; preserve request/input/destruction boundaries and stop");return 0;
}
