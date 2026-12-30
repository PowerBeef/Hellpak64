// SPDX-License-Identifier: GPL-2.0-or-later
// Host-only stress tests for the cartridge's fixed renderer pools.
// Run tools/rendercheck.sh on a Linux host. Raster callbacks and WAD reads
// are test doubles. The BSP clipping, sorting, span generation, deferred wall
// and opening allocations come from the same sources as the cartridge.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "r_local.h"
#include "r_state.h"
#include "r_sky.h"
#include "z_zone.h"
#include "i_system.h"
#include "doomstat.h"
#include "fdpixels.h"
#include "fdfloor_layout.h"
#include "fdlayout.h"
#include "fdmotion.h"
#include "fdpool.h"
#include "fdview.h"
#include "fdvisibility.h"

extern visplane_t *lastvisplane;
extern void R_ClipSolidWallSegment(int, int);
extern void R_ClipPassWallSegment(int, int);
extern void R_StoreWallRange(int, int);

static sector_t room;
static side_t side;
static line_t line;
// Scale one from end to end
static const mappoint_t left={{80,300}},right={{80,-300}};
extern void fd_face_none(void);
void fd_light_wall(int a,int b,int scale,int step){}
static seg_t seg;
static int trans[] = {0,1};
static fixed_t heights[] = {0,1};
static int npixels, ncols;
player_t players[MAXPLAYERS],*viewplayer=players;
fixed_t pspriteiscale=FRACUNIT;
int fd_pads=1;
int viewwidth, viewheight, centery, centerxfrac, centeryfrac, viewx, viewy, viewz;
int extralight, skyflatnum = -1, detailshift, firstflat, skytexture, skytexturemid;
int *texturetranslation = trans, *flattranslation = trans, *textureheight = heights;
angle_t xtoviewangle[SCREENWIDTH+1], viewangle;
int *finecosine = &finesine[FINEANGLES / 4];
lighttable_t *fixedcolormap, *colormaps;
int fd_view_inverse;
fd_eye fd_view={.depth_x=1/65536.f,.across_y=-1/65536.f,.half=80,.pixel=1/160.f,.scale=80,.change=1/6.f};
static int widths[]={0,0};int *texturewidthmask=widths;void **lumpcache;
fd_window *fd_capture;
// Counts the columns of a grate that are still to be drawn, and marks them.
void fd_wall_grate(const drawseg_t *ds,int x1,int x2,int tex,fixed_t mid) {
    assert(x1>=ds->x1 && x1<=x2 && x2<=ds->x2 && x2<viewwidth);
    for(int x=x1;x<=x2;x++)if(ds->maskedtexturecol[x-ds->x1]!=MAXSHORT) {
        ds->maskedtexturecol[x-ds->x1]=MAXSHORT;
        ++ncols;
    }
}
int fd_alpha=256,gametic;
void fd_motion_weapon(const player_t *p,const pspdef_t *w,fixed_t *x,fixed_t *y) {}
// The RSP cuts planes into spans. This double takes them as columns instead.
byte fd_liquid[256];
static int armed;
enum { ROW=SCREENWIDTH };              // of the copies here
static struct { byte top[2*ROW]; int first,last,flat,light; fixed_t height; } sent[320];
static int nsent;
int fd_scene_armed(int slot) { return armed; }
void fd_wall_begin(void) {}
void fd_wall_submit(void) {}
void fd_canvas_attach(void) {}
void fd_canvas_finish(void) {}
void fd_wall_join(void) {}
void fd_floor_begin(void) { nsent=0; }
void fd_floor_done(void) {}
void fd_floor_plane(const byte *top,int first,int last,fixed_t height,int flat,int light) {
    assert(first>=0 && first<=last && last<viewwidth && height>=0);
    assert((light<128 && light%4==0 && light<=60) || light-128<=32);
    for(int x=first;x<=last;x++) {
        if(top[x]==255)continue;
        const int bottom=top[fd_rows+x];
        if(bottom<top[x])continue;
        assert(bottom<viewheight);
        npixels+=bottom+1-top[x];
    }
    memcpy(sent[nsent].top+first,top+first,last-first+1);
    memcpy(sent[nsent].top+ROW+first,top+fd_rows+first,last-first+1);
    sent[nsent].first=first;sent[nsent].last=last;sent[nsent].height=height;
    sent[nsent].flat=flat;sent[nsent++].light=light;
}
static int nsky;
static byte in_sky[FD_VIEW_LINES][SCREENWIDTH];
static int nwall;
static int textures[2];
void fd_wall_tier(int lower,int tex,int mid,int upper,int lowest,int top,int topstep,int bottom,int bottomstep) { textures[lower]=tex; }
void fd_wall_run(int lower,const fd_run *r) {
    assert(textures[lower]);
    assert(r->from>=0 && r->from<=r->to && r->to<viewwidth);
    nwall+=r->to-r->from+1;
}
void fd_wall_sky(int x0,int x1,int y0,int y1) {
    assert(x0>=0 && x0<=x1 && x1<viewwidth && y0>=0 && y0<=y1 && y1<viewheight);
    nsky+=(x1-x0+1)*(y1-y0+1);
    for(int y=y0;y<=y1;y++)memset(in_sky[y]+x0,1,x1-x0+1);
}
void I_Error(char *fmt, ...) { fprintf(stderr,"Renderer error %s\n",fmt); abort(); }
void *W_CacheLumpNum(int a,int b) {
    static struct { memblock_t m; byte body[4096]; } data;
    data.m.id=0x1d4a11;
    return data.body;
}
void Z_ChangeTag2(void *p, int n) {}

