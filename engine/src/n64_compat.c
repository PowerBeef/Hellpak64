// Small shims that let the 1997 Linux Doom tree link against newlib on the N64.

#include <fcntl.h>
#include <unistd.h>

#include "doomtype.h"
#include "m_swap.h"

// d_main.c:IdentifyVersion() probes for WADs with access(). DragonFS is
// read-only and newlib does not wire access() up to it, so answer the question
// the only way we can: try to open the file.
int access(const char *path, int mode)
{
    (void)mode;

    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return -1;

    close(fd);
    return 0;
}

// m_swap.c only compiles SwapSHORT/SwapLONG when __BIG_ENDIAN__ is *not*
// defined, while m_swap.h only calls them when it *is* -- the original release
// was never built for a big-endian target, so the two halves never met. MIPS
// is big-endian and WAD data is little-endian, so we need the real thing here.
// m_swap.c is excluded from the build in favour of these.
short SwapSHORT(short x)
{
    unsigned short v = (unsigned short)x;
    return (short)((v >> 8) | (v << 8));
}

long SwapLONG(long x)
{
    unsigned long v = (unsigned long)x;
    return (long)((v >> 24)
                  | ((v >> 8) & 0x0000ff00ul)
                  | ((v << 8) & 0x00ff0000ul)
                  | ((v << 24) & 0xff000000ul));
}
