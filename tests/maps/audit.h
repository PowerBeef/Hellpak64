// SPDX-License-Identifier: GPL-2.0-or-later
// Include only in the diagnostic r_plane.o. Invoke the shipping sampler
// first, then check each indexed byte through independent scalar addressing.
#ifndef F64_FILTER_AUDIT
#define F64_FILTER_AUDIT
#define fd_flat16 fd_production16
#define fd_flat32 fd_production32
#define fd_level fd_production_level
#include "fdmip.h"
#undef fd_level
#undef fd_flat32
#undef fd_flat16

extern volatile uint32_t fd_probe[];
extern uint8_t *ds_source;
static inline int fd_level(int distance, int half_width) {
    int level=fd_production_level(distance,half_width);
    int wanted=(distance>=3LL*half_width)+(distance>=6LL*half_width);
    fd_probe[60]++;
    if(level!=wanted || half_width<=0)fd_probe[61]++;
    return level;
}

static __attribute__((noinline)) void fd_reference_readback(
    const uint8_t *dest, unsigned pairs, const uint8_t *tile, const uint8_t *lighting,
    uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, unsigned reduction) {
    unsigned different=0,wrong=0, pixels=2*pairs;
    unsigned shift=16+reduction, width=64>>reduction;
    unsigned index=reduction==1 ? 52 : 56;
    for (unsigned i=0;i<pixels;i++) {
        unsigned u=(x>>shift)&(width-1), v=(y>>shift)&(width-1);
        unsigned original=((y>>16)&63)*64+((x>>16)&63);
        uint8_t expected=lighting[tile[v*width+u]];
        different+=dest[i]!=lighting[ds_source[original]];
        wrong+=dest[i]!=expected;
        x+=sx>>1;
        y+=sy>>1;
    }
    fd_probe[index]++;
    fd_probe[index+1]+=pixels;
    fd_probe[index+2]+=different;
    fd_probe[index+3]+=wrong;
}

#define FD_AUDIT_DRAW(WIDTH, REDUCTION) \
static inline void fd_flat##WIDTH(uint8_t *dest,int n,const uint8_t *tile, \
                         const uint8_t *map,uint32_t x,uint32_t y,uint32_t sx,uint32_t sy) { \
    fd_production##WIDTH(dest,n,tile,map,x,y,sx,sy); \
    fd_reference_readback(dest,n,tile,map,x,y,sx,sy,REDUCTION); \
}
FD_AUDIT_DRAW(32,1)
FD_AUDIT_DRAW(16,2)
#undef FD_AUDIT_DRAW
#endif
