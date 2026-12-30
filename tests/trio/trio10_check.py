"""Exercise the exact release board and strip code on a guarded CI8 canvas."""
import os,sys,subprocess,tempfile
from pathlib import Path
src=Path(sys.argv[1] if len(sys.argv)>1 else 'engine').resolve()/'src'
s=(src/'fdfront.c').read_text()
head=r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "fdui.inc"
#include "fdlayout.h"
typedef uint8_t byte;
enum { TICRATE=35 };
int fd_pads=3,fd_fraglimit=10,gamemap=1,leveltime;
byte canvas[64000],*screens[]={canvas}, old[64000];
#define data_cache_hit_writeback(x,y) ((void)0)
#define fd_writeback(x,y) ((void)0)
"""
body=s[s.index('static void small('):s.index('static int pane_left(int p)')]
tests=r"""
static void guards(void){
    for(int y=0;y<200;y++)for(int x=0;x<320;x++)
        if(y<100 || x<160)assert(canvas[y*320+x]==42);
}
static void draw(int p1,int p2,int p3,int sec){
    int f[3]={p1,p2,p3};
    leveltime=sec*TICRATE;
    for(int p=0;p<3;p++)update_strip(p,160, p?100:0,95,f[p]);
    trio_board();
}
int main(void){
    int limits[]={5,10,20,30},cases=0;
    for(int i=0;i<4;i++){
        trio_second=-1; gamemap=1+i; fd_fraglimit=limits[i];
        memset(canvas,42,sizeof(canvas));
        for(int f=-2;f<=fd_fraglimit;f++){
            draw(f,0,-3,1);
            for(int j=0;j<fd_fraglimit;j++){
                int x=160+37+j*BOARD_BAR/fd_fraglimit;
                assert(canvas[128*320+x]==(j<f?trio_accent[0]:105));
            }
            memcpy(old,canvas,sizeof(old)); draw(f,0,-3,1);
            assert(!memcmp(old,canvas,sizeof(old)));
            draw(f,0,-3,59);
            assert(memcmp(old,canvas,sizeof(old)));
            for(int y=0;y<200;y++)for(int x=0;x<320;x++){
                if(canvas[y*320+x]!=old[y*320+x])assert(x>=160+BOARD_RIGHT-52&&x<=304&&y>=104&&y<120);
            }
            // Nothing but background in the outer 5% that a CRT may hide.
            for(int y=102;y<200;y++)for(int x=160;x<320;x++)
                if(x>304 || y>190)assert(canvas[y*320+x]==7);
            for(int p=0;p<3;p++)assert(fd_score_pixels[160*12*p+160+fd_strip_left(p,160)-1]==trio_accent[p]);
            draw(0,f,f,6000); draw(0,-9999,f,60001);
            draw(f,0,-3,1); assert(!memcmp(old,canvas,sizeof(old)));
            guards(); cases++;
        }
    }
    printf("3P board and score strips passed %d guarded cases, including all targets, ties, penalties, cache reuse and clock rollover.\n",cases);
}
"""
with tempfile.TemporaryDirectory()as d:
    c=Path(d)/'board.c'; c.write_text(head+body+tests)
    exe=c.with_suffix('')
    subprocess.run(['cc','-std=gnu11','-O2','-no-pie','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I',str(src),str(c),'-o',str(exe)],check=True)
    subprocess.run([exe],env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'},check=True)
