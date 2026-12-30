/* Test double for all system commands. This binary never connects to X or logind. */
#include "popup.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
WM wm;
PopupConfig ui;
static enum ScreenKind shown;
static char last[512];
static bool confirm = true;
void command_spawn(const char *cmd) { snprintf(last, sizeof last, "%s", cmd); }
void popup_close(void) { shown = CLOSED; }
void popup_show(enum ScreenKind kind) { shown = kind; }
void popup_reload(void) {}
bool popup_bool(const char *key, bool def)
{
    return strncmp(key, "system_menu.confirm_", 20) == 0 ? confirm : def;
}
int main(void)
{
    const char *expected[] = {"/usr/bin/loginctl lock-session",
                              "/usr/bin/systemctl suspend",
                              "/usr/bin/systemctl hibernate",
                              "logout-stub",
                              "reboot-stub",
                              "poweroff-stub"};
    strcpy(wm.config.system_logout_command, expected[3]);
    strcpy(wm.config.system_reboot_command, expected[4]);
    strcpy(wm.config.system_poweroff_command, expected[5]);
    int ids[16];
    ui.enabled = true;
    assert(system_items(ids) == 5);
    for (int id = 4; id <= 9; id++) {
        last[0] = 0;
        system_activate(id, false);
        if (id >= 7) {
            assert(shown == CONFIRM && !last[0]);
            system_activate(id, true);
        }
        assert(!strcmp(last, expected[id - 4]));
    }
    confirm = false;
    system_activate(8, false);
    assert(shown == CLOSED && !strcmp(last, "reboot-stub"));
    puts("PASS simulated power actions, unavailable actions and confirmations");
}
