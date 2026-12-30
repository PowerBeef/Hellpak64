// SPDX-License-Identifier: GPL-2.0-or-later
// Walls, grates and the sky, drawn by the RDP straight into the output. The CPU
// decides what shows and which pages of texture that takes. The RSP turns it into
// triangles, see rsp_walls.S. A piece goes as far as a page does and has at most two
// of them. Sprites follow in fdsprite.c.
//
// Walls arrive front to back and Doom's column clipping stays exact, in whole
// lines. An edge of a wall with open space next to it may cover more than it
// should, since whatever fills that space comes later and is exact again. Only
// the sky is there first, so edges in front of it are at most a line off.
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define FD_RENDER_FAST 1
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "r_sky.h"
#include "v_video.h"
#include "i_system.h"
#include "i_sound.h"
#include "fdpixels.h"
#include "fdcache.h"
#include "fdfloor.h"
#include "fdindex.h"
#include "fdview.h"
#include "fdpool.h"
#include "fdstream.h"
#include "fdwall_layout.h"
#include "fdsprite.h"
#include "fdlayout.h"
#include "fdfx.h"
#include <rdk.h>

extern int *texturewidthmask;
#include "fdemission.h"
#include "fdtone.h"
#ifndef FD_DISABLE_EMISSION
enum { EMIT_LEVELS=8 };
static byte emit_tex[1024];
fd_emit_mask fd_emit_view[4];
fd_emit_mask *fd_emit_current;
unsigned fd_rdp_emit_pixels,fd_rdp_glow_cuts;
// Column x of the view is lit from line y0 to y1.
static void __attribute__((noinline)) mark_emitter(int x,int y0,int y1){
    FD_COUNT(fd_rdp_emit_pixels+=(y1-y0+1)<<detailshift);
    const int wide=10>>detailshift;
    if(x%wide!=wide>>1)return;       // the middle of a cell of the light
    const int rows=viewheight==FD_VIEW_LINES?FD_LIGHT_ROWS_ALONE:FD_LIGHT_ROWS;
    for(int j=0;j<rows;j++){
        const int middle=(2*j+1)*viewheight/(2*rows);
        if(middle<y0 || middle>y1)continue;
        fd_emit_current->row[j+1]|=1u<<x/wide;
        fd_emit_current->live=1;
    }
}
#else
enum { EMIT_LEVELS=0 };
#endif

// ---- Texture pages -------------------------------------------------------
// A page fills the half of texture memory that a 256-color palette leaves:
// 16 columns at full size, 64 at half size or 256 at quarter size, always 128
// texels high in the original. All come from walls.fdw. A texture that shows as
// a grate has pages of its own, with holes. It goes by the number of the
// texture plus GRATE.
enum { PAGES=128, WAYS=4, EMITTED=FD_LUT_GLOWS, LUT_COUNT=EMITTED+EMIT_LEVELS, GRATE=4096 };
typedef struct { unsigned key,frame; } page_t;
static page_t pages[PAGES];
static uint8_t data[PAGES][16][128] __attribute__((aligned(64)));
static uint16_t lut[LUT_COUNT][256] __attribute__((aligned(64)));
static unsigned frame,ready,recent;
// Pages that an unfinished view shows must stay: those from frame oldest on.
static unsigned oldest,started[2],unfinished;
static uint64_t loading;             // the latest page still on its way
// The three other colors of a player, in place of the greens
static uint16_t dress[2][3][16] __attribute__((aligned(16)));

// ---- Commands ------------------------------------------------------------
// Groups go to the RDP while the BSP walk is still finding more walls. From
// fd_wall_begin until fd_wall_join, the RDP reads them.
// Behind the end there is room for whatever comes before the next look at it.
enum { WORDS=12288, PIECE=FD_PIECE, GROUP=FD_GROUP, SPARE=(GROUP*SHEET_BYTES+4*GROUP*2*RANGE_BYTES)/4+32 };
static uint32_t stream[WORDS] __attribute__((aligned(64),section("fd_stream_bss,\"aw\",@nobits#")));
fd_stream_t fd_stream;
#define batch fd_stream
#define view_x batch.left            // place of the current view on the output
#define view_y batch.top
int fd_place_left,fd_place_top;        // and of the next one
static unsigned count,attached;
unsigned fd_rdp_pieces,fd_rdp_commands,fd_rdp_uploads,fd_rdp_page_loads;
static void fd_wall_send(void);
static void offer(void);
DEFINE_RSP_UCODE(rsp_walls);
enum { CMD_WALLS=0, CMD_PLACES=1, CMD_COPY=2 };
static uint32_t overlay;
void fd_wall_init(void)
{
    overlay=rspq_overlay_register(&rsp_walls);
    rspq_write(overlay,CMD_PLACES,0,PhysicalAddr(data),PhysicalAddr(lut));
}
#ifdef FD_SWEEP
// For the view sweep (fdsweep.inc): time spent on texture pages, pages loaded,
// waits for a free page and for room in the stream, then the most of each pool
unsigned fd_sweep[16];
#define SWEEP(x) x
#else
#define SWEEP(x)
#endif

