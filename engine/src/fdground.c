// SPDX-License-Identifier: GPL-2.0-or-later
// Soft discs on the floor: a shadow under whatever stands there, and the light of
// shots and flames above it. The RDP mixes them with the finished floors before the
// first sprite.
//
// A disc shows only where the floor under its thing does. Doom already knows these
// places, column by column: they are the planes that have just been drawn. So no
// disc ever reaches over an edge, onto a wall or over something nearer.
#include <stdint.h>
#include <string.h>
#define FD_RENDER_FAST 1
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "fdcache.h"
#include "fdground.h"
#include "fdhalo.h"
#include "fdindex.h"
#include "fdpixels.h"
#include "fdstream.h"
#include "fdview.h"
#include "fdlayout.h"
#include <rdk.h>

extern visplane_t *lastvisplane;
enum { SIZE=32, MOST=FD_GROUNDS };
static uint8_t disc[SIZE*SIZE] __attribute__((aligned(16),section("fd_late_bss,\"aw\",@nobits#")));
static fd_ground_t grounds[MOST];
static int count;
unsigned fd_rdp_spots;

static void __attribute__((noinline)) make_disc(void)
{
    for(int y=0;y<SIZE;y++)for(int x=0;x<SIZE;x++){
        // It falls off smoothly and reaches zero inside the border.
        const int dx=2*x+1-SIZE,dy=2*y+1-SIZE,d=dx*dx+dy*dy,n=(SIZE-3)*(SIZE-3);
        const int f=d<n?(n-d)*256/n:0;
        disc[y*SIZE+x]=(f*(512-f)>>8)*f*255>>16;
    }
    fd_writeback(disc,sizeof disc);
}
// The floors of the view at hand. Those of a camera at rest come from its record.
void fd_ground_begin(void){count=0;}
void fd_ground_add(fixed_t height,int first,int last,const byte *top,const byte *bottom)
{
    if(count<MOST)grounds[count++]=(fd_ground_t){height,first,last,top,bottom};
}
static void find_floors(void)
{
    for(const visplane_t *pl=visplanes;pl<lastvisplane;pl++)
        if(pl->height<viewz && pl->minx<=pl->maxx && pl->picnum!=skyflatnum)
            fd_ground_add(pl->height,pl->minx,pl->maxx,pl->top,pl->top+fd_rows);
}
int fd_ground_store(fd_ground_t *to,byte *rows,int room)
{
    fd_ground_begin();find_floors();
    if(count==MOST)return -1;
    for(int i=0;i<count;i++){
        const fd_ground_t *g=grounds+i;
        const int n=g->last-g->first+1;
        if(2*n>room)return -1;
        memcpy(rows,g->top+g->first,n);memcpy(rows+n,g->bottom+g->first,n);
        to[i]=(fd_ground_t){g->height,g->first,g->last,rows-g->first,rows+n-g->first};
        rows+=2*n;room-=2*n;
    }
    return count;
}

