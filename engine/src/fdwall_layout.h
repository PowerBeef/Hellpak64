// SPDX-License-Identifier: GPL-2.0-or-later
// Shared by fdwall.c and rsp_walls.S: walls as the CPU hands them to the RSP. All
// offsets in bytes, all places in pixels of the view.
#ifndef FD_WALL_LAYOUT_H
#define FD_WALL_LAYOUT_H
// First comes a sheet: what the ranges of a wall have in common, as long as its
// texture keeps one size and its light one slope. W, the place along the wall times
// w, and the brightness, all 16.16 at pixel SHEET_X, and their steps from pixel to
// pixel. W is positive, which tells a sheet from a range.
#define SHEET_W 0
#define SHEET_T 4
#define SHEET_TONE 8
#define SHEET_LEVEL 12          // size of the texture: 0, 1 or 2
#define SHEET_POWER 13          // one line down the texture is 1 << power in s
#define SHEET_LIGHT 14          // palette
#define SHEET_BACK 15           // 1 if the wall runs through its texture backwards
#define SHEET_STEPS 16          // of the three
#define SHEET_X 28              // the first pixel of a column
// Two parts of the wall can hang on it, one above an opening and one below. Upper
// edge, its step, lower edge, its step: lines in 20.12 at pixel SHEET_X and for every
// two pixels. Then the texel at the height of the eye, 16.16.
#define SHEET_EDGES 32
#define SHEET_MIDS 64
#define SHEET_BYTES 80
// Then its ranges, each with up to eight pages of the texture
#define RANGE_FROM 0            // 1 << 15 | (pages - 1) << 12 | first pixel
#define RANGE_ABOVE 2           // first line, if nearer things cut the wall off
#define RANGE_BELOW 3           // and the last one
#define RANGE_HIGHEST 4         // from here on the upper edge may cover more
#define RANGE_LOWEST 5          // and the lower one up to here, exclusive
#define RANGE_FLAGS 6
#define RANGE_FIRST 7           // the first page, counted from the one at SHEET_X
#define RANGE_PAGES 8           // 16 bits each: place of the page, first pixel behind it
#define RANGE_BYTES 16          // with up to four pages, and twice as many with more
#define RANGE_MOST_PAGES 8
// Flags
#define WALL_EXACT_TOP 1        // the edge follows its line for every pixel
#define WALL_EXACT_BOTTOM 2
#define WALL_CUT_TOP 4          // the edge is a line of the view instead
#define WALL_CUT_BOTTOM 8
#define WALL_LOWER 16           // the part below the opening
// What the RSP makes of a sheet, for each of the two parts: s t w and tone, their
// steps, first the whole parts and then the fractions, and the edges
#define PART_WHOLE 0
#define PART_FRACTION 16
#define PART_EDGES 32
#define PART_BYTES 48
#define WALL_MOST_BYTES 80      // of either kind
#endif
