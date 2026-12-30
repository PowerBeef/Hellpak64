#ifndef FD_PACK_H
#define FD_PACK_H
#include "w_wad.h"

/* Set by the cart shell. 0: Phase 1, 1: Phase 2, 2: FreeDM. */
extern int fd_mode;
void fdpack_unmount(void);
int fdpack_mount(int mode, lumpinfo_t **list);
int fdpack_read(const lumpinfo_t *entry, void *dest);
#ifndef FDP_HOST
int fdpack_page(int file, unsigned stored, unsigned char *dst, unsigned size, unsigned crc);
#endif
#ifdef FDP_HOST
extern const char *fdpack_host_path;
#endif
#endif
