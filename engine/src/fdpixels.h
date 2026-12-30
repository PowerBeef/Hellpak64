// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FDPIXELS_H
#define FDPIXELS_H
#include <stdint.h>
// The line of the current wall as the view sees it. At pixel x of the view, a
// map unit is w+x*dw pixels wide and 1.2 times as many lines high, and the wall
// shows texture column (u+x*du)/(w+x*dw), both exact. Then the range in work: its first column pair, and its scale
// there and per pair in 16.16. Too close to the eye the scale is limited, and
// the range follows the exact line no longer.
typedef struct {
    float w,dw,u,du;                     // u is 1/64 of a column further on, against rounding
    union { float f; int i; } far;       // see size_at in fdwall.c
    int begun,parted,limited,light,first,last,scale,step;
    float start,length;                  // the line's own texture columns
    int pair;                            // 1 if a column has two pixels, 0 if one
    float k;                             // see fd_face in r_segs.c
    int placed;                          // u, du, far, start and length are known
    int tiers;                           // 1 for the first part of the wall, 2 for the second
} fd_line_t;
extern fd_line_t fd_line;
void fd_line_place(void);                // before the first use of those
float fd_line_column(int x);             // at pixel x, before rounding
// One of the two parts of a wall, above (0) or below an opening. A wall without one
// is the first part. Mid is where its texture begins, upper and lowest are its ends,
// all as heights over the eye. The edges on the screen are 20.12 lines at
// fd_line.first and per column pair. Edges further away than the most would not fit
// at the largest scale.
enum { FD_MOST_HEIGHT=6750 };
void fd_wall_tier(int lower,int tex,int mid,int upper,int lowest,int top,int topstep,int bottom,int bottomstep);
// Column pairs of a wall whose edges are of the same kind. Above and below are
// fixed lines where nearer things cut the wall off, or FD_OPEN for its own edge
// with room next to it. The sky is drawn before the walls, so FD_SKY stands
// for the wall's own edge in front of it, and FD_NEAR for an edge that may
// have the sky or something else behind it. Lines from highest to lowest are
// not covered by nearer things in any of the columns.
enum { FD_OPEN=-1, FD_SKY=-2, FD_NEAR=-3 };
typedef struct { int from,to,above,below,highest,lowest; } fd_run;
struct fd_tone_s;
extern const struct fd_tone_s *fd_wall_tone;     // the light of the current wall
extern int fd_view_inverse;          // the player is invulnerable: 1 for the other palettes
void fd_wall_run(int lower,const fd_run *r);
void fd_wall_sky(int x0,int x1,int y0,int y1);
// Column pairs of a texture with holes in the opening of a two-sided line.
// Mid is the height of its upper edge over the eye.
struct drawseg_s;
void fd_wall_grate(const struct drawseg_s *ds,int x1,int x2,int tex,int mid);
// Pictures. Each is the 16 bit output itself, and only the RDP draws there.
struct surface_s;
extern struct surface_s *fd_target;  // the one in the works
extern const struct surface_s *fd_finished;     // the last complete one, for the tests
extern uint16_t fd_colors[256];      // the palette of the world on the output
extern unsigned fd_veil;             // see I_SetPalette
void fd_canvas_begin(void);          // before the first view of a picture
void fd_canvas_place(int left,int top);         // where the next view goes
extern int fd_place_left,fd_place_top;
void fd_present_join(void);          // the picture before is complete
void fd_wall_colors(void);           // fd_colors has changed
void fd_wall_init(void);             // once, after the picture is set up
void fd_label(int s,int t,int w,int h,int x,int y);     // see i_video.c
// One view on the RDP, between begin and join
void fd_wall_begin(void);
void fd_wall_submit(void);           // what is left of a group
void fd_canvas_attach(void);         // before anything else that draws
void fd_masked_begin(void);          // between floors and sprites or grates
void fd_canvas_finish(void);
void fd_wall_join(void);
void fd_canvas_rest(void);           // wait in the middle of a view
// The layer of a camera that stands still
enum { FD_LAYER_BYTES=2*320*212 };
void fd_canvas_store(void);
void fd_canvas_restore(void);
void fd_canvas_dots(const short at[4][2],int color);
#endif
