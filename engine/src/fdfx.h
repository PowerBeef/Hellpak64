// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_FX_H
#define FD_FX_H
// Rows of cells of the light in a view, with one player and with several
enum { FD_LIGHT_ROWS_ALONE=14, FD_LIGHT_ROWS=8 };
struct surface_s;
void fd_light_init(void);
// Shots light the walls that they pass. Tell when one begins and when it is gone.
struct mobj_s;
void fd_shot_begin(const struct mobj_s *m);
void fd_shot_end(const struct mobj_s *m);
// Work out the light of a picture. The RSP must have been told to wait for the
// views, and nothing may change them until it is done.
void fd_fx_begin(const struct surface_s *picture);
// Blend that light and the halos over the attached 320 x 240 output.
void fd_fx(void);
#endif
