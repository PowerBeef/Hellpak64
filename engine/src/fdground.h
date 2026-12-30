// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_GROUND_H
#define FD_GROUND_H
#include "doomtype.h"
#include "m_fixed.h"
// Lines from top to bottom that show a floor, for each column pair from first to
// last. A top of 255 stands for none.
typedef struct { fixed_t height; int first,last; const byte *top,*bottom; } fd_ground_t;
enum { FD_GROUNDS=64 };
void fd_ground_draw(int kept);       // before the sprites. Kept: the floors have been added
void fd_ground_begin(void);
void fd_ground_add(fixed_t height,int first,int last,const byte *top,const byte *bottom);
// Copy the floors of this view. Returns how many, or -1 if they do not fit.
int fd_ground_store(fd_ground_t *to,byte *rows,int room);
#endif
