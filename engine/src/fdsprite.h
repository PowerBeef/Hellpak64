// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_SPRITE_H
#define FD_SPRITE_H
struct vissprite_s;
void fd_sprite_reset(void);          // new campaign
void fd_sprite_draw(const struct vissprite_s *v,const short *above,const short *below);
int fd_sprite_middle(int lump);
// The RDP has finished the view at hand: its pictures may leave memory.
void fd_sprite_done(void);
// For the zone when it is full. Returns 0 if there was nothing to give back.
int fd_view_release(void);
// In the light of a sprite: its bright colors shine, or it is a spectre. What is
// behind it shows through the dim colors of fire and through all of smoke. Eight bits
// from PART on tell how much of 255 is left of these.
enum { FD_SPRITE_GLOWS=256, FD_SPRITE_SHADOW=512, FD_SPRITE_FIRE=1024, FD_SPRITE_SMOKE=2048, FD_SPRITE_PART=16 };
#endif
