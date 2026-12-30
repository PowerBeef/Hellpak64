// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_CAMERA_H
#define FD_CAMERA_H
#include "tables.h"

// NULL means missing, stale or incomplete. Consume a
// record only after traversal and before the slot is rendered again.
enum { PROJECTION_LIMIT=640 };
typedef struct {
    void *object;             // sector when end==0, otherwise a level seg
    unsigned short first,end;
} fd_projection_t;
typedef struct {
    fixed_t x,y;
    angle_t yaw;
    int width;
    unsigned epoch,count;
    fd_projection_t list[PROJECTION_LIMIT];
} fd_camera_t;
const fd_camera_t *fd_camera_record(int slot);
#endif
