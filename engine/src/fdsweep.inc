// SPDX-License-Identifier: GPL-2.0-or-later
// View sweep (make TEST=1 N64_EXTRA_CFLAGS=-DFD_SWEEP). Included by fdtest.inc.
//
// Puts the cameras where the things of a map stand, looks into four directions
// from each place and times the pictures. No game step runs. Each view is drawn
// twice: at first with whatever textures the last one left in memory, then with
// all of its own.
extern unsigned fd_sweep[16],fd_rdp_pieces;
TEST_CODE static void sweep_put(int i,fixed_t x,fixed_t y,angle_t a){
    player_t *pl=players+i;mobj_t *m=pl->mo;
    P_UnsetThingPosition(m);
    m->x=x;m->y=y;m->angle=a;m->momx=m->momy=m->momz=0;
    P_SetThingPosition(m);
    m->floorz=m->subsector->sector->floorheight;m->ceilingz=m->subsector->sector->ceilingheight;m->z=m->floorz;
    pl->viewz=m->z+41*FRACUNIT;pl->viewheight=41*FRACUNIT;pl->deltaviewheight=0;
    if(pl->viewz>m->ceilingz-4*FRACUNIT)pl->viewz=m->ceilingz-4*FRACUNIT;
    m->moved=FD_STILL;
}
TEST_CODE static unsigned sweep_show(unsigned *hand){
    extern void R_InvalidateProjections(void);
    R_InvalidateProjections();
    memset(fd_sweep,0,sizeof fd_sweep);
    const unsigned d=fd_rdp_time_display,a=TICKS_READ();
    fd_motion_draw(256);
    if(fd_pads>1)split();else D_Display();
    fd_motion_done();
    const unsigned b=TICKS_READ();
    fd_present_join();
    *hand=TICKS_READ()-b;
    return b-a-(fd_rdp_time_display-d);   // without the wait for a free image
}
TEST_CODE void __wrap_fd_loop(void){
    enum { PLACES=16, MOST=2048 };
    static fixed_t at[MOST][2];
    const test_scene *s=test_scenes+test->scene;
    int n=0;
    fd_light_tick(1);if(!gametic)gametic=maketic=1;
    I_SetPalette(W_CacheLumpName("PLAYPAL",PU_CACHE));
    if(fd_pads>1)R_ExecuteSetViewSize();
    memset(screens[0],0,64000);
    for(thinker_t *t=thinkercap.next;t!=&thinkercap && n<MOST;t=t->next){
        const mobj_t *m=(mobj_t*)t;
        if(t->function.acp1!=(actionf_p1)P_MobjThinker || m->player || (m->flags&(MF_SPAWNCEILING|MF_NOBLOCKMAP)))continue;
        at[n][0]=m->x;at[n++][1]=m->y;
    }
    const int want=PLACES*fd_pads<n?PLACES*fd_pads:n;
    for(int k=0;k+fd_pads<=want;k+=fd_pads)for(int q=0;q<4;q++){
        const angle_t a=(unsigned)q*0x40000000u+(unsigned)k*0x1a2b3c4du;
        for(int i=0;i<fd_pads;i++){
            const int c=(int64_t)(k+i)*n/want;
            sweep_put(i,at[c][0],at[c][1],a+i*0x30000000u);
        }
        const int c=(int64_t)k*n/want;
        unsigned hand[2],cold=sweep_show(hand),load=fd_sweep[0],pages=fd_sweep[1],full=fd_sweep[2];
        const unsigned p=fd_rdp_pieces;
        unsigned warm=sweep_show(hand+1);
        debugf("VIEW,%s,%d,%d,%d,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u",s->name,k,q,at[c][0]>>16,at[c][1]>>16,a>>24,
            cold,hand[0],warm,hand[1],load,pages,full,fd_rdp_pieces-p);
        for(int i=2;i<8;i++)debugf(",%u",fd_sweep[i]);
        debugf(",%08x\n",test_picture());
    }
    debugf("SCENE,%d,%s\n",test->scene,s->name);
    if(++test->scene==TESTS)debugf("END\n");
}
