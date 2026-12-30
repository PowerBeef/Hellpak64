// SPDX-License-Identifier: GPL-2.0-or-later
// Floors and ceilings. The CPU hands each plane to the RSP, whose program in
// rsp_floors.S cuts it into spans and draws them with the RDP. Textures come
// from flats.fdm with 16 colors each and two distance levels.
#include <stdint.h>
#include <string.h>
#define FD_RENDER_FAST 1
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "v_video.h"
#include "z_zone.h"
#include "i_system.h"
#include "fdcache.h"
#include "fdmip.h"
#include "fdripple.h"
#include "fdfloor.h"
#include "fdpool.h"
#include "fdfloor_layout.h"
#include "fdlayout.h"
#include "fdpixels.h"
#include "fdstream.h"
#include "fdtone.h"
#include <rdk.h>

DEFINE_RSP_UCODE(rsp_floors);
enum { CMD_VIEW=0, CMD_PLANE=1 };
unsigned fd_rdp_floor_planes,fd_rdp_floor_loads;
static uint32_t overlay;

// What the RSP needs to know about a view. The first two lines go straight
// into vector registers.
typedef struct {
    fixed_t x,y;                     // eye. The texture runs against map Y.
    fixed_t cosine,sine;             // straight ahead, in texture space
    fixed_t step_x,step_y;           // texels per column at distance one
    int16_t center,wrap,least,line;  // least brightness, and 2 * middle - 1
    int16_t top,middle,near[2];
    int16_t left,wide,part,row;      // pixels in a column, 32nds of a texel for them, see fd_rows
    uint32_t slope[FLOOR_SLOPES_MOST];      // distance for each unit of height, by lines
} floor_view_t;
_Static_assert(sizeof(floor_view_t)==FLOOR_VIEW_BYTES && offsetof(floor_view_t,left)==FLOOR_LEFT &&
               offsetof(floor_view_t,middle)==FLOOR_MIDDLE && offsetof(floor_view_t,near)==FLOOR_NEAR && offsetof(floor_view_t,top)==FLOOR_TOP &&
               offsetof(floor_view_t,slope)==FLOOR_SLOPES && offsetof(floor_view_t,row)==FLOOR_ROW &&
               sizeof(floor_view_t)%16==0 && FLOOR_ROWS==FD_VIEW_LINES,"layout of rsp_floors.S");
static floor_view_t views[2] __attribute__((aligned(16)));


// Pages live in the zone and can be evicted between two views. Each keeps its
// 16 colors ready for the output, and again for an invulnerable player.
typedef struct { fd_flat_t art; uint16_t color[2][16]; } page_t;
enum { FLATS=FD_MAX_FLATS, PINNED=64 };
static void *blocks[FLATS];
static uint16_t pinned[2][PINNED];
static unsigned pins[2];
static byte is_pinned[FLATS];

