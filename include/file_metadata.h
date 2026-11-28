#ifndef IMGT_FILE_METADATA_H
#define IMGT_FILE_METADATA_H
/* Return 0 on success, -1 on error. Only stable mode/uid fields are exposed. */
int imgt_file_metadata(int fd, unsigned *mode, unsigned *uid);
#endif
