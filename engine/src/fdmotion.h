// SPDX-License-Identifier: GPL-2.0-or-later
// Smooth motion. The game advances 35 times per second. Pictures drawn in
// between show the world on its way from the previous step to the current one.
// Nothing here changes the state of the game.
#ifndef FD_MOTION_H
#define FD_MOTION_H
#include "p_mobj.h"
#include "d_player.h"
extern int gametic;
// How far the picture is between the last two steps, up to 256. At 256 it
// shows the exact state of the game, as menus, the automap and tests need.
extern int fd_alpha;
enum { FD_STILL=-0x7fffffff };
// Call before anything moves a thing. The first call of a step keeps its place.
static inline void fd_before_move(mobj_t *m){
    if(m->moved!=gametic){m->moved=gametic;m->oldx=m->x;m->oldy=m->y;m->oldz=m->z;}
}
// A jump of more than 64 units is a teleport and never drawn as a movement.
static inline fixed_t fd_between(fixed_t from,fixed_t to){
    const int d=to-from;
    if((unsigned)(d+64*FRACUNIT)>128*FRACUNIT)return to;
    return from+(d>>8)*fd_alpha+(((d&255)*fd_alpha)>>8);
}
// Did this thing move in the step that led to the current state?
static inline int fd_moving(const mobj_t *m){return m->moved==gametic-1 && fd_alpha!=256;}
void fd_motion_jump(mobj_t *m);      // a teleport, not a movement
void fd_before_sector(sector_t *s);
void fd_motion_reset(void);          // the previous state no longer exists
void fd_motion_step(void);           // before each game step
void fd_motion_draw(int alpha);      // before drawing, 256 for the exact state
void fd_motion_done(void);           // after drawing
void fd_motion_view(const player_t *p,fixed_t *x,fixed_t *y,fixed_t *z,angle_t *angle);
void fd_motion_weapon(const player_t *p,const pspdef_t *w,fixed_t *x,fixed_t *y);
#endif
