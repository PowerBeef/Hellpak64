// SPDX-License-Identifier: GPL-2.0-or-later
// Light over the finished views: glow around bright colors that shine, haze, muzzle
// flashes with their light on the walls, and the red and gold of hits and pickups.
//
// A color glows if the lowest bit of its pixel is 0. Walls, floors and sprites are
// drawn that way, see fd_glow_mark and fd_stream_mode. This light covers all of
// the picture and sets the bit again.
//
// A view is seen as a coarse grid. Once the RDP has finished it, the RSP takes
// four pixels of each cell and works out a color and a strength, see
// rsp_light.S. The RDP stretches the grid over the picture and blends it in.
// The CPU only describes the room and the moment, and never waits for a pixel.
//
// Inspired by the downsample -> blur -> composite sequence in Pyrite64
// n64/engine/src/renderer/hdr/postProcess.cpp (26448bc). Original code.
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "v_video.h"
#include "fdfx.h"
#include "fdcache.h"
#include "fdemission.h"
#include "fdvisibility.h"
#include "fdhalo.h"
#include "fdlayout.h"
#include "fdpixels.h"
#include "fdtone.h"
fd_window fd_windows[4];
fd_window *fd_capture;
unsigned fd_live_lights;
#include "p_local.h"
#include <limits.h>
#include <rdk.h>

DEFINE_RSP_UCODE(rsp_light);
static uint32_t overlay;
void fd_light_init(void){overlay=rspq_overlay_register(&rsp_light);}

// One cell is 10 pixels wide and about 14 lines high, or 13 in split views. No
// cell reaches into the next view or the status bar.
#include "w_wad.h"
#include "fdlight_layout.h"
enum { COLS=LIGHT_COLUMNS, ROWS=LIGHT_ROWS, VIEW_ROWS=FD_LIGHT_ROWS };
_Static_assert(ROWS==FD_LIGHT_ROWS_ALONE,"rows of the light");
// All of this belongs to the RSP and the RDP until the picture is out.
typedef struct { int16_t red,green,blue,horizon,near,away; uint32_t pixels; } fd_light_line;
typedef struct {
    uint32_t out,cuts,spots,unused3;
    int16_t width,height,pad[6];
    int16_t exposure,strength,damage,pickup,flash[3],unused;
    uint16_t veil[4],glow_from,glow_gain,unused2[2];
    uint8_t depth[COLS];
    int16_t across[COLS];
    fd_light_line line[ROWS];
} fd_light_t;
_Static_assert(sizeof(fd_light_t)==LIGHT_BYTES && offsetof(fd_light_t,width)==LIGHT_WIDTH &&
               offsetof(fd_light_t,veil)==LIGHT_VEIL && offsetof(fd_light_t,exposure)==LIGHT_ROOM &&
               offsetof(fd_light_line,pixels)==LIGHT_PIXELS &&
               offsetof(fd_light_t,depth)==LIGHT_DEPTH && offsetof(fd_light_t,across)==LIGHT_ACROSS &&
               offsetof(fd_light_t,line)==LIGHT_LINES,"layout of rsp_light.S");
static fd_light_t views[4] __attribute__((aligned(16)));
static uint32_t image[COLS*16] __attribute__((aligned(64)));
static uint8_t cuts[4*VIEW_ROWS][COLS] __attribute__((aligned(16)));
typedef struct { uint8_t red[COLS],green[COLS],blue[COLS],weight[COLS]; } fd_spot_row;
static fd_spot_row spots[4*VIEW_ROWS] __attribute__((aligned(16)));
static int flash[4],tone[4];
static uint8_t wall[4][COLS];

typedef struct { unsigned top,base; int exposure; } lighting_t;
static lighting_t room[4];
static int room_tic[4];                 // the game step that it belongs to
extern int fd_bloom;

