#ifndef AWM_BOUNDED_FILE_H
#define AWM_BOUNDED_FILE_H

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* A byte budget, not a deadline: regular files on a stalled filesystem can
 * still wait in the kernel. Inspect the opened inode and detect growth too. */
static inline char *bounded_file_read(const char *path, size_t limit, size_t *length)
{
    int fd;
    struct stat status;
    char *data;
    size_t used = 0U;
    int error = 0;

    *length = 0U;
    if (limit == SIZE_MAX) { errno = EFBIG; return NULL; }
    fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return NULL;
    if (fstat(fd, &status) != 0) error = errno;
    else if (!S_ISREG(status.st_mode)) error = EINVAL;
    else if (status.st_size < 0 || (uintmax_t)status.st_size > limit) error = EFBIG;
    if (error != 0) { close(fd); errno = error; return NULL; }
    data = malloc(limit + 1U);
    if (data == NULL) { close(fd); errno = ENOMEM; return NULL; }
    while (used < limit + 1U) {
        ssize_t got = read(fd, data + used, limit + 1U - used);
        if (got < 0) {
            if (errno == EINTR) continue;
            error = errno;
            break;
        }
        if (got == 0) break;
        used += (size_t)got;
    }
    if (used > limit) error = EFBIG;
    else if (memchr(data, '\0', used) != NULL) error = EINVAL;
    if (close(fd) != 0 && error == 0) error = errno;
    if (error != 0) { free(data); errno = error; return NULL; }
    data[used] = '\0';
    *length = used;
    return data;
}

static inline char *bounded_file_line(char **cursor)
{
    char *line = *cursor;
    char *end;
    if (line == NULL) return NULL;
    end = strchr(line, '\n');
    if (end != NULL) { *end = '\0'; *cursor = end + 1; }
    else *cursor = NULL;
    return line;
}
#endif
