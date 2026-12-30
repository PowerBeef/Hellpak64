// SPDX-License-Identifier: GPL-2.0-or-later
// The RDP commands of a view, shared by fdwall.c and fdsprite.c. A group goes
// to the RDP as soon as it is full, while the CPU still prepares the next.
// Commands come in fours of words, since whole cache lines are claimed.
#ifndef FD_STREAM_H
#define FD_STREAM_H
#include <stdint.h>
#include "doomtype.h"
// The most words that a piece of a wall can take, and the pieces in a group
enum { FD_PIECE=24, FD_GROUP=8 };
// Grates and sprites leave out texels with a palette entry of no alpha. Grates are
// in perspective like walls, floors and sprites are not. Masks are the shapes of
// spectres. Shadows take such a mask from one tile and their color from the next.
// Smoke is a sprite that mixes with the picture behind it. Spots are soft discs of
// one color on the floor.
enum { FD_MODE_WALLS, FD_MODE_FLOORS, FD_MODE_GRATES, FD_MODE_SPRITES, FD_MODE_SMOKE, FD_MODE_SPOTS, FD_MODE_MASKS, FD_MODE_SHADOWS, FD_MODE_COPY, FD_MODE_FILL };
// What a pixel may have of alpha: all of it, or this where it glows. Less than the
// least is a hole. Half of the way to full coverage lies between the two.
#ifdef FD_DIAGNOSTIC_NO_FX
enum { FD_GLOW_ALPHA=255, FD_LEAST_ALPHA=32 };          // nothing would set the bit again
#else
enum { FD_GLOW_ALPHA=64, FD_LEAST_ALPHA=32 };
#endif
#define FD_ALPHA_TO_COVERAGE (1<<12)
typedef struct {
    uint32_t *base,*p,*end;          // first word of the group, next one, limit
    const byte *page;                // what texture memory holds
    unsigned light;                  // which palette, or ~0
    int mode,left,top;               // position of the view on the output
    int records,fresh;               // the group holds records for the RSP. Anything may be in texture memory
} fd_stream_t;
extern fd_stream_t fd_stream;
// Palettes with 256 colors in full light, ready for the output, each followed by
// the one of an invulnerable player. In those of walls, colors that glow have no
// alpha. In those of sprites and grates it is FD_HOLE, the one entry that no picture
// uses. Then come the palettes of spectres, which turn a color into a shade of
// gray, the hot and the dim colors of fire, each without the others, and those of
// walls that glow by themselves.
enum { FD_LUT_WALLS=0, FD_LUT_SPRITES=2, FD_LUT_SHADES=4, FD_LUT_HOT=8, FD_LUT_DIM, FD_LUT_GLOWS };
enum { FD_HOLE=247, FD_GREEN=112, FD_SHADES=4 };
static inline unsigned fd_shade(unsigned color,unsigned turn)     // 20 to 29 of 31
{
    return 20+((color*37+turn*89>>3)&3)*3;
}
void fd_stream_count(void);          // one more piece. Sends a full group.
void fd_stream_room(int words);      // before more than a piece at once
uint32_t *fd_stream_mode(uint32_t *p,int mode);          // up to 8 words
uint32_t *fd_stream_light(uint32_t *p,unsigned light);   // a palette, and 256 times the color of a player
// Draw into another picture of 320 pixels a line, and back to the view. Eight
// words each.
uint32_t *fd_stream_target(uint32_t *p,const void *picture,int format,int x,int y,int w,int h);
uint32_t *fd_stream_target_view(uint32_t *p);
// The RDP must not read a page from memory before it is there.
void fd_stream_wait_for(uint64_t dma);
// Send everything and wait for the RDP. Then nothing is in use any more.
void fd_stream_drain(void);
#endif