#include "fdlight.h"
#include "m_bbox.h"
enum { MAX_EDGES=192, FAST_EDGES=96, MAX_MAP_LINES=8192 };
// Light of a muzzle, one for each player, or of a shot on its way. Edges are the lines
// that can stand between it and a wall, or none yet if count is negative.
enum { MUZZLES=4, SHOTS=6, LIGHTS=MUZZLES+SHOTS, NEAR_SHOT=1024 };
typedef struct {
    int x,y,z,tic,count,strength;
    unsigned color;
    const mobj_t *shot;
    fd_barrier edges[FAST_EDGES];
    uint16_t extra[MAX_EDGES-FAST_EDGES];
} emitter;
static emitter lights[LIGHTS];
static const mobj_t *shots[SHOTS];
static uint32_t seen_lines[MAX_MAP_LINES/32];
unsigned fd_rdp_lit_cells,fd_rdp_shots,fd_rdp_light_hits,fd_rdp_light_crossings,
         fd_rdp_light_blocked,fd_rdp_light_overflow,fd_rdp_other_hits;

void fd_clear_lights(void){
    fd_live_lights=0;fd_capture=NULL;
    memset(flash,0,sizeof flash);
    memset(shots,0,sizeof shots);
    for(int i=0;i<4;i++)fd_windows[i].mask=0;
}
static inline fd_barrier relative_edge(int x,int y,const line_t *l,int n){
    return fd_edge((l->v1->x>>16)-x,(l->v1->y>>16)-y,
                   (l->v2->x>>16)-x,(l->v2->y>>16)-y,n);
}
// Dense locations are rare. The normal path retains prepared barriers.
// Once the small array fills, compact it in order using an exact radius
// test, then apply the same filter to every remaining candidate.
static __attribute__((noinline)) int compact_edges(fd_barrier *edges,int count){
    int kept=0;
    for(int i=0;i<count;i++)
        if(fd_hits_disk(edges+i))edges[kept++]=edges[i];
    return kept;
}
static int collect(emitter *s){
    if((unsigned)numlines>MAX_MAP_LINES || !blockmap || !blockmaplump)return 0;
    int x=s->x-(bmaporgx>>16),y=s->y-(bmaporgy>>16);
    int left=(x-129)>>7,top=(y-129)>>7,right=(x+128)>>7,bottom=(y+128)>>7;
    if(left<0)left=0;if(top<0)top=0;
    if(right>=bmapwidth)right=bmapwidth-1;
    if(bottom>=bmapheight)bottom=bmapheight-1;
    if(left>right||top>bottom)return 0;
    memset(seen_lines,0,((unsigned)numlines+31)/32*sizeof(uint32_t));
    int dense=0;
    s->count=0;
    for(int j=top;j<=bottom;j++)for(int i=left;i<=right;i++){
        unsigned offset=(unsigned short)blockmap[j*bmapwidth+i];
        short *ip=blockmaplump+offset;
        // All supplied BLOCKMAP lists start with a zero header.
        if(*ip!=0)return 0;
        while(*++ip!=-1){
            unsigned n=(unsigned short)*ip;
            if(n>=(unsigned)numlines)return 0;
            unsigned bit=1u<<(n&31);
            if(seen_lines[n>>5]&bit)continue;
            seen_lines[n>>5]|=bit;
            line_t *l=&lines[n];
            if((l->bbox[BOXLEFT]>>16)>s->x+128 || (l->bbox[BOXRIGHT]>>16)<s->x-128 ||
               (l->bbox[BOXBOTTOM]>>16)>s->y+128 || (l->bbox[BOXTOP]>>16)<s->y-128)continue;
            fd_barrier edge=relative_edge(s->x,s->y,l,n);
            if(!dense && s->count==FAST_EDGES){
                s->count=compact_edges(s->edges,s->count);
                dense=1;
            }
            if(dense && !fd_hits_disk(&edge))continue;
            if(s->count>=MAX_EDGES)return 0;
            if(s->count<FAST_EDGES)s->edges[s->count]=edge;
            else s->extra[s->count-FAST_EDGES]=(uint16_t)n;
            s->count++;
        }
    }
    return 1;
}
static unsigned tint(int gun){
    return gun==wp_plasma?0x50a8ff:gun==wp_bfg?0x6aff89:0xff892e;
}
// Called at ammunition expenditure, never from a render or a held trigger.
void fd_muzzle(player_t *p){
    int i=p-players;
    if(!fd_bloom || (unsigned)i>=4 || !p->mo)return;
    emitter *s=&lights[i];s->x=p->mo->x>>16;s->y=p->mo->y>>16;
    s->z=(p->mo->z>>16)+32;s->color=tint(p->readyweapon);s->strength=256;s->tic=gametic;
    fd_rdp_shots++;
    if(!collect(s)){
        fd_live_lights &= ~(1u<<i);fd_rdp_light_overflow++;return;
    }
    fd_live_lights |= 1u<<i;
}
// A real ray must reach the wall. Test current heights every view. Allow
// one opening. Masked grates and ambiguous paths suppress optional spill.
static inline int gate_gain(const line_t *l,int gain,int z){
    sector_t *a=l->frontsector,*b=l->backsector;
    if(!a||!b||!(l->flags&ML_TWOSIDED))return 0;
    if(l->sidenum[0]<0 || l->sidenum[1]<0 ||
       sides[l->sidenum[0]].midtexture || sides[l->sidenum[1]].midtexture)return 0;
    if(a==b)return gain;
    if(gain!=256)return 0;
    int low=a->floorheight>b->floorheight?a->floorheight:b->floorheight;
    int high=a->ceilingheight<b->ceilingheight?a->ceilingheight:b->ceilingheight;
    return fd_aperture(low>>16,high>>16,z);
}
static int transfer(const emitter *s,line_t *target,int dx,int dy){
    int gain=256;
    const fd_reach reach=fd_reach_of(dx,dy);
    const fd_barrier *const end=s->edges+(s->count<FAST_EDGES?s->count:FAST_EDGES);
    for(const fd_barrier *e=s->edges;e<end;e++){
        if(!fd_near_ray(e,reach))continue;
        line_t *l=lines+fd_line_of(e);
        if(l==target || !fd_crosses(e,dx,dy))continue;
        gain=gate_gain(l,gain,s->z);
        if(!gain)return 0;
    }
    // Store only IDs past the first 96. The segment endpoints stay
    // fixed until level teardown, while heights are always read live.
    for(int n=FAST_EDGES;n<s->count;n++){
        int id=s->extra[n-FAST_EDGES];
        line_t *l=lines+id;
        if(l==target)continue;
        fd_barrier edge=relative_edge(s->x,s->y,l,id);
        if(!fd_crosses(&edge,dx,dy))continue;
        gain=gate_gain(l,gain,s->z);
        if(!gain)return 0;
    }
    return gain;
}
// A shot begins or ends. With too many in the air, some give no light.
void fd_shot_begin(const mobj_t *m){
    for(int i=0;i<SHOTS;i++)if(!shots[i]){shots[i]=m;return;}
}
void fd_shot_end(const mobj_t *m){
    for(int i=0;i<SHOTS;i++)if(shots[i]==m){shots[i]=NULL;fd_live_lights&=~(1u<<(MUZZLES+i));}
}
// Where the shots are after a game step. Those far from every player do not count.
static void follow_shots(void){
    for(int i=0;i<SHOTS;i++){
        const mobj_t *m=shots[i];
        const unsigned bit=1u<<(MUZZLES+i);
        fd_live_lights&=~bit;
        if(!m || !(m->frame&FF_FULLBRIGHT))continue;
        const fd_source_t light=fd_halo_source(m->sprite+1+((m->frame&FF_FRAMEMASK)<<16));
        if(!light.radius)continue;
        int near=0;
        for(int k=0;k<fd_pads;k++){
            const mobj_t *p=players[k].mo;
            near|=p && abs(p->x-m->x)<NEAR_SHOT*FRACUNIT && abs(p->y-m->y)<NEAR_SHOT*FRACUNIT;
        }
        if(!near)continue;
        emitter *s=lights+MUZZLES+i;
        const int x=m->x>>16,y=m->y>>16;
        if(s->x!=x || s->y!=y || s->shot!=m)s->count=-1;
        s->shot=m;s->x=x;s->y=y;s->z=(m->z>>16)+(m->height>>17);s->tic=gametic-1;
        s->color=light.color;s->strength=light.alpha*2;
        fd_live_lights|=bit;
    }
}
// Of the lights, those with a place in front of a camera within their 128 units. A
// view covers 45 degrees to each side, so its borders are where the way to the side
// is as long as the way ahead. 182 is 128 times the root of 2.
static uint16_t seen_lights[4];
int fd_find_lights(int camera){
    unsigned seen=0,left=fd_live_lights;
    fd_window *const win=fd_windows+camera;
    win->left=win->low=INT_MAX;win->right=win->high=INT_MIN;
    for(int i=0;left;i++,left>>=1){
        if(!(left&1))continue;
        const emitter *s=lights+i;
        const int64_t dx=s->x-(viewx>>16),dy=s->y-(viewy>>16);
        const int ahead=(dx*viewcos+dy*viewsin)>>16,side=(dx*viewsin-dy*viewcos)>>16;
        if(ahead<=-132 || abs(side)-ahead>=186)continue;
        seen|=1u<<i;
        if(s->x-130<win->left)win->left=s->x-130;
        if(s->x+130>win->right)win->right=s->x+130;
        if(s->y-130<win->low)win->low=s->y-130;
        if(s->y+130>win->high)win->high=s->y+130;
    }
    seen_lights[camera]=seen;
    return seen!=0;
}
// A camera at rest keeps its samples, and the next shot may fly somewhere else.
void fd_capture_all(void){
    if(!fd_capture)return;
    fd_capture->left=fd_capture->low=INT_MIN;fd_capture->right=fd_capture->high=INT_MAX;
}
// Scratch for one view at a time
typedef struct {int top,bottom,centre,weight;uint8_t color[3];} spot;
static spot spill[FD_BEAMS][4];
static uint8_t counts[FD_BEAMS];
static void illuminate(int view,int w){
    fd_window *win=fd_windows+view;
    int near[LIGHTS],live=0;
    for(int i=0;i<LIGHTS;i++)if(seen_lights[view]&fd_live_lights&1u<<i)near[live++]=i;
    memset(counts,0,w);
    for(unsigned k=0;k<(unsigned)w;k++){
        if(!(win->mask&(1u<<k)))continue;
        fd_beam *b=&win->ray[k];
        for(int n=0;n<live && counts[k]<4;n++){
            const unsigned i=near[n];
            emitter *s=&lights[i];
            int dx=b->x-s->x,dy=b->y-s->y;
            int weight=fd_envelope(dx,dy,gametic-1-s->tic);
            if(!weight)continue;
            if(s->count<0 && !collect(s)){fd_live_lights&=~(1u<<i);s->count=0;fd_rdp_light_overflow++;continue;}
            int g=transfer(s,b->face,dx,dy);
            if(!g){fd_rdp_light_blocked++;continue;}
            weight=(weight*g>>8)*s->strength>>8;
            if(!weight)continue;
            fd_rdp_light_hits++;if(i!=(unsigned)view)fd_rdp_other_hits++;
            if(g<256)fd_rdp_light_crossings++;
            // The scale counts pixels, and lines are lower than they are wide.
            int centre=win->horizon+((int64_t)(win->z-s->z)*b->scale*6/5>>16);
            spot *o=&spill[k][counts[k]++];
            *o=(spot){b->top,b->bottom,centre,weight,{s->color>>16,s->color>>8,s->color}};
        }
    }
}

