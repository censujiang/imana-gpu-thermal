#define _POSIX_C_SOURCE 200809L
#include "file_metadata.h"
#include <assert.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
int main(void) {
    char path[] = "/tmp/imgt-metadata-XXXXXX";
    int fd = mkstemp(path);
    unsigned mode = 0, uid = 0;
    assert(fd >= 0);
    assert(unlink(path) == 0);
    assert(fchmod(fd, 0600) == 0);
    assert(imgt_file_metadata(fd, &mode, &uid) == 0);
    assert(S_ISREG(mode) && (mode & 0777) == 0600 && uid == (unsigned)geteuid());
    assert(fchmod(fd, 0644) == 0);
    assert(imgt_file_metadata(fd, &mode, &uid) == 0);
    assert((mode & 0777) == 0644);
    assert(close(fd) == 0);
    assert(imgt_file_metadata(-1, &mode, &uid) == -1);
    puts("file metadata tests passed");
    return 0;
}
