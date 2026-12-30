#ifndef AWM_POPUP_H
#define AWM_POPUP_H
#include "wm.h"
enum Layout { SPOTLIGHT, LAUNCHPAD, HYBRID };
enum ScreenKind { CLOSED, APPLICATIONS, SYSTEM, ABOUT, CONFIRM };
enum Color { BG, TEXT, MUTED, ACCENT, SELECTED, HOVER, LINE, FIELD, COLORS };
typedef struct {
    int width, height, radius, margin, icon, opacity, font_size;
    bool border, shadow;
    const char *font, *position;
    unsigned color[COLORS];
} Style;
typedef struct {
    enum Layout layout;
    Style app, menu;
    bool enabled, classic, button, before, show_favs, recents, categories, description;
    bool separators, animate;
    int gap, columns, monitor, recent_limit, duration, button_width, button_gap, scale;
    unsigned modifiers, button_bg, button_fg;
    KeySym key;
    const char *label, *glyph, *tooltip, *brand, *brand_icon, *view, *favorites;
} PopupConfig;
extern PopupConfig ui;
const char *popup_value(const char *key, const char *fallback);
bool popup_bool(const char *key, bool fallback);
void popup_configure(void);
void popup_initialize(void);
void popup_show(enum ScreenKind kind);
void popup_resume_input(void);
void popup_close(void);
void popup_cleanup(void);
bool popup_event(XEvent *event);
int popup_tick(void);
void popup_reload(void);
int popup_signal_fd(void);
void popup_hover(int x, int y, bool active);
void popup_panel(int x, int w, int h, bool menu, unsigned long bg);
void popup_launch(const ApplicationEntry *app);
typedef struct {
    const char *key, *name, *glyph;
} SystemItem;
extern const SystemItem actions[];
int system_items(int *list);
void system_activate(int id, bool confirmed);
bool system_probe(void);
void system_cleanup(void);
void system_start(void);
void popup_worker_start(void);
void popup_worker_stop(void);
const uint32_t *popup_pixels(int index);
bool popup_receive(bool *changed);
void popup_save(const int *ids, int count);
char *popup_read_favorites(void);
#endif
