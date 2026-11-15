/* Test-only passive recorder. It adds no X11 requests and writes its buffered
 * CSV only at process exit. For each grab, t1/t3 are existing XSync reply times;
 * actual server hold is bounded by [t2-t1, t3-t0]. A zero t3 is censored.
 * The next native barrier can give a loose upper bound on older implementations.
 */
#define _GNU_SOURCE
#include <X11/Xlib.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define LIMIT 100000
#define METRICS 9
static const char *names[]={"taskbar_render","switcher_render","thumbnail_snapshot","client_manage","client_reap_destroyed","events_reap_destroyed","icon_load_client","draw_text_ellipsized","XQueryColor"};
typedef struct {uint64_t t0,t1,t2,t3,times[METRICS],starts[METRICS];unsigned int counts[METRICS],depth[METRICS];int event;Window window;char caller[128];} Record;
static Record *records,current;static size_t n;static int active,event;static Window window;static int(*real_sync)(Display*,Bool);
static uint64_t now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000U+t.tv_nsec;}
static void resolve(void *fn,const char *name,size_t size){void *p=dlsym(RTLD_NEXT,name);if(!p)abort();memcpy(fn,&p,size);}
static void dump(void){const char *path=getenv("AWM_GRAB_TRACE");if(!path)return;FILE*f=fopen(path,"w");if(!f)abort();for(size_t i=0;i<n;i++){Record*r=&records[i];fprintf(f,"%ld,%zu,%d,0x%lx,%s,%"PRIu64",%"PRIu64",%"PRIu64",%"PRIu64,(long)getpid(),i+1,r->event,r->window,r->caller,r->t0,r->t1,r->t2,r->t3);for(int j=0;j<METRICS;j++)fprintf(f,",%u,%"PRIu64,r->counts[j],r->times[j]);fputc('\n',f);}fclose(f);free(records);}
static void init(void){if(!real_sync)resolve(&real_sync,"XSync",sizeof(real_sync));if(!records){records=calloc(LIMIT,sizeof(*records));if(!records)abort();atexit(dump);}}
void awm_perf_enter(const char*name){if(active)for(int i=0;i<METRICS;i++)if(!strcmp(name,names[i])){if(current.depth[i]++==0)current.starts[i]=now();current.counts[i]++;break;}}
void awm_perf_leave(const char*name){if(active)for(int i=0;i<METRICS;i++)if(!strcmp(name,names[i])){if(current.depth[i]&&--current.depth[i]==0)current.times[i]+=now()-current.starts[i];break;}}
int XNextEvent(Display*d,XEvent*e){static int(*real)(Display*,XEvent*);if(!real)resolve(&real,"XNextEvent",sizeof(real));int result=real(d,e);event=e->type;window=e->xany.window;return result;}
int XSync(Display*d,Bool discard){init();int result=real_sync(d,discard);uint64_t t=now();if(n && !records[n-1].t3)records[n-1].t3=t;if(active&&!current.t1)current.t1=t;return result;}
int XGrabServer(Display*d){static int(*real)(Display*);init();if(!real)resolve(&real,"XGrabServer",sizeof(real));if(active)abort();memset(&current,0,sizeof(current));current.event=event;current.window=window;void*frames[8];int count=backtrace(frames,8);Dl_info info;for(int i=1;i<count&&i<4;i++)if(dladdr(frames[i],&info)&&info.dli_sname){size_t used=strlen(current.caller);if(used && used+1<sizeof(current.caller)){strcat(current.caller,"/");used++;}strncat(current.caller,info.dli_sname,sizeof(current.caller)-used-1);}current.t0=now();active=1;return real(d);}
int XUngrabServer(Display*d){static int(*real)(Display*);if(!real)resolve(&real,"XUngrabServer",sizeof(real));if(!active||n==LIMIT)abort();current.t2=now();int result=real(d);records[n++]=current;active=0;return result;}
int XQueryColor(Display*d,Colormap map,XColor*color){static int(*real)(Display*,Colormap,XColor*);if(!real)resolve(&real,"XQueryColor",sizeof(real));awm_perf_enter("XQueryColor");int result=real(d,map,color);awm_perf_leave("XQueryColor");return result;}
