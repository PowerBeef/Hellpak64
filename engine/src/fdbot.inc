// SPDX-License-Identifier: GPL-2.0-or-later
// An automatic player for the test images of tests/fights. Included by fdtest.inc.
//
// FD_FIGHTS plays the scenes of fdtest_fights.inc one step per picture, so the same
// fights look the same in every version. FD_LIVE=n plays n steps on the maps of all
// scenes with FD_LIVE_PLAYERS players in the real game loop, and logs the times of
// every picture. The bot is not clever, but it keeps shooting.
#include "p_mobj.h"
extern boolean P_CheckSight(mobj_t*,mobj_t*);
extern void P_SetPsprite(player_t*,int,statenum_t);
TEST_CODE static int bot_foe(const mobj_t *m,const mobj_t *me){
    return m!=me && m->health>0 && ((m->flags&MF_COUNTKILL)||m->type==MT_SKULL||(fd_mode==2&&m->player));
}
TEST_CODE static void bot_put(mobj_t *mo,fixed_t x,fixed_t y,angle_t a){
    P_UnsetThingPosition(mo);
    mo->x=x;mo->y=y;mo->angle=a;mo->momx=mo->momy=mo->momz=0;
    P_SetThingPosition(mo);
    mo->floorz=mo->subsector->sector->floorheight;mo->ceilingz=mo->subsector->sector->ceilingheight;mo->z=mo->floorz;
    if(mo->player)mo->player->viewz=mo->z+mo->player->viewheight;
}
// One player begins where most foes and lamps are in view, at a good distance.
TEST_CODE static void bot_place(mobj_t *me){
    const fixed_t ox=me->x,oy=me->y;const angle_t oa=me->angle;
    int best=-1,tried=0;fixed_t bx=ox,by=oy;angle_t ba=oa;
    for(thinker_t *t=thinkercap.next;t!=&thinkercap;t=t->next){
        if(t->function.acp1!=(actionf_p1)P_MobjThinker)continue;
        const mobj_t *c=(mobj_t*)t;
        if(c==me || (c->flags&(MF_SPAWNCEILING|MF_NOBLOCKMAP|MF_SOLID)) || tried++>160)continue;
        if(c->ceilingz-c->floorz<64*FRACUNIT)continue;
        bot_put(me,c->x,c->y,0);
        static struct { angle_t a; int w; } f[64];int n=0;
        for(thinker_t *u=thinkercap.next;u!=&thinkercap && n<64;u=u->next){
            if(u->function.acp1!=(actionf_p1)P_MobjThinker)continue;
            mobj_t *m=(mobj_t*)u;
            const int foe=bot_foe(m,me),lamp=!foe && (m->frame&FF_FULLBRIGHT);
            if(!foe && !lamp)continue;
            const int d=P_AproxDistance(m->x-me->x,m->y-me->y)>>FRACBITS;
            if(d<(foe?170:90) || d>1100 || !P_CheckSight(me,m))continue;
            f[n].a=R_PointToAngle2(me->x,me->y,m->x,m->y);
            f[n++].w=foe?(d<700?10:6):3;
        }
        for(int i=0;i<n;i++){
            int w=0;
            for(int j=0;j<n;j++){const int d=(int)(f[j].a-f[i].a)>>24;if(d>-28 && d<28)w+=f[j].w;}
            if(w>best){best=w;bx=c->x;by=c->y;ba=f[i].a;}
        }
    }
    if(best<0)bot_put(me,ox,oy,oa);else bot_put(me,bx,by,ba);
}
TEST_CODE static void bot_arm(player_t *p,int weapon){
    for(int i=0;i<NUMWEAPONS;i++)p->weaponowned[i]=true;
    p->backpack=true;
    p->maxammo[am_clip]=400;p->maxammo[am_shell]=100;p->maxammo[am_cell]=600;p->maxammo[am_misl]=100;
    p->ammo[am_clip]=176;p->ammo[am_shell]=48;p->ammo[am_cell]=300;p->ammo[am_misl]=50;
    p->readyweapon=weapon;p->pendingweapon=wp_nochange;p->armortype=2;p->armorpoints=100;
    P_SetPsprite(p,ps_weapon,weaponinfo[weapon].readystate);p->psprites[ps_weapon].sy=32*FRACUNIT;
}
TEST_CODE static void bot_begin(void){
    static const short arms[]={wp_missile,wp_plasma,wp_supershotgun,wp_chaingun,wp_bfg,wp_plasma,wp_missile,wp_shotgun};
    static const short team[]={wp_plasma,wp_missile,wp_supershotgun,wp_chaingun};
    for(int i=0;i<fd_pads;i++){
        int w=arms[(test->scene+i*3)%8];
        if(!fd_mode && w==wp_supershotgun)w=wp_shotgun;
        bot_arm(players+i,fd_mode==2?team[i]:w);
        if(fd_mode!=2)bot_place(players[i].mo);
    }
}
// The nearest foe. One question about the line of sight each time, so that the bot
// costs next to nothing.
TEST_CODE static mobj_t *bot_look(int i,int n){
    mobj_t *const me=players[i].mo,*foe=NULL;int near=1<<30;
    if(fd_mode==2){
        for(int k=0;k<fd_pads;k++)if(k!=i && players[k].mo && players[k].mo->health>0){
            mobj_t *m=players[k].mo;
            const int d=P_AproxDistance(m->x-me->x,m->y-me->y)>>FRACBITS;
            if(d<near){near=d;foe=m;}
        }
    }else{
        const int cx=(me->x-bmaporgx)>>MAPBLOCKSHIFT,cy=(me->y-bmaporgy)>>MAPBLOCKSHIFT;
        for(int r=0;r<9 && !foe;r++)for(int y=cy-r;y<=cy+r;y++)for(int x=cx-r;x<=cx+r;x+=y==cy-r||y==cy+r||!r?1:2*r){
            if(x<0||y<0||x>=bmapwidth||y>=bmapheight)continue;
            for(mobj_t *m=blocklinks[y*bmapwidth+x];m;m=m->bnext)if(bot_foe(m,me)){
                const int d=P_AproxDistance(m->x-me->x,m->y-me->y)>>FRACBITS;
                // Not always the same one, if a wall hides it
                if(d<near && ((m->x>>5)+(n>>3))%3){near=d;foe=m;}
            }
        }
    }
    if(!foe || !P_CheckSight(me,foe))return NULL;
    if(!foe->target && fd_mode!=2){foe->target=me;if(foe->info->seestate)P_SetMobjState(foe,foe->info->seestate);}
    return foe;
}
TEST_CODE static void bot_play(int i,ticcmd_t *c,int n){
    static mobj_t *held[4];
    static int stuck[4],turn[4];static fixed_t lx[4],ly[4];
    player_t *p=players+i;mobj_t *me=p->mo;
    memset(c,0,sizeof *c);
    if(n%200==199)for(int k=0;k<NUMAMMO;k++)p->ammo[k]=p->maxammo[k];
    if(fd_mode!=2){p->cheats|=CF_GODMODE;if(p->health<80)p->health=me->health=100;}
    else if(p->playerstate==PST_DEAD){c->buttons=BT_USE;return;}
    if(n<3)held[i]=NULL;
    if((n+i*2)%8==0 || (held[i] && held[i]->health<=0))held[i]=bot_look(i,n);
    const mobj_t *const foe=held[i];
    if(foe){
        const int near=P_AproxDistance(foe->x-me->x,foe->y-me->y)>>FRACBITS;
        const int off=(int)(R_PointToAngle2(me->x,me->y,foe->x,foe->y)-me->angle)>>16,step=off/5;
        c->angleturn=step>900?900:step<-900?-900:step;
        if(abs(off)<1500 && n>10)c->buttons=BT_ATTACK;
        c->forwardmove=near>420?25:near<200?-25:0;
        c->sidemove=(n/22+i)&1?24:-24;
    }else{
        if(P_AproxDistance(me->x-lx[i],me->y-ly[i])<2*FRACUNIT)stuck[i]=14;
        if(stuck[i]>0){stuck[i]--;c->angleturn=turn[i]?600:-600;}else turn[i]=(n/40+i)&1;
        c->forwardmove=30;
    }
    lx[i]=me->x;ly[i]=me->y;
}
#ifdef FD_LIVE
#ifndef FD_LIVE_EVERY
#define FD_LIVE_EVERY 1
#endif
static int live_from,live_done;
extern unsigned (*fd_pace_log)[8],fd_pace_logged,fd_pace_room;
TEST_CODE static int live_over(void){
    const int steps=gametic-live_from;
    if(steps>=FD_LIVE || (gamestate!=GS_LEVEL && steps>10) || gamemap!=test_scenes[test->scene].map)live_done=1;
    return live_done;
}
TEST_CODE void __wrap_fd_loop(void){
    fd_fraglimit=99;live_done=0;live_from=gametic;
    bot_begin();
    if(!fd_pace_log)fd_pace_log=malloc((FD_LIVE*2+200)*sizeof *fd_pace_log);
    fd_pace_logged=0;fd_pace_room=FD_LIVE*2+200;
    __real_fd_loop();
    fd_pace_room=0;
    rspq_wait();
    for(unsigned i=0;i<fd_pace_logged;i++){
        const unsigned *l=fd_pace_log[i];
        debugf("LIVE,%u,%u,%u,%u,%u,%u,%u\n",l[0],l[1],l[2],l[3],l[4],l[5],l[6]);
    }
    debugf("SCENE,%d,%s,%u\n",test->scene,test_scenes[test->scene].name,fd_pace_logged);
    test->scene+=FD_LIVE_EVERY;
}
#endif