static uint32_t *scissor(uint32_t *p,int x,int y,int w,int h)
{
    p[0]=0xed000000u|x<<14|y<<2;p[1]=(x+w)<<14|(y+h)<<2;
    return p+2;
}
// Tiles 0, 3 and 4 show a page at each size. S runs along a column and
// repeats, T stops at the first and last column of the page.
static void set_tiles(void)
{
    static const uint32_t tiles[]={
        0xe7000000,0, 0xe8000000,0,                         // SYNC_PIPE, SYNC_TILE
        0xf5000000|FMT_CI8<<19|16<<9, 1<<19|4<<14|7<<4,
        0xf2000000, 127<<14|15<<2,
        0xf5000000|FMT_CI8<<19|8<<9, 3<<24|1<<19|5<<14|1<<10|6<<4|1,
        0xf2000000, 3<<24|63<<14|31<<2,
        0xf5000000|FMT_CI8<<19|4<<9, 4<<24|1<<19|6<<14|2<<10|5<<4|2,
        0xf2000000, 4<<24|31<<14|63<<2,
        0xf5000000|FMT_RGBA16<<19, 1<<24,                   // loads a page
        0xf5000000|FMT_I4<<19|33<<9|256, 2<<24,             // loads a palette
        0xf5000000|FMT_I4<<19|33<<9|(256+FD_GREEN), 6<<24,  // and a part of one
        0xf9000000,FD_LEAST_ALPHA,                          // SET_BLEND_COLOR
        0xfb000000,FD_GLOW_ALPHA,                           // SET_ENV_COLOR
    };
    memcpy(batch.p,tiles,sizeof tiles);
    batch.mode=-1;
    batch.p=fd_stream_mode(batch.p+sizeof tiles/4,FD_MODE_WALLS);
    // A steep edge of a grate can pass the edge of the view.
    batch.p=scissor(batch.p,view_x,view_y,scaledviewwidth,viewheight);
    _Static_assert(sizeof tiles%16==8,"commands come in fours of words");
    batch.page=NULL;batch.light=~0u;
    batch.records=0;batch.fresh=1;
}
// Start again at the beginning. The RDP must have finished with this view.
static void batch_reset(void)
{
    batch.base=batch.p=stream+fd_bank*(WORDS/2);
    batch.end=batch.base+WORDS/fd_banks-SPARE;
    _Static_assert(SPARE>=GROUP*PIECE+4,"room for a group of commands");
    set_tiles();
}
void fd_wall_reset(void)
{
#ifndef FD_DISABLE_EMISSION
    // Resolve names after texture initialization on each campaign mount.
    static char names[][9]={"SFALL1","SFALL2","SFALL3","SFALL4","FIREBLU1","FIREBLU2"};
    memset(emit_tex,0,sizeof emit_tex);
    memset(fd_emit_view,0,sizeof fd_emit_view);
    fd_emit_current=NULL;
    for(unsigned i=0;i<sizeof names/sizeof names[0];i++){
        unsigned tex=R_CheckTextureNumForName(names[i]);
        if(tex<sizeof emit_tex)emit_tex[tex]=1;
    }
#endif
    fd_walls_open();
    fd_floor_reset();
    fd_sprite_reset();
    for(int i=0;i<PAGES;i++)pages[i]=(page_t){~0u,0};
    frame=oldest=1;count=ready=attached=recent=unfinished=0;loading=0;
}
// Each page can be in two sets of four places.
// -1 if there is none and the caller cannot wait.
static int __attribute__((noinline)) find(int tex,int level,unsigned column,unsigned key,int wait)
{
    const unsigned h=key*2654435769u;
    const unsigned set[2]={(h>>27)*WAYS,(h>>22&(PAGES/WAYS-1))*WAYS};
    int slot;
    for(;;){
        slot=-1;
        for(int k=0;k<2;k++)for(unsigned i=set[k];i<set[k]+WAYS;i++){
            const page_t *p=pages+i;
            if(p->key==key){slot=i;goto found;}
            if(p->frame<oldest && (slot<0 || p->frame<pages[slot].frame))slot=i;
        }
        if(slot>=0)break;
        if(!wait)return -1;
        // This view shows every page of both sets. Let the RDP finish them.
        SWEEP(fd_sweep[2]++;)
        fd_wall_send();
        rspq_wait();
        batch.fresh=1;
        oldest=started[fd_bank]=++frame;
    }
    SWEEP(const unsigned t=TICKS_READ();)
    pages[slot].key=key;
    data_cache_hit_invalidate(data[slot],sizeof data[slot]);
    loading=dma_read_async(data[slot],fd_walls_page(tex&(GRATE-1),level,column,tex&GRATE),sizeof data[slot]);
    fd_rdp_page_loads++;
    SWEEP(fd_sweep[0]+=TICKS_READ()-t;fd_sweep[1]++;)
found:
    pages[slot].frame=frame;
    return recent=slot;
}

// ---- Geometry ------------------------------------------------------------

#define up fd_up
#define down fd_down
// Texture places can leave the range where a wall is nearly edge-on. The CPU
// traps on a conversion that overflows.
static inline float in_range(float f)
{
    if(f>2147483392.f)f=2147483392.f;
    if(f<-2147483392.f)f=-2147483392.f;
    return f;
}
// To the nearest whole number. Steps add up over a view.
#ifdef __mips__
static inline int nearest(float f){int i;__asm__("cvt.w.s %0,%0\n\tmfc1 %1,%0":"+f"(f),"=r"(i));return i;}
#else
static inline int nearest(float f){return (int)lrintf(f);}
#endif
// What goes to the RSP: a sheet, then ranges of it. See fdwall_layout.h.
typedef struct { int top,topstep,bottom,bottomstep; } wall_edges;
typedef struct { wall_edges edge;int mid,tex,mask,glow; } fd_tier;       // see fd_wall_tier
typedef struct {
    int w,t,tone;
    uint8_t level,power,light,back;
    int dw,dt,dtone;
    uint16_t x,unused;
    wall_edges edge[2];
    int mid[2],unused2[2];
} fd_wall_sheet;
_Static_assert(sizeof(fd_wall_sheet)==SHEET_BYTES && offsetof(fd_wall_sheet,level)==SHEET_LEVEL && offsetof(fd_wall_sheet,dw)==SHEET_STEPS &&
               offsetof(fd_wall_sheet,x)==SHEET_X && offsetof(fd_wall_sheet,edge)==SHEET_EDGES && offsetof(fd_wall_sheet,mid)==SHEET_MIDS && PAGES==128,"layout of rsp_walls.S");
