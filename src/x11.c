#include "wm.h"

#include <assert.h>

static unsigned int transaction_depth;

/* The server barrier makes destruction notifications complete before any
 * client inspection. Another connection cannot destroy a live XID between
 * that snapshot and the event's dependent requests. Nested thumbnail/selector
 * grabs must not accidentally release the outer transaction. */
void x11_transaction_begin(void)
{
    if (transaction_depth++ == 0U) {
        XGrabServer(wm.display);
        XSync(wm.display, False);
    }
}

void x11_transaction_end(void)
{
    assert(transaction_depth != 0U);
    if (--transaction_depth == 0U) {
        XUngrabServer(wm.display);
        XFlush(wm.display);
    }
}
