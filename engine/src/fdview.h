// SPDX-License-Identifier: GPL-2.0-or-later
// The eye of the current view in floating point, for the map walk and walls.
#ifndef FD_VIEW_H
#define FD_VIEW_H
#include "m_fixed.h"
// Depth is measured along the view. Across runs to the right and is scaled so
// that the edges of the screen lie at across = -depth and across = depth.
// Both are in map units.
typedef struct {
    float depth_x,depth_y,across_x,across_y;
    float half;                          // columns from the middle to an edge
    float pixel;                         // half a column, as a part of that
    float scale;                         // pixels per unit at a depth of one
    float change;                        // a third of pixel * scale, see fd_line_t
} fd_eye;
extern fd_eye fd_view;
void fd_view_setup(void);                // after R_SetupFrame
typedef struct { float depth,across; } fd_spot;
// The segment that has just been projected: its first vertex, the way from there to
// the second one, and twice the area between the segment and the eye.
typedef struct { const void *seg; fd_spot from,along; float area; } fd_projected;
extern fd_projected fd_facing;
// From the difference of two 16.16 places on the map
static inline __attribute__((always_inline)) fd_spot fd_turn(int dx,int dy)
{
    const float x=dx,y=dy;
    return (fd_spot){x*fd_view.depth_x+y*fd_view.depth_y,x*fd_view.across_x+y*fd_view.across_y};
}
#if defined(__mips__) && __mips >= 3
static inline int fd_up(float f){int i;__asm__("ceil.w.s %0,%0\n\tmfc1 %1,%0":"+f"(f),"=r"(i));return i;}
static inline int fd_down(float f){int i;__asm__("floor.w.s %0,%0\n\tmfc1 %1,%0":"+f"(f),"=r"(i));return i;}
#else
#include <math.h>
static inline int fd_up(float f){return (int)ceilf(f);}
static inline int fd_down(float f){return (int)floorf(f);}
#endif
#endif
