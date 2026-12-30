#include "popup.h"
#include "config.h"
#include <X11/extensions/shape.h>
#include <X11/keysym.h>
#include <cairo.h>
#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <math.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

enum { MAX_APPS = AWM_CATALOG_LIMIT, MAX_FAV = 32, TOP = 104, FOOT = 42 };
typedef struct {
    int id, x, y, w, h, cols;
    const char *heading;
} Cell;
static struct {
    Window win, tip, fading;
    gint64 fade_start;
    cairo_surface_t *buffer;
    XIM im;
    XIC ic;
    int x, y, w, h, count, selected, hover, scroll, total, category, confirm;
    int tip_x, tip_y;
    double scale;
    gint64 opened, tip_time;
    bool grid, mixed, dirty, filter, ensure, composite;
    enum ScreenKind kind;
    const Style *style;
    char query[192];
    Cell cells[MAX_APPS + 64];
} p;
static int favorites[MAX_FAV], nf, recent[24], nr;
static char *search[MAX_APPS];
static volatile sig_atomic_t reload_requested;
static int wake[2] = {-1, -1};
int popup_signal_fd(void) { return wake[0]; }
static int reload_fd = -1;
static cairo_t *cr;
static int find_id(const int *ids, int n, int id)
{
    for (int i = 0; i < n; i++)
        if (ids[i] == id)
            return i;
    return -1;
}
static void load_favorites(const char *list)
{
    nf = 0;
    char **keys = g_strsplit(list, ",", MAX_FAV + 1);
    for (int j = 0; keys[j] && j < MAX_FAV; j++) {
        for (size_t i = 0; i < desktop_entries_count(); i++)
            if (!strcmp(keys[j], desktop_entries_get(i)->identifier) &&
                find_id(favorites, nf, i) < 0) {
                favorites[nf++] = i;
                break;
            }
    }
    g_strfreev(keys);
}
static void index_search(void)
{
    for (size_t i = 0; i < desktop_entries_count(); i++) {
        const ApplicationEntry *a = desktop_entries_get(i);
        char buf[768];
        snprintf(buf, sizeof buf, "%.255s %.500s", a->name,
                 ui.description && a->comment ? a->comment : "");
        char *safe = g_utf8_make_valid(buf, -1);
        g_free(search[i]);
        search[i] = g_utf8_casefold(safe, -1);
        g_free(safe);
    }
}
static void request_reload(int sig)
{
    (void)sig;
    int saved = errno;
    reload_requested = 1;
    if (wake[1] >= 0) {
        ssize_t sent = write(wake[1], "r", 1);
        (void)sent;
    }
    errno = saved;
}
void popup_reload(void) { reload_requested = 1; }
static void announce_config(void)
{
    static unsigned long generation;
    generation++;
    XChangeProperty(wm.display, wm.root,
                    XInternAtom(wm.display, "_ANTONIOWM_POPUP_GENERATION", False), XA_CARDINAL,
                    32, PropModeReplace, (unsigned char *)&generation, 1);
}
void popup_initialize(void)
{
    if (!pipe(wake)) {
        for (int i = 0; i < 2; i++) {
            fcntl(wake[i], F_SETFD, FD_CLOEXEC);
            fcntl(wake[i], F_SETFL, O_NONBLOCK);
        }
    }
    struct sigaction action = {0};
    action.sa_handler = request_reload;
    sigemptyset(&action.sa_mask);
    sigaction(SIGHUP, &action, NULL);
    char *saved = popup_read_favorites();
    char *ids = saved ? strchr(saved, '\n') : NULL;
    if (ids)
        *ids++ = 0;
    load_favorites(ids && !strcmp(saved, ui.favorites) ? ids : ui.favorites);
    free(saved);
    if (ui.enabled) {
        index_search();
        p.im = XOpenIM(wm.display, NULL, NULL, NULL);
    }
    system_start();
    announce_config();
}
/* Parse in a child so a slow config mount cannot suspend X dispatch. */
static bool reload_tick(void)
{
    char bytes[128];
    if (wake[0] >= 0) {
        ssize_t got = read(wake[0], bytes, sizeof bytes);
        if (got == sizeof bytes)
            reload_requested = 1;
    }
    if (reload_requested && reload_fd < 0) {
        reload_requested = 0;
        int pair[2];
        if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair))
            return false;
        pid_t pid = fork();
        if (!pid) {
            close(pair[0]);
            close(ConnectionNumber(wm.display));
            if (!runtime_config_load())
                _exit(1);
            (void)send(pair[1], &wm.config, sizeof wm.config, MSG_NOSIGNAL);
            _exit(0);
        }
        close(pair[1]);
        if (pid < 0) {
            close(pair[0]);
            return false;
        }
        reload_fd = pair[0];
    }
    if (reload_fd < 0)
        return false;
    static RuntimeConfig data;
    ssize_t n = recv(reload_fd, &data, sizeof data, MSG_DONTWAIT);
    if (n < 0)
        return true;
    close(reload_fd);
    reload_fd = -1;
    if (n == sizeof data) {
        popup_close();
        menu_close();
        char *old = g_strdup(ui.favorites);
        bool desc = ui.description, enabled = ui.enabled;
        memcpy(wm.config.ui, data.ui, sizeof data.ui);
        wm.config.ui_count = data.ui_count;
        memcpy(wm.config.screenshot_command, data.screenshot_command,
               sizeof data.screenshot_command);
        memcpy(wm.config.terminal, data.terminal, sizeof data.terminal);
        memcpy(wm.config.system_switch_user_command, data.system_switch_user_command,
               sizeof data.system_switch_user_command);
        memcpy(wm.config.system_logout_command, data.system_logout_command,
               sizeof data.system_logout_command);
        memcpy(wm.config.system_reboot_command, data.system_reboot_command,
               sizeof data.system_reboot_command);
        memcpy(wm.config.system_poweroff_command, data.system_poweroff_command,
               sizeof data.system_poweroff_command);
        popup_configure();
        if (strcmp(old, ui.favorites))
            load_favorites(ui.favorites);
        g_free(old);
        if (ui.enabled && (desc != ui.description || !enabled))
            index_search();
        if (ui.enabled && !enabled)
            p.im = XOpenIM(wm.display, NULL, NULL, NULL);
        if (!ui.enabled && enabled) {
            if (p.im)
                XCloseIM(p.im);
            p.im = NULL;
            for (int i = 0; i < MAX_APPS; i++)
                g_clear_pointer(&search[i], g_free);
        }
        if (!ui.recents) {
            memset(recent, 0, sizeof recent);
            nr = 0;
        }
        if (!ui.enabled)
            popup_worker_stop();
        nr = MIN(nr, ui.recent_limit);
        keyboard_grab_keys();
        taskbar_update();
        if (!ui.classic && !system_probe())
            system_start();
        announce_config();
    }
    return false;
}
void popup_hover(int x, int y, bool active)
{
    if (p.tip) {
        XDestroyWindow(wm.display, p.tip);
        p.tip = None;
    }
    p.tip_time = active && *ui.tooltip ? g_get_monotonic_time() + 450000 : 0;
    p.tip_x = x;
    p.tip_y = y;
}
static void release_input(void)
{
    XUngrabKeyboard(wm.display, CurrentTime);
    XUngrabPointer(wm.display, CurrentTime);
    if (p.ic) {
        XDestroyIC(p.ic);
        p.ic = NULL;
    }
    if (p.buffer) {
        cairo_surface_destroy(p.buffer);
        p.buffer = NULL;
    }
}
void popup_close(void)
{
    popup_hover(0, 0, false);
    if (p.fading) {
        XDestroyWindow(wm.display, p.fading);
        p.fading = None;
    }
    if (!p.win)
        return;
    release_input();
    XDestroyWindow(wm.display, p.win);
    p.win = None;
    p.kind = CLOSED;
    taskbar_update();
}
void popup_cleanup(void)
{
    popup_close();
    signal(SIGHUP, SIG_IGN);
    if (wake[0] >= 0) {
        close(wake[0]);
        close(wake[1]);
    }
    if (reload_fd >= 0)
        close(reload_fd);
    system_cleanup();
    XDeleteProperty(wm.display, wm.root,
                    XInternAtom(wm.display, "_ANTONIOWM_POPUP_GENERATION", False));
    popup_worker_stop();
    if (p.im)
        XCloseIM(p.im);
    for (int i = 0; i < MAX_APPS; i++)
        g_free(search[i]);
}
static void rounded(double x, double y, double w, double h, double radius)
{
    double a = MIN(radius, MIN(w, h) * .5);
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - a, y + a, a, -G_PI_2, 0);
    cairo_arc(cr, x + w - a, y + h - a, a, 0, G_PI_2);
    cairo_arc(cr, x + a, y + h - a, a, G_PI_2, G_PI);
    cairo_arc(cr, x + a, y + a, a, G_PI, 3 * G_PI_2);
    cairo_close_path(cr);
}
static void shape(int w, int h, int radius)
{
    int ev, err;
    if (!radius || !XShapeQueryExtension(wm.display, &ev, &err))
        return;
    Pixmap mask = XCreatePixmap(wm.display, p.win, w, h, 1);
    GC gc = XCreateGC(wm.display, mask, 0, NULL);
    XSetForeground(wm.display, gc, 0);
    XFillRectangle(wm.display, mask, gc, 0, 0, w, h);
    XSetForeground(wm.display, gc, 1);
    int d = 2 * MIN(radius, MIN(w, h) / 2);
    XFillRectangle(wm.display, mask, gc, d / 2, 0, w - d, h);
    XFillRectangle(wm.display, mask, gc, 0, d / 2, w, h - d);
    for (int i = 0; i < 4; i++)
        XFillArc(wm.display, mask, gc, i % 2 ? w - d : 0, i / 2 ? h - d : 0, d, d, 0, 360 * 64);
    XFreeGC(wm.display, gc);
    XShapeCombineMask(wm.display, p.win, ShapeBounding, 0, 0, mask, ShapeSet);
    XFreePixmap(wm.display, mask);
}
static void opacity(double f)
{
    if (!p.composite)
        return;
    unsigned long alpha = (unsigned long)(4294967295.0 * f * p.style->opacity / 100.);
    XChangeProperty(wm.display, p.win, XInternAtom(wm.display, "_NET_WM_WINDOW_OPACITY", False),
                    XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&alpha, 1);
}
static int row_height(void)
{
    return MAX(40, MAX(ui.menu.font_size + 16, MIN(64, ui.menu.icon + 12)));
}
void popup_show(enum ScreenKind kind)
{
    if (screenshot_fd() >= 0) return;
    if (kind == APPLICATIONS && !ui.enabled)
        return;
    if (kind == CONFIRM)
        p.confirm = p.cells[p.selected].id;
    popup_close();
    menu_close();
    task_preview_cancel();
    switcher_cancel();
    Monitor m;
    Window root, child;
    int rx, ry, wx, wy;
    unsigned mask;
    if (ui.monitor >= 0 && (size_t)ui.monitor < wm.monitor_count)
        m = wm.monitors[ui.monitor];
    else if (XQueryPointer(wm.display, wm.root, &root, &child, &rx, &ry, &wx, &wy, &mask))
        monitor_for_rectangle(rx, ry, 1, 1, &m);
    else
        monitor_primary(&m);
    bool apps = kind == APPLICATIONS;
    const Style *s = p.style = apps ? &ui.app : &ui.menu;
    p.kind = kind;
    p.query[0] = 0;
    p.category = -1;
    p.selected = 0;
    p.hover = -1;
    p.count = 0;
    p.scroll = 0;
    p.grid = !strcmp(ui.view, "grid") || (strcmp(ui.view, "list") && ui.layout != SPOTLIGHT);
    p.mixed = ui.layout == HYBRID && strcmp(ui.view, "grid") && strcmp(ui.view, "list");
    p.dirty = p.ensure = true;
    p.filter = apps;
    int width = s->width, height = s->height,
        bar = wm.config.taskbar_enabled ? (int)wm.config.taskbar_height : 0;
    if (kind == SYSTEM) {
        int ids[16];
        p.count = system_items(ids);
        int y = s->margin;
        if (!p.count) {
            p.kind = CLOSED;
            return;
        }
        for (int j = 0; j < p.count; j++) {
            if (ui.separators && j &&
                ((ids[j] >= 4 && ids[j - 1] < 4) || (ids[j] >= 7 && ids[j - 1] < 7)))
                y += 15;
            p.cells[j] =
                (Cell){ids[j], s->margin, y, width - 2 * s->margin, row_height(), 1, NULL};
            y += row_height();
        }
        height = y + s->margin;
    } else if (!apps) {
        width = 460;
        height = kind == CONFIRM ? 178 : 296;
        if (kind == CONFIRM) {
            p.count = 2;
            p.cells[0].cols = p.cells[1].cols = 1;
        }
    }
    if (m.width < 120 || m.height < bar + 120) {
        p.kind = CLOSED;
        return;
    }
    p.scale =
        MIN(ui.scale / 100., MIN((m.width - 16.) / width, (m.height - bar - 20.) / height));
    int w = MAX(1, (int)(width * p.scale)), h = MAX(1, (int)(height * p.scale));
    p.w = width;
    p.h = height;
    p.x = m.x + (m.width - w) / 2;
    p.y = m.y + (m.height - bar - h) / 2;
    if (kind == SYSTEM && strcmp(s->position, "center")) {
        p.x = m.x + (!strcmp(s->position, "right") ? m.width - w - 9 : 9);
        p.y = m.y + m.height - bar - h - 10;
    } else if (apps && !strcmp(s->position, "top"))
        p.y = m.y + 10;
    XSetWindowAttributes attr = {.override_redirect = True,
                                 .event_mask =
                                     ExposureMask | StructureNotifyMask | FocusChangeMask};
    p.win = XCreateWindow(wm.display, wm.root, p.x, p.y, w, h, 0, CopyFromParent, InputOutput,
                          CopyFromParent, CWOverrideRedirect | CWEventMask, &attr);
    XStoreName(wm.display, p.win, apps ? "AntonioWM Launcher" : "AntonioWM System");
    Atom type = wm.atoms.net_wm_window_type_popup_menu;
    XChangeProperty(wm.display, p.win, XInternAtom(wm.display, "_NET_WM_WINDOW_TYPE", False),
                    XA_ATOM, 32, PropModeReplace, (unsigned char *)&type, 1);
    shape(w, h, s->radius * p.scale);
    char name[64];
    snprintf(name, sizeof name, "_NET_WM_CM_S%d", wm.screen);
    p.composite = XGetSelectionOwner(wm.display, XInternAtom(wm.display, name, False)) != None;
    if (p.composite && s->opacity < 100 && popup_bool("popup.blur", true))
        XChangeProperty(wm.display, p.win,
                        XInternAtom(wm.display, "_KDE_NET_WM_BLUR_BEHIND_REGION", False),
                        XA_CARDINAL, 32, PropModeReplace, NULL, 0);
    unsigned long shadow = s->shadow;
    XChangeProperty(wm.display, p.win, XInternAtom(wm.display, "_COMPTON_SHADOW", False),
                    XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&shadow, 1);
    p.opened = g_get_monotonic_time();
    opacity(ui.animate ? .35 : 1);
    XMapRaised(wm.display, p.win);
    popup_resume_input();
}

