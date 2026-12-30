#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Differential host test of two LinuxDoom renderers in the Nightshift tree.

Pass paths to the 0.1 engine and new engine in this order. Compare the
geometry functions outside the cartridge, exercising the portable FixedMul
path. The wall comparison intercepts the column callback and checks arguments
and clipping state. Separate byte-level drawer tests cover direct CI8 output.
"""
from pathlib import Path
import sys,subprocess,os,tempfile
if len(sys.argv)!=3:
    raise SystemExit("usage: python3 differential.py engine-old engine-new")
base,newroot=[Path(x).resolve()/"vendor/doom/linuxdoom-1.10" for x in sys.argv[1:]]
old=(base/"r_main.c").read_text()
new=(newroot/"r_main.c").read_text()
info='''#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include "tables.h"
#include "doomtype.h"
#include <stdint.h>
fixed_t FixedDiv(fixed_t a, fixed_t b) {
 if ((abs(a)>>14)>=abs(b)) return (a^b)<0? INT32_MIN:INT32_MAX;
 return (fixed_t)(((int64_t)a*65536)/b);
}
angle_t viewangle, rw_normalangle;
int projection, centerx, detailshift, viewx,viewy,rw_distance;
'''
for i,s in [('old',old),('new',new)]:
 for k in ['angle_t\nR_PointToAngle\n', 'fixed_t\nR_PointToDist\n','fixed_t R_ScaleFromGlobalAngle (angle_t visangle)']:
  p=s.index(k)
  info+=s[p:s.index('\n}',s.index("#endif",p) if "Scale" in k else p)+2].replace('R_',i+'_')+'\n'
info+='''
int main(void) {
 srand(42);
 for (int i=0; i<1200000; ++i) {
   int x=rand()%1800000001 - 900000000, y=rand()%1800000001-900000000;
   if (i<40000) { x=i%200-100; y=i/200-100; }
   else if (i<42000) {x=i-41000; y=(i%2 ? x:-x); }
   assert(old_PointToAngle(x,y)==new_PointToAngle(x,y));
   if (x||y) assert(old_PointToDist(x,y)==new_PointToDist(x,y));
   viewangle=(unsigned)rand()<<1;
   centerx=30+rand()%131;
   detailshift=rand()%2;
   projection=centerx<<16;
   rw_distance=rand()%2000000000;
   angle_t aa=viewangle + (rand()%0x40000000)-0x20000000;
   rw_normalangle = aa+(unsigned)rand()-0x40000000;
   assert(old_ScaleFromGlobalAngle(aa)==new_ScaleFromGlobalAngle(aa));
 }
 puts("1,200,000 viewpoints matched angle and scale, nonzero vectors also matched distance");
}
'''

orig=(base/'r_segs.c').read_text()
new=(newroot/'r_segs.c').read_text()
def code(s):
 a=s.index('void R_RenderSegLoop (void)')
 b=s.index('\n}',a)+2
 return s[a:b]
compare='''
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
typedef int fixed_t;
typedef unsigned int angle_t;
typedef unsigned char byte;
enum {FINEANGLES=8192,HEIGHTBITS=12,HEIGHTUNIT=1<<12,FRACBITS=16,ANGLETOFINESHIFT=19,LIGHTSCALESHIFT=12,MAXLIGHTSCALE=48};
static inline fixed_t FixedMul(fixed_t a,fixed_t b) {return ((long long)a*b)>>16;}
typedef struct {unsigned char top[320],bottom[320];} plane;
typedef struct {int x,yl,yh,iscale,mid,src,light;} call;
typedef struct {
    short high[320],low[320],masks[320];
    plane floor,ceiling;
    call calls[640];
    int n;
} state;
state test;
#define floorplane (&test.floor)
#define ceilingplane (&test.ceiling)
#define ceilingclip test.high
#define floorclip test.low
short *maskedtexturecol;
int markfloor,markceiling,segtextured,midtexture,toptexture,bottomtexture,maskedtexture;
int rw_x,rw_stopx,rw_offset,rw_distance,rw_scale,rw_scalestep,rw_midtexturemid,rw_toptexturemid,rw_bottomtexturemid;
int topfrac,topstep,bottomfrac,bottomstep,pixlow,pixlowstep,pixhigh,pixhighstep;
int finetangent[4096],walllights[MAXLIGHTSCALE],viewheight;
angle_t xtoviewangle[320],rw_centerangle;
int dc_colormap,dc_x,dc_yl,dc_yh,dc_iscale,dc_texturemid,dc_source;
int R_GetColumn(int t,int c){return t*1000000+c;}
int R_ResidentColumn(int t,int c){return R_GetColumn(t,c);}
void colfunc(void) {
    if (dc_yl>dc_yh) return;
    assert(test.n<640 && dc_x>=0 && dc_x<320 && dc_yh<viewheight && dc_yl>=0);
    test.calls[test.n++]=(call){dc_x,dc_yl,dc_yh,dc_iscale,dc_texturemid,dc_source,dc_colormap};
}
'''
compare+=code(orig).replace('R_RenderSegLoop','original')+'\n'
compare+=code(new).replace('R_RenderSegLoop','optimized')+'\n'
compare+='''
void initialize(unsigned seed){
    memset(&test,0, sizeof(test));
    srand(seed);
    int sizes[]={160,75,100,168,126,200};
    viewheight=sizes[rand()%6];
    rw_x=rand()%320;
    rw_stopx=rw_x+1+rand()%(320-rw_x);
    topfrac=(rand()%400-100)*HEIGHTUNIT;
    bottomfrac=topfrac+rand()%(300*HEIGHTUNIT);
    topstep=rand()%4096-2048;
    bottomstep=rand()%4096-2048;
    pixhigh=topfrac+rand()%(300*HEIGHTUNIT);
    pixlow=bottomfrac-rand()%(300*HEIGHTUNIT);
    pixhighstep=rand()%4096-2048;
    pixlowstep=rand()%4096-2048;
    markceiling=rand()%2;
    markfloor=rand()%2;
    midtexture=rand()%3==0;
    toptexture=midtexture?0:rand()%2;
    bottomtexture=midtexture?0:rand()%2;
    maskedtexture=midtexture?0:rand()%2;
    maskedtexturecol=test.masks;
    segtextured=midtexture|toptexture|bottomtexture|maskedtexture;
    rw_midtexturemid=rand();rw_toptexturemid=rand();rw_bottomtexturemid=rand();
    rw_offset=rand()%1000000;
    rw_distance=rand()%1000000;
    rw_scale=50000+rand()%700000;rw_scalestep=rand()%2?rand()%201-100:0;
    rw_centerangle=rand()%0x40000000u;
    for(int i=rw_x;i<rw_stopx;++i){
        ceilingclip[i]=rand()%(viewheight+2)-1;
        floorclip[i]=rand()%(viewheight+2)-1;
        xtoviewangle[i]=rand()%0x40000000u;
    }
}
int main(void) {
    srand(54);
    for(int i=0;i<4096;++i) finetangent[i]=rand()%10000000;
    for(int i=0;i<MAXLIGHTSCALE;++i)walllights[i]=i;
    state saved;
    unsigned long long cols=0;
    for(unsigned i=0;i<100000;++i){
        initialize(i);
        original();
        saved=test;
        cols+=test.n;
        initialize(i);
        optimized();
        assert(!memcmp(&saved,&test,sizeof(saved)));
    }
    printf("100,000 randomized ranges matched, %llu visible wall columns\\n",cols);
}
'''


with tempfile.TemporaryDirectory() as tmp:
    for label,src,flags in [
        ('wall',compare,['-fno-omit-frame-pointer','-fsanitize=address,undefined','-fno-sanitize-recover']),
        ('geometry',info,['-DFD_RENDER_FAST','-fwrapv',str(newroot/'tables.c')])]:
        c=Path(tmp)/(label+'.c')
        exe=Path(tmp)/label
        c.write_text(src)
        subprocess.run([os.environ.get("CC_HOST","gcc"),"-O1","-I"+str(newroot),str(c),*flags,"-o",str(exe)],check=True)
        subprocess.run([str(exe)],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