void fd_light_tick(int reset) {
    if(reset){
        fd_clear_lights();
        return;
    }
    if(!fd_bloom)return;
    for(int i=0;i<fd_pads;i++){
        if((fd_live_lights&(1u<<i)) && (unsigned)(gametic-1-lights[i].tic)>=5)fd_live_lights &= ~(1u<<i);
        if(flash[i]>0)flash[i]--;
        if(players[i].extralight>0){flash[i]=3;tone[i]=players[i].readyweapon;}
    }
    follow_shots();
}

// Quantities below are in RGB888. The colors follow the camera sector.
// Luminous liquids spill light upward. Daylight shifts the ceiling toward
// cyan. Lighting follows moving sectors and switchable lights on every view.
static lighting_t sample_room(const sector_t *s) {
    int dim=255-(s->lightlevel<0?0:s->lightlevel>255?255:s->lightlevel);
    unsigned upper=s->ceilingpic==skyflatnum?0x599acd:0x345da4;
    unsigned lower=0x622b15;
    const char *flat=lumpinfo[firstflat+s->floorpic].name;
    if(!memcmp(flat,"LAVA",4)||!memcmp(flat,"BLOOD",5))lower=0xe83e12;
    else if(!memcmp(flat,"NUKAGE",6)||!memcmp(flat,"SLIME",5))lower=0x49ab36;
    else if(!memcmp(flat,"FWATER",6)||!memcmp(flat,"WATER",5))lower=0x16879e;
    else if(s->special==5 || s->special==7 || s->special==16)lower=0xd8671a;
    if(s->ceilingpic!=skyflatnum && s->lightlevel<112)upper=0x423688;
    return (lighting_t){upper,lower,12+(dim>>4)};
}
// A new room takes over within a quarter of a second: every game step brings the
// light a quarter of the way to it.
static int nearer(int from,int to){
    const int d=to-from;
    return from+(d+(d>0?3:-3))/4;
}
static unsigned nearer_color(unsigned from,unsigned to){
    unsigned c=0;
    for(int i=0;i<24;i+=8)c|=nearer(from>>i&255,to>>i&255)<<i;
    return c;
}
static void enter_room(int i,lighting_t to){
    int steps=gametic-room_tic[i];
    room_tic[i]=gametic;
    lighting_t *r=room+i;
    if(leveltime<2 || steps<0 || steps>=TICRATE){*r=to;return;}
    while(steps-->0)*r=(lighting_t){nearer_color(r->top,to.top),nearer_color(r->base,to.base),nearer(r->exposure,to.exposure)};
}
// How near the solid walls are, at the middle of each cell of the light. Gaps are
// treated as distant sky. A doorway and its transparent grate do not block. A view
// that is not drawn again keeps what it has.
static uint8_t *depths=wall[0];
void fd_light_begin(int view){depths=wall[view];memset(depths,0,COLS);}
static inline __attribute__((always_inline)) void near_cells(int x1,int x2,int scale,int step,const int wide){
    const int mid=wide>>1,shift=fd_pads>2?9:10;
    const unsigned first=(unsigned)(x1-mid+wide-1)/wide,last=(unsigned)(x2-mid+wide)/wide;
    scale+=((int)first*wide+mid-x1)*step;
    for(unsigned k=first;k<last && k<COLS;k++,scale+=wide*step){
        const int value=scale>>shift;
        if(value>depths[k])depths[k]=value>160?160:value;
    }
}
// Columns x1 to x2 of a solid wall, with the scale at the first one
void fd_light_wall(int x1,int x2,int scale,int step){
    if(detailshift)near_cells(x1,x2,scale,step,5);
    else near_cells(x1,x2,scale,step,10);
}
// Called while the DP still draws the view. Only geometry may be read.
void fd_light_view(player_t *pl){
    int idx=pl-players;
    fd_halo_begin(idx);
    if(!fd_bloom||(unsigned)idx>=4 || !pl->mo)return;
    fd_windows[idx].z=viewz>>16;fd_windows[idx].horizon=centery;
    enter_room(idx,sample_room(pl->mo->subsector->sector));
}

