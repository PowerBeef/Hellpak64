// SPDX-License-Identifier: GPL-2.0-or-later
// Predicts when the next picture will reach the screen, so that motion runs at
// an even speed although drawing times and refreshes do not line up. A picture
// that would be ready too early begins later instead, and so looks at the pads
// later.
#ifndef FD_PACE_H
#define FD_PACE_H
#include <stdint.h>
void fd_pace_init(void);
// Plan the next picture and tell which game step it shows. The game has reached
// step last. With hold, first wait for as long as the picture can still make its
// refresh.
int fd_pace_next(int last,int hold);
void fd_pace_start(void);            // the steps are done, drawing begins
// Game time in 256ths of a step at the moment when a picture appears whose
// drawing begins now
int64_t fd_pace_clock(void);
// The time from the start of drawing to the screen varies with the refresh.
// This much older input makes up for it, so that all pictures lag the same.
uint32_t fd_pace_delay(void);
// The newest pictures: what the CPU took to draw them, all together
uint32_t fd_pace_drawn(int pictures);
void fd_pace_view(void);             // once per picture, after fd_pace_clock
void fd_pace_blocked(uint32_t ticks);           // spent waiting for a free buffer
void fd_pace_output(void);           // the RDP has all of the picture
void fd_pace_done(void);             // and has finished it. Interrupt context.
#endif
