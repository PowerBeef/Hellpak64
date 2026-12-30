#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the packed 4-bit copies of src/fdripple.c with the plain formula."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
source=r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
typedef unsigned char byte;
enum { FINEANGLES=8192, FRACBITS=16, FRACUNIT=65536 };
static int finesine[10240],gametic,firstflat=7;
int numflats=6;
typedef struct { char name[8]; } lumpinfo_t;
static lumpinfo_t names_[32],*lumpinfo=names_;
static int waits;
static void rspq_wait(void){waits++;}
#define fd_writeback(p,n) ((void)(p))
#define FD_POOL_H
static int fd_bank;
#include "fdripple.c"
static int turn(unsigned t,int size){return (int)floor(sin((t&255)/256.0*2*M_PI)*size+.5);}
static void swap(fd_flat_t *p){
#if __BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__
    uint32_t *a=(uint32_t*)p->near;for(int i=0;i<512;i++)a[i]=__builtin_bswap32(a[i]);
    uint16_t *b=(uint16_t*)p->middle;for(int i=0;i<256;i++)b[i]=__builtin_bswap16(b[i]);
#endif
}
int main(void){
    for(int i=0;i<10240;i++)finesine[i]=(int)(65536*sin((i+.5)*2*M_PI/8192));
    const char *n[]={"FLOOR0_1","NUKAGE3","FWATER1","SLIME08","SLIME09","BLOOD2"};
    for(int i=0;i<6;i++)strncpy(names_[7+i].name,n[i],8);
    fd_ripple_reset();
    assert(!fd_liquid[0]&&fd_liquid[1]&&fd_liquid[2]&&fd_liquid[3]&&!fd_liquid[4]&&fd_liquid[5]);
    static fd_flat_t flat[5] __attribute__((aligned(16)));
    static fd_flat_t plain[5];
    for(int f=0;f<5;f++){
        for(unsigned i=0;i<sizeof *flat;i++)((byte*)(flat+f))[i]=rand();
        plain[f]=flat[f];swap(flat+f);
    }
#define TEXEL(rows,w,y,x) ((rows)[(y)*(w)/2+(x)/2]>>((x)&1?0:4)&15)
    unsigned checked=0,off=0,overlaps=0;
    for(gametic=0;gametic<2000;gametic++){
        const unsigned t=gametic>>1;
        const fd_flat_t *kept[3];
        for(int f=0;f<3;f++){kept[f]=fd_ripple(f,flat+f);assert(kept[f]==fd_ripple(f,flat+f));}
        assert(kept[0]!=kept[1]&&kept[1]!=kept[2]&&kept[0]!=kept[2]);
        for(int f=0;f<3;f++){
            // The game reads whole big-endian words.
            static fd_flat_t out;
            out=*kept[f];swap(&out);
            const byte *a=out.near,*b=out.middle;
            for(int y=0;y<64;y++)for(int x=0;x<64;x++){
                int sx=(x+wave(y*8-t*7,3))&63,sy=(y+wave((x&~7)*4+t*5,2))&63;
                assert(TEXEL(a,64,y,x)==TEXEL(plain[f].near,64,sy,sx));
            }
            for(int y=0;y<32;y++)for(int x=0;x<32;x++){
                int sx=(x+wave(y*16-t*7,1))&31,sy=(y+wave((x&~3)*8+t*5,1))&31;
                assert(TEXEL(b,32,y,x)==TEXEL(plain[f].middle,32,sy,sx));
            }
            assert(!memcmp(kept[f]->far,flat[f].far,128+16));
            checked+=4096+1024;
        }
        // A fifth liquid has to wait for the RDP, exactly once.
        const int before=waits;
        fd_ripple(3,flat+3);assert(waits==before);
        fd_ripple(4,flat+4);assert(waits==before+1);
        fd_ripple_done();
        fd_ripple(4,flat+4);fd_ripple(3,flat+3);
        fd_ripple_done();
        // Two views in the works. What one shows must stay until it is done,
        // although the other one finishes and new game steps come.
        fd_bank=0;const fd_flat_t *shown=fd_ripple(1,flat+1);
        static fd_flat_t copy;copy=*shown;
        fd_bank=1;const fd_flat_t *same=fd_ripple(1,flat+1);assert(same==shown);
        fd_ripple(2,flat+2);fd_ripple_done();
        const int waited=waits;
        gametic+=2;fd_ripple(0,flat);fd_ripple(3,flat+3);fd_ripple_done();
        fd_ripple(4,flat+4);fd_ripple(2,flat+2);fd_ripple_done();gametic-=2;
        assert(waits==waited && !memcmp(&copy,shown,sizeof copy));overlaps++;
        fd_bank=0;fd_ripple_done();
    }
    for(int s=1;s<4;s++)for(unsigned t=0;t<256;t++){assert(abs(wave(t,s))<=s);off+=wave(t,s)!=turn(t,s);}
    assert(off<12);
    printf("PASS %u liquid texels over 2,000 game steps, seams and distance pages included, %u overlapping views\n",checked,overlaps);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    for name in ['doomdef.h','doomstat.h','r_local.h','tables.h','w_wad.h','i_system.h','rdk.h']:(d/name).touch()
    (d/'doomtype.h').write_text('')
    (d/'driver.c').write_text(source)
    subprocess.run([os.getenv('CC_HOST','cc'),'-I'+tmp,'-I'+str(root/'src'),'-std=gnu11','-O1','-fsanitize=address,undefined','-fno-sanitize-recover',str(d/'driver.c'),'-o',str(d/'ripple'),'-lm'],check=True)
    subprocess.run([str(d/'ripple')],check=True)
