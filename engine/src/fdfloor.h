// SPDX-License-Identifier: GPL-2.0-or-later
// Floors and ceilings, drawn by the RSP and the RDP while the CPU prepares
// the sprites. See fdfloor.c.
#ifndef FD_FLOOR_H
#define FD_FLOOR_H
#include "doomtype.h"
#include "m_fixed.h"
void fd_floor_init(void);            // once after power on
void fd_floor_reset(void);           // the zone has been rebuilt
void fd_floor_colors(void);          // fd_colors has changed
void fd_floor_begin(void);           // a new view, after R_SetupFrame
// One plane: the first line of each column in top, the last line fd_rows
// bytes further, and 255 in top where the plane has a gap. The lines must stay
// as they are until fd_floor_done. Light is the darkest of Doom's levels, or 128
// and more for full light.
void fd_floor_plane(const byte *top,int first,int last,fixed_t height,int flat,int light);
// The RDP has finished the view. Its textures may be evicted again.
void fd_floor_done(void);
int fd_floor_holds(void);            // does anything wait for that?
extern unsigned fd_rdp_floor_planes,fd_rdp_floor_loads;
#endif
