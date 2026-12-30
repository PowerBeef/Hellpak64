#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the RDP cost model with the published measurements on a console.

Builds the command lists of playtendo's rdptime test on the host, adds up what
the model charges for each and compares the sum with the busy counter that a
real console reported (playtendo/console.csv). Needs a C++20 compiler.
-v prints every line.

The game draws rectangles without a depth buffer, loads textures and draws
triangles, all but those of the floors with upright sides like the ones of this
test. Since 0.17 it draws them into a 16-bit image, up to 0.16 into one of 8 bits.
For triangles in 16-bit images the model takes the time of each row from
rectangles and corrects it by what the triangles of whole games cost. Those have
slanted sides. Without the correction it comes closer to this test, and the walls
of the game are between the two. So the triangles are added up in three ways:
as they are, without the correction, and for an 8-bit image. Triangles with a
depth buffer are only printed.
"""
import csv,io,os,subprocess,sys,tempfile
from pathlib import Path
here=Path(__file__).resolve().parent
src=(here/'playtendo/rdptime.c').read_text()
FIT='kGameFlat[2] = {{-5.5, 0.29, 0.11}, {-5.8, 0.40, 0.41}}'
# Only the command lists and the table of tests. The rest needs a console.
tests=src[src.index('// ---------------------------------------------------------------- memoria'):src.index('#define NTESTS')]
driver='''
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <n64/cal/rdp_timing.hpp>
#define W 320
#define H 240
static uint64_t lists[1<<20],*cl=lists;static int cn;
static void put(uint64_t w){cl[cn++]=w;}
struct meas_t{int ok;};static meas_t run_list(){cn=0;return {};}
static uint8_t ram[8<<20];
#define fill_mem(...)
'''+tests+'''
#undef W
#undef H
int main(){
    addr_c=0x200000;addr_zs=0x260000;addr_zo=0x300000;addr_tex=0x2A0000;
    for(int bytes=2;bytes;bytes--)for(const auto &T:tests){
        cn=0;addr_z=T.zother?addr_zo:addr_zs;
        T.build(T.arg);put(0x29ull<<56);
        playtendo::pandora::RdpTiming model;
        double sum=playtendo::pandora::RdpTiming::kStartLatency;
        for(int i=0;i<cn;){
            const unsigned op=cl[i]>>56&63;
            if(op==0x3f && bytes==1)cl[i]=(cl[i]&~(3ull<<51))|1ull<<51;
            const int n=op>=8&&op<16?4+((op&4)?8:0)+((op&2)?8:0)+((op&1)?2:0):op==0x24||op==0x25?2:1;
            sum+=model.cost(cl+i,op);i+=n;
        }
        printf("%d,%s,%.0f\\n",bytes,T.name,sum);
    }
}
'''
console={r['test']:int(r['pipe_min']) for r in csv.DictReader(io.StringIO('\n'.join(l for l in (here/'playtendo/console.csv').read_text().splitlines() if l[0]!='#')))}
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp);(d/'n64/cal').mkdir(parents=True)
    (d/'n64/cal/rdp_timing.hpp').write_bytes((here/'playtendo/rdp_timing.hpp').read_bytes())
    model=(here/'playtendo/rdp_timing.cpp').read_text();assert model.count(FIT)==1
    (d/'driver.cpp').write_text(driver);out=''
    for plain in(0,1):
        (d/'n64/cal/rdp_timing.cpp').write_text(model.replace(FIT,'kGameFlat[2] = {}') if plain else model)
        subprocess.run([os.getenv('CXX','c++'),'-std=c++20','-O1','-w','-fpermissive','-I.','driver.cpp','n64/cal/rdp_timing.cpp','-o','t'],cwd=d,check=True)
        out+=''.join(('plain' if plain and l[0]=='2' else l[0])+l[1:]+'\n' for l in subprocess.run(['./t'],cwd=d,capture_output=True,text=True,check=True).stdout.splitlines() if not(plain and l[0]=='1'))
error=[];row=None;count=0;walls={'2':[],'plain':[],'1':[]}
for size,name,cost in(l.split(',') for l in out.splitlines()):
    e=(int(cost)-console[name])/console[name]
    if name.startswith(('tri0','tri2','tri4')) and '1x1' not in name:
        walls[size].append(e)
        if '-v' in sys.argv and size!='2':print(f"{name+(' 8-bit' if size=='1' else ' plain'):20}{console[name]:8} {cost:>8} {100*e:+6.1f}%")
    if size!='2':continue
    count+=1
    used=not(name.startswith('tri') or ' z' in name)
    if used:error.append(abs(e))
    if name=='tri0 1x1 x500':row=e
    if '-v' in sys.argv:print(f"{name:20}{console[name]:8} {cost:>8} {100*e:+6.1f}% {'not used by the game' if name.startswith(('tri1','tri7')) or ' z' in name else ''}")
error.sort()
span=lambda q:f'{100*min(q):+.0f} to {100*max(q):+.0f}%'
print('RDP cost model: %d console measurements of what the game draws besides triangles, median error %.1f%%, largest %.1f%%. Triangles of one row cost %.0f%% more than on the console. %d kinds of upright triangles, as walls use them: %s, or %s without the correction for games, and %s in an 8-bit image.'%(len(error),100*error[len(error)//2],100*error[-1],100*row,len(walls['1']),span(walls['2']),span(walls['plain']),span(walls['1'])))
assert count==52 and len(error)==31 and error[-1]<.06 and 0<=row<.2 and all(len(q)==7 for q in walls.values())
assert max(map(abs,walls['1']))<.12 and max(map(abs,walls['plain']))<.25
