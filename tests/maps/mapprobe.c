// SPDX-License-Identifier: GPL-2.0-or-later
// Headless diagnostic ROM only. The renderer and play simulation are unmodified.
#include <stdio.h>
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "g_game.h"
#include "r_local.h"
#include "z_zone.h"
#include "i_video.h"
#include "i_system.h"
#include "v_video.h"
#include "w_wad.h"
#include "fdvisibility.h"
#if __has_include("fdmarks.h")
#include "fdmarks.h"
#endif
#include <rdk.h>
extern int fd_mode,fd_pads,fd_map,fd_skill,fd_episode,fd_turbo,fd_fast,fd_bloom,fd_rdp;
extern byte *ylookup[];
extern int columnofs[],fuzzpos;
extern void fd_light_tick(int),fd_muzzle(player_t*),fd_present_join(void);
extern unsigned fd_rdp_lit_cells,fd_rdp_shots,fd_rdp_light_hits,fd_rdp_light_crossings,
    fd_rdp_other_hits,fd_rdp_light_overflow,fd_rdp_light_blocked;
volatile uint32_t fd_probe[64] __attribute__((aligned(16)));
static int seq;
static void report(int phase) {
    fd_probe[0]=0xf64012a5;fd_probe[1]=seq;fd_probe[2]=phase;
    fd_probe[3]=fd_mode;fd_probe[4]=fd_episode;fd_probe[5]=fd_map;
    data_cache_hit_writeback((void *)fd_probe,sizeof fd_probe);
}
void __wrap_fd_launch(void){
    if(seq==200){report(100);for(;;){}}
    int n=seq%100;
    fd_mode=n>=68?2:n>=36?1:0;
    fd_pads=fd_mode==2?4:1;
    fd_skill=3;fd_turbo=0;fd_rdp=fd_fast=fd_bloom=1;
    fd_episode=fd_map=1;report(1);
}
// FNV-1a over individual big-endian bytes. Mixing whole words can
// cancel four simultaneous 90 degree turns in the high bits of the angle.
static void fold(int k,uint32_t v){
    uint32_t h=fd_probe[k];
    for(int s=24;s>=0;s-=8)h=(h^((v>>s)&255u))*16777619u;
    fd_probe[k]=h;
}
static void camera(int i) {
    player_t *p=&players[i];
    displayplayer=i;
    int x=fd_pads==1?0:(i&1)*160, y=fd_pads==1?0:(i>>1)*100;
    for(int j=0;j<viewheight;j++)ylookup[j]=screens[0]+(j+y)*320;
    for(int j=0;j<viewwidth;j++)columnofs[j]=j+x;
    fold(8,p->mo->x);fold(8,p->mo->y);fold(8,p->mo->z);
    fold(8,p->mo->angle);fold(8,p->viewz);fold(8,p->health);
    fd_window others[4],first;
    memcpy(others,fd_windows,sizeof others);
    int before=fuzzpos,after=0;
    memcpy(screens[1],screens[0],64000);
    for(int pass=0;pass<3;pass++){
        if(pass){
            memcpy(screens[0],screens[1],64000);
#ifdef FD_MARKS_H
            // This diagnostic just replaced pixels outside the masked bands.
            fd_dirty_all(i);
#endif
            fuzzpos=before;
        }
        R_RenderPlayerView(p);
        for(int j=0;j<fd_pads;j++)
            if(j!=i && memcmp(others+j,fd_windows+j,sizeof first))fd_probe[20]++;
        fd_window *w=fd_windows+i;
        if(fd_capture || (fd_pads==4 && w->mask>>16))fd_probe[21]++;
        if(pass){
            if(memcmp(screens[2],screens[0],64000)||fuzzpos!=after)fd_probe[22]++;
            if(memcmp(&first,w,sizeof first))fd_probe[23]++;
            continue;
        }
        first=*w;after=fuzzpos;
        memcpy(screens[2],screens[0],64000);
        fold(9,w->mask);fold(9,w->z);fold(9,w->horizon);
        for(int k=0;k<FD_BEAMS;k++)if(w->mask&(1u<<k)){
            fd_beam *s=w->ray+k;
            fd_probe[10]++;
            if(s->top<0 || s->bottom<s->top || s->bottom>=viewheight ||
               s->scale<=0 || s->face<lines || s->face>=lines+numlines ||
               s->face->backsector){fd_probe[21]++;continue;}
            fold(9,k);fold(9,s->face-lines);fold(9,s->top);fold(9,s->bottom);
            fold(9,s->scale);fold(9,s->x);fold(9,s->y);
        }
    }
    fd_probe[11]++;
}
static void step(int motion,int fire){
    for(int i=0;i<fd_pads;i++){
        ticcmd_t *cmd=&netcmds[i][(gametic/ticdup)%BACKUPTICS];
        memset(cmd,0,sizeof *cmd);
        if(motion){
            cmd->forwardmove=motion<=12?38:22;
            cmd->sidemove=(i&1)?-12:12;
            cmd->angleturn=(i&1)?-340:340;
            if(motion==12)cmd->buttons=BT_USE;
        }
    }
    G_Ticker();
    if(fire)for(int f=0;f<fd_pads;f++)fd_muzzle(&players[f]);
    gametic++;
    fd_light_tick(0);
}
void __wrap_fd_loop(void){
    int first=seq,stop=first+(fd_mode==0?36:32);
    I_SetPalette(W_CacheLumpName("PLAYPAL",PU_CACHE));
    for(;seq<stop;seq++){
        int k=seq-first, moving=seq>=100;
        fd_episode=fd_mode?1:1+k/9;
        fd_map=fd_mode?1+k:1+k%9;
        report(2);
        if(seq!=first)G_InitNew(fd_skill,fd_episode,fd_map);
        if(gameepisode!=fd_episode||gamemap!=fd_map)I_Error("Map number mismatch");
        for(int i=0;i<fd_pads;i++)if(!players[i].mo||!playeringame[i])I_Error("Missing player %d",i);
        fd_light_tick(1);
        R_ExecuteSetViewSize();
        memset(screens[0],0,64000);
        report(3);
        int startx[4],starty[4];
        if(moving){
            step(0,0);
            for(int i=0;i<fd_pads;i++){
                startx[i]=players[i].mo->x;
                starty[i]=players[i].mo->y;
            }
            for(int t=1;t<=17;t++)step(t,0);
        }
        for(int a=0;a<(moving?1:4);a++){
            for(int j=6;j<64;j++)fd_probe[j]=0;
            fd_probe[8]=fd_probe[9]=2166136261u;
            fd_rdp_lit_cells=fd_rdp_shots=fd_rdp_light_hits=fd_rdp_light_crossings=0;
            fd_rdp_other_hits=fd_rdp_light_overflow=fd_rdp_light_blocked=0;
            step(moving?18:0,1);
            fd_probe[6]=leveltime;fd_probe[7]=fd_pads;
            for(int i=0;i<fd_pads;i++){
                if(a)players[i].mo->angle+=ANG90;
                if(moving && (players[i].mo->x!=startx[i]||players[i].mo->y!=starty[i]))fd_probe[24]++;
                camera(i);
            }
            displayplayer=0;
            I_FinishUpdate();fd_present_join();rspq_wait();
            data_cache_hit_writeback(screens[0],64000);
            fd_probe[12]=(uint32_t)(uintptr_t)screens[0];
            fd_probe[13]=fd_rdp_shots;fd_probe[14]=fd_rdp_light_hits;
            fd_probe[15]=fd_rdp_light_crossings;fd_probe[16]=fd_rdp_other_hits;
            fd_probe[17]=fd_rdp_light_blocked;fd_probe[18]=fd_rdp_light_overflow;
            fd_probe[19]=fd_rdp_lit_cells;fd_probe[25]=fd_live_lights;
            fd_probe[26]=Z_FreeMemory();fd_probe[27]=fuzzpos;
            report(10+a);
            wait_ms(40);
        }
        Z_CheckHeap();
    }
}
