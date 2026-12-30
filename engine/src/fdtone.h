// SPDX-License-Identifier: GPL-2.0-or-later
// Light as a brightness that changes from pixel to pixel. Doom has 32 palettes for
// it, each 1/32 darker than the one before, and picks one by the light of the room
// and the distance: level = darkest level of the room - 1280 / distance. The RDP
// multiplies the full colors with the same amount, without the steps.
//
// The brightness option lifts dark shades more than bright ones. Two straight
// lines follow that curve to within 2%.
#ifndef FD_TONE_H
#define FD_TONE_H
#include <stdint.h>
// Brightness of a wall, from 0 to 255, by its scale w in pixels for each map unit:
// (base + gain * w) / 65536, with other numbers from each bound on.
typedef struct fd_tone_s { float bound[3],over,base[4],gain[4]; } fd_tone;
extern fd_tone fd_tones[16];         // by the light of the room, 15 is the brightest
extern const fd_tone fd_tone_full;
extern uint8_t fd_tone_level[33];    // and the brightness of each of Doom's levels
static inline int fd_tone_at(const fd_tone *t,float w)
{
    const int k=(w>=t->bound[0])+(w>=t->bound[1])+(w>=t->bound[2]);
    return (int)(t->base[k]+t->gain[k]*w)>>16;
}
// The same for a floor or ceiling, in 64ths. Lines count from the horizon, and the
// middle of line i is at 2*i+1. The smaller of two lines counts, but at least least.
typedef struct { int16_t base[2],gain[2]; } fd_tone_floor;
extern int fd_tone_least;
fd_tone_floor fd_floor_tone(int level,int height);  // full light from level 128 on
void fd_tone_setup(void);            // another size of the views or brightness option
// A glowing pixel gives each part of its color as c * c * s, where s grows with the
// brightest part above a limit. In full light the three are from 0 to 7. See Add in
// rsp_light.S.
static inline int fd_glow_part(int c,int peak,int from,int gain)
{
    return peak>from?((unsigned)(c*c)*(unsigned)((peak-from)*gain)>>16)+64>>7:0;
}
extern int fd_glow_from,fd_glow_gain;
int fd_is_hot(int color);            // among the bright ones of a flame
uint16_t fd_glow_mark(int color);    // a color of the palette, without alpha if it glows
#endif
