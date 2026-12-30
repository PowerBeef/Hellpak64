// Random play on one map: moves, shots, use, weapon changes, resurrection.
#include <math.h>
#include <fenv.h>
extern int feenableexcept(int);
#include "p_local.h"
int MAXCUT;
#include "m_argv.h"
extern void D_DoomMain(void);
extern int z_purged,z_blocks;extern unsigned long z_live;extern long z_kept(void);
extern unsigned long words_sent;
static unsigned long long rs;
static unsigned rnd(void){rs^=rs<<13;rs^=rs>>7;rs^=rs<<17;return (unsigned)(rs>>16);}
void __real_fd_launch(void);
#include <sys/time.h>
int main(int argc,char **argv){
    extern int fd_mode;extern boolean nomonsters;
    fd_mode=atoi(argv[1]);fd_episode=atoi(argv[2]);fd_map=atoi(argv[3]);fd_pads=atoi(argv[4]);fd_skill=atoi(argv[5]);
    rs=atoi(argv[6])*0x9e3779b97f4a7c15ull+1;
    static char *args[]={"f64",NULL};
    myargc=1;myargv=args;
    // As on the console, where these end the game
    feenableexcept(FE_DIVBYZERO|FE_INVALID|FE_OVERFLOW);
    D_DoomMain();
    return 0;
}
// The fog of a respawn belongs 20 units in front of the player.
static void starts(void){
    extern boolean G_CheckSpot(int,mapthing_t*);extern mobj_t *bodyque[];
    int good=0,all=0;
    for(mapthing_t *t=deathmatchstarts;t<deathmatch_p;t++,all++){
        P_TeleportMove(players[0].mo,-30000*FRACUNIT,-30000*FRACUNIT);
        thinker_t *last=thinkercap.prev;
        if(!G_CheckSpot(0,t)){good++;continue;}     // someone stands there
        mobj_t *fog=(mobj_t*)thinkercap.prev;
        if(&fog->thinker==last || fog->type!=MT_TFOG)continue;
        const double turn=t->angle/45*45*M_PI/180,dx=(fog->x-(t->x<<FRACBITS))/65536.,dy=(fog->y-(t->y<<FRACBITS))/65536.;
        if(fabs(dx-20*cos(turn))<.1 && fabs(dy-20*sin(turn))<.1)good++;
        else fprintf(stderr,"start %d angle %d: fog at %.1f %.1f\n",all,t->angle,dx,dy);
    }
    fprintf(stderr,"DONE starts %d good %d\n",all,good);
}
// Looks around from every place where something stands, and from the middle of its
// square of 64 units. Compass directions make walls exactly parallel to the picture.
static void put(player_t *pl,fixed_t x,fixed_t y,angle_t a,int up){
    mobj_t *m=pl->mo;
    P_UnsetThingPosition(m);
    m->x=x;m->y=y;m->angle=a;m->momx=m->momy=m->momz=0;
    P_SetThingPosition(m);
    const sector_t *s=m->subsector->sector;
    m->floorz=m->z=s->floorheight;m->ceilingz=s->ceilingheight;
    pl->viewheight=up*FRACUNIT;pl->deltaviewheight=0;pl->viewz=m->z+pl->viewheight;
    if(pl->viewz>m->ceilingz-4*FRACUNIT)pl->viewz=m->ceilingz-4*FRACUNIT;
    m->moved=FD_STILL;
}
static void look(int extra){
    enum { MOST=4096 };
    static fixed_t at[MOST][2];
    int n=0,views=0;
    extern void R_InvalidateProjections(void);
    extern unsigned fd_rdp_pieces;
    for(thinker_t *t=thinkercap.next;t!=&thinkercap && n<MOST;t=t->next){
        const mobj_t *m=(mobj_t*)t;
        if(t->function.acp1!=(actionf_p1)P_MobjThinker || m->player || (m->flags&(MF_SPAWNCEILING|MF_NOBLOCKMAP)))continue;
        at[n][0]=m->x;at[n++][1]=m->y;
    }
    for(int k=0;k<n;k++)for(int q=0;q<16+extra;q+=fd_pads){
        for(int i=0;i<fd_pads;i++){
            fixed_t *const p=at[(k+i*7)%n];const int c=q+i,mid=c>>3&1;
            const angle_t a=c<16?(unsigned)c<<29:rnd()*65536u+rnd();
            put(players+i,mid?(p[0]&~(64*FRACUNIT-1))+32*FRACUNIT:p[0],mid?(p[1]&~(64*FRACUNIT-1))+32*FRACUNIT:p[1],a,k&1?41:6+rnd()%36);
        }
        R_InvalidateProjections();
        fd_motion_draw(256);
        if(fd_pads>1)split();else D_Display();
        fd_motion_done();views+=fd_pads;
    }
    fprintf(stderr,"DONE views mode %d map %d/%d pads %d: %d from %d places, %u pieces\n",fd_mode,fd_episode,fd_map,fd_pads,views,n,fd_rdp_pieces);
}
void fd_loop(void){
    const int tics=getenv("TICS")?atoi(getenv("TICS")):4000,every=getenv("EVERY")?atoi(getenv("EVERY")):3;
    fd_light_tick(1);
    memset(bars,0,sizeof bars);trio_second=-1;
    I_SetPalette(W_CacheLumpName("PLAYPAL",PU_CACHE));
    if(fd_pads>1)R_ExecuteSetViewSize();
    int turn[4]={0},hold[4]={0},fwd[4]={0},side[4]={0},btn[4]={0};long kept=0;int maps=0,views=0;
    const int leave=getenv("EXIT")?atoi(getenv("EXIT")):0;
    if(getenv("STARTS")){starts();exit(0);}
    if(getenv("VIEWS")){if(!gametic)gametic=maketic=1;look(atoi(getenv("VIEWS")));exit(0);}
    for(int n=0;n<tics;n++){
        // Through the tally to the next map, with the story after the last one
        if(leave && n%leave==leave-1 && gamestate==GS_LEVEL && gameaction==ga_nothing && fd_pads==1){if(rnd()%4)G_ExitLevel();else G_SecretExitLevel();}
        for(int i=0;i<fd_pads;i++){
            if(!hold[i]--){hold[i]=5+rnd()%40;turn[i]=rnd()%3?0:(int)(rnd()%2400)-1200;fwd[i]=rnd()%5?50:-50;side[i]=(int)(rnd()%3-1)*40;btn[i]=rnd()%3?BT_ATTACK:0;}
            ticcmd_t *c=&netcmds[i][(gametic/ticdup)%BACKUPTICS];
            memset(c,0,sizeof *c);
            c->angleturn=turn[i];c->forwardmove=fwd[i];c->sidemove=side[i];c->buttons=btn[i];
            if(rnd()%8==0)c->buttons|=BT_USE;
            // Take aim at something that lives
            if(players[i].mo && rnd()%25==0){int k=rnd()%200;for(thinker_t *t=thinkercap.next;t!=&thinkercap;t=t->next){const mobj_t *m=(mobj_t*)t;if(t->function.acp1==(actionf_p1)P_MobjThinker && m!=players[i].mo && (m->flags&MF_SHOOTABLE) && m->health>0 && P_CheckSight(players[i].mo,(mobj_t*)m) && !k--%8){players[i].mo->angle=R_PointToAngle2(players[i].mo->x,players[i].mo->y,m->x,m->y);turn[i]=0;btn[i]=BT_ATTACK;hold[i]=20;break;}}}
            if(rnd()%60==0)c->buttons=(c->buttons&~BT_CHANGE)|BT_CHANGE|(rnd()%8<<BT_WEAPONSHIFT);
            player_t *p=players+i;
            if(p->playerstate==PST_DEAD)c->buttons|=BT_USE;
            // Everything in reach, now and then
            if(p->mo && rnd()%700==0){for(int w=0;w<NUMWEAPONS;w++)if(fd_mode||w!=wp_supershotgun)p->weaponowned[w]=true;for(int a=0;a<NUMAMMO;a++)p->ammo[a]=p->maxammo[a];for(int k=0;k<NUMCARDS;k++)p->cards[k]=true;}
            if(fd_pads==1 && !getenv("MORTAL")){if(p->mo && p->playerstate==PST_LIVE && p->health<60)p->health=p->mo->health=200;}
            // Jump to another thing, to see the whole map
            if(p->mo && p->playerstate==PST_LIVE && rnd()%350==0){
                int k=rnd()%600;
                for(thinker_t *t=thinkercap.next;t!=&thinkercap;t=t->next){const mobj_t *m=(mobj_t*)t;if(t->function.acp1==(actionf_p1)P_MobjThinker && !m->player && !(m->flags&(MF_SPAWNCEILING|MF_MISSILE)) && !k--){
                    if(P_TeleportMove(p->mo,m->x,m->y)){p->mo->z=p->mo->floorz;p->viewz=p->mo->z+p->viewheight;}break;}}
            }
            if(p->mo && rnd()%900==0)p->powers[pw_invisibility]=10*TICRATE,p->mo->flags|=MF_SHADOW;
            if(p->mo && rnd()%900==0)p->powers[pw_invulnerability]=5*TICRATE;
        }
        fd_motion_step();
        G_Ticker();gametic++;maketic++;
        fd_light_tick(gamestate!=GS_LEVEL);
        if(gamestate==GS_LEVEL&&players[0].mo)S_UpdateSounds(players[0].mo);
        if(gamestate!=GS_LEVEL){ // tally or finale: press on
            for(int k=0;k<300 && gamestate!=GS_LEVEL;k++){ticcmd_t *c=&netcmds[0][(gametic/ticdup)%BACKUPTICS];memset(c,0,sizeof *c);if(k&1)c->buttons=BT_USE|BT_ATTACK;G_Ticker();gametic++;maketic++;fd_motion_draw(256);D_Display();fd_motion_done();}
            if(gamestate!=GS_LEVEL)G_InitNew(fd_skill,fd_episode,fd_map);
            maps++;continue;
        }
        if(gameaction==ga_completed && fd_pads>1)gameaction=ga_nothing;
        if(n%every==0){
            if(fd_pads==1 && rnd()%200==0)AM_Start();
            if(automapactive && rnd()%20==0)AM_Stop();
            fd_motion_draw(rnd()%3?rnd()%256:256);
            fd_fresh_panes=n&64?1+(n&1):3; // the upper and lower views take turns half of the time
            if(fd_pads>1)split();else D_Display();
            fd_motion_done();views+=fd_pads;
        }
        const long k=z_kept();if(k>kept)kept=k;
        if(getenv("TRACE")&&n%100==0)fprintf(stderr,"%d: state %d health %d at %d,%d kills %d weapon %d ammo %d attackdown %d cmd %d %d\n",n,players[0].playerstate,players[0].health,players[0].mo->x>>16,players[0].mo->y>>16,players[0].killcount,players[0].readyweapon,players[0].ammo[0],players[0].attackdown,players[0].cmd.forwardmove,players[0].cmd.buttons);
    }
    extern unsigned fd_rdp_pieces,fd_rdp_sprites,fd_rdp_floor_planes;
    fprintf(stderr,"DONE intercepts %d mode %d map %d/%d pads %d: %d tics, left the map %d times, most kept %ld KB, purged %d, kills %d/%d frags %d, views %d pieces %u sprites %u planes %u words %lu\n",MAXCUT,fd_mode,fd_episode,fd_map,fd_pads,tics,maps,kept>>10,z_purged,players[0].killcount,totalkills,score(0),views,fd_rdp_pieces,fd_rdp_sprites,fd_rdp_floor_planes,words_sent);
#ifdef FD_CHECK_SHOTS
    extern unsigned long fd_shots_checked,fd_shots_saved;
    fprintf(stderr,"DONE %d tics, %lu shots and aims searched to the end, %lu more things or lines found, none in front of the wall\n",tics,fd_shots_checked,fd_shots_saved);
#endif
    exit(0);
}
