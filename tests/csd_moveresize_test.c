#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Display *d;
static Window root;
static void pause_ms(void)
{
    struct timespec t = {0, 150000000};
    XSync(d, False); nanosleep(&t, NULL);
}
static Atom atom(const char *s) { return XInternAtom(d, s, False); }
static void message(Window w, const char *name, long a, long b, long c, long e)
{
    XEvent v = {0};
    v.xclient.type = ClientMessage; v.xclient.window = w;
    v.xclient.message_type = atom(name); v.xclient.format = 32;
    v.xclient.data.l[0] = a; v.xclient.data.l[1] = b;
    v.xclient.data.l[2] = c; v.xclient.data.l[3] = e;
    v.xclient.data.l[4] = 1;
    XSendEvent(d, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &v);
    pause_ms();
}
static XWindowAttributes geometry(Window w)
{
    XWindowAttributes a; Window child;
    assert(XGetWindowAttributes(d, w, &a));
    XTranslateCoordinates(d, w, root, 0, 0, &a.x, &a.y, &child);
    return a;
}
static void motion(int x, int y) { XTestFakeMotionEvent(d, -1, x, y, CurrentTime); pause_ms(); }
static void button(unsigned int b, Bool down) { XTestFakeButtonEvent(d, b, down, CurrentTime); pause_ms(); }
static void key(KeySym k, Bool down) { XTestFakeKeyEvent(d, XKeysymToKeycode(d, k), down, CurrentTime); pause_ms(); }
static void drag(Window w, int x, int y, int dx, int dy, Bool alt)
{
    XWindowAttributes a = geometry(w), b;
    motion(x, y);
    if (alt) key(XK_Alt_L, True);
    button(1, True); motion(x + 8, y + 5); motion(x + dx, y + dy);
    button(1, False);
    if (alt) key(XK_Alt_L, False);
    b = geometry(w);
    printf("drag alt=%d before=%d,%d after=%d,%d expected_delta=%d,%d\n", alt, a.x, a.y, b.x, b.y, dx, dy);
    fflush(stdout);
    assert(b.x == a.x + dx && b.y == a.y + dy);
}
static Window find_app(const char *name)
{
    for (int i = 0; i < 100; ++i) {
        Atom type; int fmt; unsigned long n, after; unsigned char *data = NULL;
        XGetWindowProperty(d, root, atom("_NET_CLIENT_LIST"), 0, 4096, False,
                           XA_WINDOW, &type, &fmt, &n, &after, &data);
        if (fmt == 32 && data) {
            Window *windows = (Window *)data;
            for (unsigned long j = 0; j < n; ++j) {
                XClassHint hint = {0};
                if (XGetClassHint(d, windows[j], &hint)) {
                    Bool match = (hint.res_class && strstr(hint.res_class, name)) ||
                                 (hint.res_name && strstr(hint.res_name, name));
                    XFree(hint.res_class); XFree(hint.res_name);
                    if (match) { Window w = windows[j]; XFree(data); return w; }
                }
            }
        }
        XFree(data); pause_ms();
    }
    fprintf(stderr, "Application %s not found\n", name); abort();
}
static unsigned long property(Window w, const char *name)
{
    Atom type; int fmt; unsigned long n, after, value = ~0UL; unsigned char *data = NULL;
    XGetWindowProperty(d, w, atom(name), 0, 1, False, AnyPropertyType,
                       &type, &fmt, &n, &after, &data);
    if (fmt == 32 && n && data) value = *(unsigned long *)data;
    XFree(data); return value;
}
static unsigned int popup_count(void)
{
    Window r, parent, *children = NULL;
    unsigned int count = 0, visible = 0;
    assert(XQueryTree(d, root, &r, &parent, &children, &count));
    for (unsigned int i = 0; i < count; ++i) {
        XWindowAttributes a;
        if (XGetWindowAttributes(d, children[i], &a) &&
            a.override_redirect && a.map_state == IsViewable) ++visible;
    }
    XFree(children); return visible;
}
static void lifecycle(Window w)
{
    assert(property(root, "_NET_ACTIVE_WINDOW") == w);
    message(w, "WM_CHANGE_STATE", IconicState, 0, 0, 0);
    assert(property(w, "WM_STATE") == IconicState);
    message(w, "_NET_ACTIVE_WINDOW", 2, 0, 0, 0);
    assert(property(w, "WM_STATE") == NormalState);
    assert(geometry(w).map_state == IsViewable);
    assert(property(root, "_NET_ACTIVE_WINDOW") == w);
}
int main(int argc, char **argv)
{
    d = XOpenDisplay(NULL); assert(d); root = DefaultRootWindow(d);
    if (argc > 2 && strcmp(argv[1], "--close") == 0) {
        message((Window)strtoul(argv[2], NULL, 0), "_NET_CLOSE_WINDOW", 0, 2, 0, 0);
        XCloseDisplay(d); return 0;
    }
    if (argc > 1) {
        Window w = find_app(argv[1]); XWindowAttributes a = geometry(w);
        printf("APP window=0x%lx class=%s frame_left=%lu\n", w, argv[1], property(w, "_NET_FRAME_EXTENTS"));
        if (getenv("CSD_BASELINE_ALT_ONLY")) {
            drag(w, a.x + 220, a.y + 100, 40, 30, True);
            lifecycle(w);
            puts("PASS baseline Alt-drag, minimize/restore and focus");
            XCloseDisplay(d); return 0;
        }
        Bool qt = strcmp(argv[1], "awm-csd-qt") == 0;
        drag(w, a.x + 220, a.y + (qt ? -15 : 28), 60, 45, False);
        a = geometry(w); drag(w, a.x + 220, a.y + 100, 40, 30, True);
        a = geometry(w);
        if (qt) key(XK_Alt_L, True);
        motion(a.x + a.width - 1, a.y + a.height - 1);
        button(qt ? 3 : 1, True); motion(a.x + a.width + 35, a.y + a.height + 25); button(qt ? 3 : 1, False);
        if (qt) key(XK_Alt_L, False);
        XWindowAttributes b = geometry(w);
        assert(b.width > a.width && b.height > a.height);
        lifecycle(w);
        if (strcmp(argv[1], "awm-csd-gtk") == 0) {
            a = geometry(w);
            unsigned int popups = popup_count();
            unsigned long point = property(w, "_AWM_TEST_MENU_POINT");
            assert(point != ~0UL);
            motion(a.x + (int)(point & 0xffff), a.y + (int)(point >> 16));
            button(1, True); button(1, False);
            assert(popup_count() > popups);
            key(XK_Escape, True); key(XK_Escape, False);
            assert(popup_count() == popups);
            motion(a.x + 35, a.y + 25); button(1, True); button(1, False);
            Window active = property(root, "_NET_ACTIVE_WINDOW"), parent = None;
            assert(active != w && active != None);
            assert(XGetTransientForHint(d, active, &parent) && parent == w);
            key(XK_Escape, True); key(XK_Escape, False);
            assert(property(root, "_NET_ACTIVE_WINDOW") == w);
            puts("PASS GTK menu dismissal and modal transient dialog focus/close");
        } else if (qt) {
            a = geometry(w);
            unsigned int popups = popup_count();
            motion(a.x + 20, a.y + 10); button(1, True); button(1, False);
            assert(popup_count() > popups);
            key(XK_Down, True); key(XK_Down, False);
            key(XK_Return, True); key(XK_Return, False);
            Window active = property(root, "_NET_ACTIVE_WINDOW"), parent = None;
            assert(active != w && active != None);
            assert(XGetTransientForHint(d, active, &parent) && parent == w);
            key(XK_Escape, True); key(XK_Escape, False);
            assert(property(root, "_NET_ACTIVE_WINDOW") == w);
            puts("PASS Qt menu and modal transient dialog focus/close");
        }
        Window other = XCreateSimpleWindow(d, root, 950, 600, 180, 100, 0, 0, 0);
        XStoreName(d, other, "Temporary AltTab companion");
        XMapWindow(d, other); pause_ms(); pause_ms();
        assert(property(root, "_NET_ACTIVE_WINDOW") == other);
        key(XK_Alt_L, True); key(XK_Tab, True); key(XK_Tab, False); key(XK_Alt_L, False);
        assert(property(root, "_NET_ACTIVE_WINDOW") == w);
        XDestroyWindow(d, other); pause_ms();
        puts("PASS application move, Alt-drag, resize, minimize/restore, focus, AltTab");
        XCloseDisplay(d); return 0;
    }
    Window unrelated = XCreateSimpleWindow(d, root, 950, 600, 180, 100, 0, 0, 0);
    XStoreName(d, unrelated, "Unrelated focus regression window");
    XMapWindow(d, unrelated); pause_ms(); pause_ms();
    for (int csd = 0; csd < 2; ++csd) {
        Window w = XCreateSimpleWindow(d, root, 100, 100, 380, 240, 0, 0, 0xffffff);
        if (csd) {
            unsigned long motif[5] = {2, 0, 0, 0, 0};
            XChangeProperty(d, w, atom("_MOTIF_WM_HINTS"), atom("_MOTIF_WM_HINTS"), 32,
                            PropModeReplace, (unsigned char *)motif, 5);
        }
        XStoreName(d, w, "CSD protocol regression"); XMapWindow(d, w); pause_ms(); pause_ms();
        assert((property(w, "_NET_FRAME_EXTENTS") == 0) == csd);
        for (int direction = 0; direction <= 8; ++direction) {
            XWindowAttributes a = geometry(w);
            int px = a.x + a.width / 2, py = a.y + a.height / 2;
            motion(px, py);
            message(w, "_NET_WM_MOVERESIZE", px, py, direction, 1);
            motion(px + 20, py + 15);
            button(2, True); button(2, False); /* Must not end Button1 operation. */
            motion(px + 40, py + 30);
            XWindowAttributes b = geometry(w);
            if (direction == 8) assert(b.x == a.x + 40 && b.y == a.y + 30);
            else {
                int left = direction == 0 || direction == 6 || direction == 7;
                int top = direction <= 2;
                int horizontal = direction != 1 && direction != 5;
                int vertical = direction != 3 && direction != 7;
                assert(b.width == a.width + (horizontal ? (left ? -40 : 40) : 0));
                assert(b.height == a.height + (vertical ? (top ? -30 : 30) : 0));
            }
            button(1, True); button(1, False);
            motion(px + 50, py + 40);
            XWindowAttributes c = geometry(w);
            assert(c.x == b.x && c.y == b.y && c.width == b.width && c.height == b.height);
        }
        for (int direction = 9; direction <= 10; ++direction) {
            XWindowAttributes a = geometry(w);
            message(w, "_NET_WM_MOVERESIZE", 0, 0, direction, 0);
            key(XK_Right, True); key(XK_Right, False);
            key(XK_Down, True); key(XK_Down, False);
            key(XK_Return, True); key(XK_Return, False);
            XWindowAttributes b = geometry(w);
            if (direction == 9) assert(b.width == a.width + 10 && b.height == a.height + 10);
            else assert(b.x == a.x + 10 && b.y == a.y + 10);
        }
        message(w, "_NET_WM_MOVERESIZE", 400, 400, 8, 1);
        message(w, "_NET_WM_MOVERESIZE", 0, 0, 11, 0);
        XWindowAttributes a = geometry(w); motion(420, 420);
        assert(geometry(w).x == a.x);
        message(w, "_NET_WM_MOVERESIZE", 420, 420, 8, 1);
        key(XK_Escape, True); key(XK_Escape, False); motion(440, 440);
        assert(geometry(w).x == a.x);
        message(w, "_NET_WM_MOVERESIZE", 440, 440, 12, 1); motion(460, 460);
        assert(geometry(w).x == a.x);
        /* Another connection's active grab must leave no phantom operation. */
        assert(XGrabPointer(d, root, False, 0, GrabModeAsync, GrabModeAsync, None, None, CurrentTime) == GrabSuccess);
        message(w, "_NET_WM_MOVERESIZE", 460, 460, 8, 1);
        XUngrabPointer(d, CurrentTime); motion(480, 480);
        assert(geometry(w).x == a.x);
        lifecycle(w);
        Window dialog = XCreateSimpleWindow(d, root, 300, 300, 160, 100, 0, 0, 0);
        XSetTransientForHint(d, dialog, w); XMapWindow(d, dialog); pause_ms(); pause_ms();
        assert(property(root, "_NET_ACTIVE_WINDOW") == dialog);
        XDestroyWindow(d, dialog); pause_ms(); pause_ms();
        assert(property(root, "_NET_ACTIVE_WINDOW") == w);
        XDestroyWindow(d, w); pause_ms();
    }
    XDestroyWindow(d, unrelated); pause_ms();
    puts("PASS traditional/CSD: eight resize edges, move, initiating button, keyboard, cancel, Escape, invalid direction, failed grab, transient parent focus, minimize/restore");
    XCloseDisplay(d); return 0;
}
