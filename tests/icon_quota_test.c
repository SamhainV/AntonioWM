#include "wm.h"
#include <assert.h>
#include <stdio.h>
WM wm;
int main(int argc, char **argv)
{
    IconImage a={0}, b={0}, c={0};
    assert(argc==2);
    assert(icon_load_png(argv[1], &a));
    assert(icon_load_png(argv[1], &b));
    assert(!icon_load_png(argv[1], &c));
    icon_free(&a);
    assert(icon_load_png(argv[1], &c));
    /* Loading into an already populated image must release its old admission. */
    assert(icon_load_png(argv[1], &c));
    icon_free(&c); icon_free(&c); icon_free(&b);
    assert(icon_load_png(argv[1], &a)); icon_free(&a);
    puts("PASS global icon quota admission, reuse, release and repeated free");
    return 0;
}
