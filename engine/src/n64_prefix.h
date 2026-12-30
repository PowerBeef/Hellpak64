#ifndef __N64_PREFIX_H__
#define __N64_PREFIX_H__

// Force-included into every translation unit (see -include in the Makefile).
//
// w_wad.c defines its own "void strupr(char*)", which collides with newlib's
// "char *strupr(char*)". A plain -Dstrupr=... does not work: it rewrites every
// occurrence of the token, newlib's own declaration included, so the conflict
// just moves to the new name. Pulling <string.h> in first and defining the
// rename afterwards leaves newlib's declaration intact and renames only the
// uses in Doom's sources.

#include <string.h>

#define strupr doom_strupr

#endif
