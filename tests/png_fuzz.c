#define _GNU_SOURCE
#include "wm.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>
WM wm;
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static int fd=-1; char path[64]; IconImage image={0};
    if(size>1024U*1024U)return 0;
    if(fd<0){fd=memfd_create("awm-png-fuzz",MFD_CLOEXEC);assert(fd>=0);}
    assert(ftruncate(fd,0)==0);
    assert(pwrite(fd,data,size,0)==(ssize_t)size);
    snprintf(path,sizeof(path),"/proc/self/fd/%d",fd);
    (void)icon_load_png(path,&image);icon_free(&image);return 0;
}
