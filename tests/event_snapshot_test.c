#include "wm.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
WM wm;
static XEvent queue[512];
static size_t queued,visits,reaps;
static uint64_t serial=1;
static Client clients[2];
static bool alive[2];
uint64_t x11_transaction_serial(void){return serial;}
Client *client_find(Window window)
{
 for(size_t i=0;i<2;++i)if(alive[i]&&clients[i].window==window)return &clients[i];
 return NULL;
}
void client_reap_destroyed(void)
{
 ++reaps;
 for(size_t i=0;i<2;++i)if(clients[i].destroyed)alive[i]=false;
}
Bool XCheckIfEvent(Display *display,XEvent *event,Bool (*predicate)(Display*,XEvent*,XPointer),XPointer data)
{
 for(size_t i=0;i<queued;++i){++visits;if(predicate(display,&queue[i],data)){*event=queue[i];memmove(&queue[i],&queue[i+1],(--queued-i)*sizeof(*queue));return True;}}
 return False;
}
int XPutBackEvent(Display *display,XEvent *event)
{(void)display;assert(queued<512);memmove(&queue[1],&queue[0],queued++*sizeof(*queue));queue[0]=*event;return 0;}
static XEvent event(int type,Window window)
{
 XEvent e={0};e.type=type;
 if(type==DestroyNotify)e.xdestroywindow.window=window;
 else if(type==MapRequest)e.xmaprequest.window=window;
 else e.xany.window=window;
 return e;
}
static void reset(void)
{
 ++serial;queued=visits=reaps=0;memset(clients,0,sizeof(clients));
 clients[0].window=10;clients[1].window=11;alive[0]=alive[1]=false;
}
int main(void)
{
 reset();for(size_t i=0;i<100;++i)queue[queued++]=event(Expose,99);
 XEvent current=event(Expose,99);events_reap_destroyed(&current);size_t first=visits;
 for(size_t i=0;i<100;++i){current=event(Expose,99);events_reap_destroyed(&current);}
 assert(visits==first&&reaps==1);
 ++serial;events_reap_destroyed(&current);assert(visits>first&&reaps==2);
 puts("PASS one complete death scan per frozen transaction; renewed after release");
 reset();alive[0]=true;queue[queued++]=event(PropertyNotify,10);queue[queued++]=event(DestroyNotify,10);queue[queued++]=event(MapRequest,10);
 current=event(PropertyNotify,10);events_reap_destroyed(&current);
 assert(current.type==0&&clients[0].destroyed&&!alive[0]);assert(queued==1&&queue[0].type==MapRequest);
 puts("PASS managed death removes old events and preserves the next XID lifetime");
 reset();queue[queued++]=event(PropertyNotify,99);queue[queued++]=event(DestroyNotify,99);queue[queued++]=event(MapRequest,99);
 current=event(MapRequest,99);events_reap_destroyed(&current);
 assert(current.type==0&&queued==2&&queue[0].type==DestroyNotify&&queue[1].type==MapRequest);
 puts("PASS early death keeps notification for its owner and preserves later reuse");
 reset();alive[0]=true;queue[queued++]=event(DestroyNotify,10);queue[0].xdestroywindow.send_event=True;
 current=event(Expose,10);events_reap_destroyed(&current);assert(alive[0]&&!clients[0].destroyed&&queued==1);
 current=queue[0];events_reap_destroyed(&current);assert(current.type==0&&alive[0]);
 puts("PASS synthetic destruction is not proof of death");
 reset();alive[0]=alive[1]=true;queue[queued++]=event(PropertyNotify,11);queue[queued++]=event(DestroyNotify,11);queue[queued++]=event(MapRequest,10);
 current=event(DestroyNotify,10);events_reap_destroyed(&current);
 assert(!alive[0]&&!alive[1]&&clients[0].destroyed&&clients[1].destroyed&&queued==1&&queue[0].type==MapRequest);
 puts("PASS complete batch retired before consulting survivors");
 return 0;
}
