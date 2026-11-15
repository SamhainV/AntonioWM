/* Test-only interposer: observe protocol errors even inside temporary Xlib
 * traps, then forward unchanged to the handler selected by the application. */
#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static XErrorHandler selected;
static XErrorHandler (*real_set_handler)(XErrorHandler);
static int log_fd = -1;

static int observe(Display *display, XErrorEvent *error)
{
    if (log_fd >= 0) {
        dprintf(log_fd, "pid=%ld error=%u request=%u minor=%u resource=0x%lx serial=%lu\n",
                (long)getpid(), error->error_code, error->request_code,
                error->minor_code, error->resourceid, error->serial);
    }
    return selected != NULL ? selected(display, error) : 0;
}

XErrorHandler XSetErrorHandler(XErrorHandler handler)
{
    if (real_set_handler == NULL) {
        void *symbol = dlsym(RTLD_NEXT, "XSetErrorHandler");
        memcpy(&real_set_handler, &symbol, sizeof(real_set_handler));
        if (real_set_handler == NULL) abort();
        const char *path = getenv("AWM_PROTOCOL_ERRORS");
        if (path != NULL) {
            log_fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0600);
            if (log_fd < 0) abort();
        }
        selected = real_set_handler(observe);
    }
    XErrorHandler previous = selected;
    if (handler == NULL) {
        (void)real_set_handler(NULL);
        selected = real_set_handler(observe);
    } else {
        selected = handler;
    }
    return previous;
}
