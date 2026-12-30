// SPDX-License-Identifier: GPL-2.0-or-later
// Console test (make TEST=1). Included at the end of fdfront.c.
//
// Plays fixed scenes with exactly one game tic per picture, times each part,
// and checks every picture against the values recorded in the emulators. The
// results stay on screen, and also go to the debug log when one is attached.
// It never writes to the two save sectors: the write test uses a spare one.
#include <flashram.h>
#include "p_local.h"
// Code and data sit behind the game's own, so that the rest of this image is
// placed as in the release and the timings carry over.
#define TEST_CODE __attribute__((section("fdtest_text"),noinline))
#define TEST_DATA __attribute__((section("fdtest_rodata")))
// Two other tests visit all 100 maps, see tests/sweep. FD_ALL_MAPS plays 48
// steps on each, FD_SWEEP looks around from many places.
//
// tests/fights lets a bot play: FD_FIGHTS fixed fights, FD_LIVE in the real game loop.
#ifdef FD_LIVE
#define FD_ALL_MAPS
#endif
#if defined FD_ALL_MAPS || defined FD_SWEEP || defined FD_FIGHTS
#define FD_NO_RECORD                    // nothing to compare the pictures with
#endif
#ifdef FD_STEPS
enum { TEST_STEPS=FD_STEPS };
#elif defined FD_FIGHTS
enum { TEST_STEPS=120 };
#elif defined FD_NO_RECORD
enum { TEST_STEPS=48 };
#else
enum { TEST_STEPS=144 };
#endif
typedef struct { const char *name; short mode,episode,map,pads; } test_scene;
TEST_DATA static const test_scene test_scenes[]={
#ifdef FD_FIGHTS
#include "fdtest_fights.inc"
#elif defined FD_NO_RECORD
#include "fdtest_maps.inc"
#else
    {"4P DM01",2,1,1,4},{"4P DM08",2,1,8,4},{"4P DM11",2,1,11,4},{"4P DM18",2,1,18,4},
    {"1P E1M1",0,1,1,1},{"1P E3M9",0,3,9,1},{"1P P2 M11",1,1,11,1},{"1P P2 M26",1,1,26,1},
#endif
};
enum { TESTS=sizeof test_scenes/sizeof *test_scenes };
typedef struct { unsigned tick,draw,wall,hand,clock,pipe,tmem; } test_step;
typedef struct { unsigned mean[7],p95,worst,pictures,world,good; } test_total;
// Statics outside the engine survive the reset between scenes.
static struct { test_total total[TESTS]; test_step step[TEST_STEPS]; unsigned write_mean,write_max; int writes,scene; unsigned order[TEST_STEPS]; } *test;
#ifdef FD_NO_RECORD
TEST_DATA static const unsigned test_expected[TESTS][TEST_STEPS];
#else
#include "fdtest_expected.h"
#endif
extern volatile unsigned fd_rdp_time_walljoin,fd_rdp_time_camera,fd_rdp_time_bsp,fd_rdp_time_planes,
    fd_rdp_time_masked,fd_rdp_time_submit,fd_rdp_time_sort,fd_rdp_time_depth,fd_rdp_time_copy,fd_rdp_time_display,fd_rdp_time_overlay;
extern unsigned n64_audio_ticks;
extern void __real_fd_launch(void),__real_fd_loop(void);

