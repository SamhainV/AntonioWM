/* Exercise the actual wait predicate with deterministic Xlib and clock doubles.
 * No X server, real sleep or enlarged response deadline is used. */
#define main scale_fixture_main
#define clock_gettime fixture_clock_gettime
#define nanosleep fixture_nanosleep
#include "scale_soak_client.c"
#undef main
static unsigned long observed;
static unsigned long reads;
static uint64_t fake_ns;
int fixture_clock_gettime(clockid_t clock_id, struct timespec *t)
{
 (void)clock_id;t->tv_sec=(time_t)(fake_ns/1000000000ULL);
 t->tv_nsec=(long)(fake_ns%1000000000ULL);return 0;
}
int fixture_nanosleep(const struct timespec *requested,struct timespec *remaining)
{
 (void)remaining;fake_ns+=(uint64_t)requested->tv_sec*1000000000ULL+(uint64_t)requested->tv_nsec;return 0;
}
Atom XInternAtom(Display *display,const char *name,Bool only_if_exists)
{(void)display;(void)name;(void)only_if_exists;return 42;}
int XGetWindowProperty(Display *display,Window window,Atom property,long offset,long length,Bool remove,Atom requested,Atom *type,int *format,unsigned long *n,unsigned long *after,unsigned char **data)
{
 (void)display;(void)window;(void)property;(void)offset;(void)length;(void)remove;(void)requested;
 ++reads;*type=XA_WINDOW;*format=32;*n=1;*after=0;*data=(unsigned char*)&observed;return Success;
}
int XFree(void *data){(void)data;return 0;}
int main(int argc,char **argv)
{
 assert(argc==2);observed=strcmp(argv[1],"success")==0?77:12;
 wait_value(99,"_NET_ACTIVE_WINDOW",77);
 assert(reads==1&&fake_ns==0);puts("PASS immediate response");return 0;
}