typedef struct { float x0,x1,y0,y1; uint32_t color; } spot;
static void draw(const spot *o,fixed_t floor)
{
    int x0=fd_up(o->x0),x1=fd_up(o->x1),y0=fd_up(o->y0),y1=fd_up(o->y1);
    if(x0<0)x0=0;
    if(x1>scaledviewwidth)x1=scaledviewwidth;
    if(y0<0)y0=0;
    if(y1>viewheight)y1=viewheight;
    if(x0>=x1 || y0>=y1)return;
    // Texture coordinates have 5 bits below one, their steps 10. A pixel takes the
    // color at its middle, and that of a texel is half a texel from its corner.
    const float across=SIZE/(o->x1-o->x0),down=SIZE/(o->y1-o->y0);
    const float s0=(.5f-o->x0)*across-.5f,t0=(.5f-o->y0)*down-.5f;
    const uint32_t steps=(uint32_t)(int)(across*1024.f+.5f)<<16|(int)(down*1024.f+.5f);
    const int left=fd_stream.left,top=fd_stream.top,pair=detailshift;
    for(int i=0;i<count;i++){
        const fd_ground_t *g=grounds+i;
        if(g->height!=floor || g->first<<pair>=x1 || g->last+1<<pair<=x0)continue;
        const int from=g->first<<pair,behind=g->last+1<<pair,end=behind<x1?behind:x1;
        int x=from<x0?x0:from;
        fd_stream_room(24+(4>>pair)*(end-x)+4);
        uint32_t *p=fd_stream_mode(fd_stream.p,FD_MODE_SPOTS);
        if(fd_stream.page!=disc){
            fd_stream.page=disc;
            p[0]=0xe6000000u;p[1]=0;p[2]=0xe8000000u;p[3]=0;                        // SYNC_LOAD, SYNC_TILE
            p[4]=0xfd10003fu;p[5]=PhysicalAddr(disc);
            p[6]=0xf3000000u;p[7]=1<<24|(SIZE*SIZE/2-1)<<12|2048/(SIZE/8);          // LOAD_BLOCK
            p[8]=0xf5000000u|FMT_I8<<19|(SIZE/8)<<9;p[9]=5<<24|1<<19|1<<9;
            p[10]=0xf2000000u;p[11]=5<<24|(SIZE-1)<<14|(SIZE-1)<<2;
            p+=12;
        }
        p[0]=0xfa000000u;p[1]=o->color;p[2]=p[3]=0;                                 // SET_PRIM_COLOR
        p+=4;
        while(x<end){
            int c=g->top[x>>pair],d=g->bottom[x>>pair]+1,to=(x|pair)+1;
            if(c==255)d=0;
            for(;to<end;to+=1<<pair){
                const int e=g->top[to>>pair],f=e==255?0:g->bottom[to>>pair]+1;
                if((e!=c && (e>y0 || c>y0)) || (f!=d && (f<y1 || d<y1)))break;
            }
            if(to>end)to=end;
            if(c<y0)c=y0;
            if(d>y1)d=y1;
            if(c<d){
                const float s=x*across+s0,t=c*down+t0;
                p[0]=0xe4000000u|(left+to)<<14|(top+d)<<2;p[1]=5<<24|(left+x)<<14|(top+c)<<2;
                p[2]=(uint32_t)(int)(s*32.f)<<16|((int)(t*32.f)&0xffff);p[3]=steps;
                p+=4;
            }
            x=to;
        }
        fd_stream.p=p;
        fd_stream_count();
        fd_rdp_spots++;
    }
}
// Black for a shadow, of 255. High above the floor it is weaker.
enum { DARKEST=190, HIGHEST=128, SMALLEST=3 };
void fd_ground_draw(int kept)
{
    if(fd_view_inverse)return;
    if(!disc[SIZE*SIZE/2+SIZE/2])make_disc();
    if(!kept)count=-1;                       // not known yet
    const float ahead=centerx<<detailshift,eye=viewz*(1/65536.f);
    for(const vissprite_t *v=vissprites;v<vissprite_p;v++){
        if(!(v->shadow|v->halo))continue;
        const float size=v->scale*(1/65536.f);
        float r=v->shadow*(1/16.f);uint32_t color=0,strength=DARKEST;
        if(v->halo){
            const fd_source_t light=fd_halo_source(v->halo);
            if(light.radius){r=light.radius;color=light.color<<8;strength=light.alpha;}
        }
        if(r*size<SMALLEST)continue;
        const fixed_t floor=v->floor;
        const float high=(v->gz-floor)*(1/65536.f),below=eye-floor*(1/65536.f);
        if(below<=0 || high<-8 || high>=HIGHEST)continue;
        const float z=ahead/size,fall=below*ahead*FD_TALL;
        if(z-r<4 || 2*r*fall<z*z)continue;    // less than a line high
        if(high>0)strength=strength*(1-high*(1.f/HIGHEST));
        const float x=(v->left+FixedMul(spriteoffset[v->patch],v->scale))*(1/65536.f);
        const spot o={x-r*size,x+r*size,centery+fall/(z+r),centery+fall/(z-r),color|strength};
        if(count<0){count=0;find_floors();}
        draw(&o,floor);
    }
}
