#include "wm.h"
#include "popup.h"
#include "config.h"

static Bool destroy_for_client(Display *display, XEvent *queued, XPointer data)
{
    Window window = *(const Window *)data;

    (void)display;
    return queued->type == DestroyNotify && !queued->xdestroywindow.send_event &&
           queued->xdestroywindow.window == window;
}

/* Window fields differ for substructure events: xany.window is their parent. */
static Window event_target(const XEvent *event)
{
    switch (event->type) {
    case DestroyNotify: return event->xdestroywindow.window;
    case UnmapNotify: return event->xunmap.window;
    case MapNotify: return event->xmap.window;
    case MapRequest: return event->xmaprequest.window;
    case ConfigureRequest: return event->xconfigurerequest.window;
    case ConfigureNotify: return event->xconfigure.window;
    case KeyPress: case KeyRelease: case ButtonPress: case ButtonRelease:
    case MotionNotify: case EnterNotify: case LeaveNotify: case FocusIn:
    case FocusOut: case Expose: case PropertyNotify: case ClientMessage:
        return event->xany.window;
    default: return None;
    }
}

typedef struct {
    Window window;
    size_t before_destroy;
    size_t index;
} ObsoleteEvents;

static Bool obsolete_event(Display *display, XEvent *event, XPointer data)
{
    ObsoleteEvents *obsolete = (ObsoleteEvents *)data;
    (void)display;
    return obsolete->index++ < obsolete->before_destroy &&
           event_target(event) == obsolete->window;
}

/* Remove only events preceding this death. A client may reuse its XID and
 * queue a new MapRequest after DestroyNotify; that is a different lifetime. */
static void discard_obsolete_events(Window window, size_t before_destroy)
{
    XEvent unused;
    ObsoleteEvents obsolete = {window, before_destroy, 0U};
    while (obsolete.before_destroy != 0U) {
        obsolete.index = 0U;
        if (!XCheckIfEvent(wm.display, &unused, obsolete_event, (XPointer)&obsolete)) break;
        --obsolete.before_destroy;
    }
}

typedef struct {
    size_t position;
    bool any_destroy;
} DestroyScan;

static uint64_t snapshot_serial;
static bool snapshot_has_destroy;

static Bool managed_destroy(Display *display, XEvent *event, XPointer data)
{
    DestroyScan *scan = (DestroyScan *)data;
    (void)display;
    ++scan->position;
    if (event->type != DestroyNotify || event->xdestroywindow.send_event) return False;
    scan->any_destroy = true;
    return client_find(event->xdestroywindow.window) != NULL;
}

static Bool target_destroy(Display *display, XEvent *event, XPointer data)
{
    ObsoleteEvents *target = (ObsoleteEvents *)data;
    ++target->index;
    return destroy_for_client(display, event, (XPointer)&target->window);
}

/* Caller holds the nestable server transaction. Retire the complete snapshot
 * before any focus, icons, properties or thumbnails can consult another XID. */
void events_reap_destroyed(XEvent *current)
{
    XEvent destroyed;
    Window target = current != NULL ? event_target(current) : None;
    Client *client = client_find(target);
    uint64_t serial = x11_transaction_serial();
    bool scan_needed = snapshot_serial != serial;
    bool current_death = false;

    if (current != NULL && current->type == DestroyNotify) {
        if (current->xdestroywindow.send_event) current->type = 0;
        else if (client != NULL) { client->destroyed = true; current_death = true; }
    }
    /* A stale MapRequest/frame-extents request may belong to a window which
     * died before it was ever managed. Preserve its DestroyNotify for tray
     * and other owners, but never execute its obsolete requests. */
    if (current != NULL && current->type != 0 && current->type != DestroyNotify &&
        target != None && client == NULL &&
        (scan_needed || snapshot_has_destroy)) {
        ObsoleteEvents match = {target, 0U, 0U};
        if (XCheckIfEvent(wm.display, &destroyed, target_destroy, (XPointer)&match)) {
            discard_obsolete_events(target, match.index - 1U);
            XPutBackEvent(wm.display, &destroyed);
            current->type = 0;
        }
    }
    /* The outer grab freezes other X connections. A notification batch can
     * reuse this complete death snapshot until that grab is released. The
     * only WM-initiated client death (XKillClient) invalidates it explicitly.
     * This cache never crosses an outer transaction or an XID lifetime. */
    if (scan_needed) {
        for (;;) {
            DestroyScan scan = {0U, false};
            if (!XCheckIfEvent(wm.display, &destroyed, managed_destroy,
                               (XPointer)&scan)) {
                snapshot_has_destroy = scan.any_destroy;
                break;
            }
            Window window = destroyed.xdestroywindow.window;
            Client *dead = client_find(window);
            dead->destroyed = true;
            discard_obsolete_events(window, scan.position - 1U);
        }
        snapshot_serial = serial;
    }
    if (current != NULL && client != NULL && client->destroyed) current->type = 0;
    if (scan_needed || current_death) client_reap_destroyed();
}

