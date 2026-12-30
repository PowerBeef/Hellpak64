// SPDX-License-Identifier: GPL-2.0-or-later
// Light around projectiles, explosions, torches and lamps. The CPU keeps one
// short record for each source that it has just drawn. The RDP blends a soft
// disc over the finished view while the CPU runs the next game step.
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "fdhalo.h"
#include "fdsprite.h"
#include "fdcache.h"
#include "fdlayout.h"
#include <rdk.h>

enum { MAX_HALOS=12, SIZE=32 };
typedef struct { short x,y,radius,alpha; unsigned color; } halo;
static halo halos[MAXPLAYERS][MAX_HALOS] __attribute__((section("fd_late_bss,\"aw\",@nobits#")));
static uint16_t used[MAXPLAYERS];       // so many were recorded, the last twelve are kept
static uint8_t disc[SIZE*SIZE] __attribute__((aligned(16),section("fd_late_bss,\"aw\",@nobits#")));

// Colors were averaged over the bright texels of the Freedoom 0.13.0 sprites.
// Sizes are map units. drop is the distance from the top of the sprite to the
// flame, or MIDDLE. frames is the length of a fading animation.
enum { MIDDLE=255 };
typedef struct { unsigned color; uint8_t radius,alpha,drop,frames; } source;
static const source sources[NUMSPRITES]={
    [SPR_BAL1]={0xffb850,34,120,MIDDLE,0},  [SPR_BAL2]={0x4c4cff,36,120,MIDDLE,0},
    [SPR_BAL7]={0x6af060,40,120,MIDDLE,0},  [SPR_MANF]={0xffa060,52,120,MIDDLE,0},
    [SPR_FATB]={0xff9840,40,110,MIDDLE,0},  [SPR_FBXP]={0xffa04a,64,130,MIDDLE,3},
    [SPR_PLSS]={0x5858ff,34,115,MIDDLE,0},  [SPR_PLSE]={0x4848ff,48,110,MIDDLE,5},
    [SPR_APLS]={0xb0ff80,34,120,MIDDLE,0},  [SPR_APBX]={0xb0ff80,48,120,MIDDLE,5},
    [SPR_BFS1]={0x4c4cff,84,130,MIDDLE,0},  [SPR_BFE1]={0x4444ff,128,140,MIDDLE,6},
    [SPR_BFE2]={0x4c4cff,56,120,MIDDLE,4},  [SPR_MISL]={0xff8c30,110,150,MIDDLE,3},
    [SPR_BEXP]={0xff8630,100,140,MIDDLE,5}, [SPR_FIRE]={0xffd850,64,120,38,0},
    [SPR_TFOG]={0xd8ff70,64,120,MIDDLE,10}, [SPR_IFOG]={0x8080ff,44,100,MIDDLE,5},
    [SPR_SKUL]={0xff9850,44,90,12,0},       [SPR_PUFF]={0xffc050,12,110,MIDDLE,2},
    [SPR_TBLU]={0x5a58ff,64,110,20,0},      [SPR_TGRN]={0x8cf070,64,110,22,0},
    [SPR_TRED]={0xff7030,64,110,20,0},      [SPR_SMBT]={0x5a58ff,52,110,20,0},
    [SPR_SMGT]={0x8cf070,52,110,22,0},      [SPR_SMRT]={0xff7030,52,110,20,0},
    [SPR_FCAN]={0xffa838,52,110,14,0},      [SPR_CAND]={0xffc870,20,100,4,0},
    [SPR_CBRA]={0xffb870,44,105,10,0},      [SPR_COLU]={0xffd880,44,95,14,0},
    [SPR_TLMP]={0xf0ecd8,52,95,18,0},       [SPR_TLP2]={0xf0ecd8,46,95,9,0},
    [SPR_FSKU]={0xffa850,44,85,22,0},       [SPR_CEYE]={0xff5a4a,40,80,20,0},
    [SPR_SOUL]={0xd8c078,40,85,MIDDLE,0},   [SPR_MEGA]={0xff9850,40,85,MIDDLE,0},
    [SPR_PINV]={0x6af060,40,85,MIDDLE,0},   [SPR_PINS]={0xb0b0ff,36,75,MIDDLE,0},
};

