#ifndef NB_STORAGE_H
#define NB_STORAGE_H
#include "net.h"
#include <sys/types.h>

bool nb_dir(const char *path);
bool nb_absent(const char *path);
bool nb_regular(const char *path, size_t limit, size_t *size);
bool nb_write(const char *path, const void *data, size_t size, mode_t mode);
bool nb_read(const char *path, void *data, size_t size);
bool nb_matches(const char *path, size_t size, const unsigned char expected[32]);
void nb_sync(const char *dir);
void nb_status_file(const char *path,const char *text);
#endif
