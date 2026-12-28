#include "wm.h"

#include <time.h>

#define NOTIFICATION_BATCH_LIMIT 64U
#define NOTIFICATION_BATCH_NS 2000000ULL

static uint64_t monotonic_ns(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (uint64_t)time.tv_sec * 1000000000ULL + (uint64_t)time.tv_nsec;
}

/* Do not batch client requests, input, withdrawals, destruction, root layout
 * changes or extension events. Keep their existing transaction boundaries. */
static bool batchable(const XEvent *event)
{
    switch (event->type) {
    case CreateNotify:
    case ReparentNotify:
    case MapNotify:
    case Expose:
    case FocusIn:
    case FocusOut:
    case PropertyNotify:
        return true;
    case ConfigureNotify:
        return event->xconfigure.window != wm.root;
    default:
        return false;
    }
}

unsigned int events_dispatch_batch(XEvent *event, unsigned int limit)
{
    unsigned int processed = 0U;
    uint64_t deadline;

    if (limit == 0U) return 0U;
    if (!batchable(event)) {
        events_dispatch(event);
        return 1U;
    }
    deadline = monotonic_ns() + NOTIFICATION_BATCH_NS;
    x11_transaction_begin();
    do {
        XEvent pending;
        events_dispatch(event);
        ++processed;
        if (!wm.running || processed >= limit ||
            processed >= NOTIFICATION_BATCH_LIMIT ||
            monotonic_ns() >= deadline || XPending(wm.display) == 0) break;
        XPeekEvent(wm.display, &pending);
        if (!batchable(&pending)) break;
        XNextEvent(wm.display, event);
    } while (true);
    x11_transaction_end();
    return processed;
}