// A sheet in the group and the pages along it. They are counted from the one at its
// first pixel and found when a range needs them.
enum { SHEET_PAGES=64 };
typedef struct {
    const fd_wall_sheet *head;
    float w,dw,u,du,span;            // as in fd_line, but at the first pixel
    int start,stop;                  // its first pixel, and the first one behind it
    int number,back,shift,most,count;
    int hint[2];                     // the page where the last range of each part ended
    uint16_t end[SHEET_PAGES];       // first pixel behind each page
} sheet;
static sheet whole,part;             // all of the current wall, or some of its columns
static const sheet *shown;           // the last one in the group
static fd_tier tiers[2];             // above and below an opening, or all of a wall
typedef struct { float w,dw,u,du; } wall_line;      // as at the start of fd_line
_Static_assert(offsetof(fd_line_t,du)==offsetof(wall_line,du),"start of fd_line");
// First and last line of the wall itself in column x, before clipping
static inline int first_row(const fd_tier *t,int x){return (t->edge.top+(x-fd_line.first)*t->edge.topstep+4095)>>12;}
static inline int last_row(const fd_tier *t,int x){return (t->edge.bottom+(x-fd_line.first)*t->edge.bottomstep)>>12;}
// Records and commands do not mix. Send what there is of the other kind.
static void __attribute__((noinline)) change_kind(int records)
{
    if(batch.p!=batch.base){count++;fd_wall_send();}
    batch.records=records;
}
// Pixels x0 to x1-1 of a line. The brightness is base+gain*w. The functions from here
// to fd_wall_run are kept small and apart: together with the walk through the map they
// just fit into the instruction cache.
static void __attribute__((noinline)) prepare(sheet *s,const wall_line *l,const fd_tier *t,int x0,int x1,int level,float base,float gain,int light)
{
    static const struct { float span,part; } sizes[3]={{16,1/16.f},{64,1/64.f},{256,1/256.f}};
    if(count>=GROUP)offer();
    if(!batch.records)change_kind(1);
    fd_wall_sheet *const o=(fd_wall_sheet*)batch.p;
    const float dw=l->dw,du=l->du,w=l->w+x0*dw,u=l->u+x0*du,last=w+(x1-1-x0)*dw;
    const int shift=4+2*level,back=du*w<u*dw,number=down(u/w*sizes[level].part);
    FD_CLAIM(o);FD_CLAIM((byte*)o+16);FD_CLAIM((byte*)o+32);FD_CLAIM((byte*)o+64);
    batch.p+=SHEET_BYTES/4;shown=s;
    s->head=o;s->w=w;s->dw=dw;s->u=u;s->du=du;s->span=sizes[level].span;
    s->start=x0;s->stop=x1;s->number=number;s->back=back;s->shift=shift;s->most=SHEET_PAGES>>2*level;
    s->count=s->hint[0]=s->hint[1]=0;
    // W is multiplied with a power of two and with half of 1.2, up to 2^30 at the
    // larger end. One line down the texture then is a power of two as well.
    union { float f; unsigned i; } k={w>last?w:last};
    const unsigned size=k.i>>23;
    k.i=(283-size)<<23;
    k.f*=FD_TALL/2;
    const float kt=k.f*(1/1024.f),origin=(int)((unsigned)number<<shift);
    o->w=(int)(k.f*w);o->t=nearest(in_range(kt*(u-origin*w)));o->tone=(int)(base+gain*w);
    // A single pixel has no use for steps, and large ones overflow. But it can be the
    // second one of its column.
    const int pair=fd_line.pair;
    if(x1-x0>1){o->x=x0;o->dw=nearest(k.f*dw);o->dt=nearest(in_range(kt*(du-origin*dw)));o->dtone=(int)(gain*dw);}
    else{o->x=x0&~pair;o->dw=o->dt=o->dtone=0;}
    o->level=level;o->power=145-size;o->light=light;o->back=back;
    const int place=(x0>>pair)-fd_line.first,twice=1-pair;     // steps for two pixels
    // A part that does not show keeps what was there. The RSP never looks at it.
    for(int i=0;i<2;i++)if(fd_line.tiers>>i&1){
        if(i)FD_CLAIM((byte*)o+48);
        o->edge[i].top=t[i].edge.top+place*t[i].edge.topstep;o->edge[i].topstep=t[i].edge.topstep<<twice;
        o->edge[i].bottom=t[i].edge.bottom+place*t[i].edge.bottomstep;o->edge[i].bottomstep=t[i].edge.bottomstep<<twice;
        o->mid[i]=t[i].mid;
    }
}
// Where does the next page of a sheet end?
static void __attribute__((noinline)) extend(sheet *s)
{
    const int n=s->count++,back=s->back,x0=s->start,number=s->number+(back?-n:n);
    const float limit=(number+!back)*s->span,at=s->u-limit*s->w,change=s->du-limit*s->dw,behind=at+change*(s->stop-1-x0);
    int end=s->stop;
    if(back?behind<0:behind>=0){
        // One pixel can skip a page where a wall is nearly edge-on. The first pixel
        // is always in the first page.
        const int least=n?s->end[n-1]:x0+1;
        end=x0+(back?down(at/-change)+1:up(-at/change));
        if(end>s->stop)end=s->stop;
        if(end<least)end=least;
    }
    s->end[n]=end;
}
// The group went before a sheet had all of its ranges. Repeat it in the next one.
static void __attribute__((noinline)) repeat_sheet(sheet *s)
{
    if(!batch.records)change_kind(1);
    uint64_t *to=(uint64_t*)batch.p;
    const uint64_t *from=(const uint64_t*)s->head;
    s->head=(const fd_wall_sheet*)to;
    for(int i=0;i<SHEET_BYTES/16;i++,to+=2,from+=2){FD_CLAIM(to);to[0]=from[0];to[1]=from[1];}
    batch.p+=SHEET_BYTES/4;
    shown=s;
}
// Pixels x0 to x1-1 of a range. The result is the first pixel that is left when the
// sheet has no more pages.
static int __attribute__((noinline)) stretch(sheet *s,const fd_tier *t,const fd_run *r,int x0,int x1)
{
    const int lower=t-tiers==1;
    int k=s->hint[lower];
    unsigned edges=0xff00,flags=lower?WALL_LOWER:0,rows=0;       // highest and lowest
    if(r->above>=0){flags|=WALL_CUT_TOP;rows=r->above<<8;}
    else if(r->above==FD_SKY)flags|=WALL_EXACT_TOP;
    else if(r->above==FD_OPEN)edges=r->highest<<8;
    if(r->below>=0){flags|=WALL_CUT_BOTTOM;rows|=r->below;}
    else if(r->below==FD_SKY)flags|=WALL_EXACT_BOTTOM;
    else if(r->below==FD_OPEN)edges|=r->lowest+1;
    do {
        // Which page is it?
        for(;;k++){
            if(k==s->count){
                if(k==s->most){s->hint[lower]=0;return x0;}
                extend(s);
            }
            if(s->end[k]>x0)break;
        }
        const int first=k;
        int x=x0,n=0;
        uint16_t page[RANGE_MOST_PAGES];
        for(;;){
            const unsigned number=s->back?s->number-k:s->number+k,key=t->tex<<12|(s->shift-4)<<9|(number&t->mask>>s->shift);
            int slot=recent;
            if(__builtin_expect(pages[slot].key!=key,0)){
                slot=find(t->tex,(s->shift-4)>>1,(number<<s->shift)&t->mask,key,!n);
                if(slot<0)break;
            }
            pages[slot].frame=frame;
            x=s->end[k];
            if(x>x1)x=x1;
            page[n++]=slot<<9|x;
            if(__builtin_expect(x==x1,1) || n==RANGE_MOST_PAGES)break;
            if(++k==s->count){
                if(k==s->most)break;
                extend(s);
            }
            if(s->end[k]<=x)break;                          // skips a page
        }
        if(__builtin_expect(shown!=s,0))repeat_sheet(s);
        uint32_t *const p=batch.p;
        FD_CLAIM(p);
        p[0]=(0x8000u|(n-1)<<12|x0)<<16|rows;
        p[1]=edges<<16|flags<<8|first;
        p[2]=page[0]<<16|page[1];p[3]=page[2]<<16|page[3];
        batch.p=p+RANGE_BYTES/4;
        if(__builtin_expect(n>4,0)){
            FD_CLAIM(p+4);
            for(int i=0;i<4;i+=2)p[4+i/2]=page[4+i]<<16|page[5+i];
            p[6]=p[7]=0;
            batch.p=p+RANGE_BYTES/2;
        }
        fd_rdp_pieces++;
        if(++count>=4*GROUP)offer();
        x0=x;
    }while(__builtin_expect(x0<x1,0));
    s->hint[lower]=k;
    return x0;
}
// One of the two parts of a wall: its texture, the texel at the height of the eye
// and its edges. Heights are over the eye.
void fd_wall_tier(int lower,int tex,fixed_t mid,fixed_t upper,fixed_t lowest,int top,int topstep,int bottom,int bottomstep)
{
    fd_tier *const t=tiers+lower;
    fd_line.tiers|=1<<lower;
    // The texture repeats after 128 texels, and the RDP knows 1,024 to either
    // side. Count from the repetition at the upper edge. Walls higher than
    // 880 units use both sides, and the few beyond 1,900 start at the eye.
    const int height=(upper-lowest)>>FRACBITS;
    int from=((mid-upper)>>FRACBITS)&~127;
    if(height>880)from=height>1900?mid>>FRACBITS&~127:from+1024;
    t->mid=mid-(from<<FRACBITS)+FRACUNIT/64;                // 1/64 against rounding
    t->tex=tex;t->mask=texturewidthmask[tex];
    t->edge=(wall_edges){top,topstep,bottom,bottomstep};
#ifndef FD_DISABLE_EMISSION
    t->glow=(unsigned)tex<sizeof emit_tex && emit_tex[tex] && fd_emit_current && !fd_view_inverse;
#endif
}
#ifndef FD_DISABLE_EMISSION
static void __attribute__((noinline)) glow(const fd_tier *t,int x0,int x1,int above,int below)
{
    for(int x=x0;x<x1;x++){
        const int y0=above>=0?above:first_row(t,x),y1=below>=0?below:last_row(t,x);
        if(y0<=y1)mark_emitter(x,y0,y1);
    }
}
#endif
// Scales compare as whole numbers, which is quicker. Those below zero are smaller
// than all others that way, too.
static inline int as_int(float f){union { float f; int i; } u={f};return u.i;}
// Texels per pixel are change / w^2 along the wall and 1 / w upright. Half size
// begins at 1.5 texels upright or 3 along, quarter size at twice as many. So the
// limit of w^2 is change / 3, but at least 4 / 9.
static inline __attribute__((always_inline)) int size_at(float w)
{
    const int i=as_int(w*w),far=fd_line.far.i;
    return ((i<far)|(i<0x3ee38e39))+((i<far-0x00800000)|(i<0x3de38e39));
}
static inline __attribute__((always_inline)) int part_at(const fd_tone *l,float w)
{
    const int i=as_int(w);
    return (i>=as_int(l->bound[0]))+(i>=as_int(l->bound[1]))+(i>=as_int(l->over));
}
// Pixels of a wall that share a sheet with others, from x on: until the light or
// the size of the texture changes.
static void __attribute__((noinline)) prepare_part(int x,int light,int fresh)
{
    const fd_tone *const l=fd_wall_tone;
    const float w=fd_line.w+x*fd_line.dw,far=sqrtf(fd_line.far.f),half=far*.70710678f;
    const float bounds[5]={far>2/3.f?far:2/3.f,half>1/3.f?half:1/3.f,l->bound[0],l->bound[1],l->over};
    float low=-1e30f,high=1e30f;
    for(int i=0;i<5;i++){
        if(bounds[i]<=w){if(bounds[i]>low)low=bounds[i];}
        else if(bounds[i]<high)high=bounds[i];
    }
    const int more=fd_line.pair;
    int from=fd_line.first<<more,to=fd_line.last+1<<more;
    const float at=fd_line.w+from*fd_line.dw,end=fd_line.w+(to-1)*fd_line.dw,change=fd_line.dw,back=change==0?0:1/change;
    const int start=from;
    if(change>0){
        if(at<low)from=start+up((low-at)*back);
        if(end>=high)to=start+up((high-at)*back);
    }else{
        if(at>=high)from=start+down((high-at)*back)+1;
        if(end<low)to=start+down((low-at)*back)+1;
    }
    // Whole columns, and x is in one of them
    const int pair=(x|more)+1;
    from=(from+more)&~more;to&=~more;
    if(from>x || fresh)from=x;
    const int k=part_at(l,w);
    if(to>=pair && !(from&more)){prepare(&part,(const wall_line*)&fd_line,tiers,from,to,size_at(w),l->base[k],l->gain[k],light);return;}
    // The change comes within this column. Each pixel has its own light.
    const float next=w+change;
    const int m=part_at(l,next);
    prepare(&part,(const wall_line*)&fd_line,tiers,x,pair,size_at(w),l->base[k]+l->gain[k]*w,0,light);
    if(pair-x>1){
        // It is still in the group.
        fd_wall_sheet *const o=(fd_wall_sheet*)part.head;
        o->dtone=(int)(l->base[m]+l->gain[m]*next)-o->tone;
    }
}
// Next to the eye the scale of the lines no longer follows the line, so each column
// stands alone.
static void __attribute__((noinline)) run_close(const fd_tier *t,const fd_run *r,int light)
{
    for(int x=r->from;x<=r->to;x++){
        const int y0=r->above>=0?r->above:first_row(t,x),y1=r->below>=0?r->below:last_row(t,x);
        if(y0>y1)continue;
        const float w=(fd_line.scale+(x-fd_line.first)*fd_line.step)*(1/65536.f);
        const int from=x<<fd_line.pair,to=x+1<<fd_line.pair;
        const float a=(fd_line_column(from)+1/64.f)*w,b=(fd_line_column(from+1)+1/64.f)*w;
        const wall_line line={w,0,a-from*(b-a),b-a};
        const fd_run alone={x,x,y0,y1};
        const int k=part_at(fd_wall_tone,w);
        for(int i=from;i<to;){
            prepare(&part,&line,tiers,i,to,size_at(w),fd_wall_tone->base[k]+fd_wall_tone->gain[k]*w,0,light);
            i=stretch(&part,t,&alone,i,to);
        }
    }
    part.stop=0;
}
#ifndef FD_DISABLE_EMISSION
// A wall that shines has palettes for every fourth of Doom's levels.
static int step_at(float w)
{
    const int k=part_at(fd_wall_tone,w),tone=(int)(fd_wall_tone->base[k]+fd_wall_tone->gain[k]*w)>>16;
    int n=0;
    while(n<EMIT_LEVELS-1 && tone<=fd_tone_level[4*n+4])n++;
    return n;
}
static void __attribute__((noinline)) run_glow(const fd_tier *t,const fd_run *r)
{
    glow(t,r->from,r->to+1,r->above,r->below);
    if(fd_line.limited){run_close(t,r,EMITTED+step_at(fd_line.scale*(1/65536.f)));return;}
    const int pair=fd_line.pair;
    for(int x=r->from<<pair,to=r->to+1<<pair;x<to;){
        const float w=fd_line.w+x*fd_line.dw;
        const int step=step_at(w),size=size_at(w);
        int end=(x|pair)+1;
        for(;!(x&pair) && end<to;end+=1<<pair){
            const float v=fd_line.w+end*fd_line.dw;
            if(step_at(v)!=step || size_at(v)!=size)break;
        }
        while(x<end){
            prepare(&part,(const wall_line*)&fd_line,tiers,x,end,size,255*65536.f,0,EMITTED+step);
            x=stretch(&part,t,r,x,end);
        }
    }
    part.stop=0;
}
#endif
static void __attribute__((noinline)) run_parts(const fd_tier *t,const fd_run *r,int x)
{
#ifndef FD_DISABLE_EMISSION
    if(t->glow){run_glow(t,r);return;}
#endif
    if(fd_line.limited){run_close(t,r,fd_line.light);return;}
    const int to=r->to+1<<fd_line.pair;
    if(x<part.start || x>=part.stop)prepare_part(x,fd_line.light,0);
    for(;;){
        const int left=stretch(&part,t,r,x,to<part.stop?to:part.stop);
        if(left>=to)return;
        // Either the next part, or this one has shown all of its pages.
        prepare_part(left,fd_line.light,left<part.stop);
        x=left;
    }
}
// The first range of a wall
static void __attribute__((noinline)) begin(void)
{
    if(!fd_line.placed)fd_line_place();
    const fd_tone *const l=fd_wall_tone;
    const int from=fd_line.first<<fd_line.pair,to=fd_line.last+1<<fd_line.pair;
    const float w=fd_line.w+from*fd_line.dw,last=fd_line.w+(to-1)*fd_line.dw;
    const int size=size_at(w),k=part_at(l,w);
    fd_line.begun=1;
    fd_line.parted=fd_line.limited|(size^size_at(last))|(k^part_at(l,last));
    if(fd_line.parted)part.stop=0;
    else prepare(&whole,(const wall_line*)&fd_line,tiers,from,to,size,l->base[k],l->gain[k],fd_line.light);
}
// Columns of the current wall. See fd_run.
void fd_wall_run(int lower,const fd_run *r)
{
    const fd_tier *const t=tiers+lower;
    if(!fd_line.begun)begin();
    int x=r->from<<fd_line.pair;
    if(__builtin_expect(!(fd_line.parted|t->glow),1)){
        const int to=r->to+1<<fd_line.pair;
        x=stretch(&whole,t,r,x,to);
        if(__builtin_expect(x>=to,1))return;
        part.stop=0;
    }
    run_parts(t,r,x);
}
// ---- Grates ---------------------------------------------------------------
// A grate hangs in an opening, so its texture ends where it ends and what is
// nearer has left lines to spare in every column. Columns whose edges are of
// the same kind go together. An edge that others cut at the same place, give
// or take a line, is the grate's own. Only the edge of the view stays exact.
void fd_wall_grate(const drawseg_t *ds,int x1,int x2,int tex,fixed_t mid)
{
    const float w=fd_line.w+(ds->x1<<fd_line.pair)*fd_line.dw,end=fd_line.w+((ds->x2+1<<fd_line.pair)-1)*fd_line.dw;
    fd_line.limited=w>64.f || end>64.f || w<1/256.f || end<1/256.f;
    fd_line.first=x1;fd_line.last=x2;
    fd_line.scale=ds->scale1+(x1-ds->x1)*ds->scalestep;
    fd_line.step=ds->scalestep;
    fd_line.begun=fd_line.tiers=0;fd_line.light=FD_LUT_SPRITES+fd_view_inverse;
    const fixed_t height=textureheight[tex]<128*FRACUNIT?textureheight[tex]:128*FRACUNIT;
    const float rows=fd_line.scale*(FD_TALL/65536.f/16),step=fd_line.step*(FD_TALL/65536.f/16);
    // So that the lines fit 20.12, as in R_StoreWallRange
    const float far=FD_MOST_HEIGHT*65536.f,a=mid>far?far:mid<-far?-far:mid,b=mid-height<-far?-far:mid-height;
    fd_wall_tier(0,tex,mid,mid,mid-height,(centery<<12)-(int)(rows*a),-(int)(step*a),
                 (centery<<12)-(int)(rows*b),-(int)(step*b));
    tiers[0].tex|=GRATE;tiers[0].glow=0;
    if(batch.mode!=FD_MODE_GRATES){
        fd_stream_room(PIECE+8);
        batch.p=fd_stream_mode(batch.p,FD_MODE_GRATES);
    }
    fd_run run={.to=-1};
    for(int x=x1;x<=x2;x++){
        short *const column=ds->maskedtexturecol+x-ds->x1;
        if(*column==MAXSHORT)continue;
        *column=MAXSHORT;
        const int top=ds->sprtopclip[x-ds->x1]+1,bottom=ds->sprbottomclip[x-ds->x1]-1;
        const int first=first_row(tiers,x),last=last_row(tiers,x);
        if(top>bottom || top>last || bottom<first)continue;
        const int above=(top?top>first+1:first<=0)?top:FD_SKY;
        const int below=(bottom<viewheight-1?bottom<last-1:last>=bottom)?bottom:FD_SKY;
        if(run.to!=x-1 || above!=run.above || below!=run.below){
            if(run.to>=0)fd_wall_run(0,&run);
            run=(fd_run){x,x,above,below,0,0};
        }else run.to=x;
    }
    if(run.to>=0)fd_wall_run(0,&run);
}
// ---- Sky -------------------------------------------------------------------
// The sky wraps around the eye, so its columns follow the angle of a pixel. A
// piece goes straight from its first angle to its last one, which leaves its
// middle less than a pixel off. It covers one page, or half of a wider one.
// The pieces are the same for everything that a view draws of its sky.
enum { SKY_PIECES=20, SKY_TEXELS=ANGLETOSKYSHIFT };
static struct { int from,to; float u,du; unsigned column; } sky[SKY_PIECES];
static int sky_count,sky_level;      // no pieces yet at the start of a view
static fd_tier sky_tier[2];
static float sky_scale;
static void __attribute__((noinline)) sky_setup(void)
{
    const int scale=pspriteiscale>>detailshift;        // texels per row, 16.16
    const int level=(scale>FRACUNIT*3/2)+(scale>FRACUNIT*3),shift=SKY_TEXELS+4+2*level;
    const int half=shift-(level>0),stop=scaledviewwidth;
    sky_tier[0]=(fd_tier){.mid=skytexturemid+FRACUNIT/64,.tex=skytexture,.mask=texturewidthmask[skytexture]};
    sky_level=level;sky_scale=65536.f/scale;
    const float unit=sky_scale*(1.f/(1<<SKY_TEXELS));
#define SKY_ANGLE(x) (viewangle+xtoviewangle[x])
    angle_t angle=SKY_ANGLE(0);
    int n=0;
    for(int x=0;x<stop && n<SKY_PIECES;n++){
        // From left to right the angle falls.
        const unsigned number=angle>>shift;
        angle_t last=angle,next=angle;
        int end=x+1;
        for(;end<stop;end++){
            next=SKY_ANGLE(end);
            if(next>>half!=angle>>half)break;
            last=next;
        }
        sky[n]=(typeof(*sky)){x,end,(angle-(number<<shift))*unit,
            end-x>1?-(float)(int)(angle-last)*unit/(end-x-1):0,(number<<(4+2*level))&sky_tier[0].mask};
        x=end;angle=next;
    }
    sky_count=n;
}
// Lines y0 to y1 of the sky in columns x0 to x1.
void fd_wall_sky(int x0,int x1,int y0,int y1)
{
    if(!sky_count)sky_setup();
    fd_line.tiers=1;
    const fd_run run={.above=y0,.below=y1};
    const int from=x0<<fd_line.pair,to=x1+1<<fd_line.pair;
    part.stop=0;
    for(int i=0;i<sky_count && sky[i].from<to;i++){
        if(sky[i].to<=from)continue;
        const int a=sky[i].from<from?from:sky[i].from,b=sky[i].to>to?to:sky[i].to;
        const wall_line line={sky_scale,0,sky[i].u+sky[i].column*sky_scale-sky[i].from*sky[i].du,sky[i].du};
        for(int x=a;x<b;){
            prepare(&part,&line,sky_tier,x,b,sky_level,255*65536.f,0,FD_LUT_WALLS);
            x=stretch(&part,sky_tier,&run,x,b);
        }
    }
}

