// SPDX-License-Identifier: GPL-2.0-or-later
// Light around visible projectiles, explosions, torches and lamps.
#ifndef FD_HALO_H
#define FD_HALO_H
struct vissprite_s;
// Forget the halos of a view before its sprites are drawn.
void fd_halo_begin(int view);
// The light of a thing with its frame as in vissprite_t.halo: reach in map units,
// strength of 255 and color. No reach if it has none.
typedef struct { int radius,alpha; unsigned color; } fd_source_t;
fd_source_t fd_halo_source(unsigned halo);
// Record a light source that has just been drawn, with its clip lines.
void fd_halo_add(const struct vissprite_s *v,const short *top,const short *bottom);
// Blend every second halo of a view, from the first or from the second on. The view
// starts at (x,y). Returns 0 when there was nothing to draw.
int fd_halo_draw(int view,int odd,int x,int y,int width,int height,int ready);
#endif
