// SPDX-License-Identifier: GPL-2.0-or-later
// Shared by fdfloor.c and rsp_floors.S.
#ifndef FD_FLOOR_LAYOUT_H
#define FD_FLOOR_LAYOUT_H
#define FLOOR_COLUMNS 320       // columns of the widest view
#define FLOOR_ROWS 202          // lines of the tallest view
// Bytes in the block of view parameters
#define FLOOR_TOP 32            // place on the output, in quarters of a line
#define FLOOR_MIDDLE 34         // first line under the horizon
#define FLOOR_NEAR 36           // where the two distance levels begin
#define FLOOR_LEFT 40           // place on the output. The rest goes into one register too:
                                // pixels in a column, 32 / pixels in a column, and
                                // bytes from the first lines of a plane to the last
#define FLOOR_ROW 46
#define FLOOR_SLOPES 48
#define FLOOR_SLOPES_MOST 104   // at least half of the lines
#define FLOOR_VIEW_BYTES (FLOOR_SLOPES+4*FLOOR_SLOPES_MOST)
#endif
