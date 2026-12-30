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
#if !defined(FD_ROUTE) && __has_include("fdmarks.h")
#include "fdmarks.h"
extern unsigned fd_rdp_restored_bytes,fd_rdp_unchanged_bytes;
#endif
#include <rdk.h>
extern int fd_mode,fd_pads,fd_map,fd_skill,fd_episode,fd_turbo,fd_fast,fd_bloom,fd_rdp;
extern byte *ylookup[];
extern int columnofs[],fuzzpos;
extern void fd_light_tick(int),fd_muzzle(player_t*),fd_present_join(void);
extern unsigned fd_rdp_lit_cells,fd_rdp_shots,fd_rdp_light_hits,fd_rdp_light_crossings,
    fd_rdp_other_hits,fd_rdp_light_overflow,fd_rdp_light_blocked;
#ifdef FD_ROUTE
enum { PROBE_WORDS = 64, ROUTE_TICKS = 22 };
extern unsigned fd_rdp_replays,fd_rdp_recordings,fd_rdp_overflows;
#else
enum { PROBE_WORDS = 64, ROUTE_TICKS = 10 };
#endif
volatile uint32_t fd_probe[PROBE_WORDS] __attribute__((aligned(16)));
static int seq;
static void report(int phase) {
    fd_probe[0]=0xf64012a5;fd_probe[1]=seq;fd_probe[2]=phase;
    fd_probe[3]=fd_mode;fd_probe[4]=fd_episode;fd_probe[5]=fd_map;
    data_cache_hit_writeback((void *)fd_probe,sizeof fd_probe);
}
void __wrap_fd_launch(void){
    if(seq==100){report(100);for(;;){}}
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
#ifdef FD_HAS_SCENE
extern unsigned fd_rdp_scene_hits,fd_rdp_scene_copies,fd_rdp_scene_rejects,fd_rdp_scene_full;
#else
static unsigned fd_rdp_scene_hits,fd_rdp_scene_copies,fd_rdp_scene_rejects,fd_rdp_scene_full;
#endif
extern void fd_probe_masked(void);
// Same profiler hook as a normal render, preceded by a copy of the opaque
// layer for this camera. screens[3] remains exclusively engine-owned.
void __wrap_R_DrawMasked(void){
    int ox=columnofs[0],oy=(ylookup[0]-screens[0])/320;
    if(ox<0 || ox+viewwidth*2>320 || oy<0 || oy+viewheight>200)
        I_Error("Invalid viewport");
    for(int j=0;j<viewheight;j++)
        memcpy(screens[1]+(oy+j)*320+ox,ylookup[j]+ox,viewwidth*2);
    fd_probe[11]++;
    fd_probe_masked();
#ifdef FD_MARKS_H
    // Independently compare opaque and post-mask bytes outside each
    // declared interval. These rows must remain unchanged for safe reuse.
    if(fd_marks){
        unsigned bit=1u<<displayplayer;
        fd_probe[24]|=bit;
        int start=fd_pads>1?12:0;
        for(int k=0;k<viewwidth/8;k++){
            int first=fd_marks[k].top,last=fd_marks[k].bottom;
            if(first<=last && last>=viewheight)fd_probe[24]|=bit<<4;
            for(int j=start;j<viewheight;j++){
                if(j>=first && j<=last)continue;
                int off=(oy+j)*320+ox+k*16;
                if(memcmp(screens[0]+off,screens[1]+off,16))
                    fd_probe[24]|=bit<<4;
            }
        }
        // The normal split HUD also writes a small central crosshair.
        if(fd_pads>1)for(int d=-1;d<=1;d+=2){
            fd_band b=fd_marks[(viewwidth/2+d)/8];
            if(b.top>viewheight/2-2 || b.bottom<viewheight/2+2)
                fd_probe[24]|=bit<<4;
        }
    }
#endif
}
typedef struct {fixed_t x,y,z; angle_t yaw;} pose;
static void camera(int i,pose fixed){
    player_t *p=&players[i];
    pose saved={p->mo->x,p->mo->y,p->viewz,p->mo->angle};
    p->mo->x=fixed.x;p->mo->y=fixed.y;p->viewz=fixed.z;p->mo->angle=fixed.yaw;
    displayplayer=i;
    int x=fd_pads==1?0:(i&1)*160,y=fd_pads==1?0:(i>>1)*100;
    for(int j=0;j<viewheight;j++)ylookup[j]=screens[0]+(j+y)*320;
    columnofs[0]=x;
    fold(8,p->mo->x);fold(8,p->mo->y);fold(8,p->viewz);fold(8,p->mo->angle);
    fd_window others[4];memcpy(others,fd_windows,sizeof others);
    unsigned before=fd_rdp_scene_hits;
#ifdef FD_ROUTE
    unsigned replay=fd_rdp_replays;
    fd_probe[32+i*4]=p->mo->x;
    fd_probe[33+i*4]=p->mo->y;
    fd_probe[34+i*4]=p->viewz;
    fd_probe[35+i*4]=p->mo->angle;
#endif
    R_RenderPlayerView(p);
#ifdef FD_ROUTE
    if(fd_rdp_replays!=replay)fd_probe[51]|=1u<<i;
#endif
    if(fd_rdp_scene_hits!=before)fd_probe[22]|=1u<<i;
    for(int j=0;j<fd_pads;j++)
        if(j!=i && memcmp(others+j,fd_windows+j,sizeof(fd_window)))fd_probe[20]++;
    fd_window *w=fd_windows+i;
    if(fd_capture || (fd_pads==4 && w->mask>>16) || (!fd_live_lights && w->mask))fd_probe[21]++;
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
    p->mo->x=saved.x;p->mo->y=saved.y;p->viewz=saved.z;p->mo->angle=saved.yaw;
}
#ifndef FD_ROUTE
static void toggle(void){
    for(int i=0;i<numsectors;i++)sectors[i].lightlevel^=128;
}
#endif
void __wrap_fd_loop(void){
    int first=seq,stop=first+(fd_mode==0?36:32);
    I_SetPalette(W_CacheLumpName("PLAYPAL",PU_CACHE));
    for(;seq<stop;seq++){
        int k=seq-first;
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
        pose fixed[4];
#ifdef FD_ROUTE
        angle_t start[4];
        for(int i=0;i<fd_pads;i++)start[i]=players[i].mo->angle;
#endif
        for(int t=1;t<=ROUTE_TICKS;t++){
            for(int j=6;j<PROBE_WORDS;j++)fd_probe[j]=0;
            fd_probe[8]=fd_probe[9]=2166136261u;
            fd_rdp_lit_cells=fd_rdp_shots=fd_rdp_light_hits=fd_rdp_light_crossings=0;
            fd_rdp_other_hits=fd_rdp_light_overflow=fd_rdp_light_blocked=0;
#ifdef FD_MARKS_H
            unsigned restored=fd_rdp_restored_bytes,spared=fd_rdp_unchanged_bytes;
#endif
            unsigned hits=fd_rdp_scene_hits,copies=fd_rdp_scene_copies;
            unsigned rejects=fd_rdp_scene_rejects,full=fd_rdp_scene_full;
#ifdef FD_ROUTE
            unsigned replays=fd_rdp_replays,records=fd_rdp_recordings,over=fd_rdp_overflows;
            for(int i=0;i<fd_pads;i++){
                ticcmd_t *cmd=&netcmds[i][(gametic/ticdup)%BACKUPTICS];
                memset(cmd,0,sizeof *cmd);
                if(t<=16){
                    // Two full rotations. Alternate angular direction by player.
                    cmd->angleturn=(i&1)?-8192:8192;
                    cmd->forwardmove=t<=8?26:36;
                    cmd->sidemove=(i&1)?-11:11;
                    if(t==12)cmd->buttons=BT_USE;
                }
            }
            G_Ticker();
            if(t==1 || t==7 || t==13 || t==17)
                for(int i=0;i<fd_pads;i++)fd_muzzle(&players[i]);
#else
            for(int i=0;i<fd_pads;i++)memset(&netcmds[i][(gametic/ticdup)%BACKUPTICS],0,sizeof(ticcmd_t));
            G_Ticker();
            if(t==5)for(int i=0;i<fd_pads;i++)fd_muzzle(&players[i]);
#endif
            gametic++;
            fd_light_tick(0);
            fd_probe[6]=leveltime;fd_probe[7]=fd_pads;
#ifndef FD_ROUTE
            // Force every recorded sector light dependency to change once.
            if(t==7)toggle();
#endif
#ifdef FD_MARKS_H
            if(t==10){
                // Simulate an external drawing pass over the retained world.
                // Global invalidation must recover the old 0.6 result even
                // when a compatible scene is still live.
                for(int i=0;i<fd_pads;i++){
                    int x=fd_pads==1?0:(i&1)*160;
                    int y=fd_pads==1?0:(i>>1)*100;
                    for(int j=fd_pads==1?0:12;j<viewheight;j++)
                        memset(screens[0]+(y+j)*320+x,0xa6,viewwidth*2);
                    fd_dirty_all(i);
                }
            }
#endif
            memcpy(screens[1],screens[0],64000);
            for(int i=0;i<fd_pads;i++){
                player_t *p=players+i;
#ifdef FD_ROUTE
                // Preserve the exact two-turn yaw even if the simulation
                // changes the player's facing. Physics still supplies x/y/z.
                angle_t delta=(angle_t)t*ANG45;
                if(t<=16)fixed[i]=(pose){p->mo->x,p->mo->y,p->viewz,
                                         start[i]+((i&1)?-delta:delta)};
                // Hold 16 through 19. Shift only one coordinate at a time
                // below integer precision and finally return to the old pose.
                pose shown=fixed[i];
                if(t==20)shown.x+=FRACUNIT/16;
                if(t==21)shown.y+=FRACUNIT/16;
                camera(i,shown);
#else
                if(t==1)fixed[i]=(pose){p->mo->x,p->mo->y,p->viewz,p->mo->angle};
                camera(i,fixed[i]);
#endif
            }
            displayplayer=0;
            I_FinishUpdate();fd_present_join();rspq_wait();
#ifdef FD_ROUTE
            fd_probe[48]=fd_rdp_replays-replays;
            fd_probe[49]=fd_rdp_recordings-records;
            fd_probe[50]=fd_rdp_overflows-over;
#else
            if(t==7)toggle();
#endif
            data_cache_hit_writeback(screens[0],64000);
            data_cache_hit_writeback(screens[1],64000);
            fd_probe[12]=(uint32_t)(uintptr_t)screens[0];
            fd_probe[13]=fd_rdp_shots;fd_probe[14]=fd_rdp_light_hits;
            fd_probe[15]=fd_rdp_light_crossings;fd_probe[16]=fd_rdp_other_hits;
            fd_probe[17]=fd_rdp_light_blocked;fd_probe[18]=fd_rdp_light_overflow;
            fd_probe[19]=fd_rdp_lit_cells;fd_probe[25]=fd_live_lights;
            fd_probe[26]=Z_FreeMemory();fd_probe[27]=fuzzpos;
            fd_probe[28]=(uint32_t)(uintptr_t)screens[1];
            fd_probe[29]=fd_rdp_scene_hits-hits;fd_probe[30]=fd_rdp_scene_copies-copies;
            fd_probe[31]=fd_rdp_scene_rejects-rejects;fd_probe[23]=fd_rdp_scene_full-full;
#ifdef FD_MARKS_H
            restored=fd_rdp_restored_bytes-restored;
            spared=fd_rdp_unchanged_bytes-spared;
            // Two 12-bit counts in units of 16 bytes. A complete frame
            // uses at most 3,520 such units across all four playfields.
            if(fd_marks || ((restored|spared)&15u) || restored+spared>56320)
                fd_probe[24]|=0xf0u;
            if(t==10){
                if(restored || spared)fd_probe[24]|=0xf0u;
                fd_probe[24]|=0x100u;
            }else fd_probe[24]|=((restored>>4)<<8)|((spared>>4)<<20);
#endif
#ifdef FD_ROUTE
            report(39+t);
#else
            report(19+t);
#endif
            wait_ms(40);
        }
        Z_CheckHeap();
    }
}