static void init_view(int w, int h) {
    viewwidth=w;
    detailshift=w<=160;
    viewheight=h;
    centerxfrac=w*FRACUNIT/2;
    centeryfrac=h*FRACUNIT/2;
    centery=h/2;
    side.midtexture=0;
    room.ceilingheight=0;
    room.floorheight=-FRACUNIT;
    seg.frontsector=seg.backsector=frontsector=backsector=&room;
    seg.sidedef=&side;
    seg.linedef=&line;
    seg.v1=left;seg.v2=right;seg.length=600;
    fd_face_none();
    fd_pool_use(fd_bank,fd_banks);          // planes have the width of the view
    curline=&seg;
    R_ClearDrawSegs();
    R_ClearPlanes();
    R_ClearClipSegs();
    R_ClearSprites();
}

static void check_sprites(void) {
    for(int n=0;n<=MAXVISSPRITES+32;n++) {
        R_ClearSprites();
        for(int i=0;i<n;i++) {
            // Beyond the last record they all share one, as in R_ProjectSprite.
            static vissprite_t spare;
            vissprite_t *s=vissprite_p==vissprites_end?&spare:vissprite_p++;
            s->scale=(i%13==0)?MAXINT:rand()%11;
            s->patch=i;
        }
        R_SortVisSprites();
        int seen=0;
        vissprite_t *prev=sprite_order;
        for(vissprite_t *p=sprite_order->next;p!=sprite_order;p=p->next) {
            assert(p->prev==prev && p->patch<MAXVISSPRITES);
            if(prev!=sprite_order)
                assert(prev->scale<p->scale || (prev->scale==p->scale && prev->patch<p->patch));
            prev=p;
            assert(++seen<=MAXVISSPRITES);
        }
        assert(seen==(n<MAXVISSPRITES?n:MAXVISSPRITES) && prev==sprite_order->prev);
    }
}

static void check_ranges(int w) {
    for(int n=0;n<80;n++) {
        init_view(w,100);
        byte covered[SCREENWIDTH]={0};
        for(int i=0;i<w;i++) {
            int l=rand()%w, r=l+rand()%(w-l);
            // First fill every other column, then bridge all the gaps.
            if(!n) l=r=i<w/2 ? i*2+1 : 2*(i-w/2);
            if(n==1 && i<w/2) l=r=i*2+1;
            int block=(n==0 || rand()%2);
            R_ClearDrawSegs();
            if(block) R_ClipSolidWallSegment(l,r);
            else R_ClipPassWallSegment(l,r);
            byte emitted[SCREENWIDTH]={0};
            for(drawseg_t *ds=drawsegs;ds!=ds_p;ds++) {
                assert(ds->x1>=l && ds->x2<=r && ds->x1<=ds->x2);
                for(int x=ds->x1;x<=ds->x2;x++) emitted[x]++;
            }
            for(int x=0;x<w;x++) {
                assert(emitted[x]==(x>=l && x<=r && !covered[x]));
                if(block) covered[x]|=emitted[x];
            }
        }
    }
}

