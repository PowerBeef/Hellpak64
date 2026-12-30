#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""checkglow.py FOLDER: the right colors glow, and as much as they should.

Up to 0.17 a table by hand said what each color of the palette gives to the light
around it. Now it follows from the color itself, see fd_glow_mark in fdtone.c and Add
in rsp_light.S. This compares the two with the code of the cartridge, for the palette
of each WAD in the folder and every brightness step.
"""
from pathlib import Path
import os,struct,subprocess,sys,tempfile
root=Path(__file__).resolve().parents[1];src=root/'src'
video=(root/'vendor/doom/linuxdoom-1.10/v_video.c').read_text()
def lump(path,name):
    d=path.read_bytes();n,o=struct.unpack('<ii',d[4:12])
    for i in range(n):
        a,l,k=struct.unpack('<ii8s',d[o+16*i:o+16*i+16])
        if k.rstrip(b'\0')==name:return d[a:a+l]
wads=sorted(Path(sys.argv[1]).rglob('*.wad'));palettes={lump(w,b'PLAYPAL')[:768] for w in wads}
assert wads and palettes
gamma=video[video.index('byte gammatable[5][256]'):];gamma=gamma[:gamma.index('};')+2]
code=r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "v_video.h"
#include "fdtone.h"
#include "fdstream.h"
int usegamma,viewwidth=160,detailshift=1;
uint16_t fd_colors[256];
'''+gamma+r'''
#define E(r,g,b) ((r)|(g)<<5|(b)<<10)       // each from 0 to 7
static const uint16_t energy[256]={
    [4]=E(6,6,6), [48]=E(3,2,1),E(2,1,1), [80]=E(3,3,3),E(2,2,2),
    [112]=E(2,7,3),E(1,6,2),E(1,4,1),E(0,2,1), [160]=E(7,6,2),E(5,4,1),
    [168]=E(7,6,6),E(6,4,4),E(6,3,3), [171 ... 173]=E(6,2,1), [174 ... 176]=E(7,1,0), [177]=E(5,0,0),E(3,0,0),
    [192]=E(5,6,7), [193 ... 195]=E(3,4,7), [196 ... 198]=E(1,3,7), [199 ... 200]=E(0,2,7), [201]=E(0,1,4),
    [208]=E(7,7,6), [209 ... 211]=E(7,5,3), [212 ... 214]=E(7,4,1), [215 ... 216]=E(7,3,0), [217]=E(4,1,0),E(2,1,0),
    [224 ... 226]=E(7,7,4), [227 ... 231]=E(7,6,1), [248]=E(7,4,1),E(7,6,1),E(7,3,7),E(6,1,7),
};
static const byte palettes[][768]={PALETTES};
int main(void){
    int most=0,sum=0,n=0;
    for(unsigned k=0;k<sizeof palettes/sizeof *palettes;k++)for(usegamma=0;usegamma<5;usegamma++){
        const byte *g=gammatable[usegamma],*p=palettes[k];
        for(int i=0;i<256;i++,p+=3)fd_colors[i]=(g[p[0]]>>3)<<11|(g[p[1]]>>3)<<6|(g[p[2]]>>3)<<1|1;
        fd_tone_setup();
        int glowing=0;
        for(int i=0;i<256;i++){
            if(i==FD_HOLE)continue;
            const uint16_t c=fd_glow_mark(i);
            const int part[3]={c>>11,c>>6&31,c>>1&31};
            int peak=part[0]>part[1]?part[0]:part[1];
            if(part[2]>peak)peak=part[2];
            // The two lightest browns gave a little by hand and give nothing now.
            if(!(c&1)!=(energy[i] && i!=48 && i!=49)){printf("color %d\n",i);return 1;}
            if(c&1)continue;
            glowing+=peak>fd_glow_from;
            for(int j=0;j<3;j++){
                const int gives=fd_glow_part(part[j],peak,fd_glow_from,fd_glow_gain),off=abs(gives-(energy[i]>>5*j&31));
                if(gives<0 || gives>7){printf("color %d gives %d\\n",i,gives);return 1;}
                sum+=off;n++;
                if(off>most)most=off;
                if(off>LIMIT){printf("color %d at brightness %d: part %d gives %d instead of %d\\n",i,usegamma,j,gives,energy[i]>>5*j&31);return 1;}
            }
        }
        if(glowing<40){printf("%d colors glow at brightness %d\\n",glowing,usegamma);return 1;}
    }
    printf("PASS bright colors glow as they did by hand: %.3f of 7 off on average, %d at most, at 5 brightness steps\\n",(double)sum/n,most);
}
'''.replace('PALETTES',','.join('{'+','.join(map(str,p))+'}' for p in sorted(palettes))).replace('LIMIT',os.getenv('LIMIT','3')).replace('\\\\n','\\n')
with tempfile.TemporaryDirectory() as t:
    (Path(t)/'glow.c').write_text(code)
    subprocess.run([os.getenv('CC_HOST','cc'),'-std=gnu11','-O1','-w','-fcommon','-DNORMALUNIX','-DLINUX','-fsanitize=address,undefined','-fno-sanitize-recover','-fno-sanitize=shift','-I'+str(src),'-I'+str(root/'vendor/doom/linuxdoom-1.10'),t+'/glow.c',str(src/'fdtone.c'),'-o',t+'/glow','-lm'],check=True)
    sys.exit(subprocess.run([t+'/glow'],env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0')).returncode)
