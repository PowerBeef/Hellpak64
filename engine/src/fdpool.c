// SPDX-License-Identifier: GPL-2.0-or-later
#include "doomdef.h"
#include "r_local.h"
#include "fdpool.h"
static drawseg_t draw_pool[MAXDRAWSEGS];
static short opening_pool[MAXOPENINGS] __attribute__((aligned(16)));
static vissprite_t sprite_pool[MAXVISSPRITES],order_pool[2];
static visplane_t plane_pool[MAXVISPLANES];
// 160 planes across the whole screen, or as many in each half of a split one
static byte row_pool[160*2*SCREENWIDTH] __attribute__((aligned(16)));
drawseg_t *drawsegs,*drawsegs_end,*ds_p;
short *openings,*openings_end,*lastopening;
vissprite_t *vissprites,*vissprites_end,*vissprite_p,*sprite_order;
visplane_t *visplanes,*visplanes_end;
int fd_rows=SCREENWIDTH;byte *fd_plane_rows;
int fd_bank,fd_banks=1;
void fd_pool_use(int bank,int banks)
{
    fd_bank=bank;fd_banks=banks;
    const int draws=MAXDRAWSEGS/banks,opens=MAXOPENINGS/banks,sprites=MAXVISSPRITES/banks,planes=MAXVISPLANES/banks,rows=sizeof row_pool/banks;
    drawsegs=ds_p=draw_pool+bank*draws;drawsegs_end=drawsegs+draws;
    openings=lastopening=opening_pool+bank*opens;openings_end=openings+opens;
    vissprites=vissprite_p=sprite_pool+bank*sprites;vissprites_end=vissprites+sprites;
    if(viewwidth>0)fd_rows=viewwidth+15&~15;
    fd_plane_rows=row_pool+bank*rows;
    visplanes=plane_pool+bank*planes;visplanes_end=visplanes+(rows/(2*fd_rows)<planes?rows/(2*fd_rows):planes);
    sprite_order=order_pool+bank;
}
