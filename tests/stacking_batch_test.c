#include "wm.h"
#include <assert.h>
#include <stdio.h>
WM wm;
static bool active;
static unsigned int publications;
bool x11_transaction_active(void) { return active; }
void ewmh_update_client_list(void) { ++publications; }
bool menu_is_open(void) { return false; }
Client *client_find(Window window) { (void)window; return NULL; }
Client *client_find_any(Window window) { (void)window; return NULL; }
void task_preview_raise(void) {}
void switcher_raise(void) {}
int main(void)
{
    active = true;
    for (unsigned int i=0; i<500U; ++i) stacking_enforce();
    assert(publications==0U);
    stacking_flush(); assert(publications==1U);
    stacking_flush(); assert(publications==1U);
    active = false; stacking_enforce(); assert(publications==2U);
    puts("PASS 500 stacking requests coalesced before transaction release");
    return 0;
}
