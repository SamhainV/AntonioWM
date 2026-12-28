#include "wm.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

WM wm;
static bool fail_allocation;
void *__real_malloc(size_t size);
void *__wrap_malloc(size_t size);
void *__wrap_malloc(size_t size)
{
    return fail_allocation ? NULL : __real_malloc(size);
}
void decor_redraw(Client *client) { (void)client; }
void taskbar_update(void) {}
void task_preview_client_title_changed(Client *client) { (void)client; }

int main(void)
{
    Client client = {0};
    const size_t size = 1024U * 1024U;
    unsigned char *text = malloc(size);
    Atom protocols[65];
    assert(text != NULL);
    memset(text, 'A', size);
    wm.display = XOpenDisplay(NULL);
    assert(wm.display != NULL);
    wm.screen = DefaultScreen(wm.display);
    wm.root = DefaultRootWindow(wm.display);
    wm.atoms.net_wm_name = XInternAtom(wm.display, "_NET_WM_NAME", False);
    wm.atoms.utf8_string = XInternAtom(wm.display, "UTF8_STRING", False);
    wm.atoms.wm_protocols = XInternAtom(wm.display, "WM_PROTOCOLS", False);
    wm.atoms.wm_take_focus = XInternAtom(wm.display, "WM_TAKE_FOCUS", False);
    client.window = XCreateSimpleWindow(wm.display, wm.root, 0, 0, 100, 100, 0, 0, 0);
    XChangeProperty(wm.display, client.window, wm.atoms.net_wm_name,
                    wm.atoms.utf8_string, 8, PropModeReplace, text, (int)size);
    client_update_title(&client);
    printf("title_bytes=%zu\n", strlen(client.title));
    fflush(stdout);
    assert(strlen(client.title) == 4096U);
    char *previous = client.title;
    fail_allocation = true;
    client_update_title(&client);
    fail_allocation = false;
    assert(client.title == previous && strlen(client.title) == 4096U);
    /* A three-byte character straddles the 4096-byte boundary. */
    text[4095] = 0xe2; text[4096] = 0x82; text[4097] = 0xac;
    XChangeProperty(wm.display, client.window, wm.atoms.net_wm_name,
                    wm.atoms.utf8_string, 8, PropModeReplace, text, (int)size);
    client_update_title(&client);
    assert(strlen(client.title) == 4095U);
    XChangeProperty(wm.display, client.window, wm.atoms.net_wm_name,
                    XA_CARDINAL, 8, PropModeReplace, text, 32);
    XStoreName(wm.display, client.window, "legacy");
    client_update_title(&client);
    assert(strcmp(client.title, "legacy") == 0);
    XDeleteProperty(wm.display, client.window, wm.atoms.net_wm_name);
    XChangeProperty(wm.display, client.window, XA_WM_NAME,
                    XA_STRING, 8, PropModeReplace, text, (int)size);
    client_update_title(&client);
    assert(strlen(client.title) == 4096U);
    XDeleteProperty(wm.display, client.window, XA_WM_NAME);
    client_update_title(&client);
    assert(strcmp(client.title, "(sin titulo)") == 0);
    for (size_t i = 0; i < 65U; ++i) protocols[i] = wm.atoms.wm_take_focus;
    XChangeProperty(wm.display, client.window, wm.atoms.wm_protocols, XA_ATOM,
                    32, PropModeReplace, (unsigned char *)protocols, 65);
    assert(!hints_supports_protocol(client.window, wm.atoms.wm_take_focus));
    XChangeProperty(wm.display, client.window, wm.atoms.wm_protocols, XA_ATOM,
                    32, PropModeReplace, (unsigned char *)protocols, 64);
    assert(hints_supports_protocol(client.window, wm.atoms.wm_take_focus));
    XChangeProperty(wm.display, client.window, wm.atoms.wm_protocols, XA_CARDINAL,
                    32, PropModeReplace, (unsigned char *)protocols, 1);
    assert(!hints_supports_protocol(client.window, wm.atoms.wm_take_focus));
    free(client.title);
    free(text);
    XDestroyWindow(wm.display, client.window);
    XCloseDisplay(wm.display);
    puts("PASS bounded UTF8/legacy titles, wrong types, absent properties, protocols");
    return 0;
}
