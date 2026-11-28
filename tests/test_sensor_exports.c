#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
int main(int argc, char **argv) {
    assert(argc == 2);
    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    const char *names[] = {"chip_sm_init", "chip_sm_test", "chip_sm_read",
        "chip_sm_get_event", "chip_sm_get_status", "chip_sm_set_status"};
    for (unsigned i=0; i<sizeof names/sizeof names[0]; ++i) assert(dlsym(lib, names[i]));
    int (*read_sensor)(void *, int, int) = (int (*)(void *, int, int))dlsym(lib, "chip_sm_read");
    assert(read_sensor(NULL, 0, 0) == 0x8000);
    assert(read_sensor((void *)1, 99, 0) == 0x8000);
    assert(read_sensor((void *)1, 0, 1) == 0x8000);
    assert(read_sensor((void *)1, 0, 0) == 0x8000);
    dlclose(lib);
    puts("sensor export tests passed");
    return 0;
}