static void handle_map_request(const XMapRequestEvent *event)
{
    Client *client = client_find(event->window);

    if (client != NULL) {
        client_show(client);
    } else {
        client_manage(event->window, true);
    }
}

static void handle_unmap_notify(const XUnmapEvent *event)
{
    Client *client = client_find(event->window);

    if (client != NULL) {
        if (client->ignore_unmap > 0U) {
            --client->ignore_unmap;
            return;
        }
        /* All deaths preceding this transaction were already retired. The
         * server grab keeps this withdrawal alive through its cleanup. */
        client_unmanage(client, false);
        return;
    }

    client = client_find_any(event->window);
    if (client != NULL && event->window == client->frame) {
        client->visible = false;
    }
}

static void handle_destroy_notify(const XDestroyWindowEvent *event)
{
    Client *client = client_find(event->window);

    if (client != NULL) {
        client_unmanage(client, true);
    }
}

static void handle_enter_notify(const XCrossingEvent *event)
{
    Client *client;

    wm.last_event_time = event->time;
    if (switcher_blocks_enter(event)) return;
    (void)taskbar_handle_enter(event);
    decor_handle_enter(event);
    if (!wm.config.focus_follows_mouse || event->mode != NotifyNormal ||
        event->detail == NotifyInferior) {
        return;
    }

    client = client_find_any(event->window);
    if (client != NULL && client->visible) {
        client_focus(client, false);
    }
}

static void handle_leave_notify(const XCrossingEvent *event)
{
    wm.last_event_time = event->time;
    (void)taskbar_handle_leave(event);
    decor_handle_leave(event);
}

static void handle_normal_hints(Client *client)
{
    int width;
    int height;

    if (client->maximized) {
        width = client->old_width;
        height = client->old_height;
        client_apply_size_hints(client, &width, &height);
        client->old_width = width;
        client->old_height = height;
        return;
    }
    if (client->fullscreen) {
        width = client->fullscreen_width;
        height = client->fullscreen_height;
        client_apply_size_hints(client, &width, &height);
        client->fullscreen_width = width;
        client->fullscreen_height = height;
        return;
    }

    width = client->width;
    height = client->height;
    client_apply_size_hints(client, &width, &height);
    if (width != client->width || height != client->height) {
        client->width = width;
        client->height = height;
        decor_apply_geometry(client);
    }
}

static void handle_property_notify(const XPropertyEvent *event)
{
    Client *client = client_find(event->window);

    wm.last_event_time = event->time;
    if (client != NULL && event->atom == wm.atoms.net_wm_icon) {
        icon_free(&client->taskbar_icon);
        client->taskbar_icon_loaded = false;
        taskbar_update();
    } else if (client != NULL &&
        (event->atom == XA_WM_NAME || event->atom == wm.atoms.net_wm_name)) {
        client_update_title(client);
    } else if (client != NULL && event->atom == XA_WM_HINTS) {
        icon_free(&client->taskbar_icon);
        client->taskbar_icon_loaded = false;
        hints_refresh_focus_model(client);
        hints_refresh_urgency(client);
        client_reconsider_focus(client);
        taskbar_update();
    } else if (client != NULL && event->atom == wm.atoms.wm_protocols) {
        hints_refresh_focus_model(client);
        client_reconsider_focus(client);
    } else if (client != NULL && event->atom == XA_WM_NORMAL_HINTS) {
        handle_normal_hints(client);
    } else if (client != NULL &&
               (event->atom == XA_WM_TRANSIENT_FOR ||
                event->atom == wm.atoms.net_wm_window_type ||
                event->atom == wm.atoms.motif_wm_hints)) {
        Client *parent;

        client_refresh_decor(client);
        parent = client_find(client->transient_for);
        if (parent != NULL && !client->sticky &&
            client->desktop != parent->desktop) {
            desktop_move_client(client, parent->desktop);
        }
    } else if (client != NULL &&
               (event->atom == wm.atoms.net_wm_strut ||
                event->atom == wm.atoms.net_wm_strut_partial)) {
        ewmh_refresh_strut(client);
        ewmh_recalculate_workarea();
        stacking_enforce();
    }
}

static void handle_focus_in(const XFocusChangeEvent *event)
{
    Client *client;
    Window actual_focus;
    int revert_to;

    if (event->mode != NotifyNormal && event->mode != NotifyWhileGrabbed) {
        return;
    }
    if (event->detail == NotifyInferior || event->detail == NotifyPointer) {
        return;
    }

    client = client_find(event->window);
    if (client == NULL) {
        return;
    }

    XGetInputFocus(wm.display, &actual_focus, &revert_to);
    (void)revert_to;
    if (actual_focus == event->window) {
        client_note_focus(client);
    }
}

