#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the projection of walls and boxes, the one-gap clip and the sector
cache of the renderer."""
import os, subprocess, tempfile
from pathlib import Path
d=Path(__file__).resolve().parents[1]/'vendor/doom/linuxdoom-1.10'
bsp=(d/'r_bsp.c').read_text()
main=(d/'r_main.c').read_text()
def part(src,a,b):return src[src.index(a):src.index(b)]
def fn(src,anchor):
    i=src.index(anchor)
    return src[i:src.index('\n}',i)+2]+'\n'
code=r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "tables.h"
#include <stdint.h>
#include <string.h>
static unsigned rng=84221;
unsigned next(void) { rng^=rng<<13; rng^=rng>>17; return rng^=rng<<5; }
typedef unsigned char byte;
typedef struct {int first,last;} cliprange_t;
cliprange_t solidsegs[2],*newend=solidsegs+2;
typedef int visplane_t;
typedef struct {int floorheight,ceilingheight,floorpic,ceilingpic,lightlevel,validcount;void *thinglist;} sector_t;
sector_t sectors[96],*frontsector;
visplane_t *floorplane,*ceilingplane,planes[32],skip;
int viewz=10,skyflatnum=9,lookups=0,drawn=0,low=0,high=0;
unsigned view_stamp;
#define VIEW_DATA
visplane_t *R_FindPlane(int h,int p,int l) {
    lookups++;
    return l>=8 ? &skip : planes+((h+p+l)&31);
}
int validcount;
void R_AddSprites(sector_t *s) {assert(0);}
void R_StoreWallRange(int a,int b) {drawn++;low=a;high=b;}
'''
code+=bsp[bsp.index('enum { BASE_PLANE_SLOTS'):bsp.index('static base_planes_t base_planes')]+ 'static base_planes_t base_planes[BASE_PLANE_SLOTS];\n'
code+=part(bsp,'enum { CROWDS=','static void R_VisitSector(void)')+fn(bsp,'static void R_VisitSector(void)')
i=bsp.index('    if (newend==solidsegs+2)');j=bsp.index('#endif',i)
code+='void clip(int x1,int x2){\n'+bsp[i:j]+'}\n'
code+=r'''
// ---- The projection ----
#include <math.h>
#include "m_fixed.h"
#include "fdview.h"
typedef enum {false,true} boolean;
enum { BOXTOP,BOXBOTTOM,BOXLEFT,BOXRIGHT, FIELDOFVIEW=2048 };
typedef struct {int x,y;} vertex_t;
typedef union { struct { short x,y; }; int both; } mappoint_t;
typedef struct {mappoint_t v1,v2;} seg_t;
static int viewx,viewy,viewwidth,centerx,centerxfrac,detailshift=1,viewsin,viewcos;
int FixedDiv(int a,int b){return (int)(((int64_t)a<<16)/b);}
static angle_t viewangle;static seg_t *curline;fd_eye fd_view;static int recording;fd_projected fd_facing;
static seg_t ring[24];static int got1[24],got2[24];
#define POINT(v) (mappoint_t){{(v).x>>16,(v).y>>16}}
static void record_projection(void *l,int a,int b){}
static void R_ClassifyLine(seg_t *l,int a,int b){assert(l==curline && l==fd_facing.seg && fd_facing.area>0);got1[l-ring]=a;got2[l-ring]=b;}
'''
code+=fn(main,'void fd_view_setup (void)')
code+=part(bsp,'// Between the two edges of the screen.','//\n// R_CheckBBox\n')
code+=part(bsp,'static inline __attribute__((always_inline)) boolean R_CheckBBox','//\n// R_Subsector\n')
code+=r'''
static double real_column(vertex_t v){
    const double t=(int)viewangle*(M_PI/2147483648.),x=(double)v.x-viewx,y=(double)v.y-viewy;
    const double across=x*sin(t)-y*cos(t),depth=x*cos(t)+y*sin(t);
    return centerx+hypot(fd_view.across_x,fd_view.across_y)*65536*centerx*across/depth;
}
static int range(int a,int b){return a+next()%(b-a+1);}
static unsigned rings,lines,boxes,hidden;
static void projection(void){
    static const int wide[]={160,160,80,80};
    viewwidth=wide[next()&3];centerx=viewwidth/2;centerxfrac=centerx<<16;
    viewangle=next()*2u;viewx=range(-3000,3000)*65536+(next()&65535);viewy=range(-3000,3000)*65536+(next()&65535);
    fd_view_setup();
    solidsegs[0].last=-1;solidsegs[1].first=viewwidth;newend=solidsegs+2;
    // A ring of walls around the eye covers every column once. No crack may
    // open at a corner, wherever it lies.
    vertex_t v[24];const int n=range(3,24);const double size=pow(2,1+next()%1100/100.),first=next()%6283/1000.;
    for(int i=0;i<n;i++){
        const double t=first-(i+next()%800/1000.)*2*M_PI/n;
        // Whole units, as on a map, and no wall may touch the eye.
        v[i].x=((int)floor(viewx/65536.+size*cos(t)))*65536;v[i].y=((int)floor(viewy/65536.+size*sin(t)))*65536;
    }
    byte seen[320]={0};int valid=1;
    for(int i=0;i<n;i++){
        const vertex_t a=v[i],b=v[(i+1)%n];
        const double cross=((double)a.x-viewx)*((double)b.y-viewy)-((double)a.y-viewy)*((double)b.x-viewx);
        if(cross>=-4294967296.*2)valid=0;       // seen edge-on or from behind
    }
    for(int i=0;i<n;i++){ring[i].v1=POINT(v[i]);ring[i].v2=POINT(v[(i+1)%n]);got1[i]=got2[i]=0;}
    // All at once, so that neighbors share what is known of their corner
    if(valid)R_AddLines(ring,n,fd_view,viewx,viewy);
    for(int i=0;i<n && valid;i++){
        const int l=got1[i],h=got2[i];
        for(int x=l;x<h;x++)seen[x]++;
        if(l<h){
            // Exact but for ends within a hundredth of a column of a border
            const double c1=real_column(v[i]),c2=real_column(v[(i+1)%n]);
            if(l>0 && fabs(l-.5-c1)>=.51 || h<viewwidth && fabs(h-.5-c2)>=.51)fprintf(stderr,"%d %d %g %g size %g\n",l,h,c1,c2,size);
            if(l>0)assert(fabs(l-.5-c1)<.51);
            if(h<viewwidth)assert(fabs(h-.5-c2)<.51);
            lines++;
        }
    }
    if(valid){for(int x=0;x<viewwidth;x++)assert(seen[x]==1);rings++;}
    // A box may not hide a wall inside.
    for(int k=0;k<20;k++){
        const int far=1<<range(3,12),cx=(viewx>>16)+range(-far,far),cy=(viewy>>16)+range(-far,far),w=range(0,far/2),h=range(0,far/2);
        const short box[4]={cy+h,cy-h,cx-w,cx+w};
        const int open=R_CheckBBox(box,fd_view,viewx,viewy);
        for(int j=0;j<8;j++){
            vertex_t a={range(cx-w,cx+w)*65536,range(cy-h,cy+h)*65536},b={range(cx-w,cx+w)*65536,range(cy-h,cy+h)*65536};
            if(j<4){a.x=box[2+(j&1)]*65536;b.x=box[2+(j&1)]*65536;}
            ring[0]=(seg_t){POINT(a),POINT(b)};
            got1[0]=got2[0]=0;R_AddLines(ring,1,fd_view,viewx,viewy);
            assert(got1[0]>=got2[0] || open);
        }
        boxes++;hidden+=!open;
    }
}
int main(void) {
    for(int i=0;i<300000;i++)projection();
    assert(rings>100000 && hidden>boxes/3);
    printf("PASS %u rings of walls without a crack, %u walls in the right columns, %u boxes\n",rings,lines,boxes);

    for(int i=0;i<200000;i++){
        int w=1+next()%320,l=next()%w,h=l+next()%(w-l);
        int a=next()%(h+1),b=(a>l?a:l);b+=next()%(w-b);
        solidsegs[0].last=l-1;solidsegs[1].first=h+1;
        drawn=0;clip(a,b+1);
        assert(drawn==1 && low==(a>l?a:l) && high==(b<h?b:h));
    }
    for(view_stamp=1;view_stamp<=400;view_stamp++) {
        crowds=0;validcount=view_stamp;
        for(int i=0;i<96;i++)sectors[i]=(sector_t){next()%20,next()%20,next()%10,next()%10,next()%16,0,i%3?sectors:NULL};
        for(int i=0;i<720;i++) {
            sector_t *s=frontsector=sectors+(i<96?i:next()%96);
            visplane_t *f=s->floorheight<viewz?R_FindPlane(s->floorheight,s->floorpic,s->floorpic==skyflatnum?-1:s->lightlevel):NULL;
            visplane_t *c=s->ceilingheight>viewz||s->ceilingpic==skyflatnum?R_FindPlane(s->ceilingheight,s->ceilingpic,s->lightlevel):NULL;
            R_VisitSector();assert(floorplane==f && ceilingplane==c);
            floorplane=planes;ceilingplane=planes+1;
            int look=lookups;R_VisitSector();
            assert(floorplane==f && ceilingplane==c && lookups==look);
        }
        // Each sector with things once, in the order of the first visit
        assert(crowds==64);
        for(int i=0;i<crowds;i++)assert(crowded[i]==sectors+i/2*3+1+i%2);
    }
    puts("PASS 200000 clipped windows, 288000 sector pairs with split, overflow and collision controls");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/'probe.c';path.write_text(code)
    subprocess.run([os.environ.get('CC_HOST','cc'),'-std=gnu11','-w','-DFD_RENDER_FAST','-O2','-fsanitize=address,undefined','-fno-sanitize-recover','-I'+str(d),'-I'+str(Path(__file__).resolve().parents[1]/'src'),str(path),str(d/'tables.c'),'-o',str(path.with_suffix('')),'-lm'],check=True)
    subprocess.run([str(path.with_suffix(''))],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
