#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check src/fdmotion.c: what lies between two steps, and that nothing stays."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
source=r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fdmotion.c"
int gametic,fd_pads=2;
player_t players[MAXPLAYERS];
static int invalid,live,turned;
void R_InvalidateProjections(void){invalid++;}
int fd_input_turning(int pad,uint32_t age,int *turn){*turn=turned;return live;}
uint32_t fd_pace_delay(void){return 0;}
void fd_pace_view(void){}
static sector_t rooms[80];
static fixed_t x,y,z;static angle_t a;
static void step(void){fd_motion_step();}
int main(void){
    static mobj_t one,two;
    int cases=0;
    srand(12);
    for(int run=0;run<20000;run++){
        // One step: player 1 walks or is teleported, player 2 stands still,
        // some sectors move, some of them twice.
        mobj_t *m=&one;
        one.player=players;two.player=players+1;
        players[0].mo=&one;players[1].mo=&two;
        one.moved=two.moved=FD_STILL;
        gametic=1+rand()%100000;
        one.x=(rand()%8000-4000)<<16|(rand()&65535);one.y=(rand()%8000-4000)<<16;one.z=(rand()%500)<<16;
        one.angle=rand()*7u;two=(mobj_t){.x=5,.y=6,.z=7,.angle=8,.moved=FD_STILL,.player=players+1};
        one.reactiontime=0;
        players[0].viewz=one.z+(41<<16);players[1].viewz=99;
        players[0].playerstate=PST_LIVE;
        for(int w=0;w<NUMPSPRITES;w++)players[0].psprites[w]=(pspdef_t){.sx=1<<16,.sy=32<<16};
        for(int i=0;i<80;i++)rooms[i]=(sector_t){.floorheight=(rand()%64)<<16,.ceilingheight=(100+rand()%64)<<16};
        const mobj_t before=one;const player_t was=players[0];
        sector_t old[80];memcpy(old,rooms,sizeof old);
        fd_motion_reset();step();
        const int jump=run%5==0,far=run%7==0;
        fd_before_move(m);m->x+=(rand()%2001-1000)*(far?70000:3000);
        fd_before_move(m);m->y+=(rand()%2001-1000)*3000;m->z+=(rand()%17-8)<<16;
        if(jump){fd_motion_jump(m);m->x=1<<20;m->y=1<<21;m->z=0;players[0].viewz=41<<16;m->angle=ANG90;}
        // Moving on after a teleport starts at the new place.
        const fixed_t landed=m->x;
        const int onward=jump && run%2;
        if(onward){fd_before_move(m);m->x+=8<<16;}
        if(!jump){m->angle+=rand()%20000000-10000000;players[0].viewz+=(rand()%9-4)<<16;}
        for(int w=0;w<NUMPSPRITES;w++){players[0].psprites[w].sx+=5<<16;players[0].psprites[w].sy-=6<<16;}
        const int count=rand()%80;
        for(int i=0;i<count;i++){
            fd_before_sector(rooms+i);rooms[i].floorheight+=(rand()%5)<<16;
            fd_before_sector(rooms+i);rooms[i].ceilingheight-=(rand()%5)<<16;
        }
        gametic++;
        const mobj_t now=one;const player_t is=players[0];
        sector_t fresh[80];memcpy(fresh,rooms,sizeof fresh);
        for(int k=0;k<4;k++){
            const int part=k==3?256:rand()%256;
            live=rand()&1;turned=rand()%3000-1500;
            const int seen=invalid;
            fd_motion_draw(part);
            fd_motion_view(players,&x,&y,&z,&a);
#define MIX(from,to) (abs((to)-(from))>64*FRACUNIT?(to):(from)+(int)(((int64_t)((to)-(from))*part)>>8))
            if(part==256){
                assert(x==now.x&&y==now.y&&z==is.viewz&&a==now.angle&&invalid==seen&&!memcmp(rooms,fresh,sizeof rooms));
            }else{
                assert((invalid>seen)==(count>0));
                if(jump){
                    assert(x==(onward?MIX(landed,now.x):now.x)&&y==now.y&&z==is.viewz&&a==now.angle);
                }else{
                    assert(abs(x-MIX(before.x,now.x))<=1&&abs(y-MIX(before.y,now.y))<=1&&abs(z-MIX(was.viewz,is.viewz))<=1);
                    const int turn=(int)(now.angle-before.angle);
                    if(live)assert(a==now.angle+((unsigned)turned<<16));
                    else assert(abs((int)(a-(before.angle+(int)(((int64_t)turn*part)>>8))))<=1);
                }
                for(int i=0;i<80;i++){
                    const int moved=i<count && i<64;
                    assert(abs(rooms[i].floorheight-(moved?MIX(old[i].floorheight,fresh[i].floorheight):fresh[i].floorheight))<=1);
                    assert(abs(rooms[i].ceilingheight-(moved?MIX(old[i].ceilingheight,fresh[i].ceilingheight):fresh[i].ceilingheight))<=1);
                }
                fd_motion_weapon(players,&players[0].psprites[ps_flash],&x,&y);
                assert(jump?x==6<<16&&y==26<<16:abs(x-MIX(1<<16,6<<16))<=1&&abs(y-MIX(32<<16,26<<16))<=1);
                // Whoever stands still does not even look for an old position.
                assert(!fd_moving(&two));
                fd_motion_view(players+1,&x,&y,&z,&a);assert(x==5&&y==6&&z==99);
            }
            fd_motion_done();
            assert(fd_alpha==256&&!memcmp(rooms,fresh,sizeof rooms)&&!memcmp(&one,&now,sizeof one)&&!memcmp(players,&is,sizeof is));
            cases++;
        }
        // Two steps later the old positions no longer count.
        step();gametic++;
        fd_motion_draw(100);
        assert(!fd_moving(&one)&&!memcmp(rooms,fresh,sizeof rooms));
        fd_motion_done();
        // A new map forgets everything.
        fd_motion_reset();fd_motion_draw(100);live=0;
        fd_motion_view(players,&x,&y,&z,&a);assert(x==now.x&&z==is.viewz&&a==now.angle);
        fd_motion_done();
    }
    // Waiting after a teleport or lying dead does not turn with the stick.
    one.reactiontime=5;step();gametic++;live=1;turned=900;
    fd_motion_draw(100);fd_motion_view(players,&x,&y,&z,&a);assert(a==one.angle);
    printf("PASS %d moments between steps with teleports, lifts, turning and weapons\n",cases);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    (d/'rdk.h').write_text('#include <stdint.h>\ntypedef struct { unsigned raw; } joypad_buttons_t;\ntypedef struct { int x; } joypad_inputs_t;\n')
    (d/'driver.c').write_text(source)
    subprocess.run([os.getenv('CC_HOST','cc'),'-I'+tmp,'-I'+str(root/'vendor/doom/linuxdoom-1.10'),'-I'+str(root/'src'),'-DNORMALUNIX','-DLINUX','-std=gnu11','-O1','-w','-fcommon','-fwrapv','-fsanitize=address,undefined','-fno-sanitize-recover','-fno-sanitize=shift',str(d/'driver.c'),'-o',str(d/'motion')],check=True)
    subprocess.run([str(d/'motion')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
