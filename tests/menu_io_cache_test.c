#include "../src/menu.c"
#include <assert.h>
#include <stdio.h>
WM wm;
static unsigned int accesses;
static bool allow_access;
static int access_result;
int __wrap_access(const char *path, int mode);
int __wrap_access(const char *path, int mode)
{
    assert(allow_access);
    assert(path != NULL && mode == X_OK);
    ++accesses;
    return access_result;
}
int main(void)
{
    assert(setenv("PATH", "/fixture/bin", 1) == 0);
    for (unsigned int available = 0; available < 2; ++available) {
        allow_access = true;
        access_result = available ? 0 : -1;
        default_switch_user_available = executable_available("gdmflexiserver");
        allow_access = false;
        assert(default_switch_user_available == (available != 0));
        unsigned int before = accesses;
        for (unsigned int i = 0; i < 1000; ++i)
            assert((switch_user_command() != NULL) == (available != 0));
        assert(accesses == before);
        strcpy(wm.config.system_switch_user_command, "configured-helper --option");
        assert(strcmp(switch_user_command(), "configured-helper --option") == 0);
        wm.config.system_switch_user_command[0] = '\0';
    }
    puts("PASS menu default helper present/absent, explicit override, 2000 lookups without file I/O");
    return 0;
}
