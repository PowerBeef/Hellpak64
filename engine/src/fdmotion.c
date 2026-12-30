// SPDX-License-Identifier: GPL-2.0-or-later
// State of the previous game step, and the views in between. See fdmotion.h.
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "p_local.h"
#include <rdk.h>
#include "fdinput.h"
#include "fdpace.h"
#include "fdmotion.h"

int fd_alpha=256;
unsigned fd_shown_time;              // moment of the picture, in 256ths of a step
unsigned fd_shown_yaw;               // and where player 1 looks
extern void R_InvalidateProjections(void);
extern int fd_pads;

enum { MOVERS=64 };
typedef struct { sector_t *sector; fixed_t floor,ceiling,newfloor,newceiling; } mover_t;
static mover_t movers[MOVERS];
static int moving,shifted;
static struct { const mobj_t *body; angle_t angle; fixed_t viewz,sx,sy; } old[MAXPLAYERS];

void fd_motion_reset(void)
{
    moving=shifted=0;
    memset(old,0,sizeof old);
}
void fd_motion_jump(mobj_t *m)
{
    m->moved=FD_STILL;
    if(m->player)old[m->player-players].body=NULL;
}
// Sectors move through T_MovePlane only. More than 64 at once still move,
// but in whole steps.
void fd_before_sector(sector_t *s)
{
    for(int i=0;i<moving;i++)if(movers[i].sector==s)return;
    if(moving<MOVERS)movers[moving++]=(mover_t){s,s->floorheight,s->ceilingheight};
}
void fd_motion_step(void)
{
    // The last picture may have shown these sectors on their way.
    if(moving)R_InvalidateProjections();
    moving=0;
    for(int i=0;i<fd_pads;i++){
        const player_t *p=players+i;
        old[i]=(typeof(*old)){p->mo};
        if(!p->mo)continue;
        old[i].angle=p->mo->angle;old[i].viewz=p->viewz;
        old[i].sx=p->psprites[ps_weapon].sx;old[i].sy=p->psprites[ps_weapon].sy;
    }
}
void fd_motion_draw(int alpha)
{
    fd_alpha=alpha;
    fd_pace_view();
    fd_shown_time=gametic*256+alpha-256;
    if(alpha==256 || !moving)return;
    shifted=1;
    R_InvalidateProjections();
    for(int i=0;i<moving;i++){
        mover_t *m=movers+i;sector_t *s=m->sector;
        m->newfloor=s->floorheight;m->newceiling=s->ceilingheight;
        s->floorheight=fd_between(m->floor,m->newfloor);
        s->ceilingheight=fd_between(m->ceiling,m->newceiling);
    }
}
void fd_motion_done(void)
{
    if(shifted)for(int i=0;i<moving;i++){
        const mover_t *m=movers+i;
        m->sector->floorheight=m->newfloor;m->sector->ceilingheight=m->newceiling;
    }
    shifted=0;
    fd_alpha=256;
}
void fd_motion_view(const player_t *p,fixed_t *x,fixed_t *y,fixed_t *z,angle_t *angle)
{
    const mobj_t *m=p->mo;
    const int i=p-players;
    *x=m->x;*y=m->y;*z=p->viewz;*angle=m->angle;
    if(!i)fd_shown_yaw=*angle;
    if(fd_alpha==256)return;
    if(fd_moving(m)){*x=fd_between(m->oldx,m->x);*y=fd_between(m->oldy,m->y);}
    if(old[i].body!=m)return;
    *z=fd_between(old[i].viewz,p->viewz);
    // Turning shows without waiting for a game step. What the stick has asked
    // for since the last one is exactly what the next one will turn.
    int turn;
    if(p->playerstate==PST_LIVE && fd_input_turning(i,fd_pace_delay(),&turn)){
        if(!m->reactiontime)*angle+=(angle_t)turn<<16;
    }else{
        const int back=(int)(m->angle-old[i].angle);
        *angle-=(angle_t)(((int64_t)back*(256-fd_alpha))>>8);
    }
    if(!i)fd_shown_yaw=*angle;
}
void fd_motion_weapon(const player_t *p,const pspdef_t *w,fixed_t *x,fixed_t *y)
{
    const int i=p-players;
    *x=w->sx;*y=w->sy;
    if(fd_alpha==256 || old[i].body!=p->mo)return;
    // Both layers of a weapon share one position.
    const pspdef_t *base=p->psprites+ps_weapon;
    *x+=fd_between(old[i].sx,base->sx)-base->sx;
    *y+=fd_between(old[i].sy,base->sy)-base->sy;
}