static void check_planes(int w, int h) {
    init_view(w,h);
    visplane_t *p=R_FindPlane(0,1,0);
    p=R_CheckPlane(p,0,w-1);
    for(int i=0;i<w;i++) {
        p->top[i]=0;
        p->top[fd_rows+i]=h-1;
    }
    npixels=0;
    R_DrawPlanes();
    assert(npixels==w*h);
    visplane_t *alt=p;
    const int most=visplanes_end-visplanes;
    assert(most==(w>160?160:320));
    for(int i=1;i<most;i++) {
        alt=R_CheckPlane(p,0,w-1);
        assert(alt==visplanes+i);
    }
    assert(lastvisplane==visplanes+most);
    for(int i=0;i<1024;i++) {
        alt=R_CheckPlane(p,0,w-1);
        assert(alt==R_FindPlane(12345,1,0));
        assert(alt==R_CheckPlane(alt,0,w-1));
        alt->top[0]=1;
        alt->top[fd_rows+w-1]=1;
    }
    assert(lastvisplane==visplanes+most);
    npixels=0;
    R_DrawPlanes();
    assert(npixels==w*h);
}

// A stored view keeps up to twelve liquid planes per camera and draws exactly
// the same ones again. More than that must make the record unusable.
extern int fd_wet_stored(int),fd_wet_count(int);
extern void fd_wet_redraw(int),R_BeginSky(int),R_DrawSky(int);
static void check_liquids(int pads, int w, int h) {
    static typeof(sent) kept[4];
    int number[4];
    fd_pads=pads;armed=1;fd_liquid[1]=1;
    for(int n=0;n<16;n++) {
        for(int slot=0;slot<pads;slot++) {
            viewplayer=players+slot;
            init_view(w,h);
            number[slot]=0;
            for(int i=0;i<n;i++) {
                // Alternate with a dry floor
                visplane_t *p=R_FindPlane(-(slot*64+i*8+8)*FRACUNIT,1,i*16);
                visplane_t *q=R_FindPlane(-(slot*64+i*8+8)*FRACUNIT,0,i*16);
                int l=rand()%w,r=l+rand()%(w-l);
                p=R_CheckPlane(p,l,r);
                for(int x=l;x<=r;x++) { p->top[x]=rand()%h;p->top[fd_rows+x]=p->top[x]+rand()%(h-p->top[x]); }
                q=R_CheckPlane(q,l,l);
                q->top[l]=q->top[fd_rows+l]=0;
            }
            R_DrawPlanes();
            for(int i=0;i<nsent;i++)if(sent[i].flat==1)kept[slot][number[slot]++]=sent[i];
            assert(fd_wet_stored(slot)==(n<=12) && number[slot]==n && (n>12 || fd_wet_count(slot)==n));
        }
        if(n<=12)for(int slot=0;slot<pads;slot++) {
            viewplayer=players+slot;
            fd_wet_redraw(slot);
            assert(nsent==number[slot]);
            for(int i=0;i<nsent;i++) {
                const int a=kept[slot][i].first,size=kept[slot][i].last+1-a;
                assert(sent[i].first==a && sent[i].last==kept[slot][i].last && sent[i].height==kept[slot][i].height);
                assert(sent[i].light==kept[slot][i].light && sent[i].flat==1);
                assert(!memcmp(sent[i].top+a,kept[slot][i].top+a,size));
                assert(!memcmp(sent[i].top+ROW+a,kept[slot][i].top+ROW+a,size));
            }
        }
    }
    armed=0;fd_liquid[1]=0;fd_pads=1;viewplayer=players;
}
static void check_sky(int w, int h) {
    // The first picture has the sky at the end, the next ones begin with it.
    // However far it moves, every column must be covered.
    skyflatnum=5;
    int early=0;
    for(int n=0;n<400;n++) {
        init_view(w,h);
        R_BeginSky(1);
        early+=nsky>0;
        visplane_t *p=R_CheckPlane(R_FindPlane(0,5,0),0,w-1);
        const int horizon=n<200?h/2+rand()%9-4:rand()%h;
        for(int i=0;i<w;i++) { p->top[i]=i%5?0:255;p->top[fd_rows+i]=horizon-rand()%(horizon<3?1:3); }
        nsent=npixels=0;
        R_DrawSky(1);
        for(int i=0;i<w;i++)if(i%5)for(int y=0;y<=p->top[fd_rows+i];y++)assert(in_sky[y][i]);
        R_DrawPlanes();
        assert(!npixels && !nsent);
        memset(in_sky,0,sizeof in_sky);nsky=0;
    }
    assert(early>300);
    // Without a sky in view the next picture starts without one.
    init_view(w,h);R_DrawSky(1);
    init_view(w,h);nsky=0;R_BeginSky(1);assert(!nsky);
    skyflatnum=-1;
}

