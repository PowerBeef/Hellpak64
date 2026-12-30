// SPDX-License-Identifier: GPL-2.0-or-later
// The records of a view: walls for sprite clipping, their clip rows, sprites,
// and floors. With several players, two views are in the works at a time. The
// CPU walks the map for one while the RDP still draws the other, whose sprites
// follow. Each then has half of every pool. See R_OpenView.
#ifndef FD_POOL_H
#define FD_POOL_H
#include "r_defs.h"
extern drawseg_t *drawsegs,*drawsegs_end,*ds_p;
extern short *openings,*openings_end,*lastopening;
extern vissprite_t *vissprites,*vissprites_end,*vissprite_p,*sprite_order;
extern visplane_t *visplanes,*visplanes_end;
extern int fd_rows;                 // from the first lines of a plane to the last
extern byte *fd_plane_rows;
static inline byte *fd_rows_of(const visplane_t *p){return fd_plane_rows+(p-visplanes)*2*fd_rows;}
// The half that belongs to the view at hand. fdwall.c, fdfloor.c and
// fdripple.c keep their own data apart by it.
extern int fd_bank,fd_banks;
void fd_pool_use(int bank,int banks);
#endif
