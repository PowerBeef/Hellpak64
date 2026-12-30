/* Name/precedence checks for WAD mounting. The test references no gameplay. */
#include <stdio.h>
#include <stdlib.h>
#include "fdpack.h"
int fd_mode;
void I_Error(char *error, ...) {
    fprintf(stderr,"WAD self-test failure: %s\n",error);
    abort();
}
void *Z_Malloc(int size, int tag, void *user) {(void)size;(void)tag;(void)user;abort();}
void Z_ChangeTag2(void *ptr, int tag) {(void)ptr;(void)tag;abort();}
void release_mount(void) {
    free(lumpinfo);lumpinfo=NULL;
    free(lumpcache);lumpcache=NULL;
    numlumps=0;
}

#include "fdsight.h"
/* Exercise the exact inline function used by P_CheckSight for every ordered
 * pair. The independent reference reads the original row-major WAD bits. */
int verify_sight(const unsigned char *table, unsigned size, unsigned flags,
                 const unsigned char *wad, unsigned raw_size, unsigned n)
{
    if (!fd_sight_valid(n,size,flags) || !fd_sight_valid(n,raw_size,0))
        return -1;
    for (unsigned a=0;a<n;a++) {
        for (unsigned b=0;b<n;b++) {
            unsigned bit=a*n+b;
            unsigned old=(wad[bit>>3]>>(bit&7))&1u;
            if (!!fd_sight_reject(table,n,a,b,flags)!=old)
                return -1;
        }
    }
    return 0;
}
