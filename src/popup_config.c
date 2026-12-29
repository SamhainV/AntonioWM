#include "config.h"
#include "popup.h"
#include <glib.h>
#include <stdlib.h>
#include <string.h>
PopupConfig ui;
const char *popup_value(const char *key, const char *fallback)
{
    for (size_t i = wm.config.ui_count; i; i--) {
        const char *v = wm.config.ui[i - 1].value;
        if (!strcmp(key, wm.config.ui[i - 1].key) && g_utf8_validate(v, -1, NULL))
            return v;
    }
    return fallback;
}
bool popup_bool(const char *key, bool fallback)
{
    const char *v = popup_value(key, "");
    return !strcmp(v, "true") ? true : !strcmp(v, "false") ? false : fallback;
}
static int number(const char *k, int def, int lo, int hi)
{
    const char *v = popup_value(k, "");
    char *end;
    long n = strtol(v, &end, 10);
    return *v && !*end && n >= lo && n <= hi ? (int)n : def;
}
static unsigned color(const char *k, unsigned def)
{
    const char *v = popup_value(k, "");
    return *v == '#' && strlen(v) == 7 && strspn(v + 1, "0123456789abcdefABCDEF") == 6
               ? (unsigned)strtoul(v + 1, NULL, 16)
               : def;
}
static const struct {
    const char *name;
    unsigned colors[COLORS];
} themes[] = {
    {"glass-dark",
     {0x192139, 0xf6f8ff, 0xbac7dd, 0x8edaff, 0x285681, 0x344762, 0x536183, 0x101b31}},
    {"glass-light",
     {0xf3f6fc, 0x15233e, 0x405677, 0x0052ab, 0xc0dcff, 0xdbe7f8, 0x9caeca, 0xffffff}},
    {"midnight-blue",
     {0x081930, 0xecf6ff, 0xa0bddc, 0x5de6ff, 0x164477, 0x123660, 0x33557e, 0x061124}},
    {"nord", {0x2e3440, 0xeceff4, 0xd8dee9, 0x88c0d0, 0x475e78, 0x434c5e, 0x56637b, 0x242933}},
    {"minimal",
     {0x202020, 0xffffff, 0xcccccc, 0xf0f0f0, 0x494949, 0x383838, 0x555555, 0x161616}},
    {"classic",
     {0x252a2f, 0xdce1e4, 0xc2cbd5, 0xa6cde2, 0x536b7c, 0x405666, 0x41484e, 0x30363c}}};
static void style(Style *s, bool menu, int theme)
{
    static const char *names[] = {"background", "text",  "muted", "accent",
                                  "selection",  "hover", "line",  "field"};
    char key[64];
    for (int i = 0; i < COLORS; i++) {
        snprintf(key, sizeof key, "%s.%s", menu ? "system_menu" : "popup", names[i]);
        s->color[i] = color(key, menu ? ui.app.color[i] : themes[theme].colors[i]);
    }
#define OPT(k) (menu ? "system_menu." k : "popup." k)
    s->width = number(OPT("width"), menu ? 296 : (int[]){644, 920, 766}[ui.layout],
                      menu ? 230 : 360, 1600);
    s->height =
        number(OPT("height"), menu ? 600 : (int[]){526, 684, 606}[ui.layout], 240, 1200);
    s->radius = number(OPT("radius"), menu ? 17 : 24, 0, 48);
    s->margin = number(OPT("margin"), menu ? 10 : 24, 4, 40);
    s->icon = number(OPT("icon_size"), menu ? 20 : (int[]){40, 72, 56}[ui.layout], 12, 96);
    s->opacity = number(OPT("opacity"), theme >= 4 ? 100 : 94, 60, 100);
    s->font_size = number(OPT("font_size"), menu ? 15 : 16, 11, 24);
    s->border = popup_bool(OPT("border"), true);
    s->shadow = popup_bool(OPT("shadow"), theme < 4);
    s->font = popup_value(OPT("font"), "Noto Sans");
    s->position = popup_value(OPT("position"), menu ? "left" : "center");
#undef OPT
}
void popup_configure(void)
{
    const char *l = popup_value("popup.layout", "spotlight"),
               *theme = popup_value("popup.theme", "");
    ui.layout = !strcmp(l, "launchpad") ? LAUNCHPAD : !strcmp(l, "hybrid") ? HYBRID : SPOTLIGHT;
    int choice = 0;
    for (unsigned i = 0; i < G_N_ELEMENTS(themes); i++)
        if (!strcmp(theme, themes[i].name))
            choice = (int)i;
    style(&ui.app, false, choice);
    style(&ui.menu, true, choice);
    ui.enabled = popup_bool("popup.enabled", true);
    ui.classic = popup_bool("system_menu.classic", false);
    ui.button = ui.enabled && popup_bool("search_button.visible", true);
    ui.before = !strcmp(popup_value("search_button.position", "after"), "before");
    ui.button_width = number("search_button.width", 34, 22, 180);
    ui.button_gap = number("search_button.gap", wm.config.taskbar_gap, 0, 32);
    ui.button_bg = color("search_button.background", wm.bar_item);
    ui.button_fg = color("search_button.text", ui.app.color[ACCENT]);
    ui.label = popup_value("search_button.label", "");
    ui.glyph = popup_value("search_button.icon", "search");
    ui.tooltip = popup_value("search_button.tooltip", "Aplicaciones");
    ui.brand = popup_value("system_menu.label", AWM_NAME);
    ui.brand_icon = popup_value("system_menu.icon", "");
    ui.separators = popup_bool("system_menu.separators", true);
    ui.gap = number("popup.gap", 6, 2, 20);
    int mm = DisplayWidthMM(wm.display, wm.screen);
    int dpi = mm > 0 ? (int)(25.4 * DisplayWidth(wm.display, wm.screen) / mm) : 96;
    ui.scale = number("popup.scale", dpi >= 132 ? MIN(200, dpi * 100 / 96) : 100, 75, 200);
    ui.columns = number("popup.columns", 6, 1, 12);
    ui.monitor = number("popup.monitor", -1, -1, 63);
    ui.categories = popup_bool("popup.categories", true);
    ui.description = popup_bool("popup.search_comments", true);
    ui.show_favs = popup_bool("popup.show_favorites", true);
    ui.recents = popup_bool("popup.recents", false);
    ui.recent_limit = number("popup.recent_limit", 6, 1, 24);
    ui.animate = popup_bool("popup.animate", false);
    ui.duration = number("popup.duration", 130, 40, 400);
    ui.view = popup_value("popup.view", "auto");
    ui.favorites = popup_value("popup.favorites",
                               "firefox-esr.desktop,thunderbird.desktop,spotify.desktop,gimp."
                               "desktop,libreoffice-writer.desktop,vlc.desktop");
    ui.modifiers = AWM_SUPER_MOD;
    const char *shortcut = popup_value("popup.shortcut", "Super+space");
    ui.key = XK_space;
    if (!strcmp(shortcut, "none") || !ui.enabled)
        ui.key = NoSymbol;
    else if (g_str_has_prefix(shortcut, "Super+")) {
        KeySym code = XStringToKeysym(shortcut + 6);
        if (code == XK_space || (code >= XK_F1 && code <= XK_F12) ||
            (code >= XK_a && code <= XK_z && code != AWM_MAXIMIZE_KEY &&
             code != AWM_FULLSCREEN_KEY))
            ui.key = code;
    }
}