static void check_mask(int w, int h) {
    int start=w/2;
    int need=3*(w-start);
    init_view(w,h);
    side.midtexture=1;
    R_StoreWallRange(start,w-1);
    assert(lastopening-openings==need);
    assert(ds_p==drawsegs+1 && drawsegs->maskedtexturecol==openings);
    ncols=0;
    R_RenderMaskedSegRange(drawsegs,start+1,w-1);
    assert(ncols==w-start-1);
    R_RenderMaskedSegRange(drawsegs,start,w-1);
    assert(ncols==w-start);
    lastopening=openings+MAXOPENINGS-need+1;
    R_StoreWallRange(start,w-1);
    assert(lastopening==openings+MAXOPENINGS-need+1 && ds_p==drawsegs+1);
    lastopening=openings+MAXOPENINGS-need;
    R_StoreWallRange(start,w-1);
    assert(lastopening==openings+MAXOPENINGS && ds_p==drawsegs+2);
    for(int i=0;i<2048;++i) R_StoreWallRange(0,w-1);
    assert(lastopening==openings+MAXOPENINGS && ds_p==drawsegs+2);
    side.midtexture=0;
    for(int i=0;i<2048;++i) R_StoreWallRange(0,w-1);
    assert(ds_p==drawsegs+MAXDRAWSEGS);
    backsector=NULL;
    side.midtexture=1;
    floorplane=R_FindPlane(-FRACUNIT,1,0);
    room.ceilingheight=FRACUNIT;
    ceilingplane=R_FindPlane(FRACUNIT,1,0);
    nwall=0;
    R_StoreWallRange(0,w-1);
    assert(ds_p==drawsegs+MAXDRAWSEGS && nwall==w);
}

// Two views share the pools. Neither may reach into the other's half.
static void check_banks(void) {
    viewwidth=160;
    fd_pool_use(0,2);
    drawseg_t *d=drawsegs;short *o=openings;vissprite_t *s=vissprites;visplane_t *v=visplanes;
    assert(drawsegs_end-d==MAXDRAWSEGS/2 && openings_end-o==MAXOPENINGS/2);
    assert(vissprites_end-s==MAXVISSPRITES/2 && visplanes_end-v==MAXVISPLANES/2);
    vissprite_t *order=sprite_order;
    fd_pool_use(1,2);
    assert(drawsegs==d+MAXDRAWSEGS/2 && openings==o+MAXOPENINGS/2 && order!=sprite_order);
    assert(vissprites==s+MAXVISSPRITES/2 && visplanes==v+MAXVISPLANES/2);
    // Fill the first half to the last record and look at the second.
    static byte before[sizeof *visplanes*(MAXVISPLANES/2)];
    memcpy(before,visplanes,sizeof before);
    visplane_t *second=visplanes;
    fd_pool_use(0,2);
    init_view(160,100);
    visplane_t *p=R_FindPlane(0,1,0),*last=p;
    for(int i=0;i<MAXVISPLANES;i++) {
        last=R_CheckPlane(p,0,159);
        last->top[0]=1;last->top[fd_rows+159]=1;
    }
    assert(lastvisplane==visplanes_end && !memcmp(before,second,sizeof before));
    fd_pool_use(0,1);
}
int main(void) {
    fd_pool_use(0,1);
    check_banks();
    check_sprites();
    int widths[]={1,40,60,80,120,159,160,319,320};
    for(size_t i=0;i<sizeof widths/sizeof widths[0];i++)
        check_ranges(widths[i]);
    for(int w=80;w<=320;w*=2)
        for(int h=FD_PANE_VIEW;h<=FD_VIEW_LINES;h+=FD_VIEW_LINES-FD_PANE_VIEW) {
            check_planes(w,h);
            check_mask(w,h);
        }
    check_liquids(1,320,FD_VIEW_LINES);
    check_liquids(2,160,FD_PANE_VIEW);
    check_liquids(4,80,FD_PANE_VIEW);
    check_sky(320,FD_VIEW_LINES);
    check_sky(80,FD_PANE_VIEW);
    puts("Renderer pool and clipping checks passed.");
}
