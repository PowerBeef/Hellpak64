// SPDX-License-Identifier: GPL-2.0-or-later
// Preserved world layer per stationary camera. Depend on the *values*
// used by projection, not an approximate hash. The RDP copies the layer
// before masked walls, actors, hands and HUD.
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "r_sky.h"
#include "v_video.h"
#include "fdvisibility.h"
#include "fdcamera.h"
#include "fdclock.h"
#include "fdpixels.h"
#include "fdemission.h"
#include "fdground.h"
extern int fd_pads;
enum { NSECT=144, NSIDE=224, NDRAW=208, NOPEN=1280, NROWS=6144 };
typedef struct {
    sector_t *s;
    fixed_t floor,ceil;
    short fp,cp,level,flat,roof;
} surface_key;
typedef struct {
    side_t *s;
    fixed_t u,v;
    short top,mid,bot,tt,tm,tb;
} wall_key;
typedef struct {
    int live,armed,can_light,left,top,pads;
    int x,y,z,yaw,width,height,extra,sky;
    lighttable_t *fixed;
    unsigned epoch,ns,nw,nd,no;
    fd_window window;
    surface_key sectors[NSECT];
    wall_key walls[NSIDE];
    drawseg_t draws[NDRAW];
    int floors;
    fd_ground_t ground[FD_GROUNDS];
} scene;
#define VIEWS __attribute__((section(".bss.fd_views"), aligned(64)))
static scene snapshot[MAXPLAYERS] VIEWS;
// Fewer players have wider views, and more room for what goes by columns.
static short clip_pool[MAXPLAYERS*NOPEN] VIEWS;
static byte row_pool[MAXPLAYERS*NROWS] VIEWS;
static inline int share(void){return MAXPLAYERS/fd_pads;}
#define CLIPS(slot) (clip_pool+(slot)*share()*NOPEN)
#define ROWS(slot) (row_pool+(slot)*share()*NROWS)
unsigned fd_rdp_scene_hits,fd_rdp_scene_copies,fd_rdp_scene_rejects,fd_rdp_scene_full;
volatile unsigned fd_rdp_time_reuse,fd_rdp_time_copy;
// A new map. The end screens have used the memory of the layer.
void fd_scene_flush(void){
    for(int i=0;i<MAXPLAYERS;i++)snapshot[i].live=snapshot[i].armed=0;
    data_cache_hit_writeback_invalidate(screens[3],FD_LAYER_BYTES);
}
static int valid(const scene *t)
{
    for(unsigned i=0;i<t->ns;i++){
        const surface_key *a=t->sectors+i;
        sector_t *s=a->s;
        if(s->lightlevel!=a->level || s->floorheight!=a->floor ||
           s->ceilingheight!=a->ceil || s->floorpic!=a->fp || s->ceilingpic!=a->cp ||
           flattranslation[a->fp]!=a->flat || flattranslation[a->cp]!=a->roof)return 0;
    }
    for(unsigned i=0;i<t->nw;i++){
        const wall_key *a=t->walls+i;
        side_t *s=a->s;
        if(s->textureoffset!=a->u || s->rowoffset!=a->v ||
           s->toptexture!=a->top || s->midtexture!=a->mid || s->bottomtexture!=a->bot ||
           texturetranslation[a->top]!=a->tt || texturetranslation[a->mid]!=a->tm ||
           texturetranslation[a->bot]!=a->tb)return 0;
    }
    return 1;
}
int fd_scene_armed(int slot){return snapshot[slot].armed;}
extern int fd_wet_stored(int),fd_wet_count(int);
extern void fd_wet_redraw(int);
static int reuse(int slot)
{
    scene *t=&snapshot[slot];
    const fd_camera_t *c=fd_camera_record(slot);
    t->armed=0;
    if(!c || !c->count || c->x!=viewx || c->y!=viewy || c->yaw!=viewangle ||
       c->width!=viewwidth || !screens[3]){t->live=0;return 0;}
    // Never dereference an old level pointer before the generation guard.
    if(!t->live || t->epoch!=c->epoch || t->left!=fd_place_left || t->top!=fd_place_top || t->pads!=fd_pads ||
       t->x!=viewx || t->y!=viewy || t->z!=viewz || (unsigned)t->yaw!=viewangle ||
       t->width!=viewwidth || t->height!=viewheight || t->fixed!=fixedcolormap ||
       t->sky!=skytexture || t->extra!=extralight || (fd_capture&&!t->can_light) || !valid(t)){
        if(t->live)fd_rdp_scene_rejects++;
        t->live=0;t->armed=1;t->left=fd_place_left;t->top=fd_place_top;
        return 0;
    }
    fd_wall_begin();
    fd_canvas_restore();
    if(fd_wet_count(slot))fd_wet_redraw(slot);
    memcpy(drawsegs,t->draws,t->nd*sizeof(drawseg_t));
    memcpy(openings,CLIPS(slot),t->no*sizeof(short));
    ds_p=drawsegs+t->nd;lastopening=openings+t->no;
    if(fd_capture)*fd_capture=t->window;
    fd_ground_begin();
    for(int i=0;i<t->floors;i++){
        const fd_ground_t *g=t->ground+i;
        fd_ground_add(g->height,g->first,g->last,g->top,g->bottom);
    }
    // Restore the original front-to-back order for the sprite pass. All
    // sector object chains and their lighting are consulted on every hit.
    for(unsigned i=0;i<c->count;i++)
        if(!c->list[i].end)R_AddSprites(c->list[i].object);
    fd_rdp_scene_hits++;
    return 1;
}
int fd_scene_try(int slot)
{
    FD_BEGIN(reuse);
    int hit=reuse(slot);
#ifndef FD_DISABLE_EMISSION
    // Each slot stores its own opaque emission footprint. The reuse test
    // above already guards animation, palette overrides, level and pose.
    fd_emit_current=NULL;
    if(!hit){
        fd_emit_mask *m=fd_emit_view+slot;
        if(m->live)memset(m,0,sizeof *m);
        if(!fixedcolormap)fd_emit_current=m;
    }
#endif
    FD_END(reuse);
    return hit;
}
static int remember_sector(scene *t,sector_t *s)
{
    if(!s)return 1;
    // A collision repeats a check next frame, never omits one.
    for(unsigned i=t->ns,len=0;i && len<4;len++)
        if(t->sectors[--i].s==s)return 1;
    if(t->ns==NSECT)return 0;
    int f=s->floorpic,c=s->ceilingpic;
    if(f<0 || c<0)return 0;
    t->sectors[t->ns++]=(surface_key){s,s->floorheight,s->ceilingheight,f,c,
                                       s->lightlevel,flattranslation[f],flattranslation[c]};
    return 1;
}
static int save(scene *t,int slot)
{
    const fd_camera_t *c=fd_camera_record(slot);
    if(!c || !c->count || ds_p-drawsegs>NDRAW || lastopening-openings>share()*NOPEN)return 0;
    t->epoch=c->epoch;t->x=viewx;t->y=viewy;t->z=viewz;t->yaw=viewangle;
    t->width=viewwidth;t->height=viewheight;t->pads=fd_pads;t->sky=skytexture;
    t->fixed=fixedcolormap;t->extra=extralight;
    t->ns=t->nw=0;
    for(unsigned i=0;i<c->count;i++){
        const fd_projection_t *r=c->list+i;
        if(!r->end){if(!remember_sector(t,r->object))return 0;continue;}
        seg_t *seg=r->object;
        if(!remember_sector(t,seg->backsector) || t->nw==NSIDE)return 0;
        side_t *s=seg->sidedef;
        int a=s->toptexture,b=s->midtexture,d=s->bottomtexture;
        if(a<0 || b<0 || d<0)return 0;
        t->walls[t->nw++]=(wall_key){s,s->textureoffset,s->rowoffset,a,b,d,
                        texturetranslation[a],texturetranslation[b],texturetranslation[d]};
    }
    t->floors=fd_ground_store(t->ground,ROWS(slot),share()*NROWS);
    if(t->floors<0)return 0;
    t->nd=ds_p-drawsegs;t->no=lastopening-openings;
    memcpy(t->draws,drawsegs,t->nd*sizeof(drawseg_t));
    memcpy(CLIPS(slot),openings,t->no*sizeof(short));
    t->can_light=fd_capture!=NULL;
    if(t->can_light)t->window=*fd_capture;
    fd_canvas_store();
    return 1;
}
void fd_scene_store(int slot)
{
    scene *t=&snapshot[slot];
    if(!t->armed)return;
    FD_BEGIN(copy);
    t->armed=0;t->live=fd_wet_stored(slot) && save(t,slot);
    if(t->live)fd_rdp_scene_copies++;else fd_rdp_scene_full++;
    FD_END(copy);
}