// ---- One view --------------------------------------------------------------
// The DP interrupt releases the stream. Do not recycle it until then.
static volatile unsigned pending[2];
unsigned fd_rdp_batches,fd_rdp_waits;
static void wall_done(void *bank){pending[(int)bank]=0;}
void fd_canvas_place(int left,int top){fd_place_left=left;fd_place_top=top;}
void fd_wall_begin(void)
{
    view_x=fd_place_left;view_y=fd_place_top;
    fd_line.pair=detailshift;
    started[fd_bank]=++frame;
    unfinished|=1<<fd_bank;
    sky_count=0;
    oldest=unfinished==3?started[fd_bank^1]:frame;
    batch_reset();
}
void fd_canvas_attach(void)
{
    if(attached)return;
    attached=1;
    rdpq_attach(fd_target,NULL);
}
// The palettes. A spectre has four of its own, see fdsprite.c.
void fd_wall_colors(void){ready=0;}
static void __attribute__((noinline)) make_palettes(void)
{
    for(int l=0;l<2;l++){
        const byte *map=colormaps+(l?NUMCOLORMAPS*256:0);
        for(int i=0;i<256;i++){
            const uint16_t c=fd_colors[map[i]];
            lut[FD_LUT_SPRITES+l][i]=c;
            lut[FD_LUT_WALLS+l][i]=l?c:fd_glow_mark(i);
        }
        for(int c=0;c<3;c++)for(int i=0;i<16;i++)
            dress[l][c][i]=fd_colors[map[translationtables[c*256+FD_GREEN+i]]];
    }
    for(int l=0;l<FD_SHADES;l++)for(int i=0;i<256;i++)
        lut[FD_LUT_SHADES+l][i]=fd_shade(i,l)*0x0842u|1;
    _Static_assert(FD_LUT_HOT==FD_LUT_SHADES+FD_SHADES,"palettes");
    for(int i=0;i<256;i++){
        const int hot=fd_is_hot(i);
        lut[FD_LUT_HOT][i]=hot?fd_colors[i]:0;
        lut[FD_LUT_DIM][i]=hot?0:fd_colors[i];
    }
#ifndef FD_DISABLE_EMISSION
    for(int l=0;l<EMIT_LEVELS;l++)for(int i=0;i<256;i++)
        lut[EMITTED+l][i]=fd_glow_mark(fd_emit_texel(i,l,colormaps[l*4*256+i]));
#endif
    for(int l=0;l<LUT_COUNT;l++)lut[l][FD_HOLE]=0;
    fd_writeback(lut,sizeof lut);
    fd_writeback(dress,sizeof dress);
    ready=1;
}
#ifdef FD_CHECK_WALLS
#include "fdwall_check.inc"
#else
#define WALL_CHECK(p,n) ((void)0)
#endif
static void __attribute__((noinline)) fd_wall_send(void)
{
    if(!ready)make_palettes();
    if(!count)return;
    shown=NULL;
    SWEEP(const unsigned t=TICKS_READ();)
    if(loading){dma_wait_finished(loading);loading=0;}
    SWEEP(fd_sweep[0]+=TICKS_READ()-t;)
    fd_canvas_attach();
    uint32_t *p=batch.p;
    if(batch.records){
        const int bytes=(p-batch.base)*4;
        fd_writeback(batch.base,bytes);
        WALL_CHECK(batch.base,bytes);
        rspq_write(overlay,CMD_WALLS,!fd_line.pair<<17|batch.fresh<<16|bytes,PhysicalAddr(batch.base),view_x<<16|view_y,centery);
        batch.fresh=0;
        batch.page=NULL;batch.light=~0u;
    }else{
        FD_CLAIM(p);
        p[0]=0xe7000000u;p[1]=0;p[2]=p[3]=0;                // SYNC_PIPE, NOP
        p+=4;
        fd_writeback(batch.base,(p-batch.base)*4);
        rdpq_exec(batch.base,(p-batch.base)*4);
        batch.fresh=1;
    }
    rspq_flush();
    batch.base=batch.p=p;
    fd_rdp_commands+=count;
    count=0;
    // Is there room for another group? It takes hundreds of pieces to get here.
    if(p>batch.end){SWEEP(fd_sweep[3]++;)rspq_wait();batch_reset();}
}
// A group is full. While one of its textures is still on its way, it takes more
// pieces instead, as long as they find room.
static void offer(void)
{
    if(loading && batch.p<=batch.end && !dma_finished(loading))return;
    fd_wall_send();
}
void fd_wall_submit(void)
{
    fd_wall_send();
}

