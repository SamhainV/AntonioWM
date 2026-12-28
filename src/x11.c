#include "wm.h"

#include <assert.h>

static unsigned int transaction_depth;
static uint64_t transaction_serial;

uint64_t x11_transaction_serial(void)
{
    return transaction_serial;
}

/* The server barrier makes destruction notifications complete before any
 * client inspection. Another connection cannot destroy a live XID between
 * that snapshot and the event's dependent requests. Nested thumbnail/selector
 * grabs must not accidentally release the outer transaction. */
void x11_transaction_begin(void)
{
    if (transaction_depth++ == 0U) {
        if (++transaction_serial == 0U) ++transaction_serial;
        XGrabServer(wm.display);
        XSync(wm.display, False);
    }
}

bool x11_transaction_active(void)
{
    return transaction_depth != 0U;
}

void x11_transaction_end(void)
{
    assert(transaction_depth != 0U);
    if (transaction_depth == 1U) {
        taskbar_flush();
        stacking_flush();
        switcher_flush();
        ewmh_flush_client_list();
    }
    if (--transaction_depth == 0U) {
        XUngrabServer(wm.display);
        /* A reply after UngrabServer acknowledges the release before another
         * grab can be queued. Other X clients can run while we await it. */
        XSync(wm.display, False);
    }
}
