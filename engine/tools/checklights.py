#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the same emitter, occlusion, clip and per-viewport code on the host."""
from pathlib import Path
import tempfile,subprocess,os
src=Path(__file__).resolve().parents[1]/'src'
fx=(src/'fdfx.c').read_text()
code=r'''
#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
typedef int fixed_t;
typedef struct {int x,y;} vertex_t;
typedef struct {int floorheight,ceilingheight;} sector_t;
typedef struct {vertex_t *v1,*v2;sector_t *frontsector,*backsector;int bbox[4],flags,sidenum[2];} line_t;
typedef struct {int midtexture;} side_t;
typedef struct {int x,y,z,height,sprite,frame;} mobj_t;
typedef struct {mobj_t *mo;int readyweapon,extralight;} player_t;
enum{BOXTOP,BOXBOTTOM,BOXLEFT,BOXRIGHT,ML_TWOSIDED=4,wp_plasma=5,wp_bfg=6,
     FF_FULLBRIGHT=0x8000,FF_FRAMEMASK=0x7fff,FRACUNIT=1<<16};
// Sprite 1 shines, sprite 0 does not.
typedef struct { int radius,alpha; unsigned color; } fd_source_t;
static fd_source_t fd_halo_source(int n){return (n&0xffff)==2?(fd_source_t){20,64,0xff8040}:(fd_source_t){0};}
#include "fdvisibility.h"
#include "fdlight.h"
static int bmaporgx,bmaporgy,bmapwidth=1,bmapheight=1;
static int fd_pads=4,fd_bloom=1,gametic=300,flash[4],tone[4];
static uint16_t inv[512];
static line_t lines[200];
static int numlines;
static player_t players[4];
static side_t sides[2];
static short blockmap[1],blockmaplump[260];
static unsigned fd_live_lights_dummy;
unsigned fd_live_lights;
fd_window fd_windows[4],*fd_capture;
enum {COLS=32,ROWS=17};
typedef struct { uint8_t red[COLS],green[COLS],blue[COLS],weight[COLS]; } fd_spot_row;
static int viewx,viewy,viewcos=65536,viewsin;
#define FD_COUNT(x) do{x;}while(0)
#define fd_writeback(p,n) (void)0
#define COLOR(o) ((unsigned)(o).color[0]<<16|(o).color[1]<<8|(o).color[2])
'''
code+=fx[fx.index('enum { MAX_EDGES'):fx.index('// Quantities below')]
code+='static int detailshift;static uint8_t wall[4][COLS];\n'+fx[fx.index('static uint8_t *depths'):fx.index('// Called while the DP still draws the view. Only')]
code+=fx[fx.index('// Light of shots on the walls'):fx.index('// Where the cells of each view are')]
code+=r'''
// The nearest solid wall at the middle column of each cell, asked column by column
static void cells(void){
    static const struct { int pads,shift,width; } kinds[]={{1,0,320},{1,1,160},{2,1,160},{4,1,80}};
    int marks=0;
    for(int n=0;n<200000;n++){
        const int k=n&3,columns=kinds[k].width,wide=kinds[k].shift?5:10;
        uint8_t plain[COLS]={0};
        fd_pads=kinds[k].pads;detailshift=kinds[k].shift;
        fd_light_begin(n&3);
        for(int i=rand()%6;i>=0;i--){
            const int x1=rand()%columns,x2=x1+(rand()%3?rand()%4:rand()%columns),last=x2<columns?x2:columns-1;
            const int scale=1+(rand()%2?rand()%4000000:rand()%200000),end=1+rand()%200000,step=last>x1?(end-scale)/(last-x1):0;
            fd_light_wall(x1,last,scale,step);
            for(int c=wide/2,cell=0;c<columns;c+=wide,cell++)if(c>=x1 && c<=last){
                int v=(scale+(c-x1)*step)>>(fd_pads>2?9:10);
                if(v>160)v=160;
                if(v>plain[cell])plain[cell]=v;
                marks++;
            }
        }
        assert(!memcmp(plain,wall[n&3],COLS));
    }
    printf("PASS the depth of 200000 views, %d walls in the middle of a cell\n",marks);
}
static int64_t turn(int a,int b,int c,int d,int e,int f){
    return (int64_t)(c-a)*(f-b)-(int64_t)(d-b)*(e-a);
}
static int oracle(int a,int b,int c,int d,int x,int y){
    int l=x<0?x:0,h=x>0?x:0,u=y<0?y:0,v=y>0?y:0;
    if((a<l&&c<l)||(a>h&&c>h)||(b<u&&d<u)||(b>v&&d>v))return 0;
    int o=fd_sign(turn(a,b,c,d,0,0)),p=fd_sign(turn(a,b,c,d,x,y));
    int q=fd_sign(turn(0,0,x,y,a,b)),r=fd_sign(turn(0,0,x,y,c,d));
    // An emitter sitting exactly on a passable threshold can illuminate
    // either side. A contact solely at the source does not traverse an
    // opening. For collinear overlap we conservatively retain contact.
    if(o==0 && (q||r))return 0;
    return o*p<=0 && q*r<=0;
}
static int val(int n){return rand()%(2*n+1)-n;}
// Every light with every beam, and every cell with every light
static int plain(int view,int w,int h,int lines,fd_spot_row *to){
    int any=0;
    memset(to,0,h*sizeof *to);
    fd_window *win=fd_windows+view;
    for(int k=0;k<w;k++){
        spot list[4];int n=0;
        if(!(win->mask&(1u<<k)))continue;
        fd_beam *b=&win->ray[k];
        for(int i=0;i<LIGHTS && n<4;i++){
            if(!(fd_live_lights&(1u<<i)))continue;
            emitter *s=&lights[i];
            int dx=b->x-s->x,dy=b->y-s->y,weight=fd_envelope(dx,dy,gametic-1-s->tic);
            if(!weight)continue;
            weight=(weight*transfer(s,b->face,dx,dy)>>8)*s->strength>>8;
            if(!weight)continue;
            list[n++]=(spot){b->top,b->bottom,win->horizon+((int64_t)(win->z-s->z)*b->scale*6/5>>16),weight,{s->color>>16,s->color>>8,s->color}};
        }
        for(int j=0;j<h;j++){
            const int row=(2*j+1)*lines/(2*h);
            int remaining=55,c[3]={0};
            for(int i=0;i<n;i++){
                if(row<list[i].top||row>list[i].bottom)continue;
                const int falloff=64-abs(row-list[i].centre)*5/6;
                if(falloff<=0)continue;
                int amount=(list[i].weight*falloff)>>6;
                if(amount>remaining)amount=remaining;
                remaining-=amount;
                for(int q=0;q<3;q++)c[q]+=amount*list[i].color[q];
            }
            const int all=55-remaining;
            if(!all)continue;
            to[j].red[k]=c[0]/all;to[j].green[k]=c[1]/all;to[j].blue[k]=c[2]/all;to[j].weight[k]=all;any=1;
        }
    }
    return any;
}
#include <math.h>
static void views(void){
    static fd_spot_row a[ROWS],b[ROWS];
    int lit=0,unseen=0,looked=0,mixed=0;
    numlines=0;blockmaplump[1]=-1;gametic++;
    for(int n=0;n<200000;n++){
        const int far=n%3?200:4000;
        viewx=val(2000)*65536+(rand()&65535);viewy=val(2000)*65536+(rand()&65535);
        const double angle=rand()*(6.283185307/RAND_MAX);
        viewcos=(int)(cos(angle)*65536);viewsin=(int)(sin(angle)*65536);
        fd_live_lights=0;
        for(int i=0;i<LIGHTS;i++){
            if(rand()%3)continue;
            fd_live_lights|=1u<<i;
            lights[i].x=(viewx>>16)+val(far);lights[i].y=(viewy>>16)+val(far);lights[i].z=val(64);
            lights[i].tic=gametic-1;lights[i].count=0;lights[i].strength=rand()%257;lights[i].color=rand()&0xffffff;
        }
        const int view=n&3,w=n&4?16:32,h=n&8?8:17,lines=h==8?101:203;
        fd_begin_visibility(view);
        looked++;unseen+=fd_live_lights && !fd_capture;
        const fd_window box=fd_windows[view];if(n&16)fd_capture_all();
        // Beams wherever this camera can see
        fd_window *q=fd_windows+view;q->horizon=lines/2+val(20);q->z=val(64);q->mask=0;
        int out[32]={0};
        for(int k=0;k<w;k++){
            if(rand()%5==0)continue;
            const double t=(k*2+1-w)/(double)w,ahead=rand()%(far*2)+1;
            q->mask|=1u<<k;
            const int top=rand()%lines;
            const int bx=(int)((viewx/65536.)+ahead*(viewcos/65536.+t*viewsin/65536.)),by=(int)((viewy/65536.)+ahead*(viewsin/65536.-t*viewcos/65536.));
            out[k]=bx<box.left||bx>box.right||by<box.low||by>box.high;
            q->ray[k]=(fd_beam){NULL,rand()%200000+500,
                bx,by,top,top+rand()%(lines-top)};
        }
        memset(a,0,sizeof a);memset(b,0,sizeof b);
        const int y=plain(view,w,h,lines,b);
        for(int k=0;k<w;k++)if(!(n&16) && out[k])q->mask&=~(1u<<k);
        const int x=light_walls(view,w,h,lines,a);
        assert(x==y && (!x || !memcmp(a,b,h*sizeof *a)));
        lit+=x;
        for(int k=0;k<w;k++)mixed+=counts[k]>1 && x;
    }
    assert(lit>50000 && unseen>10000 && mixed>50000);
    printf("PASS the light of up to %d lights in %d views, %d of them lit, %d without a light in reach\n",LIGHTS,looked,lit,unseen);
}
int main(void){
    srand(5);
    int tried=0,kept=0,met=0;
    for(int i=0;i<300000;i++){
        int n=i%2?65535:160;
        int a=val(n),b=val(n),c=val(n),d=val(n),x=val(128),y=val(128);
        if(i%6==0)a=x,b=y;
        if(i%11==0)c=0,d=0;
        if(i%13==0)a=x*2,b=y*2,c=x*3,d=y*3;
        if(!(x|y))x=1;
        fd_barrier e=fd_edge(a,b,c,d,0);
        const int want=oracle(a,b,c,d,x,y),near=fd_near_ray(&e,fd_reach_of(x,y));
        if(fd_crosses(&e,x,y)!=want || (want && !near)){fprintf(stderr,"Fail %d at %d %d %d %d %d %d got %d, near %d\n",i,a,b,c,d,x,y,fd_crosses(&e,x,y),near);abort();}
        if(!(i&1)){tried++;kept+=near;met+=want;}
        fd_reach none=fd_reach_of(0,0);assert(fd_near_ray(&e,none));
    }
    printf("%d of %d lines near a ray, %d cross it\n",kept,tried,met);assert(kept<tried*3/4 && kept>=met);
    vertex_t v[2]={{32<<16,0},{32<<16,64<<16}};
    sector_t sec[2]={{0,128<<16},{0,128<<16}};
    line_t wall={v,v+1,sec,sec+1,{64<<16,0,32<<16,32<<16},4,{0,1}};
    lines[0]=wall;
    mobj_t mo={8<<16,32<<16,0};
    players[0]=(player_t){&mo,wp_plasma,0};
    blockmaplump[0]=0;blockmaplump[1]=0;blockmaplump[2]=0;blockmaplump[3]=-1;numlines=1;
    fd_light_tick(1);fd_muzzle(players);gametic++;fd_light_tick(0);
    assert(fd_live_lights==1 && lights[0].count==1);
    for(int i=0;i<4;i++){
        fd_begin_visibility(i);
        assert(fd_capture==fd_windows+i);
        fd_capture->mask=5;
        fd_capture->horizon=50;fd_capture->z=32;
        fd_capture->ray[0]=fd_capture->ray[2]=(fd_beam){lines+1,65536,56,32,15,76};
    }
    for(int i=3;i>=0;i--){
        illuminate(i,16);
        assert(counts[0]==1 && counts[1]==0 && counts[2]==1);
        spot a=spill[0][0];assert(a.top==15 && a.bottom==76 && a.centre==50 && COLOR(a)==0x50a8ff);
    }
    assert(fd_rdp_other_hits==6);
    int peak=spill[0][0].weight;
    sec[1].ceilingheight=40<<16;
    illuminate(1,16);assert(counts[0]==1 && spill[0][0].weight<peak);
    sec[1].ceilingheight=0;
    illuminate(1,16);assert(!counts[0]);
    sec[1].ceilingheight=128<<16;
    sides[1].midtexture=1;
    illuminate(1,16);assert(!counts[0]);sides[1].midtexture=0;
    lines[0].backsector=NULL;
    illuminate(1,16);assert(!counts[0]);lines[0]=wall;
    lines[1]=wall;numlines=2;blockmaplump[2]=1;
    fd_muzzle(players);gametic++;fd_light_tick(0);
    fd_windows[1].ray[0].face=lines+2;
    illuminate(1,16);assert(!counts[0]);
    fd_begin_visibility(0);assert(!fd_windows[0].mask && fd_windows[1].mask==5);
    for(int i=0;i<5;i++){gametic++;fd_light_tick(0);}
    assert(!fd_live_lights);
    fd_barrier edge=fd_edge(-65535,128,65535,128,0);
    assert(fd_hits_disk(&edge));
    edge=fd_edge(-65535,129,65535,129,0);assert(!fd_hits_disk(&edge));
    edge=fd_edge(65535,0,0,65535,0);assert(!fd_hits_disk(&edge));
    edge=fd_edge(0,-128,0,-128,0);assert(fd_hits_disk(&edge));
    edge=fd_edge(1,-128,1,-128,0);assert(!fd_hits_disk(&edge));
    for(int i=0;i<=MAX_EDGES;i++){
        lines[i]=wall;
        lines[i].backsector=sec; // pass-through self-reference
        blockmaplump[i+1]=i;
    }
    numlines=MAX_EDGES;blockmaplump[numlines+1]=-1;fd_muzzle(players);
    assert(fd_live_lights==1 && lights[0].count==MAX_EDGES);
    assert(transfer(lights,NULL,48,0)==256);
    lines[MAX_EDGES-1].backsector=sec+1;
    assert(transfer(lights,NULL,48,0)==192);
    lines[MAX_EDGES-1].backsector=NULL;
    assert(!transfer(lights,NULL,48,0));
    assert(transfer(lights,lines+MAX_EDGES-1,48,0)==256);
    blockmaplump[++numlines]=MAX_EDGES;
    blockmaplump[numlines+1]=-1;fd_muzzle(players);
    assert(fd_rdp_light_overflow==1 && !fd_live_lights);
    // A point just inside the bounding square but outside the disk.
    vertex_t outside={128<<16,152<<16};
    for(int i=0;i<MAX_EDGES-1;i+=2)lines[i].v1=lines[i].v2=&outside;
    fd_muzzle(players);
    assert(fd_live_lights==1 && lights[0].count==97);
    assert(fd_line_of(lights[0].edges)==1 && lights[0].extra[0]==MAX_EDGES);
    // Shots: they live until they end, find their walls once in each place, and a
    // seventh gives no light.
    fd_clear_lights();gametic++;
    lines[0]=wall;numlines=1;blockmaplump[1]=0;blockmaplump[2]=-1;
    mobj_t shot[SHOTS+1];
    for(int i=0;i<=SHOTS;i++){shot[i]=(mobj_t){8<<16,32<<16,24<<16,16<<16,1,FF_FULLBRIGHT};fd_shot_begin(shot+i);}
    fd_light_tick(0);
    assert(fd_live_lights==63u<<MUZZLES);
    for(int i=0;i<SHOTS;i++)assert(lights[MUZZLES+i].count==-1 && lights[MUZZLES+i].z==32);
    fd_begin_visibility(2);fd_capture->mask=1;fd_capture->horizon=50;fd_capture->z=32;
    fd_capture->ray[0]=(fd_beam){lines+1,65536,56,32,15,76};
    illuminate(2,16);
    assert(counts[0]==4 && COLOR(spill[0][0])==0xff8040 && spill[0][0].centre==50);
    for(int i=0;i<4;i++)assert(lights[MUZZLES+i].count==1);
    assert(lights[MUZZLES+4].count==-1);
    int dim=spill[0][0].weight;assert(dim>0 && dim<peak);
    for(int i=0;i<40;i++){gametic++;fd_light_tick(0);}
    assert(fd_live_lights==63u<<MUZZLES && lights[MUZZLES].count==1);
    illuminate(2,16);assert(spill[0][0].weight==dim);
    shot[0].x+=1<<16;fd_light_tick(0);assert(lights[MUZZLES].count==-1);
    shot[0].x=(8+NEAR_SHOT)<<16;fd_light_tick(0);assert(fd_live_lights==62u<<MUZZLES);
    shot[1].sprite=0;shot[2].frame=0;fd_light_tick(0);assert(fd_live_lights==56u<<MUZZLES);
    for(int i=3;i<=SHOTS;i++)fd_shot_end(shot+i);
    assert(!fd_live_lights);
    fd_shot_begin(shot+SHOTS);fd_light_tick(0);assert(fd_live_lights==8u<<MUZZLES);
    fd_clear_lights();fd_light_tick(0);assert(!fd_live_lights);
    views();
    cells();
    puts("PASS 300000 ray tests, real line zero, duplicate list, disjoint windows, four views in reverse order, opening height, closed door, grate, solid wall, second boundary, tick expiry, disk compaction, 192 barriers, overload and shots");
}
'''
with tempfile.TemporaryDirectory() as q:
    p=Path(q)
    (p/'test.c').write_text(code)
    subprocess.run([os.getenv('CC_HOST','cc'),'-std=c11','-O2','-fsanitize=address,undefined','-fno-sanitize-recover','-I'+str(src),str(p/'test.c'),'-o',p/'test','-lm'],check=True)
    subprocess.run([p/'test'],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
