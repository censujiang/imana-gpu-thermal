#define main telemetry_main
#include "../src/gpu_telemetry.c"
#undef main
#include <assert.h>
int main(void) {
    struct stat st = {0};
    st.st_uid = 0;
    st.st_size = 8;
    st.st_mode = S_IFREG | 0400;
    assert(password_mode_ok("/etc/example", &st));
    assert(setenv("CREDENTIALS_DIRECTORY", "/run/credentials/gpu-telemetry.service", 1) == 0);
    const char *path = "/run/credentials/gpu-telemetry.service/bmc-password";
    st.st_mode = S_IFREG | 0440;
    assert(password_mode_ok(path, &st));
    assert(!password_mode_ok("/tmp/bmc-password", &st));
    assert(!password_mode_ok("/run/credentials/other.service/bmc-password", &st));
    assert(!password_mode_ok("/run/credentials/gpu-telemetry.service/bmc-password.old", &st));
    st.st_mode = S_IFREG | 0444;
    assert(!password_mode_ok(path, &st));
    st.st_mode = S_IFREG | 0460;
    assert(!password_mode_ok(path, &st));
    st.st_mode = S_IFREG | 0440;
    st.st_size = 0;
    assert(!password_mode_ok(path, &st));
    puts("credential permission tests passed");
    return 0;
}
