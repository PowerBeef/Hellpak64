// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_SAVE_H
#define FD_SAVE_H
#include "fdsettings.h"

extern int fd_mode;   // owned by the front end, 0 = Phase 1, 1 = Phase 2, 2 = FreeDM

void fd_save_init(void);  // idempotent, call once at power on
void fd_save_step(void);  // call once per picture: gets on with a save
int fd_save_status(void); // 0 unavailable, 1 ready, 2 saving, -1 last write or read failed

// One checkpoint per Phase 1 episode and one for Phase 2.
// Episode 0 asks for the most recent checkpoint of that phase.
int fd_resume_info(int mode, int episode, int *ep, int *map, int *skill);
int fd_store(void);         // record the current player, returns 1 when the save has begun
int fd_apply(void);         // returns 1 when the current map's checkpoint was applied
int fd_save_settings(void); // persist fd_settings if they changed
#endif
