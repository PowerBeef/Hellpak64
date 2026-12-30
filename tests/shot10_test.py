#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare real aim and shot paths with and without the early object filter.
Run python3 -B shot10_test.py /path/to/engine. No emulator or game data needed.
Builds the real Doom path functions and impact trigger dispatch. Test doubles
record the downstream effect, switch, mover and damage requests. Damage may
retire a target between pellets. No engine files are modified.
"""
import os,sys,tempfile,subprocess
from pathlib import Path
engine=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else Path('engine').resolve()
doom=engine/'vendor/doom/linuxdoom-1.10'
src=(doom/'p_map.c').read_text()
assert src.count('|PT_ATTACK')==2
spec=(doom/'p_spec.c').read_text()
a=spec.index('void\nP_ShootSpecialLine\n')
impact=spec[a:spec.index('\n}',a)+2]
code=r"""
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "doomdef.h"
#include "p_local.h"
#include "r_state.h"
int validcount,skyflatnum=99;
fixed_t *finecosine=finesine+FINEANGLES/4;
fixed_t topslope,bottomslope;
fixed_t FixedMul(fixed_t a,fixed_t b){return ((int64_t)a*b)>>16;}
fixed_t FixedDiv(fixed_t a,fixed_t b){
 if((abs(a)>>14)>=abs(b))return (a^b)<0?MININT:MAXINT;
 return ((int64_t)a*65536)/b;
}
int bmapwidth=4,bmapheight=1;
fixed_t bmaporgx,bmaporgy;
short offsets[4],wallids[]={0,-1},*blockmaplump=wallids,*blockmap=offsets;
static mobj_t *heads[4],actors[260];
mobj_t **blocklinks=heads;
static line_t wall;
line_t *lines=&wall;
static vertex_t v[2];
static sector_t room[2];
static player_t player;
static int impacts,switches,hits,blood,puff,hitid,seen;
static uint32_t digest;
static void event(unsigned x){digest=(digest^x)*16777619u;}
static void coords(int x,int y,int z){event(x);event(y);event(z);}
void P_DamageMobj(mobj_t *t,mobj_t *i,mobj_t *s,int d){
 assert(s==actors && i==s && t!=s && (t->flags&MF_SHOOTABLE));
 hits++;hitid=t-actors;event(100+hitid);event(d);
 if((t->health-=d)<=0)t->flags&=~MF_SHOOTABLE;
}
void P_SpawnPuff(int x,int y,int z){event(1);puff++;coords(x,y,z);}
void P_SpawnBlood(int x,int y,int z,int d){event(2);blood++;coords(x,y,z);event(d);}
int EV_DoFloor(line_t *l,floor_e t){assert(l==lines&&t==raiseFloor);impacts++;event(24);return 1;}
int EV_DoPlat(line_t *l,plattype_e t,int n){assert(l==lines&&t==raiseToNearestAndChange&&n==0);impacts++;event(47);return 1;}
int EV_DoDoor(line_t *l,vldoor_e t){assert(l==lines&&t==open);impacts++;event(46);return 1;}
void P_ChangeSwitchTexture(line_t *l,int repeat){
 assert(l==lines && repeat==(l->special==46));
 switches++;event(10+repeat);if(!repeat)l->special=0;
}
"""+impact+r"""
#define U(a) ((a)*FRACUNIT)
static void add(int id,int x,int flags,int life){
 int b=x/128;assert(b>=0 && b<4);
 mobj_t *m=actors+id;
 m->x=U(x);m->y=U(64);m->height=U(56);m->radius=U(12);m->health=life;
 m->flags=flags;m->bnext=heads[b];heads[b]=m;
}
static void setup(int special,int monster,int block,int clutter){
 memset(heads,0,sizeof heads);memset(actors,0,sizeof actors);memset(room,0,sizeof room);
 impacts=switches=hits=puff=blood=seen=0;hitid=-1;
 room[0].ceilingheight=room[1].ceilingheight=U(128);
 v[0]=(vertex_t){U(80),U(1)};v[1]=(vertex_t){U(80),U(127)};
 wall=(line_t){.v1=v,.v2=v+1,.x1=U(80),.y1=U(1),.dx=0,.dy=U(126),.flags=block?0:ML_TWOSIDED,.special=special,
               .frontsector=room,.backsector=block?NULL:room+1};
 add(0,24,MF_SHOOTABLE,100);actors->player=monster?NULL:&player;
 add(2,316,MF_SHOOTABLE|MF_NOBLOOD,600);
 add(1,154,MF_SHOOTABLE,5);
 for(int j=0;j<clutter;j++)add(4+j,32+(j%114),j&1?MF_CORPSE:0,0);
}
static boolean count_actor(intercept_t *i){assert(!i->isaline);seen++;return true;}
static int aim(angle_t a){
 fixed_t slope=P_AimLineAttack(actors,a,U(500));
 event(linetarget?(linetarget-actors+1):0);event(slope);event(topslope);event(bottomslope);return slope;
}
static void fire(angle_t a,int slope,int damage){
 P_LineAttack(actors,a,U(500),slope,damage);
 event(wall.special);event(hits);event(impacts);event(puff);event(blood);
}
static uint32_t seed=579;
static uint32_t next(void){return seed=seed*1664525u+1013904223u;}
int main(void){
 int specials[]={24,46,47};
 for(int s=0;s<3;s++)for(int monster=0;monster<2;monster++)for(int block=0;block<=1;block++){
   setup(specials[s],monster,block,180);
   aim(0);assert(linetarget==(block?NULL:actors+1));assert(!impacts&&!switches);
   int n=intercept_p-intercepts;
   assert(FILTER ? n==3 : n>175);
   fire(0,0,5);
   int allowed=!monster||s==1;
   assert(impacts==allowed&&switches==allowed);
   if(block){assert(!hits&&puff==1&&!blood);}
   else {assert(hits==1&&blood==1&&hitid==1);assert(!(actors[1].flags&MF_SHOOTABLE));}
   for(int j=1;j<20;j++)fire(0,0,5);
   assert(impacts==(s==1?20:allowed)&&switches==impacts);
   if(!block){assert(hits==20&&hitid==2&&puff==19&&blood==1);}
   else {assert(!hits&&puff==20&&!blood);}
   assert(P_PathTraverse(U(24),U(64),U(524),U(64),PT_ADDTHINGS,count_actor));
   assert(seen>=182);
 }
 setup(46,0,0,13);room[1].ceilingheight=U(8);aim(0);assert(!linetarget);
 fire(0,0,5);assert(impacts==1&&puff==1&&!hits);
 setup(46,0,0,12);add(3,154,MF_SHOOTABLE,5);aim(0);assert(linetarget==actors+3);
 fire(0,0,5);assert(hitid==3);fire(0,0,5);assert(hitid==1);
 setup(46,0,0,6);add(3,56,MF_SHOOTABLE,10);aim(0);assert(linetarget==actors+3);
 fire(0,0,5);assert(!impacts&&hitid==3);
 setup(24,0,0,3);fire(0,0,0);assert(!hits&&blood==1&&impacts==1);
 for(int i=0;i<1024;i++){
   setup(specials[i%3],i&1,i%5==0,next()%64);
   actors[1].z=U((int)(next()%128)-64);
   actors[2].z=U((int)(next()%64)-32);
   room[1].floorheight=U(next()%56);room[1].ceilingheight=U(32+next()%97);
   angle_t a=i%4?((next()%201)-100u)<<19:next();
   int slope=aim(a);
   for(int j=0;j<7;j++){
      unsigned da=(next()%155u-77u)<<19;
      int ds=((int)(next()%255)-127)*32,d=5*(1+next()%3);
      fire(a+da,slope+ds,d);
   }
 }
 printf("%08x\n",digest);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    t=Path(tmp)
    test=t/'test.c';test.write_text(code)
    out=[]
    for filtered in [False,True]:
        m=t/'map.c';m.write_text(src if filtered else src.replace('|PT_ATTACK',''))
        exe=t/'test'
        subprocess.run([os.getenv('CC_HOST','cc'),'-std=gnu11','-O0','-fwrapv','-fcommon','-no-pie',
          '-fsanitize=address,undefined','-fno-sanitize-recover','-ffunction-sections','-fdata-sections','-Wl,--gc-sections',
          '-DLINUX','-DNORMALUNIX','-DFILTER='+str(int(filtered)),'-I'+str(doom),'-I'+str(engine/'src'),str(test),str(m),str(doom/'p_maputl.c'),str(doom/'tables.c'),'-o',str(exe)],check=True)
        out.append(subprocess.check_output([str(exe)],env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0')))
    assert out[0]==out[1],out
    print("PASS aim, hit order, pellet retargeting, specials 24/46/47, generic traversal and 1,024 seven-shot comparisons.",out[0].decode().strip())