static inline int channel(unsigned a,int shift){return (a>>shift)&255;}
static inline int mix8(int a,int b,int t){return a+(((b-a)*t)>>8);}
#ifndef FD_DISABLE_EMISSION
// Glow spreads from walls that shine by themselves. Where such a wall ends, a
// nearer edge, a sill or the sky must not catch it. Unknown depth stays closed.
static int stop_glow(int player,int w,int h,uint8_t (*to)[COLS]){
    const fd_emit_mask *mask=fd_emit_view+player;
    if(!mask->live)return 0;
    const uint32_t *rows=mask->row;
    const byte *z=wall[player];
    for(int j=0;j<h;j++){
        const uint32_t lit=rows[j+1];
        for(int i=0;i<w;i++){
            const uint32_t bit=1u<<i;
            int c=0;
            if(!(lit&bit)){
                if(lit&(bit>>1) && (!z[i]||!z[i-1]||z[i]>z[i-1]))c|=CUT_LEFT;
                if(i+1<w && lit&(bit<<1) && (!z[i]||!z[i+1]||z[i]>z[i+1]))c|=CUT_RIGHT;
                if(rows[j]&bit)c|=CUT_ABOVE;
                if(rows[j+2]&bit)c|=CUT_BELOW;
                FD_COUNT(fd_rdp_glow_cuts+=c!=0);
            }
            to[j][i]=c;
        }
    }
    fd_writeback(to,h*COLS);
    return 1;
}
#endif
// Light of shots on the walls, as a color and a weight for each cell
static int light_walls(int player,int w,int h,int lines,fd_spot_row *to){
    if(!(seen_lights[player]&fd_live_lights))return 0;
    illuminate(player,w);
    int any=0;
    for(int i=0;i<w;i++)any|=counts[i];
    if(!any)return 0;
    memset(to,0,h*sizeof *to);
    // The line of the view in the middle of each row
    int16_t middle[ROWS];
    for(int j=0;j<h;j++)middle[j]=(2*j+1)*lines/(2*h);
    any=0;
    for(int i=0;i<w;i++){
        const spot *const first=spill[i],*const end=first+counts[i];
        int low=lines,high=-1;
        // Further than 76 lines from its height, a light has no strength left.
        for(const spot *o=first;o<end;o++){
            const int a=o->top>o->centre-76?o->top:o->centre-76,b=o->bottom<o->centre+76?o->bottom:o->centre+76;
            if(a<low)low=a;
            if(b>high)high=b;
        }
        for(int j=0;j<h && middle[j]<=high;j++){
            const int row=middle[j];
            if(row<low)continue;
            int remaining=55,r=0,g=0,b=0,all=0;
            const spot *one=NULL;
            for(const spot *o=first;o<end;o++){
                if(row<o->top||row>o->bottom)continue;
                const int falloff=64-abs(row-o->centre)*5/6;
                if(falloff<=0)continue;
                int amount=(o->weight*falloff)>>6;
                if(amount>remaining)amount=remaining;
                if(!amount)continue;
                remaining-=amount;
                FD_COUNT(fd_rdp_lit_cells++);
                one=all?NULL:o;
                all+=amount;
                r+=amount*o->color[0];g+=amount*o->color[1];b+=amount*o->color[2];
            }
            if(!all)continue;
            // One light alone keeps its color.
            if(one){r=one->color[0];g=one->color[1];b=one->color[2];}
            else {r/=all;g/=all;b/=all;}
            to[j].red[i]=r;to[j].green[i]=g;to[j].blue[i]=b;to[j].weight[i]=all;
            any=1;
        }
    }
    if(any)fd_writeback(to,h*sizeof *to);
    return any;
}
// Where the cells of each view are
typedef struct { int x,y,w,h,lines; uint32_t *image; } fd_grid;
static fd_grid grid(int player){
    if(fd_pads==1)return (fd_grid){0,0,COLS,ROWS,FD_VIEW_LINES,image};
    const int w=fd_pads==2?32:16,x=w==16&&(player&1)?160:0;
    return (fd_grid){x,fd_view_top(fd_lower_pane(fd_pads,player)),w,VIEW_ROWS,FD_PANE_VIEW,image+player*w*VIEW_ROWS};
}
#ifdef FD_CHECK_LIGHT
#include "fdlight_check.inc"
#endif
// The views are finished. Tell the RSP what to make of them.
void fd_fx_begin(const surface_t *picture){
    if(!fd_bloom)return;
    for(int player=0;player<fd_pads;player++){
        if(!fd_fresh(player))continue;
        const fd_grid g=grid(player);
        const int w=g.w,h=g.h;
        fd_light_t *v=views+player;
        const lighting_t s=room[player];
        const unsigned fx=tint(tone[player]);
        const int damage=fd_pads>1?players[player].damagecount:0,pickup=fd_pads>1?players[player].bonuscount:0;
        if(v->width!=w || v->height!=h)for(int i=0;i<w;i++){
            const int x=(i*2+1-w)*(w==16?2:1);
            v->across[i]=x*x;
        }
        v->out=PhysicalAddr(g.image);
        v->width=w;v->height=h;
        v->glow_from=fd_glow_from;v->glow_gain=fd_glow_gain;
        for(int c=0;c<3;c++)v->veil[c]=fd_veil>>(24-8*c)&255;
        v->veil[3]=fd_veil<<8;
        v->cuts=v->spots=0;
#ifndef FD_DISABLE_EMISSION
        uint8_t (*const stop)[COLS]=cuts+player*VIEW_ROWS;
        if(stop_glow(player,w,h,stop))v->cuts=PhysicalAddr(stop);
#endif
        fd_spot_row *const shot=spots+player*VIEW_ROWS;
        if(light_walls(player,w,h,g.lines,shot))v->spots=PhysicalAddr(shot);
        v->exposure=s.exposure;v->strength=flash[player];
        v->damage=damage>48?48:damage;v->pickup=pickup>24?24:pickup;
        v->flash[0]=channel(fx,16);v->flash[1]=channel(fx,8);v->flash[2]=channel(fx,0);
        memcpy(v->depth,wall[player],COLS);
        for(int j=0;j<h;j++){
            const int y=(j*2+1-h)*(h==ROWS?3:5);
            int t=128+y*5;
            t=t<0?0:t>256?256:t;
            v->line[j]=(fd_light_line){
                mix8(channel(s.top,16),channel(s.base,16),t),
                mix8(channel(s.top,8),channel(s.base,8),t),
                mix8(channel(s.top,0),channel(s.base,0),t),
                2*(40-abs(y)),1764-y*y,y*y,
                PhysicalAddr((byte*)picture->buffer+(g.y+j*g.lines/h)*LIGHT_STRIDE+g.x*2)};
        }
        fd_writeback(v,offsetof(fd_light_t,line)+h*sizeof(fd_light_line));
        rspq_write(overlay,0,0,PhysicalAddr(v));
    }
#ifdef FD_CHECK_LIGHT
    check_light(picture);
#endif
}
// Blend it over the picture, and the halos after it.
void fd_fx(void) {
    if(!fd_bloom)return;
    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_mode_combiner(RDPQ_COMBINER_TEX);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_alphacompare(5);
    // The light is computed with 8 bits and stored with 5. An ordered pattern
    // turns the steps between two shades into a smooth gradient. The video
    // output expects this particular one and averages it away again.
    //
    // The picture below has the same pattern already. Two of them would add up, so
    // this one is a line lower: there it is the opposite. The RDP goes by the lines of
    // its image, which begins a line above the picture for this.
    rdpq_mode_dithering(DITHER_SQUARE_NONE);
    const surface_t *const to=rdpq_get_attached();
    const surface_t higher=surface_make((byte*)to->buffer-to->stride,FMT_RGBA16,to->width,to->height+1,to->stride);
    rdpq_set_color_image(&higher);
    for(int player=0;player<fd_pads;player++){
        if(!fd_fresh(player))continue;
        const fd_grid g=grid(player);
        surface_t light=surface_make(g.image,FMT_RGBA32,g.w,g.h,g.w*4);
        rdpq_tex_upload(TILE0,&light,NULL);
        rdpq_texture_rectangle_scaled(TILE0,g.x,g.y+1,g.x+g.w*10,g.y+1+g.lines,
            -0.45f,-0.46f,g.w-0.45f,g.h-0.46f);
    }
    // Halos cover each other, so every second one has the pattern of the light.
    int ready=0;
    for(int odd=0;odd<2;odd++)for(int i=0;i<fd_pads;i++){
        if(!i)rdpq_set_color_image(odd?&higher:to);
        if(!fd_fresh(i))continue;
        const fd_grid g=grid(i);
        ready=fd_halo_draw(i,odd,g.x,g.y+odd,g.w*10,g.lines,ready);
    }
    rdpq_set_color_image(to);
    rdpq_mode_pop();
}