void fd_floor_init(void)
{
    overlay=rspq_overlay_register(&rsp_floors);
}
void fd_floor_reset(void)
{
    memset(blocks,0,sizeof blocks);
    memset(is_pinned,0,sizeof is_pinned);
    pins[0]=pins[1]=0;
    views[0].center=views[1].center=0;
}
static void make_palettes(page_t *p)
{
    for(int i=0;i<16;i++){
        const int c=p->art.colors[i];
        p->color[0][i]=fd_glow_mark(c);
        p->color[1][i]=fd_colors[colormaps[NUMCOLORMAPS*256+c]];
    }
}
static page_t *__attribute__((noinline)) load(int flat)
{
    page_t *p=Z_Malloc(sizeof(page_t),PU_STATIC,&blocks[flat]);
    fd_flat_load(flat,&p->art);
    make_palettes(p);
    data_cache_hit_writeback(p,sizeof *p);
    fd_rdp_floor_loads++;
    return p;
}
// Another brightness. The RDP is at rest.
void fd_floor_colors(void)
{
    for(int i=0;i<FLATS;i++)if(blocks[i]){
        page_t *p=blocks[i];
        make_palettes(p);
        data_cache_hit_writeback(p->color,sizeof p->color);
    }
}
static page_t *use(int flat)
{
    if((unsigned)flat>=FLATS)I_Error("Floor texture %d",flat);
    page_t *p=blocks[flat] ? blocks[flat] : load(flat);
    if(!(is_pinned[flat]>>fd_bank&1)){
        if(pins[fd_bank]==PINNED){rspq_wait();fd_floor_done();}
        is_pinned[flat]|=1<<fd_bank;pinned[fd_bank][pins[fd_bank]++]=flat;
        Z_ChangeTag(blocks[flat],PU_STATIC);
    }
    return p;
}
#ifdef FD_CHECK_FLOORS
#include "fdfloor_check.inc"
#endif
void fd_floor_begin(void)
{
    floor_view_t *const v=views+fd_bank;
    if(v->center!=centerx || v->middle!=centery){
        // The middle of a line is i+1/2 lines from the horizon, or 1.2 times
        // fewer pixels: half of the view * 1.2/(i+1/2).
        const int half=centerx<<detailshift;
        for(int i=0;i<FLOOR_SLOPES_MOST;i++)v->slope[i]=(uint64_t)half*12*65536/(5*(2*i+1));
        fd_writeback(v->slope,sizeof v->slope);
        v->center=centerx;v->wrap=63;v->middle=centery;v->line=2*centery-1;
        v->near[0]=half*3/2;v->near[1]=half*3;
        v->wide=1<<detailshift;v->part=32>>detailshift;
    }
    v->least=fd_tone_least;v->row=fd_rows;
    v->left=fd_place_left;v->top=fd_place_top*4;
    v->x=viewx;v->y=-viewy;
    v->cosine=viewcos;v->sine=-viewsin;
    const unsigned right=(viewangle-ANG90)>>ANGLETOFINESHIFT;
    v->step_x=FixedDiv(finecosine[right],centerxfrac);
    v->step_y=-FixedDiv(finesine[right],centerxfrac);
    fd_writeback(v,offsetof(floor_view_t,slope));
    fd_stream_room(FD_PIECE);
    fd_stream.p=fd_stream_mode(fd_stream.p,FD_MODE_FLOORS);
    fd_stream_count();
    fd_wall_submit();
    rspq_write(overlay,CMD_VIEW,0,PhysicalAddr(v));
}
void fd_floor_plane(const byte *top,int first,int last,fixed_t height,int flat,int light)
{
    const page_t *p=use(flat);
    const fd_flat_t *art=fd_liquid[flat] ? fd_ripple(flat,&p->art) : &p->art;
    fd_writeback(top+first,last-first+1);
    fd_writeback(top+fd_rows+first,last-first+1);
    const fd_tone_floor tone=fd_floor_tone(light,height);
    const uint16_t *const colors=p->color[fd_view_inverse];
    rspq_write(overlay,CMD_PLANE,first<<12|last,PhysicalAddr(top),height,PhysicalAddr(art),PhysicalAddr(colors),
               (unsigned)tone.base[0]<<16|tone.gain[0],(unsigned)tone.base[1]<<16|tone.gain[1]);
    fd_rdp_floor_planes++;
#ifdef FD_CHECK_FLOORS
    checks[check_count++]=(check_plane){top,first,last,height,tone,art,colors};
#endif
}
int fd_floor_holds(void){return pins[0]|pins[1];}
void fd_floor_done(void)
{
    while(pins[fd_bank]){
        const int flat=pinned[fd_bank][--pins[fd_bank]];
        is_pinned[flat]&=~(1<<fd_bank);
        if(!is_pinned[flat])Z_ChangeTag(blocks[flat],PU_CACHE);
    }
    fd_ripple_done();
}