// ---- What the other drawers share --------------------------------------------
void fd_stream_count(void){if(++count>=GROUP)offer();}
// The rest of a group always finds room behind the end.
void fd_stream_room(int words)
{
    if(batch.records)change_kind(0);
    if(batch.p+words<=batch.end)return;
    count++;
    fd_wall_send();
    if(batch.p+words<=batch.end)return;
    SWEEP(fd_sweep[3]++;)
    rspq_wait();
    batch_reset();
}
void fd_stream_wait_for(uint64_t dma){loading=dma;}
void fd_stream_drain(void)
{
    fd_wall_send();
    rspq_wait();
}
uint32_t *fd_stream_mode(uint32_t *p,int mode)
{
    // The brightness of a pixel comes from the shade of a wall or, for floors and
    // sprites, from the primitive color. An ordered pattern turns its 8 bits into
    // the 5 of the picture. The lowest bit of a pixel stays 0 where it glows: alpha
    // is low there, and coverage follows it. See fdfx.c.
#define PLAIN (SOM_TF0_RGB|SOM_TF1_RGB|SOM_TLUT_RGBA16|SOM_ALPHACOMPARE_THRESHOLD|SOM_ALPHADITHER_NONE)
#define LIT (PLAIN|SOM_RGBDITHER_SQUARE|SOM_COVERAGE_DEST_CLAMP|FD_ALPHA_TO_COVERAGE)
#define EVEN (SOM_RGBDITHER_NONE|SOM_COVERAGE_DEST_ZAP)
    // What mixes with the picture leaves the lowest bit of its pixels alone.
#define MIXED (SOM_BLENDING|SOM_TF0_RGB|SOM_TF1_RGB|SOM_RGBDITHER_SQUARE|SOM_COVERAGE_DEST_SAVE|RDPQ_BLENDER((IN_RGB,IN_ALPHA,MEMORY_RGB,INV_MUX_ALPHA)))
    static const struct { uint64_t mode,combiner; } modes[]={
        [FD_MODE_WALLS]={LIT|SOM_TEXTURE_PERSP,RDPQ_COMBINER1((TEX0,0,SHADE,0),(1,ENV,TEX0,ENV))},
        [FD_MODE_FLOORS]={LIT,RDPQ_COMBINER1((TEX0,0,PRIM,0),(1,ENV,TEX0,ENV))},
        [FD_MODE_GRATES]={LIT|SOM_TEXTURE_PERSP,RDPQ_COMBINER1((TEX0,0,SHADE,0),(0,0,0,TEX0))},
        [FD_MODE_SPRITES]={LIT,RDPQ_COMBINER1((TEX0,0,PRIM,0),(TEX0,0,PRIM,0))},
        [FD_MODE_SMOKE]={MIXED|SOM_TLUT_RGBA16|SOM_ALPHACOMPARE_THRESHOLD|SOM_ALPHADITHER_NONE,RDPQ_COMBINER1((TEX0,0,PRIM,0),(TEX0,0,PRIM,0))},
        [FD_MODE_SPOTS]={MIXED|SOM_SAMPLE_BILINEAR|SOM_ALPHADITHER_SAME,RDPQ_COMBINER1((0,0,0,PRIM),(TEX0,0,PRIM,0))},
        [FD_MODE_MASKS]={PLAIN|EVEN,RDPQ_COMBINER1((0,0,0,TEX0),(0,0,0,TEX0))},
        [FD_MODE_SHADOWS]={SOM_TF0_RGB|SOM_TF1_RGB|SOM_ALPHADITHER_NONE|EVEN|SOM_CYCLE_2|SOM_ALPHACOMPARE_THRESHOLD,
            RDPQ_COMBINER2((TEX1,0,TEX0,0),(0,0,0,TEX0),(0,0,0,COMBINED),(0,0,0,COMBINED))},
        [FD_MODE_COPY]={SOM_CYCLE_COPY,RDPQ_COMBINER_TEX},
        [FD_MODE_FILL]={SOM_CYCLE_FILL,RDPQ_COMBINER_TEX},
    };
    if(batch.mode==mode)return p;
    batch.mode=mode;
    p[0]=0xe7000000u;p[1]=0;                                // SYNC_PIPE
    p[2]=0xef000000u|(uint32_t)(modes[mode].mode>>32);p[3]=(uint32_t)modes[mode].mode;
    p[4]=0xfc000000u|((uint32_t)(modes[mode].combiner>>32)&0xffffff);p[5]=(uint32_t)modes[mode].combiner;
    p[6]=p[7]=0;
    return p+8;
}
// Load a palette. Texture memory must be free, as after SYNC_LOAD. Colors 1 to
// 3 take the place of green.
uint32_t *fd_stream_light(uint32_t *p,unsigned light)
{
    const unsigned color=light>>8,number=light&255;
    if(batch.light==light)return p;
    batch.light=light;
    p[0]=0xfd1000ffu;p[1]=PhysicalAddr(lut[number]);
    p[2]=0xf0000000u;p[3]=2<<24|255<<14;
    p+=4;
    if(color){
        p[0]=0xfd10000fu;p[1]=PhysicalAddr(dress[number-FD_LUT_SPRITES][color-1]);
        p[2]=0xf0000000u;p[3]=6<<24|15<<14;
        p+=4;
    }
    return p;
}
// Where commands draw to: a picture 320 pixels wide, and the part of it that
// they can reach. Without one it is the current view again.
uint32_t *fd_stream_target(uint32_t *p,const void *picture,int format,int x,int y,int w,int h)
{
    p[0]=0xe7000000u;p[1]=0;                                // SYNC_PIPE
    p[2]=0xff000000u|format<<19|(SCREENWIDTH-1);p[3]=PhysicalAddr(picture);     // SET_COLOR_IMAGE
    p=scissor(p+4,x,y,w,h);
    p[0]=p[1]=0;
    return p+2;
}
uint32_t *fd_stream_target_view(uint32_t *p)
{
    return fd_stream_target(p,fd_target->buffer,FMT_RGBA16,view_x,view_y,scaledviewwidth,viewheight);
}
// The saved picture of a camera that stands still. It has the views only, one
// under the other.
_Static_assert(FD_LAYER_BYTES>=2*SCREENWIDTH*2*FD_PANE_VIEW && FD_LAYER_BYTES>=2*SCREENWIDTH*FD_VIEW_LINES,"saved layer");
static void copy_view(int store)
{
    const int width=scaledviewwidth,rows=4096/(2*width),left=view_x,top=view_y,layer=top?FD_PANE_VIEW:0;
    const void *const from=store?fd_target->buffer:screens[3];
    fd_stream_room(28+16*(viewheight/rows+1));
    uint32_t *p=fd_stream_mode(batch.p,FD_MODE_COPY);
    if(store)p=fd_stream_target(p,screens[3],FMT_RGBA16,left,layer,width,viewheight);
    *p++=0xe6000000u;*p++=0;*p++=0xe8000000u;*p++=0;        // SYNC_LOAD, SYNC_TILE
    *p++=0xfd000000u|FMT_RGBA16<<19|(SCREENWIDTH-1);*p++=PhysicalAddr(from);
    *p++=0xf5000000u|FMT_RGBA16<<19|(width/4)<<9;*p++=5<<24;
    for(int y=0;y<viewheight;y+=rows){
        const int n=viewheight-y<rows?viewheight-y:rows,a=y+(store?top:layer),b=y+(store?layer:top);
        *p++=0xe6000000u;*p++=0;*p++=0xe8000000u;*p++=0;
        *p++=0xf4000000u|left<<14|a<<2;*p++=5<<24|(left+width-1)<<14|(a+n-1)<<2;        // LOAD_TILE
        // TEXTURE_RECTANGLE. Four pixels at a time, and the last one counts.
        *p++=0xe4000000u|(left+width-1)<<14|(b+n-1)<<2;*p++=5<<24|left<<14|b<<2;
        *p++=left<<21|a<<5;*p++=4<<26|1<<10;
        *p++=0xe7000000u;*p++=0;
    }
    if(store)p=fd_stream_target_view(p);
    batch.p=p;batch.page=NULL;batch.light=~0u;
    count++;
}
void fd_canvas_store(void){copy_view(1);}
void fd_canvas_restore(void){copy_view(0);}
// Four single pixels
void fd_canvas_dots(const short at[4][2],int color)
{
    fd_stream_room(20);
    uint32_t *p=fd_stream_mode(batch.p,FD_MODE_FILL);
    *p++=0xf7000000u;*p++=fd_colors[color]*0x00010001u;     // SET_FILL_COLOR
    *p++=0;*p++=0;
    for(int i=0;i<4;i++){
        const uint32_t xy=(view_x+at[i][0])<<14|(view_y+at[i][1])<<2;
        *p++=0xf6000000u|xy;*p++=xy;
    }
    batch.p=p;
    count++;
}
// Sprites and grates come after the floors, which used texture memory and the
// tiles for themselves.
void fd_masked_begin(void)
{
    if(batch.records)change_kind(0);
    set_tiles();
}
// The RDP finishes the view on its own from here.
void fd_canvas_finish(void)
{
    if(!attached)return;
    attached=0;
    pending[fd_bank]=1;
    rdpq_detach_cb(wall_done,(void*)fd_bank);
    rspq_flush();
    fd_rdp_batches++;
}
// Wait until the RDP has finished all that there is of the view, for the checks.
void fd_canvas_rest(void)
{
    fd_wall_send();
    fd_canvas_finish();
    const unsigned mine=unfinished;
    fd_wall_join();
    unfinished=mine;
}
// The game stopped in the middle of a view. Give the display back.
void fd_wall_abandon(void)
{
    if(attached)rdpq_detach_wait();
    attached=0;
}
// Wait until the RDP has finished the view at hand. The other one may go on.
void fd_wall_join(void)
{
    attached=0;
    unfinished&=~(1<<fd_bank);
    if(!pending[fd_bank])return;
    fd_rdp_waits++;
    I_IdleSound();
    const unsigned start=TICKS_READ();
    while(pending[fd_bank])
        // Something is wrong after half a second. Let the SDK report it.
        if(TICKS_SINCE(start)>TICKS_PER_SECOND/2)rspq_wait();
}
