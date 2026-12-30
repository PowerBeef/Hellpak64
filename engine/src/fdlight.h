// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_LIGHT_H
#define FD_LIGHT_H
/* 2D ray to the sampled wall, in map units relative to the muzzle.
 * Components of the ray never exceed 128. WAD vertex differences fit
 * 17 bits. Use 64 bits for the constant line-side test at setup. */
#include <stdint.h>
// The tag holds the number of the line, how far it is away at least, as the longer of
// its distances in x and y up to 255, and a bit for each eighth of the circle around
// the light that it can cover.
typedef struct {int ax,ay,bx,by;unsigned tag;} fd_barrier;
static inline int fd_sign(int64_t x){return (x>0)-(x<0);}
// Eighths go up with the angle, and the opposite direction is always 4 further.
static inline unsigned fd_eighth(int x,int y){
    const int below=y<0||(y==0&&x<0);
    if(below){x=-x;y=-y;}
    return (below?4:0)+(x>0?y>=x:y>-x?2:3);
}
static inline unsigned fd_covers(int ax,int ay,int bx,int by){
    if(!(ax|ay)||!(bx|by))return 255;
    const unsigned a=fd_eighth(ax,ay),d=(fd_eighth(bx,by)-a)&7;
    // Seen from the light, a line covers less than half of the circle.
    if(d==4)return 255;
    const unsigned first=d<4?a:(a+d)&7,more=d<4?d:8-d,bits=((2u<<more)-1)<<first;
    return (bits|bits>>8)&255;
}
static inline unsigned fd_away(int a,int b){
    const int low=a<b?a:b,high=a<b?b:a;
    return low>0?low:high<0?-high:0;
}
static inline fd_barrier fd_edge(int ax,int ay,int bx,int by,int id){
    const unsigned x=fd_away(ax,bx),y=fd_away(ay,by),away=x>y?x:y;
    return (fd_barrier){ax,ay,bx,by,(unsigned)id<<16|(away>255?255:away)<<8|fd_covers(ax,ay,bx,by)};
}
static inline unsigned fd_line_of(const fd_barrier *e){return e->tag>>16;}
// The part of the tag that a line needs to reach a ray.
typedef struct {unsigned eighth,length;} fd_reach;
static inline fd_reach fd_reach_of(int x,int y){
    if(!(x|y))return (fd_reach){255,255};
    const unsigned u=x<0?-x:x,v=y<0?-y:y;
    return (fd_reach){1u<<fd_eighth(x,y),u>v?u:v};
}
static inline int fd_near_ray(const fd_barrier *e,fd_reach r){
    return (e->tag&r.eighth) && (e->tag>>8&255)<=r.length;
}
// Test against the closed 128-unit muzzle disk, including tangencies.
// All relative coordinates are signed 17-bit differences. A squared
// determinant could overflow, so reject values beyond 128 times the
// maximum possible Manhattan length before taking that square.
static inline int fd_hits_disk(const fd_barrier *e){
    int64_t ax=e->ax,ay=e->ay,bx=e->bx,by=e->by;
    int64_t dx=bx-ax,dy=by-ay;
    int64_t proj=-ax*dx-ay*dy;
    if(proj<=0)return ax*ax+ay*ay<=16384;
    int64_t len=dx*dx+dy*dy;
    if(proj>=len)return bx*bx+by*by<=16384;
    int64_t cross=ax*dy-ay*dx;
    if(cross < -128LL*131070 || cross > 128LL*131070)return 0;
    return cross*cross<=16384*len;
}
static inline int fd_crosses(const fd_barrier *e,int x,int y){
    int a=e->ax*y-e->ay*x,b=e->bx*y-e->by*x;
    if((a>0&&b>0)||(a<0&&b<0))return 0;
    const int64_t turn=(int64_t)e->ax*e->by-(int64_t)e->ay*e->bx;
    // Endpoint contact is conservative, including a collinear ray.
    if(!turn){
        int u=e->ax*x+e->ay*y,v=e->bx*x+e->by*y,len=x*x+y*y;
        return !a&&!b&&(u>=0||v>=0)&&(u<=len||v<=len);
    }
    const int64_t side=turn+b-a;
    return turn>0?side<=0:side>=0;
}
static inline int fd_aperture(int low,int high,int z){
    if(z<=low||z>=high)return 0;
    int h=high-low;
    return h>=64?192:h*3;
}
static inline int fd_envelope(int dx,int dy,int age){
    if(age<0||age>=5 || dx < -128||dx>128||dy < -128||dy>128)return 0;
    int r=16384-dx*dx-dy*dy;
    return r>0?(r*(5-age)*9)>>14:0;
}
#endif
