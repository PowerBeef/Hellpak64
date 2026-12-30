// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_MIP_H
#define FD_MIP_H
#include <stdint.h>
// One floor texture in 16 colors, ready for texture memory: the full size and
// two distance levels, two texels per byte. See tools/FDM3.md.
typedef struct {
    uint8_t near[2048],middle[512],far[128];
    uint8_t colors[16];              // entries of the game palette
} fd_flat_t;
// Read a page of the mounted campaign. The address must be 16-byte aligned.
void fd_flat_load(int flat,fd_flat_t *page);
#endif