TEST_CODE static unsigned test_fold(unsigned h,unsigned v){h=(h^v)*16777619u;return h^(h>>15);}
// The views as they are on the screen, with their light. No scores, no status bar.
TEST_CODE static unsigned test_picture(void){
    const volatile uint32_t *p=fd_finished->buffer;
    unsigned h=2166136261u;
    for(int y=0;y<FD_LINES;y++,p+=160){
        if(fd_pads==1?y>=FD_VIEW_LINES:y>=FD_PANE_VIEW && y<FD_PANE_LINES+FD_STRIP_LINES)continue;
        for(int i=0;i<160;i++)h=test_fold(h,p[i]);
    }
    return h;
}
TEST_CODE static unsigned test_world(void){
    unsigned h=2166136261u;
    for(thinker_t *t=thinkercap.next;t!=&thinkercap;t=t->next){
        if(t->function.acp1!=(actionf_p1)P_MobjThinker)continue;
        const mobj_t *m=(mobj_t*)t;
        const unsigned v[]={m->type,m->x,m->y,m->z,m->momx,m->momy,m->angle,m->health,m->flags,m->frame,m->tics};
        for(unsigned i=0;i<sizeof v/sizeof *v;i++)h=test_fold(h,v[i]);
    }
    return h;
}
// qsort and memalign would add library code in front of the game's.
TEST_CODE static void test_sort(unsigned *v,int n){
    for(int i=1;i<n;i++){
        unsigned x=v[i];int j=i;
        for(;j && v[j-1]>x;j--)v[j]=v[j-1];
        v[j]=x;
    }
}
TEST_CODE static void test_write(void){
    enum { SIZE=16384, SPARE=32768, TIMES=5 };
    flashram_info_t info;
    if(!flashram_init(NULL,&info) || info.total_size<131072 || info.sector_size!=SIZE)return;
    uint8_t *block=malloc(SIZE+16);
    if(!block)return;
    uint8_t *page=(uint8_t*)(((uintptr_t)block+15)&~(uintptr_t)15);
    unsigned sum=0;
    for(int n=0;n<TIMES;n++){
        for(int i=0;i<SIZE;i++)page[i]=i<128?i*7+n:255;
        data_cache_hit_writeback(page,SIZE);
        unsigned t=TICKS_READ();
        int ok=flashram_write(page,SPARE,SIZE)==SIZE;
        t=TICKS_READ()-t;
        if(!ok)break;
        sum+=t;test->writes++;
        if(t>test->write_max)test->write_max=t;
    }
    if(test->writes)test->write_mean=sum/test->writes;
    free(block);
}
TEST_CODE static void test_us(char *to,unsigned ticks){
    unsigned us=(uint64_t)ticks*1000/46875;
    snprintf(to,12,"%u.%u",us/1000,us/100%10);
}
TEST_CODE static void test_show(int done){
    char line[80],v[7][12];
    pixels=bg;
    box(0,0,320,240,DARK);box(16,16,4,10,GOLD);
    snprintf(line,sizeof line,"HELLPAK 64 " FD_VERSION "   CONSOLE TEST");
    text(26,16,10,WHITE,line);
    static const char *const head[]={"SCENE","GAME","DRAW","RDP","ALL","P95","PICTURE"};
    static const short col[]={16,82,118,154,196,226,262};
    for(int i=0;i<7;i++)text(col[i],36,10,GOLD,head[i]);
    for(int i=0;i<TESTS && i<8;i++){
        const test_total *t=test->total+i;
        int y=52+i*14;
        text(col[0],y,10,i<done?WHITE:GREY,test_scenes[i].name);
        if(i>=done){if(i==done)text(col[1],y,10,GREY,"RUNNING");continue;}
        static const byte shown[]={0,1,3,2};
        for(int j=0;j<4;j++){test_us(v[j],t->mean[shown[j]]);text(col[j+1],y,10,WHITE,v[j]);}
        test_us(v[4],t->p95);text(col[5],y,10,WHITE,v[4]);
        snprintf(line,sizeof line,"%d/%d",t->good,TEST_STEPS);
        text(col[6],y,10,t->good==TEST_STEPS?C(119,255,111):HOT,line);
    }
    text(16,168,10,GREY,"MS PER PICTURE. ALL IS GAME AND DRAW.");
    if(test->writes){
        test_us(v[0],test->write_mean);test_us(v[1],test->write_max);
        snprintf(line,sizeof line,"SAVE WRITE  %s MS AVERAGE  %s MS WORST",v[0],v[1]);
    }else snprintf(line,sizeof line,"SAVE WRITE  NO SAVE CHIP FOUND");
    text(16,182,10,WHITE,line);
    if(done==TESTS){
        const test_total *t=test->total;
        snprintf(line,sizeof line,"RDP 4P DM01  CLK %u  PIPE %u  TMEM %u",t->mean[4],t->mean[5],t->mean[6]);
        text(16,196,10,WHITE,line);
        text(16,214,10,GOLD,"DONE. PLEASE PHOTOGRAPH THIS SCREEN.");
    }else text(16,214,10,GOLD,"KEEP THE CONSOLE ON. ABOUT TWO MINUTES.");
    data_cache_hit_writeback(bg,sizeof bg);
    surface_t *scr=display_get();surface_t src=surface_make(bg,FMT_RGBA16,320,240,640);
    rdpq_attach(scr,NULL);rdpq_set_mode_copy(false);rdpq_tex_blit(&src,0,0,NULL);
    rdpq_detach_wait();display_show(scr);
}
TEST_CODE void __wrap_fd_launch(void){
    // Never taken. Keeps the launcher and game loop in the image.
    if(fd_mode<0){__real_fd_launch();__real_fd_loop();}
    if(!test){
#ifdef FD_NO_RECORD
        test=calloc(1,sizeof *test);
#else
        test=calloc(1,8184);   // one data cache, so later blocks keep their placement
        _Static_assert(sizeof *test<=8184,"test block");
#endif
        test_show(0);test_write();
#ifdef FD_GALLERY
        test->scene=FD_GALLERY;
#endif
    }
#ifdef FD_LIVE
    while(test->scene<TESTS && test_scenes[test->scene].pads!=FD_LIVE_PLAYERS)test->scene++;
#endif
    test_show(test->scene);
    if(test->scene>=TESTS){
#ifdef FD_LIVE
        debugf("END\n");
#endif
        for(;;)wait_ms(100);
    }
    const test_scene *s=test_scenes+test->scene;
    fd_mode=s->mode;fd_episode=s->episode;fd_map=s->map;fd_pads=s->pads;fd_skill=2;
    fd_continue=0;fd_bloom=1;
}
#if defined FD_FIGHTS || defined FD_LIVE
#include "fdbot.inc"
#endif
#ifdef FD_SWEEP
#include "fdsweep.inc"
#elif !defined FD_LIVE
TEST_CODE void __wrap_fd_loop(void){
    const test_scene *s=test_scenes+test->scene;
    test_total *t=test->total+test->scene;
    fd_light_tick(1);
    I_SetPalette(W_CacheLumpName("PLAYPAL",PU_CACHE));
    if(fd_pads>1)R_ExecuteSetViewSize();
    memset(screens[0],0,64000);
    uint64_t sum[7]={0};
    volatile unsigned *const phase[]={&fd_rdp_time_camera,&fd_rdp_time_bsp,&fd_rdp_time_planes,&fd_rdp_time_masked,&fd_rdp_time_submit,
        &fd_rdp_time_sort,&fd_rdp_time_depth,&fd_rdp_time_walljoin,&fd_rdp_time_copy,&fd_rdp_time_display,&fd_rdp_time_overlay,&n64_audio_ticks};
    enum { PHASES=sizeof phase/sizeof *phase };
    unsigned before[PHASES];
    for(int i=0;i<PHASES;i++)before[i]=*phase[i];
    t->pictures=t->world=2166136261u;t->good=0;
    for(int n=0;n<TEST_STEPS;n++){
        if(gamestate!=GS_LEVEL || gamemap!=s->map)I_Error("Test left its map");
        for(int i=0;i<fd_pads;i++){
            // The four-player input is that of tests/replay. One player also
            // turns back, so that a single route covers more of the map.
            int sign=(i&1)?-1:1;
            if(fd_pads==1 && (n/48)&1)sign=-1;
            ticcmd_t *c=&netcmds[i][(gametic/ticdup)%BACKUPTICS];
            memset(c,0,sizeof *c);
            c->angleturn=sign*946;
            if(n>=32){c->forwardmove=50;c->sidemove=sign*40;c->buttons=BT_ATTACK;}
        }
        if(fd_pads==1)players[0].cheats|=CF_GODMODE;
#ifdef FD_STILL
        memset(&netcmds[0][(gametic/ticdup)%BACKUPTICS],0,sizeof(ticcmd_t));
#endif
#ifdef FD_GALLERY
        // Light sources in front of a camera that stands still.
        for(int i=0;i<fd_pads;i++){
            ticcmd_t *c=&netcmds[i][(gametic/ticdup)%BACKUPTICS];
            memset(c,0,sizeof *c);
            if(n%24==0){
                static const short set[][5]={
                    {MT_MISC41,MT_MISC42,MT_MISC43,MT_MISC29,MT_MISC31},
                    {MT_TROOPSHOT,MT_HEADSHOT,MT_BRUISERSHOT,MT_PLASMA,MT_ARACHPLAZ},
                    {MT_ROCKET,MT_BFG,MT_TFOG,MT_FATSHOT,MT_MISC49},
                    {MT_MISC44,MT_MISC45,MT_MISC46,MT_MISC50,MT_MISC12},
                };
                const mobj_t *me=players[i].mo;
                for(int k=0;k<5;k++){
                    static mobj_t *old[4][5];
                    if(n)P_RemoveMobj(old[i][k]);
                    angle_t a=me->angle+(k-2)*(ANG45/4);unsigned f=a>>ANGLETOFINESHIFT;
                    int type=set[n/24%4][k],d=130+k%2*40;
                    int fly=mobjinfo[type].flags&MF_NOGRAVITY;
                    mobj_t *m=P_SpawnMobj(me->x+d*finecosine[f],me->y+d*finesine[f],fly?me->z+30*FRACUNIT:ONFLOORZ,type);
                    m->tics=-1;old[i][k]=m;
                }
            }
        }
#endif
#ifdef FD_FIGHTS
        if(FD_FIGHTS<2 || test->scene>=8){
            if(!n)bot_begin();
            for(int i=0;i<fd_pads;i++)bot_play(i,&netcmds[i][(gametic/ticdup)%BACKUPTICS],n);
        }
#endif
        test_step *r=test->step+n;
        // The game step with its sounds. Mixing can also happen while drawing.
        unsigned a=TICKS_READ();
        I_SubmitSound();
#ifdef FD_BETWEEN
        fd_motion_step();
#endif
        G_Ticker();gametic++;maketic++;
        fd_light_tick(0);
        S_UpdateSounds(players[0].mo);
        I_SubmitSound();
        r->tick=TICKS_READ()-a;
#ifdef FD_BETWEEN
        // Moments between two steps must leave no trace, neither in the game
        // nor in the picture of the exact state that follows.
        for(int part=40;part<256;part+=100){
            const unsigned held=test_world();
            fd_motion_draw(part);
            if(fd_pads>1)split();else D_Display();
            fd_motion_done();
            fd_present_join();
            if(test_world()!=held)I_Error("Drawing changed the game");
        }
#endif
        unsigned wall=fd_rdp_time_walljoin;
        *(volatile uint32_t*)0xA410000Cu=0x3C0;   // clear the DP counters
        a=TICKS_READ();
        if(fd_pads>1)split();else D_Display();
        unsigned b=TICKS_READ();
        fd_present_join();
        r->hand=TICKS_READ()-b;r->draw=b-a;r->wall=fd_rdp_time_walljoin-wall;
        r->clock=*(volatile uint32_t*)0xA4100010u&0xffffff;
        r->pipe=*(volatile uint32_t*)0xA4100018u&0xffffff;
        r->tmem=*(volatile uint32_t*)0xA410001Cu&0xffffff;
#ifdef FD_TURNS
        // The same moment again, first the upper and then the lower views, each time
        // with the others from the picture before. All of them are drawn again at first,
        // since the first picture of a place can load its textures in another order.
        if(fd_pads>1){
            split();fd_present_join();
            const unsigned whole=test_picture();
            for(fd_fresh_panes=1;fd_fresh_panes<3;fd_fresh_panes++){split();fd_present_join();}
            fd_fresh_panes=3;
            if(test_picture()!=whole)I_Error("Picture in two halves differs");
        }
#endif
#ifdef FD_SHOTS
        // Hold the picture for a capture. Never part of a delivered image.
        if(n%FD_SHOTS==FD_SHOTS-1){wait_ms(30);debugf("SHOT,%d-%03d\n",test->scene,n);wait_ms(120);}
#endif
        const unsigned v[]={r->tick,r->draw,r->wall,r->hand,r->clock,r->pipe,r->tmem};
        // The RDP finishes a picture while the CPU works on the next one, and
        // has a buffer of its own for that. Here the test waits for it instead,
        // which does not count.
        test->order[n]=r->draw+r->tick;
        for(int i=0;i<7;i++)sum[i]+=i==2?test->order[n]:v[i];
        unsigned pic=test_picture(),world=test_world();
        t->pictures=test_fold(t->pictures,pic);t->world=test_fold(t->world,world);
        t->good+=pic==test_expected[test->scene][n];
        debugf("STEP,%d,%d,%u,%u,%u,%u,%u,%u,%u,%08x,%08x\n",test->scene,n,v[0],v[1],v[2],v[3],v[4],v[5],v[6],pic,world);
    }
    for(int i=0;i<7;i++)t->mean[i]=sum[i]/TEST_STEPS;
    test_sort(test->order,TEST_STEPS);
    t->p95=test->order[(95*TEST_STEPS+99)/100-1];t->worst=test->order[TEST_STEPS-1];
    debugf("SCENE,%d,%s,%08x,%08x,%d\n",test->scene,s->name,t->pictures,t->world,t->good);
#ifdef FD_ALL_MAPS
    heap_stats_t heap;sys_get_heap_stats(&heap);
    debugf("HEAP,%s,%d\n",s->name,heap.total-heap.used);
#endif
    debugf("PHASE,%d",test->scene);
    for(int i=0;i<PHASES;i++)debugf(",%u",(*phase[i]-before[i])/TEST_STEPS);
    debugf("\n");
    if(++test->scene==TESTS)debugf("WRITE,%d,%u,%u\nEND\n",test->writes,test->write_mean,test->write_max);
}
#endif
