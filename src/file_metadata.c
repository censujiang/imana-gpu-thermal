/* Use the ARM Linux kernel stat64 layout, not the modern glibc time64 ABI.
 * This is deliberately isolated from <sys/stat.h> on ARM. */
#define _GNU_SOURCE
#include "file_metadata.h"
#if defined(__arm__)
#include <asm/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
int imgt_file_metadata(int fd, unsigned *mode, unsigned *uid) {
    struct stat64 st;
    if (syscall(SYS_fstat64, fd, &st) != 0) return -1;
    *mode = (unsigned)st.st_mode;
    *uid = (unsigned)st.st_uid;
    return 0;
}
#else
#include <sys/stat.h>
int imgt_file_metadata(int fd, unsigned *mode, unsigned *uid) {
    struct stat st;
    if (fstat(fd, &st)) return -1;
    *mode = (unsigned)st.st_mode;
    *uid = (unsigned)st.st_uid;
    return 0;
}
#endif
