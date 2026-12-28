#include "wm.h"
#include <assert.h>
#include <stdio.h>
WM wm;
int main(int argc, char **argv)
{
    IconImage image = {0};
    assert(argc == 6);
    assert(!icon_load_png(argv[1], &image)); /* FIFO with no writer */
    assert(!icon_load_png(argv[2], &image)); /* directory */
    assert(!icon_load_png(argv[3], &image)); /* sparse oversized file */
    assert(!icon_load_png("/dev/zero", &image));
    assert(icon_load_png(argv[4], &image)); /* ordinary icon */
    icon_free(&image);
    assert(icon_load_png(argv[5], &image)); /* symlink to ordinary icon */
    icon_free(&image);
    puts("PASS FIFO, directory, device and oversized icon rejected; regular/symlink accepted");
    return 0;
}
