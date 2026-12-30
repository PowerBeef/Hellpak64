// SPDX-License-Identifier: GPL-2.0-or-later
// Moving surfaces for water, slime, blood and lava.
#ifndef FD_RIPPLE_H
#define FD_RIPPLE_H
#include "doomtype.h"
#include "fdmip.h"
// Find the liquid flats of the mounted campaign.
void fd_ripple_reset(void);
// Nonzero for a liquid. The number is relative to the first flat.
extern byte fd_liquid[];
enum { FD_MAX_FLATS=256 };         // of one campaign, as in flats.fdm
// The page as it looks in the current game step. Valid until fd_ripple_done,
// which the renderer calls once the RDP has finished a view.
const fd_flat_t *fd_ripple(int flat,const fd_flat_t *source);
void fd_ripple_done(void);
#endif
