#include "wm.h"
#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Only XIDs and owned snapshots survive events. The order is frozen per gesture. */
typedef struct {
    Window window;
    uint64_t serial;
    size_t rank;
    Pixmap image;
    bool attempted;
    size_t bytes;
} SwitcherEntry;

#define SNAPSHOT_BYTE_LIMIT (16U * 1024U * 1024U)
static size_t snapshot_bytes;

static Window popup;
static GC image_gc;
static Window origin;
static bool active;
static bool shown;
static bool refresh_pending;
static int popup_x, popup_y, popup_width, popup_height;
static unsigned long unmap_serial;
static Monitor monitor;
static SwitcherEntry *entries;
static size_t count, selected;
static int image_width, image_height;

static bool eligible(const Client *client)
{
    return client != NULL && client->mapped && desktop_is_current(client) &&
           (client->visible || client->minimized) && client_is_focus_candidate(client);
}

bool switcher_is_active(void)
{
    return active;
}

bool switcher_blocks_enter(const XCrossingEvent *event)
{
    return active || (unmap_serial != 0UL && event->serial == unmap_serial);
}

static bool alt_is_down(void)
{
    char keys[32];
    XModifierKeymap *mapping = XGetModifierMapping(wm.display);
    bool down = false;

    XQueryKeymap(wm.display, keys);
    if (mapping == NULL) return false;
    for (int modifier = 0; modifier < 8; ++modifier) {
        if ((AWM_ALT_MOD & (1U << (unsigned int)modifier)) == 0U) continue;
        for (int index = 0; index < mapping->max_keypermod; ++index) {
            unsigned int code = mapping->modifiermap[modifier * mapping->max_keypermod + index];
            if (code != 0U && ((unsigned char)keys[code / 8U] & (1U << (code % 8U))) != 0U)
                down = true;
        }
    }
    XFreeModifiermap(mapping);
    return down;
}

static void free_image(SwitcherEntry *entry)
{
    if (entry->image != None) XFreePixmap(wm.display, entry->image);
    snapshot_bytes -= entry->bytes;
    entry->bytes = 0U;
    entry->image = None;
    entry->attempted = false;
}

void switcher_cancel(void)
{
    if (!active) return;
    active = false;
    shown = false;
    refresh_pending = false;
    if (popup != None) {
        unmap_serial = NextRequest(wm.display);
        XUnmapWindow(wm.display, popup);
    }
    XUngrabKeyboard(wm.display, CurrentTime);
    for (size_t i = 0U; i < count; ++i) free_image(&entries[i]);
    free(entries);
    entries = NULL;
    count = 0U;
    origin = None;
    image_width = image_height = 0;
}

static Bool destroyed_target(Display *display, XEvent *event, XPointer data)
{
    (void)display;
    return event->type == DestroyNotify &&
           event->xdestroywindow.window == *(const Window *)data;
}

static void finish(bool confirm)
{
    Window target = confirm && count != 0U ? entries[selected].window : origin;
    XEvent destroyed;
    /* The release may precede a queued destruction. Validate while the server
     * is grabbed, and leave DestroyNotify for the normal client lifecycle. */
    x11_transaction_begin();
    XSync(wm.display, False);
    if (target != None && XCheckIfEvent(wm.display, &destroyed, destroyed_target, (XPointer)&target)) {
        XPutBackEvent(wm.display, &destroyed);
        target = None;
    }
    switcher_cancel();
    Client *client = client_find(target);
    if (eligible(client)) {
        if (confirm && client->minimized) client_restore(client);
        if (!client->minimized && client->visible) client_focus(client, true);
    }
    x11_transaction_end();
}

void switcher_cleanup(void)
{
    switcher_cancel();
    if (image_gc != NULL) XFreeGC(wm.display, image_gc);
    image_gc = NULL;
    if (popup != None) XDestroyWindow(wm.display, popup);
    popup = None;
    popup_width = popup_height = 0;
    unmap_serial = 0UL;
}

void switcher_raise(void)
{
    if (active && popup != None) XRaiseWindow(wm.display, popup);
}

