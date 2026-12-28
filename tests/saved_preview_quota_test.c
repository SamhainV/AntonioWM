#define AWM_SAVED_PREVIEW_LIMIT 64U
#include "../src/task_preview.c"
#include <assert.h>
#include <stdlib.h>
WM wm;
static unsigned int frees;
static Pixmap next_pixmap=100;
int XSync(Display *display, Bool discard) { (void)display;(void)discard;return 0; }
int XFreePixmap(Display *display, Pixmap pixmap) { (void)display;(void)pixmap;++frees;return 0; }
Status XGetGeometry(Display *display, Drawable drawable, Window *root, int *x, int *y, unsigned int *width, unsigned int *height, unsigned int *border, unsigned int *depth)
{(void)display;(void)drawable;*root=1;*x=*y=0;*width=*height=4;*border=0;*depth=24;return 1;}
static void redirect(Display *display, Window window, int mode) { (void)display;(void)window;(void)mode; }
static Pixmap name_pixmap(Display *display, Window window) { (void)display;(void)window;return next_pixmap++; }
int main(void)
{
    _XPrivDisplay display=calloc(1,sizeof(*display));Screen screen={0};assert(display);
    screen.root_depth=24;display->screens=&screen;wm.display=(Display*)display;
    preview.available=true;preview.redirect_window=redirect;preview.unredirect_window=redirect;preview.name_window_pixmap=name_pixmap;
    Client a={0},b={0};a.window=1;b.window=2;a.mapped=a.visible=b.mapped=b.visible=true;
    task_preview_before_minimize(&a);assert(a.preview_pixmap!=None&&saved_preview_bytes==64U);
    task_preview_before_minimize(&b);assert(b.preview_pixmap==None&&saved_preview_bytes==64U&&frees==1U);
    task_preview_before_minimize(&a);assert(a.preview_pixmap!=None&&saved_preview_bytes==64U);
    task_preview_client_forgotten(&a,true);assert(saved_preview_bytes==0U);
    task_preview_before_minimize(&b);assert(b.preview_pixmap!=None&&saved_preview_bytes==64U);
    task_preview_client_forgotten(&b,false);assert(saved_preview_bytes==0U);
    free(display);puts("PASS saved pixmap quota rejection, replacement, destruction and restoration");return 0;
}