void fd_halo_begin(int view)
{
    if((unsigned)view<MAXPLAYERS)used[view]=0;
}
fd_source_t fd_halo_source(unsigned halo)
{
    const unsigned sprite=(halo&0xffff)-1;
    if(sprite>=NUMSPRITES || !sources[sprite].radius)return (fd_source_t){0};
    const source *s=sources+sprite;
    int step=halo>>16;
    if(sprite==SPR_MISL && !step--)return (fd_source_t){40,110,s->color};     // the rocket itself
    if(!s->frames)return (fd_source_t){s->radius,s->alpha,s->color};
    if(step>=s->frames)return (fd_source_t){0};
    return (fd_source_t){s->radius,s->alpha*(s->frames-step)/s->frames,s->color};
}
void fd_halo_add(const vissprite_t *v,const short *top,const short *bottom)
{
    const unsigned view=viewplayer-players;
    const fd_source_t light=fd_halo_source(v->halo);
    if(view>=MAXPLAYERS || !light.radius)return;
    const source *s=sources+(v->halo&0xffff)-1;
    int alpha=light.alpha;
    const int drop=s->drop==MIDDLE?fd_sprite_middle(v->patch):s->drop;
    const int y=centery-FixedMul(v->texturemid-drop*FRACUNIT,v->scale)*FD_TALL/FRACUNIT;
    // Count how much of the source shows between nearer walls and floors.
    int seen=0;
    for(int k=0;k<5;k++){
        int c=v->x1+(v->x2-v->x1)*k/4;
        seen+=top[c]<y && y<bottom[c];
    }
    if(!seen)return;
    int r=((int64_t)light.radius*v->scale)>>FRACBITS;
    if(r<4)return;
    // Flames waver a little. Everything else is steady.
    if(!s->frames && drop==s->drop)alpha-=(gametic*7+(v->gx>>FRACBITS))%5*4;
    // Sprites come back to front, so the nearest take the places of the farthest.
    halo *h=&halos[view][used[view]++%MAX_HALOS];
    h->x=(v->left+FixedMul(spritewidth[v->patch]>>1,v->scale))>>FRACBITS;
    h->y=y;
    h->radius=r<96?r:96;
    h->alpha=alpha*seen/5;
    h->color=light.color;
}
static void make_disc(void)
{
    for(int y=0;y<SIZE;y++)for(int x=0;x<SIZE;x++){
        // Smooth falloff that reaches zero inside the border.
        const int dx=2*x+1-SIZE,dy=2*y+1-SIZE,d=dx*dx+dy*dy,n=(SIZE-2)*(SIZE-2);
        const int f=d<n?(n-d)*256/n:0;
        // Weaker in the middle, where the source itself is. Blending would
        // otherwise dull its bright core.
        const int core=n/8,k=d<core?90+166*d/core:256;
        disc[y*SIZE+x]=((f*f>>8)*k>>8)*255>>8;
    }
    fd_writeback(disc,sizeof disc);
}
int fd_halo_draw(int view,int odd,int x,int y,int width,int height,int ready)
{
    const int n=used[view],first=(n>MAX_HALOS?n-MAX_HALOS:0)+odd;
    if(n<=first)return ready;
    if(!ready){
        if(!disc[SIZE*SIZE/2+SIZE/2])make_disc();
        surface_t s=surface_make(disc,FMT_I8,SIZE,SIZE,SIZE);
        rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM),(TEX0,0,PRIM,0)));
        rdpq_tex_upload(TILE0,&s,NULL);
    }
    const float right=x+width,low=y+height;
    for(int i=first;i<n;i+=2){
        const halo *h=&halos[view][i%MAX_HALOS];
        const float r=h->radius,ry=r*FD_TALL;
        const float cx=x+h->x,cy=y+h->y;
        float x0=cx-r,x1=cx+r,y0=cy-ry,y1=cy+ry;
        const float ds=SIZE/(2*r),dt=SIZE/(2*ry);
        float s0=0,t0=0;
        if(x0<x){s0=(x-x0)*ds;x0=x;}
        if(y0<y){t0=(y-y0)*dt;y0=y;}
        if(x1>right)x1=right;
        if(y1>low)y1=low;
        if(x1<=x0 || y1<=y0)continue;
        rdpq_set_prim_color(RGBA32(h->color>>16,(h->color>>8)&255,h->color&255,h->alpha));
        rdpq_texture_rectangle_scaled(TILE0,x0,y0,x1,y1,s0,t0,s0+(x1-x0)*ds,t0+(y1-y0)*dt);
    }
    return 1;
}