static bool create_popup(void)
{
    XSetWindowAttributes attributes;
    XWMHints hints;
    if (popup != None) return true;
    memset(&attributes, 0, sizeof(attributes));
    attributes.override_redirect = True;
    attributes.background_pixel = wm.bar_background;
    attributes.event_mask = ExposureMask;
    popup = XCreateWindow(wm.display, wm.root, 0, 0, 1U, 1U, 0U,
                           CopyFromParent, InputOutput, CopyFromParent,
                           CWOverrideRedirect | CWBackPixel | CWEventMask, &attributes);
    if (popup == None) return false;
    XGCValues gc_values;
    memset(&gc_values, 0, sizeof(gc_values));
    gc_values.graphics_exposures = False;
    image_gc = XCreateGC(wm.display, popup, GCGraphicsExposures, &gc_values);
    if (image_gc == NULL) {
        XDestroyWindow(wm.display, popup); popup = None; return false;
    }
    XStoreName(wm.display, popup, "AntonioWM Alt-Tab");
    memset(&hints, 0, sizeof(hints));
    hints.flags = InputHint;
    hints.input = False;
    XSetWMHints(wm.display, popup, &hints);
    return true;
}

static int compare_entries(const void *left, const void *right)
{
    const SwitcherEntry *a = left, *b = right;
    if (a->serial != b->serial) return a->serial > b->serial ? -1 : 1;
    return a->rank < b->rank ? -1 : a->rank > b->rank ? 1 : 0;
}

static bool collect_entries(void)
{
    Client *client;
    size_t rank = 0U;
    for (client = wm.clients; client != NULL; client = client->next)
        if (eligible(client)) ++count;
    if (count == 0U || count > SIZE_MAX / sizeof(*entries)) return false;
    entries = calloc(count, sizeof(*entries));
    if (entries == NULL) { count = 0U; return false; }
    for (client = wm.clients; client != NULL; client = client->next) {
        if (!eligible(client)) continue;
        entries[rank].window = client->window;
        entries[rank].serial = client->focus_serial;
        entries[rank].rank = rank;
        ++rank;
    }
    qsort(entries, count, sizeof(*entries), compare_entries);
    selected = count; /* No original candidate: forward starts at the first. */
    for (size_t i = 0U; i < count; ++i)
        if (entries[i].window == origin) selected = i;
    return true;
}

static void remove_entry(size_t index)
{
    free_image(&entries[index]);
    memmove(entries + index, entries + index + 1U, (count - index - 1U) * sizeof(*entries));
    --count;
    if (index < selected) --selected;
    if (selected >= count) selected = 0U;
}

static void draw_icon(Client *client, int x, int y, unsigned long background, int maximum)
{
    unsigned int width = (unsigned int)maximum, height = (unsigned int)maximum;
    IconImage *icon = &client->taskbar_icon;
    if (!client->taskbar_icon_loaded) {
        (void)icon_load_client(client->window, 24U, icon);
        client->taskbar_icon_loaded = true;
    }
    if (icon->rgba != NULL) {
        if (icon->width > icon->height) height = width * icon->height / icon->width;
        else width = height * icon->width / icon->height;
        if (width == 0U) width = 1U;
        if (height == 0U) height = 1U;
    }
    if (!icon_draw(popup, icon, x + (maximum - (int)width) / 2,
                   y + (maximum - (int)height) / 2, width, height, background)) {
        draw_rectangle(popup, wm.bar_foreground, x + 2, y + 3,
                        (unsigned int)(maximum - 5), (unsigned int)(maximum - 7));
        draw_line(popup, wm.bar_foreground, x + 2, y + 8, x + maximum - 3, y + 8);
    }
}

