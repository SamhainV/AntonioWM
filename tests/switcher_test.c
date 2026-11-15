#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>
#include <assert.h>
#include <dlfcn.h>
#include <unistd.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Display *display;
static Window root;
static int errors;
static int error_handler(Display *d, XErrorEvent *e)
{
    char text[128]; XGetErrorText(d, e->error_code, text, sizeof(text));
    fprintf(stderr, "XERROR %s request=%u\n", text, e->request_code); ++errors;
    return 0;
}
static void pause_ms(long ms)
{
    struct timespec t = {ms / 1000, ms % 1000 * 1000000};
    XSync(display, False); nanosleep(&t, NULL);
}
static Atom atom(const char *name) { return XInternAtom(display, name, False); }
static unsigned long property(Window w, const char *name)
{
    Atom type; int format; unsigned long n, after, result = ~0UL; unsigned char *data = NULL;
    XGetWindowProperty(display, w, atom(name), 0, 4096, False, AnyPropertyType,
                       &type, &format, &n, &after, &data);
    if (format == 32 && n) result = ((unsigned long *)data)[0];
    if (data) XFree(data);
    return result;
}
static void wait_property(Window w, const char *name, unsigned long expected)
{
    for (int i = 0; i < 100; ++i) { if (property(w, name) == expected) return; pause_ms(20); }
    fprintf(stderr, "%s expected=%lu actual=%lu\n", name, expected, property(w, name)); abort();
}
static Window popup(bool mapped)
{
    Window r, p, *children = NULL, result = None; unsigned int count;
    XQueryTree(display, root, &r, &p, &children, &count);
    for (unsigned int i = 0; i < count; ++i) {
        char *name = NULL; XWindowAttributes a;
        if (XFetchName(display, children[i], &name) && name) {
            if (!strcmp(name, "AntonioWM Alt-Tab") && XGetWindowAttributes(display, children[i], &a) &&
                (!mapped || a.map_state == IsViewable)) result = children[i];
            XFree(name);
        }
    }
    if (children) XFree(children);
    return result;
}
static void wait_popup(bool wanted)
{
    for (int i = 0; i < 100; ++i) { if ((popup(true) != None) == wanted) return; pause_ms(20); }
    fprintf(stderr, "popup wanted=%d\n", wanted); abort();
}
static void key(KeySym symbol, bool down)
{
    XTestFakeKeyEvent(display, XKeysymToKeycode(display, symbol), down, CurrentTime);
    pause_ms(35);
}
static void tab(void) { key(XK_Tab, true); key(XK_Tab, false); }
static void message(Window w, const char *name, long a, long b)
{
    XEvent e = {0}; e.xclient.type = ClientMessage; e.xclient.window = w;
    e.xclient.message_type = atom(name); e.xclient.format = 32;
    e.xclient.data.l[0] = a; e.xclient.data.l[1] = b;
    XSendEvent(display, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
    pause_ms(100);
}
static Window create(const char *name, int x, bool input, const char *type)
{
    Window w = XCreateSimpleWindow(display, root, x, 80, 400, 250, 0, 0, 0x3b627e);
    XStoreName(display, w, name);
    XWMHints hints = {0}; hints.flags = InputHint; hints.input = input; XSetWMHints(display, w, &hints);
    if (type) {
        Atom t = atom(type);
        XChangeProperty(display, w, atom("_NET_WM_WINDOW_TYPE"), XA_ATOM, 32,
                        PropModeReplace, (unsigned char *)&t, 1);
    }
    XMapWindow(display, w); wait_property(w, "WM_STATE", NormalState);
    return w;
}
static void activate(Window w) { message(w, "_NET_ACTIVE_WINDOW", 2, 0); wait_property(root, "_NET_ACTIVE_WINDOW", w); }
static void not_listed(Window w)
{
    Atom t; int f; unsigned long n, after; unsigned char *data = NULL;
    XGetWindowProperty(display, root, atom("_NET_CLIENT_LIST"), 0, 4096, False, XA_WINDOW,
                       &t, &f, &n, &after, &data);
    for (unsigned long i = 0; i < n; ++i) assert(((unsigned long *)data)[i] != w);
    if (data) XFree(data);
    assert(property(w, "WM_STATE") == ~0UL);
}
static void check_focus(Window w)
{
    wait_property(root, "_NET_ACTIVE_WINDOW", w);
    Window focus; int revert; XGetInputFocus(display, &focus, &revert); assert(focus == w);
}
static void snapshot(const char *name)
{
    Window w = popup(true); assert(w);
    XWindowAttributes a; XGetWindowAttributes(display, w, &a);
    XImage *im = XGetImage(display, w, 0, 0, (unsigned)a.width, (unsigned)a.height, AllPlanes, ZPixmap); assert(im);
    char path[1024]; snprintf(path, sizeof(path), "%s/%s.ppm", getenv("SWITCHER_EVIDENCE"), name);
    FILE *f = fopen(path, "wb"); assert(f); fprintf(f, "P6\n%d %d\n255\n", a.width, a.height);
    for (int y = 0; y < a.height; ++y) for (int x = 0; x < a.width; ++x) {
        unsigned long p = XGetPixel(im, x, y);
        fputc((int)(p >> 16) & 255, f); fputc((int)(p >> 8) & 255, f); fputc((int)p & 255, f);
    }
    fclose(f); XDestroyImage(im);
}
static void assert_ungrabbed(void)
{
    assert(XGrabKeyboard(display, root, False, GrabModeAsync, GrabModeAsync, CurrentTime) == GrabSuccess);
    XUngrabKeyboard(display, CurrentTime); pause_ms(20);
}
static unsigned long cpu_ticks(void)
{
    char path[128], line[4096], *save;
    const char *pid = getenv("SWITCHER_WM_PID"); assert(pid);
    snprintf(path, sizeof(path), "/proc/%s/stat", pid);
    FILE *file = fopen(path, "r"); assert(file);
    assert(fgets(line, sizeof(line), file)); fclose(file);
    char *end = strrchr(line, ')'); assert(end);
    unsigned long result = 0UL; int field = 3;
    for (char *token = strtok_r(end + 2, " ", &save); token; token = strtok_r(NULL, " ", &save), ++field)
        if (field == 14 || field == 15) result += strtoul(token, NULL, 10);
    return result;
}
typedef struct { Atom type; unsigned int count; } Resource;
static bool resources(unsigned long *count, unsigned long *bytes)
{
    static void *library;
    if (!library) {
        const char *path = getenv("AWM_XRES_LIBRARY");
        library = dlopen(path ? path : "libXRes.so.1", RTLD_NOW);
    }
    if (!library) return false;
    int (*query)(Display *, XID, int *, Resource **);
    int (*pixmaps)(Display *, XID, unsigned long *);
    void *symbol = dlsym(library, "XResQueryClientResources"); memcpy(&query, &symbol, sizeof(query));
    symbol = dlsym(library, "XResQueryClientPixmapBytes"); memcpy(&pixmaps, &symbol, sizeof(pixmaps));
    assert(query && pixmaps);
    int n; Resource *types;
    XID owner = property(root, "_NET_SUPPORTING_WM_CHECK");
    assert(query(display, owner, &n, &types)); *count = 0UL;
    for (int i = 0; i < n; ++i) *count += types[i].count;
    XFree(types); assert(pixmaps(display, owner, bytes));
    return true; /* Xlib retains extension hooks: keep the library loaded. */
}
static void paint(Window w, unsigned long color, const char *label)
{
    GC gc = XCreateGC(display, w, 0, NULL);
    XSetForeground(display, gc, color); XFillRectangle(display, w, gc, 0, 0, 400, 250);
    XSetForeground(display, gc, 0x18202a); XFillRectangle(display, w, gc, 0, 0, 400, 36);
    XSetForeground(display, gc, 0xffffff); XDrawString(display, w, gc, 14, 23, label, (int)strlen(label));
    for (int i = 0; i < 6; ++i) {
        XSetForeground(display, gc, i % 2 ? 0xffffff : 0x18202a);
        XFillRectangle(display, w, gc, 18, 55 + i * 28, (unsigned int)(80 + i * 38), 12);
    }
    XFreeGC(display, gc); pause_ms(80);
}
static unsigned int pixels(Window w, unsigned long color)
{
    XWindowAttributes a; assert(XGetWindowAttributes(display, w, &a));
    XImage *im = XGetImage(display, w, 0, 0, (unsigned int)a.width, (unsigned int)a.height, AllPlanes, ZPixmap);
    assert(im); unsigned int matches = 0;
    for (int y = 0; y < a.height; ++y) for (int x = 0; x < a.width; ++x)
        if (XGetPixel(im, x, y) == color) ++matches;
    XDestroyImage(im); return matches;
}
static void quick_tab(Window expected)
{
    XTestFakeKeyEvent(display, XKeysymToKeycode(display, XK_Alt_L), True, CurrentTime);
    XTestFakeKeyEvent(display, XKeysymToKeycode(display, XK_Tab), True, CurrentTime);
    XTestFakeKeyEvent(display, XKeysymToKeycode(display, XK_Tab), False, CurrentTime);
    XTestFakeKeyEvent(display, XKeysymToKeycode(display, XK_Alt_L), False, CurrentTime);
    wait_property(root, "_NET_ACTIVE_WINDOW", expected); wait_popup(false);
}
static void bounds(int minimum_x, int maximum_x)
{
    XWindowAttributes a; assert(XGetWindowAttributes(display, popup(true), &a));
    assert(a.x >= minimum_x && a.x + a.width <= maximum_x && a.y >= 0 && a.y + a.height <= 800);
}
static void destroy(Window w)
{
    XDestroyWindow(display, w); pause_ms(120);
}
int main(void)
{
    assert(getenv("DISPLAY") && !strcmp(getenv("DISPLAY"), ":151"));
    assert(getenv("SWITCHER_EVIDENCE")); setvbuf(stdout, NULL, _IOLBF, 0);
    bool fallback = getenv("SWITCHER_EXPECT_FALLBACK") != NULL;
    display = XOpenDisplay(NULL); assert(display); root = DefaultRootWindow(display);
    XSetErrorHandler(error_handler); wait_property(root, "_NET_NUMBER_OF_DESKTOPS", 4);
    const unsigned long colors[] = {0xb94358, 0x278a69, 0x376ab9, 0x9460b5, 0xca8337};
    const char *titles[] = {"Editor - source code", "Terminal - build output", "Browser - project page",
                            "Mail - inbox", "Charts - statistics"};
    Window app[5];
    for (int i = 0; i < 5; ++i) {
        app[i] = create(titles[i], i == 0 ? 840 : 40, true, NULL);
        if (i == 2) XResizeWindow(display, app[i], 400U, 125U);
        if (i == 3) XResizeWindow(display, app[i], 200U, 250U);
        pause_ms(80);
        paint(app[i], colors[i], titles[i]);
    }
    unsigned long icon[] = {1, 1, 0xff22cc88UL};
    XChangeProperty(display, app[0], atom("_NET_WM_ICON"), XA_CARDINAL, 32, PropModeReplace, (unsigned char *)icon, 3);
    Window dock = create("Excluded dock", 10, true, "_NET_WM_WINDOW_TYPE_DOCK");
    Window noinput = create("Excluded no input", 20, false, NULL);
    Window other = create("Other desktop", 30, true, NULL);
    message(other, "_NET_WM_DESKTOP", 1, 2);
    activate(app[0]); activate(app[1]); activate(app[0]);
    XIconifyWindow(display, app[1], DefaultScreen(display)); wait_property(app[1], "WM_STATE", IconicState);
    key(XK_Alt_L, true); tab(); wait_popup(true); check_focus(app[0]);
    Window overlay = popup(true); not_listed(overlay); bounds(640, 1280);
    XWindowAttributes attr; XGetWindowAttributes(display, overlay, &attr); assert(attr.override_redirect);
    XWMHints *hints = XGetWMHints(display, overlay); assert(hints && (hints->flags & InputHint) && !hints->input); XFree(hints);
    pause_ms(150);
    snapshot(fallback ? "fallback-initial" : "initial-cards");
    if (!fallback) for (int i = 0; i < 5; ++i) {
        unsigned int n = pixels(overlay, colors[i]);
        printf("thumbnail color %d: %u pixels\n", i, n);
        assert(n > 500U);
    }
    else for (int i = 0; i < 5; ++i) assert(pixels(overlay, colors[i]) == 0U);
    assert(pixels(overlay, 0x22cc88UL) > 20U);
    snapshot(fallback ? "fallback-five" : "five-real-thumbnails");
    unsigned long idle_before = cpu_ticks(); pause_ms(700);
    unsigned long idle_after = cpu_ticks();
    printf("Idle selector CPU: %lu ticks in 700 ms\n", idle_after - idle_before);
    assert(idle_after - idle_before <= (unsigned long)sysconf(_SC_CLK_TCK) / 5U + 2U);
    tab(); check_focus(app[0]); key(XK_Shift_L, true); tab(); key(XK_Shift_L, false);
    check_focus(app[0]); wait_property(app[1], "WM_STATE", IconicState);
    key(XK_Escape, true); key(XK_Escape, false); wait_popup(false); key(XK_Alt_L, false);
    check_focus(app[0]); wait_property(app[1], "WM_STATE", IconicState); assert_ungrabbed();
    puts("PASS five real-content cards (or explicit no-Composite fallback), icon, deferred focus, reverse and Escape; minimized card retained with taskbar previews disabled");
    quick_tab(app[1]); wait_property(app[1], "WM_STATE", NormalState);
    for (int i = 0; i < 6; ++i) quick_tab(i % 2 == 0 ? app[0] : app[1]);
    puts("PASS rapid MRU alternation and restore minimized only on confirmation");
    activate(app[1]); key(XK_Alt_L, true); tab(); check_focus(app[1]); bounds(0, 640);
    snapshot("left-monitor"); key(XK_Alt_R, true); key(XK_Alt_L, false); wait_popup(true); check_focus(app[1]);
    key(XK_Alt_R, false); wait_popup(false); check_focus(app[0]); assert_ungrabbed();
    /* Frozen initial order is A,B,E,D,C, even when a newcomer obtains focus. */
    key(XK_Alt_L, true); tab(); wait_popup(true);
    Window newcomer = create("Newcomer excluded until next gesture", 60, true, NULL);
    tab(); key(XK_Alt_L, false); wait_popup(false); check_focus(app[4]);
    puts("PASS frozen MRU order, new client not inserted mid-gesture, last Alt release, both active monitors");
    activate(app[0]); key(XK_Alt_L, true); tab(); wait_popup(true);
    destroy(app[4]); app[4] = None; wait_popup(true); check_focus(app[0]);
    key(XK_Alt_L, false); wait_popup(false); check_focus(newcomer); assert_ungrabbed();
    key(XK_Alt_L, true); tab(); wait_popup(true);
    message(root, "_NET_CURRENT_DESKTOP", 1, 0); wait_popup(false); key(XK_Alt_L, false);
    message(root, "_NET_CURRENT_DESKTOP", 0, 0); activate(app[0]); assert_ungrabbed();
    puts("PASS selected client closure prunes frozen list safely; desktop switch cleans up");
    Window many[12];
    for (int i = 0; i < 12; ++i) {
        char name[64]; snprintf(name, sizeof(name), "Window %02d - scrollable real content", i);
        many[i] = create(name, 40, true, NULL); paint(many[i], colors[i % 5], name);
    }
    key(XK_Alt_L, true); tab(); wait_popup(true);
    for (int i = 0; i < 14; ++i) tab();
    check_focus(many[11]); bounds(0, 640); snapshot("many-real-thumbnails");
    key(XK_Escape, true); key(XK_Escape, false); key(XK_Alt_L, false); check_focus(many[11]);
    for (int i = 0; i < 12; ++i) destroy(many[i]);
    activate(app[0]); puts("PASS 12+ windows, adaptive rows/paging, bounded geometry and Escape preserves original focus");
    key(XK_Alt_L, true); tab(); wait_popup(true);
    XEvent restart = {0}; restart.xkey.type = KeyPress; restart.xkey.display = display;
    restart.xkey.window = root; restart.xkey.root = root; restart.xkey.same_screen = True;
    restart.xkey.keycode = XKeysymToKeycode(display, XK_r); restart.xkey.state = Mod4Mask | ShiftMask;
    XSendEvent(display, root, False, SubstructureNotifyMask, &restart); pause_ms(600);
    key(XK_Alt_L, false); wait_popup(false); assert_ungrabbed();
    activate(app[0]);
    Window racing = create("Close immediately after Alt release", 50, true, NULL);
    activate(app[0]); key(XK_Alt_L, true); tab(); wait_popup(true);
    XTestFakeKeyEvent(display, XKeysymToKeycode(display, XK_Alt_L), False, CurrentTime);
    XDestroyWindow(display, racing); pause_ms(200); wait_popup(false);
    assert(property(root, "_NET_ACTIVE_WINDOW") != racing); assert_ungrabbed();
    puts("PASS release/close race without activating a stale XID");
    unsigned long resources_before = 0UL, bytes_before = 0UL, resources_after, bytes_after;
    bool have_resources = resources(&resources_before, &bytes_before);
    for (int i = 0; i < 15; ++i) { key(XK_Alt_L, true); tab(); key(XK_Escape, true); key(XK_Escape, false); key(XK_Alt_L, false); wait_popup(false); }
    if (have_resources) {
        assert(resources(&resources_after, &bytes_after));
        printf("XRes before=%lu/%lu bytes; after 15 gestures=%lu/%lu bytes\n",
               resources_before, bytes_before, resources_after, bytes_after);
        assert(resources_after <= resources_before + 4UL && bytes_after <= bytes_before + 4096UL);
    } else puts("SKIP XRes: library not available");
    destroy(newcomer); destroy(dock); destroy(noinput); destroy(other);
    for (int i = 1; i < 5; ++i) if (app[i] != None) destroy(app[i]);
    activate(app[0]); key(XK_Alt_L, true); tab(); wait_popup(true); check_focus(app[0]);
    key(XK_Alt_L, false); check_focus(app[0]);
    XIconifyWindow(display, app[0], DefaultScreen(display)); wait_property(app[0], "WM_STATE", IconicState);
    key(XK_Alt_L, true); tab(); wait_popup(true); key(XK_Alt_L, false);
    wait_property(app[0], "WM_STATE", NormalState); check_focus(app[0]);
    destroy(app[0]); key(XK_Alt_L, true); tab(); wait_popup(false); key(XK_Alt_L, false); assert_ungrabbed();
    assert(errors == 0); XCloseDisplay(display);
    puts("PASS restart, repeat/cancel cycles, single/minimized/zero windows, grabs and teardown without test X errors");
    return 0;
}
