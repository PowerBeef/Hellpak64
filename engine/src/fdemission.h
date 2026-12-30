// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_EMISSION_H
#define FD_EMISSION_H
#include <stdint.h>
#ifndef FD_DISABLE_EMISSION
// One bit per cell of the light, see fdfx.c, with a zero row at
// each pole. Only an opaque, already clipped wall can claim a sample.
typedef struct { uint32_t row[16]; int live; } fd_emit_mask;
extern fd_emit_mask fd_emit_view[4];
extern fd_emit_mask *fd_emit_current;
extern unsigned fd_rdp_emit_pixels,fd_rdp_glow_cuts;
// SFALL and FIREBLU use disjoint green, red and blue ramps in all three
// 0.13.0 palettes. Raise each crest more than its base. Retain some
// distance falloff, even on luminous pixels. Other colors stay shaded.
static inline unsigned fd_emit_texel(unsigned c,unsigned shade,unsigned ambient){
    if(c>=120 && c<=126){
        static const unsigned char green[]={112,113,114,116,119,122,125};
        return green[c-120]+(shade>>2);
    }
    if(c>=177 && c<=185){
        static const unsigned char red[]={169,170,171,172,173,175,178,181,184};
        return red[c-177]+(shade>>2);
    }
    if(c>=199 && c<=206){
        static const unsigned char blue[]={192,193,194,195,196,198,201,204};
        return blue[c-199]+(shade>>2);
    }
    return ambient;
}
#endif
#endif
