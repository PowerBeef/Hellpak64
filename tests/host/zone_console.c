// The game's own memory manager, in as much memory as on the console.
#include <stdlib.h>
#include "doomtype.h"
#include "z_zone.h"
#include "n64_config.h"
unsigned long z_live;int z_blocks,z_purged;
byte *I_ZoneBase(int *size){static byte *m;*size=DOOM_HEAP_8MB;if(!m)m=aligned_alloc(64,*size);return m;}
long z_kept(void){return 0;}
