// SPDX-License-Identifier: GPL-2.0-or-later
// Shared by fdfx.c and rsp_light.S: what the RSP needs to know about the light
// of a view. All offsets in bytes.
#ifndef FD_LIGHT_LAYOUT_H
#define FD_LIGHT_LAYOUT_H
#define LIGHT_COLUMNS 32        // cells of the widest view
#define LIGHT_ROWS 14           // and of the tallest
#define LIGHT_OUT 0             // where the result goes, 32 bits for each cell
#define LIGHT_CUTS 4            // see fd_cut_t. 0 if there are none
#define LIGHT_SPOTS 8           // light of shots on walls. 0 if there is none
#define LIGHT_WIDTH 16          // cells in a row
#define LIGHT_HEIGHT 18         // rows
#define LIGHT_ROOM 32           // eight numbers, see fd_light_t
#define LIGHT_VEIL 48           // and eight more
#define LIGHT_DEPTH 64          // nearness of the walls, one byte for each column
#define LIGHT_ACROSS 96         // squared distance from the middle, for each column
#define LIGHT_LINES 160         // sixteen bytes for each row
#define LIGHT_PIXELS 12         // the last four: address of the first line to look at
#define LIGHT_BYTES (LIGHT_LINES+16*LIGHT_ROWS)
// A row of cuts or a plane of spots always has room for 32 cells.
#define LIGHT_SPOT_PLANES 4     // red, green, blue, weight
// A cell has 10 pixels and takes its glow from four of them: the second and the
// eighth of its first line, and the fourth and the tenth some lines below.
#define LIGHT_STRIDE 640        // bytes from one line to the next
#define LIGHT_BELOW 7
// Neighbors whose glow must not reach a cell
#define CUT_LEFT 1
#define CUT_RIGHT 2
#define CUT_ABOVE 4
#define CUT_BELOW 8
#endif
