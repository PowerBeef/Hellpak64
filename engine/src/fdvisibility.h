// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_VISIBILITY_H
#define FD_VISIBILITY_H
#include <stdint.h>
/* One sample per 5 paired columns. Only opaque one-sided walls fill a
 * sample. The BSP has already split the interval horizontally by every
 * intervening window. Capture vertical clipping before the wall closes it.
 * Never use this structure to make sprite or gameplay visibility decisions. */
enum { FD_BEAMS=32 };
typedef struct {
    line_t *face;
    fixed_t scale;
    int x,y;
    int16_t top,bottom;
} fd_beam;
typedef struct {
    unsigned mask;
    int z,horizon;
    // Walls outside of this part of the map are out of reach and need no sample
    int left,right,low,high;
    fd_beam ray[FD_BEAMS];
} fd_window;
extern fd_window fd_windows[4];
extern fd_window *fd_capture;
extern unsigned fd_live_lights;
// The lights that can reach something that a view sees. Its camera is set up.
int fd_find_lights(int camera);
void fd_capture_all(void);
static inline void fd_begin_visibility(int camera){
    fd_capture=NULL;
    if((unsigned)camera<4){
        fd_windows[camera].mask=0;
        if(fd_find_lights(camera))fd_capture=&fd_windows[camera];
    }
}
#endif
