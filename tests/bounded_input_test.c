#include "wm.h"
#include "bounded_file.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
WM wm;
static bool fake_size;
int __real_fstat(int fd, struct stat *info);
int __wrap_fstat(int fd, struct stat *info);
int __wrap_fstat(int fd, struct stat *info)
{
    int result = __real_fstat(fd, info);
    if (result == 0 && fake_size) info->st_size = 0;
    return result;
}
int main(int argc, char **argv)
{
    char path[4096]; size_t length; char *data;
    assert(argc == 2);
    snprintf(path, sizeof(path), "%s/config", argv[1]);
    assert(setenv("ANTONIOWM_CONFIG", path, 1) == 0);
    runtime_config_load(); assert(wm.config.desktop_count == 7U);
    data = bounded_file_read(path, 1024U, &length); assert(data && length > 0U); free(data);
    snprintf(path, sizeof(path), "%s/pipe", argv[1]);
    assert(!bounded_file_read(path, 1024U, &length) && errno == EINVAL);
    assert(setenv("ANTONIOWM_CONFIG", path, 1) == 0);
    runtime_config_load(); assert(wm.config.desktop_count == 4U);
    snprintf(path, sizeof(path), "%s/large", argv[1]);
    assert(!bounded_file_read(path, 16U, &length) && errno == EFBIG);
    fake_size = true;
    assert(!bounded_file_read(path, 16U, &length) && errno == EFBIG);
    fake_size = false;
    snprintf(path, sizeof(path), "%s/nul", argv[1]);
    assert(!bounded_file_read(path, 1024U, &length) && errno == EINVAL);
    snprintf(path, sizeof(path), "%s/apps", argv[1]);
    assert(desktop_entries_load_paths(path, NULL));
    assert(desktop_entries_count() == 1U);
    assert(strcmp(desktop_entries_get(0)->name, "Valid app") == 0);
    desktop_entries_cleanup();
    puts("PASS bounded config/catalog: regular, FIFO, growth, size, NUL and malformed sibling");
    return 0;
}