static void switcher_render(void)
{
    const int padding = 12, gap = 8, heading_height = 28, caption_height = 32;
    int columns, rows, card_width, card_height, width, height, next_width, next_height;
    size_t first, capacity;
    char heading[112];
    if (!active) return;
    for (size_t i = 0U; i < count;) {
        if (!eligible(client_find(entries[i].window))) remove_entry(i);
        else ++i;
    }
    if (count == 0U) { switcher_cancel(); return; }
    /* Tiny screens retain keyboard confirmation without an invalid rectangle. */
    if (monitor.width < 192 || monitor.height < 160 || !create_popup()) return;
    width = monitor.width - 32 - 2 * padding;
    columns = (width + gap) / (264 + gap);
    if (columns < 1) columns = 1;
    if ((size_t)columns > count) columns = (int)count;
    card_width = (width - (columns - 1) * gap) / columns;
    if (card_width > 304) card_width = 304;
    next_width = card_width - 16;
    next_height = 180;
    height = monitor.height - 32 - 2 * padding - heading_height;
    if (next_height > height - caption_height - 16) next_height = height - caption_height - 16;
    card_height = next_height + caption_height + 16;
    rows = (height + gap) / (card_height + gap);
    if (rows < 1) rows = 1;
    if ((size_t)rows > (count + (size_t)columns - 1U) / (size_t)columns)
        rows = (int)((count + (size_t)columns - 1U) / (size_t)columns);
    capacity = (size_t)columns * (size_t)rows;
    first = (selected / capacity) * capacity;
    width = 2 * padding + columns * card_width + (columns - 1) * gap;
    height = 2 * padding + heading_height + rows * card_height + (rows - 1) * gap;
    if (image_width != next_width || image_height != next_height) {
        for (size_t i = 0U; i < count; ++i) free_image(&entries[i]);
        image_width = next_width;
        image_height = next_height;
    }
    int x_position = monitor.x + (monitor.width - width) / 2;
    int y_position = monitor.y + (monitor.height - height) / 2;
    if (popup_x != x_position || popup_y != y_position ||
        popup_width != width || popup_height != height) {
        XMoveResizeWindow(wm.display, popup, x_position, y_position,
                           (unsigned int)width, (unsigned int)height);
        popup_x = x_position; popup_y = y_position;
        popup_width = width; popup_height = height;
    }
    draw_fill(popup, wm.bar_background, 0, 0, (unsigned int)width, (unsigned int)height);
    (void)snprintf(heading, sizeof(heading), "Alt+Tab   %zu / %zu    Esc: cancelar", selected + 1U, count);
    draw_text_ellipsized(popup, wm.bar_foreground, padding, padding + draw_text_baseline(heading_height),
                         padding, padding, (unsigned int)(width - 2 * padding),
                         (unsigned int)heading_height, heading);
    for (size_t i = 0U; i < count; ++i) {
        SwitcherEntry *entry = &entries[i];
        Client *client;
        int x, y;
        unsigned long background;
        if (i < first || i >= first + capacity) { free_image(entry); continue; }
        client = client_find(entry->window);
        if (client == NULL) continue;
        x = padding + (int)((i - first) % (size_t)columns) * (card_width + gap);
        y = padding + heading_height + (int)((i - first) / (size_t)columns) * (card_height + gap);
        background = i == selected ? wm.bar_selected : wm.bar_item;
        draw_fill(popup, background, x, y, (unsigned int)card_width, (unsigned int)card_height);
        if (!entry->attempted) {
            uint64_t bytes = (uint64_t)(unsigned int)image_width *
                             (unsigned int)image_height *
                             (DefaultDepth(wm.display, wm.screen) <= 32 ? 4U : 8U);
            if (bytes <= SNAPSHOT_BYTE_LIMIT - snapshot_bytes) {
                entry->image = thumbnail_snapshot(client, (unsigned int)image_width,
                                                   (unsigned int)image_height);
                if (entry->image != None) {
                    entry->bytes = (size_t)bytes;
                    snapshot_bytes += entry->bytes;
                }
            }
            entry->attempted = true;
        }
        if (entry->image != None) {
            XCopyArea(wm.display, entry->image, popup, image_gc, 0, 0,
                       (unsigned int)image_width, (unsigned int)image_height, x + 8, y + 8);
        } else {
            draw_fill(popup, wm.bar_background, x + 8, y + 8,
                       (unsigned int)image_width, (unsigned int)image_height);
            int size = image_height < 40 ? image_height : 40;
            draw_icon(client, x + (card_width - size) / 2, y + 8 + (image_height - size) / 2,
                       wm.bar_background, size);
            draw_text_ellipsized(popup, wm.bar_foreground, x + 12,
                                 y + 8 + image_height - 6, x + 12, y + 8,
                                 (unsigned int)(card_width - 24), (unsigned int)image_height,
                                 "Vista no disponible");
        }
        draw_icon(client, x + 8, y + 8 + image_height + 4, background, 24);
        draw_text_ellipsized(popup, wm.bar_foreground, x + 40,
                             y + 8 + image_height + draw_text_baseline(caption_height),
                             x + 40, y + 8 + image_height,
                             (unsigned int)(card_width - 48), (unsigned int)caption_height,
                             client->title != NULL ? client->title : "(sin titulo)");
        /* A three-pixel light outline remains legible over any thumbnail. */
        for (int border = 0; border < (i == selected ? 3 : 1); ++border)
            draw_rectangle(popup, i == selected ? wm.bar_foreground : wm.bar_separator,
                            x + border, y + border, (unsigned int)(card_width - 1 - 2 * border),
                            (unsigned int)(card_height - 1 - 2 * border));
    }
    draw_rectangle(popup, wm.bar_separator, 0, 0, (unsigned int)(width - 1), (unsigned int)(height - 1));
    if (!shown) {
        shown = true;
        XMapRaised(wm.display, popup);
    }
}

