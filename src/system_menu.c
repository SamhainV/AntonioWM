#include "popup.h"
#include <glib.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
enum { INFO, CONFIG, RELOAD, OPEN, LOCK, SLEEP, HIBERNATE, LOGOUT, REBOOT, POWER, NITEM };
const SystemItem actions[] = {{"about", "Acerca de AntonioWM", "ⓘ"},
                              {"settings", "Configuración", "⚙"},
                              {"reload", "Recargar configuración", "↻"},
                              {"open", "Abrir lanzador", "⌕"},
                              {"lock", "Bloquear pantalla", "▣"},
                              {"suspend", "Suspender", "☾"},
                              {"hibernate", "Hibernar", "❄"},
                              {"logout", "Cerrar sesión", "⇥"},
                              {"reboot", "Reiniciar", "↺"},
                              {"poweroff", "Apagar", "⏻"}};
static int probe = -1;
static unsigned available;
static bool xscreensaver;
void system_cleanup(void)
{
    if (probe >= 0)
        close(probe);
    probe = -1;
}
/* Query logind in an isolated child. No power operation runs in this probe. */
void system_start(void)
{
    int fd[2];
    static gint64 last;
    gint64 now = g_get_monotonic_time();
    if (probe >= 0 || ui.classic || (last && now - last < 30000000) ||
        socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, fd))
        return;
    last = now;
    pid_t pid = fork();
    if (!pid) {
        close(ConnectionNumber(wm.display));
        close(fd[0]);
        signal(SIGCHLD, SIG_DFL);
        unsigned mask = 0;
        const char *methods[NITEM] = {[SLEEP] = "Suspend",
                                      [HIBERNATE] = "Hibernate",
                                      [REBOOT] = "Reboot",
                                      [POWER] = "PowerOff"};
        if (access("/usr/bin/loginctl", X_OK) == 0 && g_getenv("XDG_SESSION_ID")) {
            FILE *f = popen(
                "/usr/bin/loginctl --no-pager show-session self -p CanLock --value 2>/dev/null",
                "r");
            char line[64];
            if (f) {
                if (fgets(line, sizeof line, f) && !strcmp(line, "yes\n"))
                    mask |= 1U << LOCK;
                pclose(f);
            }
        }
        if (!(mask & (1U << LOCK)) && access("/usr/bin/xscreensaver-command", X_OK) == 0 &&
            system("/usr/bin/timeout 2 /usr/bin/xscreensaver-command -time >/dev/null 2>&1") ==
                0)
            mask |= (1U << LOCK) | (1U << NITEM);
        for (int i = 0; i < NITEM; i++)
            if (methods[i]) {
                char cmd[256], line[64];
                snprintf(
                    cmd, sizeof cmd,
                    "/usr/bin/busctl --system --timeout=1s call org.freedesktop.login1 "
                    "/org/freedesktop/login1 org.freedesktop.login1.Manager Can%s 2>/dev/null",
                    methods[i]);
                FILE *f = popen(cmd, "r");
                if (f) {
                    if (fgets(line, sizeof line, f) &&
                        (!strcmp(line, "s \"yes\"\n") || !strcmp(line, "s \"challenge\"\n")))
                        mask |= 1U << i;
                    pclose(f);
                }
            }
        (void)send(fd[1], &mask, sizeof mask, MSG_NOSIGNAL);
        _exit(0);
    }
    close(fd[1]);
    if (pid < 0)
        close(fd[0]);
    else
        probe = fd[0];
}
bool system_probe(void)
{
    if (probe < 0)
        return false;
    unsigned result;
    ssize_t n = recv(probe, &result, sizeof result, MSG_DONTWAIT);
    if (n < 0)
        return true;
    if (n == sizeof result)
        available = result;
    xscreensaver = (available & (1U << NITEM)) != 0;
    system_cleanup();
    return false;
}
int system_items(int *list)
{
    int n = 0;
    for (int i = 0; i < NITEM; i++) {
        char key[64];
        snprintf(key, sizeof key, "system_menu.show_%s", actions[i].key);
        if (!popup_bool(key, true) || (i == OPEN && !ui.enabled))
            continue;
        if ((i == LOCK || i == SLEEP || i == HIBERNATE || i >= REBOOT) &&
            !(available & (1U << i)))
            continue;
        if ((i == POWER && !*wm.config.system_poweroff_command) ||
            (i == REBOOT && !*wm.config.system_reboot_command))
            continue;
        list[n++] = i;
    }
    return n;
}
void system_activate(int id, bool confirmed)
{
    if (id >= LOGOUT && !confirmed) {
        char key[64];
        snprintf(key, sizeof key, "system_menu.confirm_%s", actions[id].key);
        if (popup_bool(key, true)) {
            popup_show(CONFIRM);
            return;
        }
    }
    popup_close();
    switch (id) {
    case INFO:
        popup_show(ABOUT);
        break;
    case CONFIG: {
        char *q = g_shell_quote(wm.config.config_path);
        char *cmd = g_strconcat("xdg-open ", q, NULL);
        command_spawn(cmd);
        g_free(cmd);
        g_free(q);
        break;
    }
    case RELOAD:
        popup_reload();
        break;
    case OPEN:
        popup_show(APPLICATIONS);
        break;
    case LOCK:
        command_spawn(xscreensaver ? "/usr/bin/xscreensaver-command -lock"
                                   : "/usr/bin/loginctl lock-session");
        break;
    case SLEEP:
        command_spawn("/usr/bin/systemctl suspend");
        break;
    case HIBERNATE:
        command_spawn("/usr/bin/systemctl hibernate");
        break;
    case LOGOUT:
        if (*wm.config.system_logout_command)
            command_spawn(wm.config.system_logout_command);
        else
            wm.running = false;
        break;
    case REBOOT:
        command_spawn(wm.config.system_reboot_command);
        break;
    case POWER:
        command_spawn(wm.config.system_poweroff_command);
        break;
    }
}