void popup_resume_input(void)
{
    if (!p.win)
        return;
    if (XGrabKeyboard(wm.display, p.win, False, GrabModeAsync, GrabModeAsync, CurrentTime) !=
            GrabSuccess ||
        XGrabPointer(wm.display, p.win, False,
                     PointerMotionMask | ButtonPressMask | ButtonReleaseMask, GrabModeAsync,
                     GrabModeAsync, None, None, CurrentTime) != GrabSuccess) {
        popup_close();
        return;
    }

    taskbar_update();
}
static void add_section(const char *title, const int *ids, int n, int cols, int *y)
{
    if (!n)
        return;
    int margin = ui.app.margin, w = (p.w - 2 * margin) / cols;
    int h = cols == 1 ? MAX(60, MAX(MIN(ui.app.icon, 48) + 12, ui.app.font_size * 2 + 21))
                      : MAX(86, ui.app.icon + 46);
    *y += 36;
    for (int i = 0; i < n; i++) {
        int col = i % cols;
        p.cells[p.count++] =
            (Cell){ids[i], margin + col * w, *y + (i / cols) * (h + ui.gap), w, h,
                   cols,   i ? NULL : title};
    }
    *y += ((n + cols - 1) / cols) * (h + ui.gap) + 6;
}
static void filter(void)
{
    int y = 0, ids[MAX_APPS], n = 0;
    int cols = MIN(ui.columns, MAX(1, (p.w - 2 * ui.app.margin) / 96));
    p.count = 0;
    char *q = g_utf8_casefold(p.query, -1);
    for (size_t j = 0; j < desktop_entries_count(); j++) {
        const ApplicationEntry *a = desktop_entries_get(j);
        if (p.category >= 0 && (int)a->category != p.category)
            continue;
        if (*q && !strstr(search[j], q))
            continue;
        ids[n++] = (int)j;
    }
    g_free(q);
    if (p.category < 0 && ui.show_favs && (!*p.query || ui.layout == HYBRID))
        add_section("Favoritas", favorites, nf, p.grid ? cols : 1, &y);
    if (!*p.query && ui.recents && p.category < 0)
        add_section("Recientes", recent, nr, p.grid ? cols : 1, &y);
    int start = p.count;
    add_section(*p.query ? "Resultados" : "Aplicaciones", ids, n, p.grid && !p.mixed ? cols : 1,
                &y);
    if (*p.query && !n && start) {
        p.count = 0;
        y = 0;
    }
    p.selected = *p.query && n ? start : 0;
    p.total = y;
    p.filter = false;
    p.ensure = true;
    p.scroll = 0;
    p.hover = -1;
}
static void ink(unsigned c)
{
    cairo_set_source_rgb(cr, ((c >> 16) & 255) / 255., ((c >> 8) & 255) / 255.,
                         (c & 255) / 255.);
}
static void paint(int c) { ink(p.style->color[c]); }
static void box(int x, int y, int w, int h, int radius, int c)
{
    rounded(x, y, w, h, radius);
    paint(c);
    cairo_fill(cr);
}
static void text_at(int x, int y, int w, const char *str, int size, int c, bool bold,
                    bool center)
{
    if (!str || !*str || w <= 0)
        return;
    char *safe = g_utf8_make_valid(str, strnlen(str, 512));
    cairo_save(cr);
    cairo_rectangle(cr, x, y - size, w, size * 2);
    cairo_clip(cr);
    cairo_select_font_face(cr, p.style->font, CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, safe, &ext);
    if (ext.x_advance > w) {
        int lo = 0, hi = (int)g_utf8_strlen(safe, -1);
        while (lo < hi) {
            int mid = (lo + hi + 1) / 2;
            char *end = g_utf8_offset_to_pointer(safe, mid);
            char saved = *end;
            *end = 0;
            cairo_text_extents(cr, safe, &ext);
            *end = saved;
            if (ext.x_advance + size <= w)
                lo = mid;
            else
                hi = mid - 1;
        }
        *g_utf8_offset_to_pointer(safe, lo) = 0;
        char *cut = g_strconcat(safe, "…", NULL);
        g_free(safe);
        safe = cut;
        cairo_text_extents(cr, safe, &ext);
    }
    paint(c);
    cairo_move_to(cr, x + (center ? MAX(0, (w - ext.x_advance) / 2) : 0), y + size * .35);
    cairo_show_text(cr, safe);
    cairo_restore(cr);
    g_free(safe);
}
static void magnify(int x, int y, int radius)
{
    cairo_set_line_width(cr, 2);
    cairo_new_path(cr);
    cairo_arc(cr, x - 2, y - 2, radius, 0, 2 * G_PI);
    cairo_stroke(cr);
    cairo_move_to(cr, x + radius * .42, y + radius * .42);
    cairo_line_to(cr, x + radius + 2, y + radius + 2);
    cairo_stroke(cr);
}
/* Cairo image storage stays client-side. XPutImage copies it synchronously,
 * without adding an XRender picture or an MIT-SHM segment to each redraw. */