void switcher_flush(void)
{
    if (!refresh_pending) return;
    refresh_pending = false;
    switcher_render();
}

void switcher_refresh(void)
{
    if (!active) return;
    refresh_pending = true;
    if (!x11_transaction_active()) switcher_flush();
}

void switcher_step(int direction)
{
    if (!active) {
        Window root_return, child;
        int x, y, child_x, child_y;
        unsigned int mask;
        menu_close();
        task_preview_cancel();
        client_sync_focus();
        origin = wm.focused != NULL ? wm.focused->window : None;
        if (!collect_entries()) { origin = None; return; }
        if (wm.focused != NULL) monitor_for_client(wm.focused, &monitor);
        else if (XQueryPointer(wm.display, wm.root, &root_return, &child,
                                &x, &y, &child_x, &child_y, &mask))
            monitor_for_rectangle(x, y, 1, 1, &monitor);
        else monitor_primary(&monitor);
        if (XGrabKeyboard(wm.display, wm.root, False, GrabModeAsync,
                           GrabModeAsync, wm.last_event_time) != GrabSuccess) {
            for (size_t i = 0U; i < count; ++i) free_image(&entries[i]);
            free(entries); entries = NULL; count = 0U; origin = None;
            return;
        }
        active = true;
    }
    if (selected >= count) selected = direction >= 0 ? 0U : count - 1U;
    else if (direction >= 0) selected = (selected + 1U) % count;
    else selected = selected == 0U ? count - 1U : selected - 1U;
    /* A quick chord confirms without doing unnecessary capture work. */
    if (!alt_is_down()) { finish(true); return; }
    switcher_refresh();
}

bool switcher_handle_event(XEvent *event)
{
    if (!active) return false;
    if (event->type == Expose && event->xexpose.window == popup) {
        if (event->xexpose.count == 0) switcher_refresh();
        return true;
    }
    if (event->type == MotionNotify) return true;
    if (event->type == KeyRelease) {
        wm.last_event_time = event->xkey.time;
        if (!alt_is_down()) finish(true);
        return true;
    }
    if (event->type == KeyPress) {
        KeySym symbol = XLookupKeysym(&event->xkey, 0);
        unsigned int modifiers = keyboard_clean_modifiers(event->xkey.state);
        if ((symbol == AWM_CYCLE_KEY || symbol == XK_ISO_Left_Tab) &&
            (modifiers == AWM_ALT_MOD || modifiers == (AWM_ALT_MOD | ShiftMask))) {
            wm.last_event_time = event->xkey.time;
            switcher_step((modifiers & ShiftMask) != 0U ? -1 : 1);
            return true;
        }
        if (symbol == XK_Alt_L || symbol == XK_Alt_R || symbol == XK_Shift_L || symbol == XK_Shift_R) return true;
        if (symbol == XK_Escape) { wm.last_event_time = event->xkey.time; finish(false); return true; }
        switcher_cancel();
    }
    if (event->type == ButtonPress) switcher_cancel();
    if (event->type == DestroyNotify) {
        for (size_t i = 0U; i < count; ++i) {
            if (entries[i].window == event->xdestroywindow.window) { remove_entry(i); break; }
        }
        if (count == 0U) switcher_cancel();
    }
    return false;
}
