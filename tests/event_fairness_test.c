#include "wm.h"
#include <assert.h>
#include <stdio.h>

static unsigned int dispatched, ticks, since_tick, maximum_batch;
int XPending(Display *display) { (void)display; return 1; }
int XNextEvent(Display *display, XEvent *event)
{ (void)display; event->type = 0; return 0; }
void events_dispatch(XEvent *event)
{
    (void)event;
    ++dispatched;
    ++since_tick;
    if (dispatched == 1024U) wm.running = false;
}
unsigned int events_dispatch_batch(XEvent *event, unsigned int limit)
{
    assert(limit > 0U);
    events_dispatch(event);
    return 1U;
}
void x11_transaction_begin(void) {}
void x11_transaction_end(void) {}
void events_reap_destroyed(XEvent *event) { (void)event; }
void clock_tick(void)
{
    ++ticks;
    if (since_tick > maximum_batch) maximum_batch = since_tick;
    since_tick = 0U;
}
void task_preview_tick(void) {}
int clock_next_timeout_ms(void) { return 1000; }
int task_preview_next_timeout_ms(void) { return -1; }
int main(void)
{
    wm.running = true;
    wm_run();
    printf("dispatched=%u ticks=%u maximum_batch=%u\n", dispatched, ticks, maximum_batch);
    fflush(stdout);
    assert(dispatched == 1024U && ticks == 4U && maximum_batch <= 256U);
    puts("PASS timers serviced under a continuously nonempty Xlib queue");
    return 0;
}