static void upload(cairo_surface_t *surface, Drawable dest, int x, int y)
{
    cairo_surface_flush(surface);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS)
        return;
    int w = cairo_image_surface_get_width(surface), h = cairo_image_surface_get_height(surface);
    int stride = cairo_image_surface_get_stride(surface);
    unsigned char *pixels = cairo_image_surface_get_data(surface);
    Visual *v = DefaultVisual(wm.display, wm.screen);
    XImage *img = XCreateImage(wm.display, v, DefaultDepth(wm.display, wm.screen), ZPixmap, 0,
                               NULL, w, h, 32, 0);
    if (!img)
        return;
    bool direct = img->bits_per_pixel == 32 && img->bytes_per_line == stride &&
                  v->red_mask == 0xff0000 && v->green_mask == 0xff00 && v->blue_mask == 0xff &&
                  img->byte_order == (G_BYTE_ORDER == G_LITTLE_ENDIAN ? LSBFirst : MSBFirst);
    if (direct)
        img->data = (char *)pixels;
    else {
        img->data = calloc(h, img->bytes_per_line);
        if (!img->data) {
            XDestroyImage(img);
            return;
        }
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                uint32_t col = ((uint32_t *)(pixels + j * stride))[i];
                unsigned long pixel =
                    (((col >> 16 & 255) * v->red_mask / 255) & v->red_mask) |
                    (((col >> 8 & 255) * v->green_mask / 255) & v->green_mask) |
                    (((col & 255) * v->blue_mask / 255) & v->blue_mask);
                XPutPixel(img, i, j, pixel);
            }
    }
    XPutImage(wm.display, dest, DefaultGC(wm.display, wm.screen), img, 0, 0, x, y, w, h);
    if (direct)
        img->data = NULL;
    XDestroyImage(img);
}
void popup_panel(int left, int w, int h, bool menu, unsigned long bg)
{
    if (w < 4 || h < 5)
        return;
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w - 2, h - 3);
    cr = cairo_create(s);
    int x = -1;
    ink(bg);
    cairo_paint(cr);
    const char *g = menu ? ui.brand_icon : ui.glyph, *label = menu ? ui.brand : ui.label;
    ink(menu ? wm.bar_foreground : ui.button_fg);
    int a = x + (*label ? 15 : w / 2);
    cairo_select_font_face(cr, "DejaVu Sans", CAIRO_FONT_SLANT_NORMAL,
                           CAIRO_FONT_WEIGHT_NORMAL);
    if (!strcmp(g, "search"))
        magnify(a, h / 2, MIN(7, h / 4));
    else if (*g) {
        cairo_set_font_size(cr, 15);
        cairo_move_to(cr, a - 7, h / 2 + 5);
        cairo_show_text(cr, g);
    }
    if (*label) {
        cairo_set_font_size(cr, 12);
        cairo_move_to(cr, x + (*g ? 29 : 5), h / 2 + 4);
        cairo_show_text(cr, label);
    }
    cairo_destroy(cr);
    upload(s, wm.taskbar_window, left + 1, 2);
    cairo_surface_destroy(s);
}
static void icon(int i, int x, int y, int size)
{
    const uint32_t *data = popup_pixels(i);
    if (data) {
        cairo_surface_t *s = cairo_image_surface_create_for_data(
            (unsigned char *)data, CAIRO_FORMAT_ARGB32, 80, 80, 320);
        cairo_save(cr);
        cairo_translate(cr, x - size / 2., y - size / 2.);
        cairo_scale(cr, size / 80., size / 80.);
        cairo_set_source_surface(cr, s, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);
        cairo_surface_destroy(s);
    } else {
        const char *name = desktop_entries_get(i)->name;
        char first[6] = {0};
        if (g_utf8_validate(name, -1, NULL))
            g_utf8_strncpy(first, name, 1);
        box(x - size / 2, y - size / 2, size, size, size / 4, LINE);
        text_at(x - size / 2, y, size, first, size / 2, TEXT, true, true);
    }
}
static void render_apps(void)
{
    int m = ui.app.margin, w = p.w - m * 2, fs = ui.app.font_size;
    box(m, 22, w, 61, 15, LINE);
    box(m + 1, 23, w - 2, 59, 14, FIELD);
    paint(ACCENT);
    magnify(m + 28, 52, 8);
    text_at(m + 53, 52, w - 150, *p.query ? p.query : "Buscar aplicaciones", fs + 5,
            *p.query ? TEXT : MUTED, false, false);
    int right = p.w - m;
    for (int k = 0; k < 2; k++) {
        int x = right - 82 + k * 37;
        if (p.grid == (k == 0))
            box(x, 35, 35, 35, 8, HOVER);
        for (int j = 0; j < (k ? 3 : 4); j++)
            box(x + 9 + (k ? 0 : j % 2 * 10), 44 + (k ? j * 7 : j / 2 * 10), k ? 17 : 7,
                k ? 2 : 7, 1, TEXT);
    }
    int visible = p.h - FOOT - TOP;
    if (p.ensure && p.count) {
        Cell *c = &p.cells[p.selected];
        if (c->y < p.scroll)
            p.scroll = MAX(0, c->y - 36);
        if (c->y + c->h > p.scroll + visible)
            p.scroll = c->y + c->h - visible;
        p.ensure = false;
    }
    p.scroll = CLAMP(p.scroll, 0, MAX(0, p.total - visible));
    cairo_save(cr);
    cairo_rectangle(cr, m, TOP, w, visible);
    cairo_clip(cr);
    if (!p.count)
        text_at(m, TOP + visible / 2, w, "Sin resultados", fs, MUTED, false, true);
    for (int j = 0; j < p.count; j++) {
        Cell *c = &p.cells[j];
        int y = TOP + c->y - p.scroll, x = c->x;
        if (y + c->h < TOP || y - 36 > p.h - FOOT)
            continue;
        if (c->heading)
            text_at(m + 4, y - 22, w, c->heading, fs, TEXT, true, false);
        const ApplicationEntry *a = desktop_entries_get(c->id);
        if (y >= p.h - FOOT - 22 ||
            (p.scroll == 0 && y + c->h > p.h - FOOT && c->h <= visible - 36))
            continue;
        if (j == p.selected || j == p.hover)
            box(x + 2, y, c->w - 4, c->h, 13, j == p.selected ? SELECTED : HOVER);
        if (c->cols > 1) {
            int size = MIN(ui.app.icon, c->w - 18);
            icon(c->id, x + c->w / 2, y + size / 2 + 8, size);
            text_at(x + 4, y + c->h - 19, c->w - 8, a->name, fs - 2, TEXT, true, true);
        } else {
            int size = MIN(MIN(ui.app.icon, c->h - 12), 48), tx = x + size + 26;
            icon(c->id, x + size / 2 + 13, y + c->h / 2, size);
            int detail = a->comment && *a->comment;
            text_at(tx, y + c->h / 2 - (detail ? 11 : 0), c->w - size - 90, a->name, fs + 1,
                    TEXT, true, false);
            if (detail)
                text_at(tx, y + c->h / 2 + 11, c->w - size - 90, a->comment, fs - 2, MUTED,
                        false, false);
            if (j == p.selected)
                text_at(x + c->w - 62, y + c->h / 2, 55, "Enter", 13, ACCENT, true, true);
        }
    }
    cairo_restore(cr);
    if (p.total > visible)
        box(p.w - 10, TOP + p.scroll * visible / p.total, 4,
            MAX(6, visible * visible / p.total), 2, LINE);
    box(m, p.h - FOOT, w, 1, 0, LINE);
    text_at(m + 3, p.h - 21, w - (ui.categories ? 165 : 10),
            "Tab   Navegar      Enter   Abrir      Clic derecho   Favoritos      Esc   Cerrar",
            13, MUTED, false, false);
    if (ui.categories)
        text_at(right - 150, p.h - 21, 150,
                p.category < 0 ? "Todas   ›" : desktop_entries_category_name(p.category), 13,
                ACCENT, true, true);
}
static void render_system(void)
{
    int fs = ui.menu.font_size;
    if (p.kind == SYSTEM) {
        for (int i = 0; i < p.count; i++) {
            Cell *c = &p.cells[i];
            int y = c->y + c->h / 2;
            if (i && c->y > p.cells[i - 1].y + c->h)
                box(c->x + 9, c->y - 8, c->w - 18, 1, 0, LINE);
            if (i == p.selected || i == p.hover)
                box(c->x, c->y, c->w, c->h - 2, 9, i == p.hover ? HOVER : SELECTED);
            const SystemItem *a = &actions[c->id];
            int size = MIN(ui.menu.icon, 32);
            if (c->id == 3) {
                paint(ACCENT);
                magnify(c->x + 21, y, 7);
            } else {
                cairo_select_font_face(cr, "DejaVu Sans", CAIRO_FONT_SLANT_NORMAL,
                                       CAIRO_FONT_WEIGHT_NORMAL);
                cairo_set_font_size(cr, size);
                paint(ACCENT);
                cairo_new_path(cr);
                if (c->id == 0) {
                    cairo_arc(cr, c->x + 21, y, 9, 0, 2 * G_PI);
                    cairo_stroke(cr);
                    text_at(c->x + 11, y, 20, "i", 14, ACCENT, true, true);
                } else if (c->id == 9) {
                    cairo_arc(cr, c->x + 21, y, 8, -1, 4.14);
                    cairo_stroke(cr);
                    box(c->x + 20, y - 10, 2, 10, 1, ACCENT);
                } else {
                    cairo_move_to(cr, c->x + 21 - size / 2, y + size * .35);
                    cairo_show_text(cr, a->glyph);
                }
            }
            text_at(c->x + 44, y, c->w - 46, a->name, fs, TEXT, false, false);
            if (c->id == 3 && ui.key == XK_space && c->w >= 270)
                text_at(c->x + c->w - 107, y, 105, "Super + Espacio", 12, MUTED, false, true);
        }
    } else if (p.kind == ABOUT) {
        text_at(0, 55, p.w, AWM_NAME " " AWM_VERSION, 28, TEXT, true, true);
        text_at(0, 102, p.w, "Gestor de ventanas para X11 · C", 17, MUTED, false, true);
        text_at(0, 141, p.w, "Autoría  ·  SamhainV", 16, TEXT, false, true);
        text_at(0, 189, p.w, "github.com/SamhainV/AntonioWM", 16, ACCENT, true, true);
        text_at(0, 252, p.w, "Esc   Cerrar", 14, MUTED, false, true);
    } else {
        text_at(0, 52, p.w, actions[p.confirm].name, 22, TEXT, true, true);
        for (int i = 0; i < 2; i++) {
            box(25 + 210 * i, 99, 199, 50, 12, i == p.selected ? SELECTED : FIELD);
            text_at(25 + 210 * i, 124, 199, i ? "Confirmar" : "Cancelar", 16, TEXT, true, true);
        }
    }
}
static void render(void)
{
    int w = p.w * p.scale, h = p.h * p.scale;
    if (!p.buffer)
        p.buffer = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
    cairo_surface_t *s = p.buffer;
    cr = cairo_create(s);
    cairo_scale(cr, p.scale, p.scale);
    paint(BG);
    cairo_paint(cr);
    if (p.style->border) {
        rounded(.5, .5, p.w - 1, p.h - 1, p.style->radius);
        paint(LINE);
        cairo_set_line_width(cr, 1);
        cairo_stroke(cr);
    }
    if (p.kind == APPLICATIONS)
        render_apps();
    else
        render_system();
    cairo_destroy(cr);
    upload(s, p.win, 0, 0);
    p.dirty = false;
}
static void favorite(int id)
{
    int j = find_id(favorites, nf, id);
    if (j >= 0) {
        nf--;
        memmove(favorites + j, favorites + j + 1, (nf - j) * sizeof(int));
    } else if (nf < MAX_FAV)
        favorites[nf++] = id;
    else
        return;
    popup_save(favorites, nf);
    p.filter = true;
    p.dirty = true;
}
void popup_launch(const ApplicationEntry *a)
{
    char cmd[AWM_DESKTOP_ENTRY_COMMAND_LENGTH];
    if (!desktop_entry_launch_command(a, wm.config.terminal, cmd, sizeof cmd))
        return;
    if (ui.recents) {
        int id = -1;
        for (size_t j = 0; j < desktop_entries_count(); j++)
            if (a == desktop_entries_get(j))
                id = j;
        if (id >= 0) {
            int i = find_id(recent, nr, id);
            if (i < 0) {
                nr = MIN(nr + 1, ui.recent_limit);
                i = nr - 1;
            }
            memmove(recent + 1, recent, i * sizeof(int));
            recent[0] = id;
        }
    }
    popup_close();
    menu_close();
    command_spawn(cmd);
}
static void activate(void)
{
    if (p.kind == ABOUT) {
        popup_close();
        return;
    }
    if (p.kind == CONFIRM) {
        if (p.selected)
            system_activate(p.confirm, true);
        else
            popup_close();
        return;
    }
    if (p.filter)
        filter();
    if (!p.count)
        return;
    int id = p.cells[p.selected].id;
    if (p.kind == SYSTEM)
        system_activate(id, false);
    else
        popup_launch(desktop_entries_get(id));
}
/* A disappearing window must be input-transparent from the first frame. */
static void dismiss(void)
{
    int major = 0, minor = 0, event, error;
    if (!ui.animate || !p.composite || !XShapeQueryExtension(wm.display, &event, &error) ||
        !XShapeQueryVersion(wm.display, &major, &minor) || (major == 1 && minor < 1)) {
        popup_close();
        return;
    }
    XShapeCombineRectangles(wm.display, p.win, ShapeInput, 0, 0, NULL, 0, ShapeSet, Unsorted);
    release_input();
    p.fading = p.win;
    p.win = None;
    p.kind = CLOSED;
    p.fade_start = g_get_monotonic_time();
    taskbar_update();
}
static void keypress(XKeyEvent *e)
{
    /* Only the selector leaves the popup mapped. */
    KeySym base = XLookupKeysym(e, 0);
    unsigned int mods = keyboard_clean_modifiers(e->state);
    if (base == AWM_SCREENSHOT_KEY && mods == AWM_SCREENSHOT_MOD) {
        screenshot_overlay();
        return;
    }
    if ((mods == AWM_SUPER_MOD && (base == AWM_TERMINAL_KEY || base == AWM_MAXIMIZE_KEY ||
                                   base == AWM_FULLSCREEN_KEY)) ||
        (mods == AWM_RESTART_MOD && base == AWM_RESTART_KEY) ||
        ((mods == AWM_DESKTOP_MOD || mods == AWM_SEND_DESKTOP_MOD) &&
         base >= XK_1 && base <= XK_9 && base - XK_1 < wm.desktop_count)) {
        popup_close();
        keyboard_handle_keypress(e);
        return;
    }
    KeySym sym = NoSymbol;
    char text[64];
    Status status;
    int n = p.ic ? Xutf8LookupString(p.ic, e, text, sizeof text, &sym, &status)
                 : XLookupString(e, text, sizeof text, &sym, NULL);
    if (p.ic && (status == XBufferOverflow || status == XLookupNone))
        return;
    if (sym == XK_Escape ||
        (XLookupKeysym(e, 0) == ui.key && keyboard_clean_modifiers(e->state) == ui.modifiers)) {
        dismiss();
        return;
    }
    if ((e->state & Mod1Mask) && (sym == XK_Tab || sym == XK_ISO_Left_Tab)) {
        popup_close();
        keyboard_handle_keypress(e);
        return;
    }
    if (sym == XK_Return || sym == XK_KP_Enter) {
        activate();
        return;
    }
    if (p.filter && (sym == XK_Tab || sym == XK_ISO_Left_Tab || sym == XK_Left ||
                     sym == XK_Right || sym == XK_Down || sym == XK_Up || sym == XK_F2))
        filter();
    int delta = 0, cols = p.count ? p.cells[p.selected].cols : 1;
    if (sym == XK_Left)
        delta = -1;
    else if (sym == XK_Right)
        delta = 1;
    else if (sym == XK_Up)
        delta = -cols;
    else if (sym == XK_Down)
        delta = cols;
    else if (sym == XK_Tab || sym == XK_ISO_Left_Tab)
        delta = (e->state & ShiftMask) ? -1 : 1;
    if (delta && p.count) {
        p.selected = (p.selected + delta + p.count * 12) % p.count;
        p.ensure = true;
        p.dirty = true;
        p.hover = -1;
        return;
    }
    if (p.kind != APPLICATIONS)
        return;
    size_t len = strlen(p.query);
    if (sym == XK_BackSpace && len)
        *g_utf8_prev_char(p.query + len) = 0;
    else if (sym == XK_F2 && p.count) {
        favorite(p.cells[p.selected].id);
        return;
    } else if (sym == XK_F3) {
        p.grid = !p.grid;
        p.mixed = false;
    } else if (n > 0 && n <= (int)sizeof text &&
               !(e->state & (ControlMask | Mod1Mask | Mod4Mask)) && len + n < sizeof p.query &&
               g_utf8_validate(text, n, NULL) && g_unichar_isprint(g_utf8_get_char(text))) {
        memcpy(p.query + len, text, n);
        p.query[len + n] = 0;
    } else
        return;
    p.filter = p.dirty = true;
}
static int hit(int x, int y)
{
    if (p.kind == APPLICATIONS) {
        if (y < TOP || y >= p.h - FOOT)
            return -1;
        y += p.scroll - TOP;
    }
    if (p.kind == CONFIRM)
        return y < 99 || y >= 149 ? -1 : x >= 25 && x < 224 ? 0 : x >= 235 && x < 434 ? 1 : -1;
    for (int i = 0; i < p.count; i++) {
        Cell *c = &p.cells[i];
        if (p.kind == APPLICATIONS && p.scroll == 0 && c->y + c->h > p.h - FOOT - TOP &&
            c->h <= p.h - FOOT - TOP - 36)
            continue;
        if (x >= c->x && x < c->x + c->w && y >= c->y && y < c->y + c->h)
            return i;
    }
    return -1;
}
bool popup_event(XEvent *e)
{
    if (!p.win)
        return false;
    if (e->xany.send_event && (e->type == KeyPress || e->type == ButtonPress))
        return true;
    if (e->type == MapRequest ||
        (e->type == FocusOut && e->xfocus.mode == NotifyNormal && e->xfocus.window == p.win)) {
        popup_close();
        return false;
    }
    if (e->type == Expose && e->xexpose.window == p.win) {
        p.dirty = true;
        return true;
    }
    if (e->type == KeyPress) {
        keypress(&e->xkey);
        return true;
    }
    if (e->type == KeyRelease || e->type == ButtonRelease)
        return true;
    if (e->type != ButtonPress && e->type != MotionNotify)
        return false;
    int rx = e->type == ButtonPress ? e->xbutton.x_root : e->xmotion.x_root;
    int ry = e->type == ButtonPress ? e->xbutton.y_root : e->xmotion.y_root;
    int x = floor((rx - p.x) / p.scale), y = floor((ry - p.y) / p.scale);
    int k = hit(x, y);
    if (e->type == MotionNotify) {
        if (p.hover != k) {
            p.hover = k;
            p.dirty = true;
        }
        return true;
    }
    if (x < 0 || y < 0 || x >= p.w || y >= p.h) {
        dismiss();
        return true;
    }
    unsigned b = e->xbutton.button;
    if (p.kind == ABOUT) {
        if (b == Button1 && y >= 165 && y <= 210) {
            popup_close();
            command_spawn("xdg-open https://github.com/SamhainV/AntonioWM");
        } else
            popup_close();
        return true;
    }
    if (p.kind == APPLICATIONS) {
        if (b == Button4 || b == Button5) {
            p.scroll += b == Button4 ? -90 : 90;
            p.hover = -1;
            p.dirty = true;
            return true;
        }
        if (y >= 35 && y <= 70 && x >= p.w - ui.app.margin - 82 && x < p.w - ui.app.margin) {
            p.mixed = false;
            p.grid = x < p.w - ui.app.margin - 45;
            p.filter = p.dirty = true;
            return true;
        }
        if (ui.categories && y >= p.h - FOOT && x >= p.w - ui.app.margin - 150) {
            if (++p.category == APPLICATION_CATEGORY_COUNT)
                p.category = -1;
            p.filter = p.dirty = true;
            return true;
        }
        if (b == Button3 && k >= 0) {
            favorite(p.cells[k].id);
            return true;
        }
    }
    if (k >= 0 && b == Button1) {
        p.selected = k;
        activate();
    }
    return true;
}
int popup_tick(void)
{
    bool waiting = reload_tick();
    if (system_probe())
        waiting = true;
    if (popup_receive(&p.dirty))
        waiting = true;
    gint64 now = g_get_monotonic_time();
    int timeout = waiting ? 12 : -1;
    if (p.fading) {
        double f = (now - p.fade_start) / (ui.duration * 1000.);
        if (f >= 1)
            popup_close();
        else {
            unsigned long alpha =
                (unsigned long)(4294967295.0 * (1. - f) * p.style->opacity / 100.);
            XChangeProperty(wm.display, p.fading,
                            XInternAtom(wm.display, "_NET_WM_WINDOW_OPACITY", False),
                            XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&alpha, 1);
            timeout = 16;
        }
    }
    if (p.tip_time && now >= p.tip_time) {
        int w = MIN(300, draw_text_width(ui.tooltip) + 20);
        p.tip = XCreateSimpleWindow(wm.display, wm.root, p.tip_x, p.tip_y - 32, w, 26, 1,
                                    wm.bar_separator, wm.bar_item);
        XSetWindowAttributes a = {.override_redirect = True};
        XChangeWindowAttributes(wm.display, p.tip, CWOverrideRedirect, &a);
        XMapRaised(wm.display, p.tip);
        draw_text_ellipsized(p.tip, wm.bar_foreground, 10, draw_text_baseline(26), 5, 0, w - 10,
                             26, ui.tooltip);
        p.tip_time = 0;
    } else if (p.tip_time)
        timeout = 20;
    if (p.win) {
        if (p.kind == APPLICATIONS) {
            if (p.filter)
                filter();
            if (p.im && !p.ic)
                p.ic = XCreateIC(p.im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                                 XNClientWindow, p.win, XNFocusWindow, p.win, NULL);
            popup_worker_start();
        }
        if (ui.animate && p.composite && p.opened) {
            double f = (now - p.opened) / (ui.duration * 1000.);
            opacity(MIN(1., .35 + .65 * f));
            if (f >= 1)
                p.opened = 0;
            else
                timeout = 16;
        }
        if (p.dirty) {
            render();
            timeout = 12;
        }
    }
    return timeout;
}
