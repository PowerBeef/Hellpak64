// SPDX-License-Identifier: GPL-2.0-or-later
// Included by fdfloor.c with -DFD_CHECK_FLOORS. Draws every plane of a view
// again in plain C and compares each pixel with what the RSP and the RDP have
// left in the picture. Slow. Never part of a delivered image.
#define view views[fd_bank]
#include "fdtone_model.inc"
typedef struct { const byte *top; int first,last,height; fd_tone_floor tone; const fd_flat_t *art; const uint16_t *colors; } check_plane;
// Two views can be in the works.
static check_plane check_planes[2][320];
static int check_counts[2];
#define checks check_planes[fd_bank]
#define check_count check_counts[fd_bank]
static unsigned checked,wrong,check_views,check_spans;
static int limit32(int64_t v){return v>INT32_MAX?INT32_MAX:(int)v;}
static void check_span(const check_plane *p,int y,int x1,int x2)
{
    const int k=y>=view.middle?y-view.middle:view.middle-1-y;
    const int far=limit32((int64_t)p->height*(int)view.slope[k]>>16);
    const int sx=(int64_t)far*view.step_x>>16,sy=(int64_t)far*view.step_y>>16;
    unsigned s=view.x+(unsigned)((int64_t)far*view.cosine>>16)+(x1-view.center)*sx;
    unsigned t=view.y+(unsigned)((int64_t)far*view.sine>>16)+(x1-view.center)*sy;
    const int lod=(far>>16>=view.near[0])+(far>>16>=view.near[1]);
    int tone=255*64;
    for(int i=0;i<2;i++){
        const int64_t v=p->tone.base[i]+(int64_t)(2*k+1)*p->tone.gain[i];
        if(v<tone)tone=v;
    }
    if(tone<view.least)tone=view.least;
    tone>>=6;
    const byte *tex=lod==0?p->art->near:lod==1?p->art->middle:p->art->far;
    const volatile uint16_t *out=(uint16_t*)fd_target->buffer+(view.top/4+y)*SCREENWIDTH+view.left+x1*view.wide;
    // The RDP drops the lowest bits of its start and step values.
    s=(s&0x3fffff)<<5&~0x3ffu;t=(t&0x3fffff)<<5&~0x3ffu;
    const unsigned ds=(unsigned)sx*view.part&~0x1fu,dt=(unsigned)sy*view.part&~0x1fu;
    for(int x=x1*view.wide;x<(x2+1)*view.wide;x++,s+=ds,t+=dt){
        const int u=(int)s>>21>>lod&(63>>lod),v=(int)t>>21>>lod&(63>>lod);
        const byte two=tex[v*(32>>lod)+u/2];
        const uint16_t want=tone_pixel(p->colors[u&1?two&15:two>>4],tone,view.left+x,view.top/4+y);
        checked++;
        if(*out!=want && wrong++<20)
            debugf("FLOOR line %d column %d of %d-%d: %04x instead of %04x (level %d, light %d)\n",y,x,x1*view.wide,(x2+1)*view.wide-1,*out,want,lod,tone);
        out++;
    }
    check_spans++;
}
#undef view
// Called when the RDP has finished the floors and nothing is on top of them.
void fd_floor_check(void)
{
    for(int i=0;i<check_count;i++){
        const check_plane *p=checks+i;
        int start[FLOOR_ROWS],t0=255,b0=0;
        for(int x=p->first;x<=p->last+1;x++){
            int t1=x>p->last?255:p->top[x],b1=t1==255?0:p->top[views[fd_bank].row+x];
            for(int y=t0;y<=b0 && t0!=255;y++)if(t1==255||y<t1||y>b1)check_span(p,y,start[y],x-1);
            for(int y=t1;y<=b1 && t1!=255;y++)if(t0==255||y<t0||y>b0)start[y]=x;
            t0=t1;b0=b1;
        }
    }
    check_count=0;
    if(++check_views%64==0)debugf("FLOORS %u views, %u spans, %u pixels, %u wrong\n",check_views,check_spans,checked,wrong);
}