static void refresh_screen_layout(bool refresh_monitors)
{
    XWindowAttributes attributes;
    Client *client;

    switcher_cancel();
    task_preview_cancel();
    if (XGetWindowAttributes(wm.display, wm.root, &attributes) != 0) {
        wm.screen_width = attributes.width;
        wm.screen_height = attributes.height;
    } else {
        wm.screen_width = DisplayWidth(wm.display, wm.screen);
        wm.screen_height = DisplayHeight(wm.display, wm.screen);
    }
    if (refresh_monitors) {
        monitor_refresh();
    }
    for (client = wm.clients; client != NULL; client = client->next) {
        ewmh_refresh_strut(client);
    }
    ewmh_recalculate_workarea();
    stacking_enforce();
    taskbar_update();
    popup_close();
    menu_reconfigure();
}

static void handle_configure_notify(const XConfigureEvent *event)
{
    if (event->window != wm.root) {
        return;
    }

    wm.screen_width = event->width;
    wm.screen_height = event->height;
    refresh_screen_layout(true);
}

static void handle_client_message(const XClientMessageEvent *event)
{
    Client *client;

    if (ewmh_handle_client_message(event)) {
        return;
    }

    if (event->message_type != wm.atoms.wm_change_state || event->format != 32 ||
        event->data.l[0] != IconicState) {
        return;
    }

    client = client_find(event->window);
    if (client != NULL) {
        client_minimize(client);
    }
}

static void handle_map_notify(const XMapEvent *event)
{
    Client *client = client_find(event->window);

    if (client != NULL) {
        client->mapped = true;
        return;
    }

    client = client_find_any(event->window);
    if (client != NULL && event->window == client->frame) {
        client->visible = desktop_is_current(client) && !client->minimized;
    }
}

static void dispatch_event(XEvent *event)
{
    /* Ignore queued input during the selector handoff, including the
     * classic menu. Keep dispatching expose, mapping and client events. */
    if (screenshot_fd() >= 0 &&
        (event->type == KeyPress || event->type == ButtonPress ||
         event->type == ButtonRelease || event->type == MotionNotify))
        return;
    if (popup_event(event)) return;
    if (switcher_handle_event(event)) return;
    if (monitor_handle_event(event)) {
        refresh_screen_layout(true);
        return;
    }
    if (tray_handle_event(event)) {
        return;
    }

    switch (event->type) {
    case MapRequest:
        handle_map_request(&event->xmaprequest);
        break;
    case ConfigureRequest:
        client_configure_request(&event->xconfigurerequest);
        break;
    case DestroyNotify:
        handle_destroy_notify(&event->xdestroywindow);
        break;
    case UnmapNotify:
        handle_unmap_notify(&event->xunmap);
        break;
    case ButtonPress:
        task_preview_cancel();
        if (!menu_handle_button_press(&event->xbutton) &&
            !taskbar_handle_button_press(&event->xbutton)) {
            mouse_handle_button_press(&event->xbutton);
        }
        break;
    case ButtonRelease:
        if (!menu_handle_button_release(&event->xbutton) &&
            !taskbar_handle_button_release(&event->xbutton)) {
            mouse_handle_button_release(&event->xbutton);
        }
        break;
    case MotionNotify:
        if (wm.drag.keyboard_mode) break;
        if (!menu_handle_motion(&event->xmotion) &&
            !taskbar_handle_motion(&event->xmotion)) {
            mouse_handle_motion(&event->xmotion);
        }
        break;
    case KeyPress:
        if (mouse_handle_drag_key(&event->xkey)) break;
        if (!menu_handle_keypress(&event->xkey)) {
            keyboard_handle_keypress(&event->xkey);
        }
        break;
    case EnterNotify:
        handle_enter_notify(&event->xcrossing);
        break;
    case LeaveNotify:
        handle_leave_notify(&event->xcrossing);
        break;
    case PropertyNotify:
        handle_property_notify(&event->xproperty);
        break;
    case ClientMessage:
        handle_client_message(&event->xclient);
        break;
    case ConfigureNotify:
        handle_configure_notify(&event->xconfigure);
        break;
    case FocusIn:
        handle_focus_in(&event->xfocus);
        break;
    case Expose:
        task_preview_handle_expose(&event->xexpose);
        menu_handle_expose(&event->xexpose);
        taskbar_handle_expose(&event->xexpose);
        decor_handle_expose(&event->xexpose);
        break;
    case MappingNotify:
        keyboard_refresh_mapping(&event->xmapping);
        break;
    case MapNotify:
        handle_map_notify(&event->xmap);
        break;
    default:
        break;
    }
}

void events_dispatch(XEvent *event)
{
    x11_transaction_begin();
    events_reap_destroyed(event);
    if (event->type != 0) dispatch_event(event);
    /* WM-initiated XKillClient can itself destroy several windows inside
     * this transaction. Reconcile before the final selector repaint. */
    if (wm.client_kill_pending) {
        wm.client_kill_pending = false;
        snapshot_serial = 0U;
        XSync(wm.display, False);
        events_reap_destroyed(NULL);
    }
    switcher_refresh();
    x11_transaction_end();
}
