#include "wm.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

WM wm;
static long fail_after = -1;
void *__real_malloc(size_t size);
void *__real_realloc(void *ptr, size_t size);
void *__wrap_malloc(size_t size);
void *__wrap_realloc(void *ptr, size_t size);
void *__wrap_malloc(size_t size)
{
    if (fail_after == 0) return NULL;
    if (fail_after > 0) --fail_after;
    return __real_malloc(size);
}
void *__wrap_realloc(void *ptr, size_t size)
{
    if (fail_after == 0) return NULL;
    if (fail_after > 0) --fail_after;
    return __real_realloc(ptr, size);
}
int main(int argc, char **argv)
{
    IconImage image = {0};
    assert(argc >= 2);
    assert(icon_load_png(argv[1], &image));
    assert(image.width == 1U && image.height == 1U);
    icon_free(&image);
    for (long failure = 0; failure < 12; ++failure) {
        fail_after = failure;
        (void)icon_load_png(argv[1], &image);
        fail_after = -1;
        icon_free(&image);
        assert(image.rgba == NULL && image.width == 0U);
    }
    for (int i = 2; i < argc; ++i) {
        (void)icon_load_png(argv[i], &image);
        icon_free(&image);
    }
    printf("PASS valid PNG, 12 allocation failure points, %d mutation cases\n", argc - 2);
    return 0;
}
