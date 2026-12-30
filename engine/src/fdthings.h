// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_THINGS_H
#define FD_THINGS_H
#include "p_mobj.h"
enum { FD_REMOVED=0x7fedbeef };      // in tics, from P_RemoveMobj on
mobj_t *fd_thing_new(void);          // not cleared
void fd_thinker_free(thinker_t *t);  // any thinker, once it is out of the list
void fd_things_reset(void);          // at the start of a level
#endif
