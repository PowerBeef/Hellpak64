// SPDX-License-Identifier: GPL-2.0-or-later
// Diagnostic build only. Exactly one live game tick per four-camera render.
#include <stdint.h>
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "g_game.h"
#include "p_local.h"
#include "r_local.h"
#include "z_zone.h"
#include "i_video.h"
#include "i_system.h"
#include "i_sound.h"
#include "s_sound.h"
#include "v_video.h"
#include "w_wad.h"
#include "fdclock.h"
#include <rdk.h>

extern int fd_mode,fd_pads,fd_episode,fd_map,fd_skill,fd_turbo,fd_fast,fd_bloom,fd_rdp;
extern int prndindex,rndindex,framecount;
extern byte fd_score_pixels[];
extern void fd_light_tick(int),fd_present_join(void),fd_replay_split(void);
volatile uint32_t proof[96] __attribute__((aligned(16)));

void __wrap_fd_launch(void){
    fd_mode=2;fd_episode=fd_map=1;fd_skill=2;fd_pads=4;
    fd_turbo=0;fd_fast=fd_bloom=fd_rdp=1;
}
static uint32_t fold(uint32_t h,uint32_t value){
    for(int s=24;s>=0;s-=8)h=(h^((value>>s)&255u))*16777619u;
    return h;
}
static void observe(int step,unsigned elapsed){
    proof[1]=step; proof[2]=(uintptr_t)screens[0];proof[3]=(uintptr_t)fd_score_pixels;
    proof[4]=gametic;proof[5]=leveltime;proof[6]=prndindex;proof[7]=rndindex;
    proof[8]=framecount;proof[9]=elapsed;
    uint32_t h=2166136261u;unsigned mobjs=0,thinkers=0;
    for(thinker_t *t=thinkercap.next;t!=&thinkercap;t=t->next){
        thinkers++;
        if(t->function.acp1!=(actionf_p1)P_MobjThinker)continue;
        const mobj_t *m=(mobj_t *)t;
        mobjs++;
        h=fold(h,m->type);h=fold(h,m->x);h=fold(h,m->y);h=fold(h,m->z);
        h=fold(h,m->momx);h=fold(h,m->momy);h=fold(h,m->momz);
        h=fold(h,m->angle);h=fold(h,m->health);h=fold(h,m->flags);
        h=fold(h,m->sprite);h=fold(h,m->frame);h=fold(h,m->tics);
        h=fold(h,m->state?(unsigned)(m->state-states):~0u);
    }
    proof[10]=h;proof[11]=mobjs;proof[12]=thinkers;
    h=2166136261u;
    for(int i=0;i<numsectors;i++){
        sector_t *s=sectors+i;
        h=fold(h,s->floorheight);h=fold(h,s->ceilingheight);
        h=fold(h,s->floorpic);h=fold(h,s->ceilingpic);h=fold(h,s->lightlevel);
        h=fold(h,s->special);
    }
    proof[13]=h;proof[14]=numsectors;proof[15]=gamemap;
    for(int i=0;i<4;i++){
        const player_t *p=players+i;
        const mobj_t *m=p->mo;
        volatile uint32_t *w=proof+16+20*i;
        w[0]=m->x;w[1]=m->y;w[2]=m->z;w[3]=m->angle;w[4]=p->viewz;
        w[5]=p->health;w[6]=p->armorpoints;w[7]=p->playerstate;
        w[8]=p->readyweapon;w[9]=p->pendingweapon;
        for(int j=0;j<4;j++)w[10+j]=p->ammo[j];
        w[14]=p->cmd.forwardmove;w[15]=p->cmd.sidemove;w[16]=p->cmd.angleturn;
        w[17]=p->cmd.buttons;w[18]=p->refire;w[19]=p->damagecount;
    }
    // Valid only after the completed draw and all evidence have settled.
    proof[0]=0xfe64acc1u;
    data_cache_hit_writeback((void*)proof,sizeof proof);
}
void __wrap_fd_loop(void){
    fd_light_tick(1);
    I_SetPalette(W_CacheLumpName("PLAYPAL",PU_CACHE));
    R_ExecuteSetViewSize();
    memset(screens[0],0,64000);
    for(int step=1;step<=144;step++){
        proof[0]=0;
        if(gamestate!=GS_LEVEL || gamemap!=1 || fd_pads!=4)I_Error("Replay left FreeDM");
        for(int i=0;i<4;i++){
            int sign=(i&1)?-1:1;
            ticcmd_t *c=&netcmds[i][(gametic/ticdup)%BACKUPTICS];
            memset(c,0,sizeof *c);
            c->angleturn=sign*946;
            if(step>32){
                c->forwardmove=50;c->sidemove=sign*40;c->buttons=BT_ATTACK;
            }
        }
        I_SubmitSound();
        FD_PHASE(tick,G_Ticker());
        gametic++;maketic++;
        fd_light_tick(0);
        S_UpdateSounds(players[0].mo);
        I_SubmitSound();
        unsigned start=fd_clock();
        fd_replay_split();
        fd_present_join();
        unsigned elapsed=fd_clock()-start;
        observe(step,elapsed);
        // Longer than one NTSC field so every transaction is observable.
        wait_ms(19);
    }
    for(;;) {}
}
