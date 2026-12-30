#include "fdclock.h"
// SPDX-License-Identifier: GPL-2.0-or-later
// Handheld-sized type, split-screen score strips and cartridge launcher.
#include <stdio.h>
#include <ctype.h>
#include "doomdef.h"
#include "doomstat.h"
#include "d_event.h"
#include "d_main.h"
#include "r_local.h"
#include "i_video.h"
#include "i_sound.h"
#include "i_system.h"
#include "v_video.h"
#include "g_game.h"
#include "s_sound.h"
#include "m_menu.h"
#include "fdsave.h"
#include "fdversion.h"
#include "fdlayout.h"
#include "fddisplay.h"
#include "sounds.h"
#include "fdui.inc"
#include <rdk.h>
#include "fdinput.h"
#include "fdmotion.h"
#include "fdpace.h"
#include "fdcache.h"
#include "fdpixels.h"
#include "fdstream.h"
extern int fd_map,fd_episode,fd_pads,fd_skill,fd_continue,fd_fraglimit,fd_bloom,fd_autosave;
extern void fd_model(unsigned);
extern void fd_fx(void),fd_light_tick(int);
extern void D_Display(void),D_ProcessEvents(void);
extern int finalestage,finalecount;
extern char* finaletext;
extern void F_StartCast(void);
extern int pars[5][10], cpars[32];
static int repaint,auto_next, pick=0, inmenu, held, pcount=2;
static unsigned frame;
// The launcher moves between these screens. REPLACE asks what a new game
// should do with the checkpoint that is already in its slot.
enum { TITLE, SETUP, CONTROLS, OPTIONS, REPLACE };
enum { F_LAUNCH, F_MAP, F_SKILL, F_RESUME, F_OPTIONS, F_CONTROLS, FIELDS };
static int stage,field,level[3],scoreidx=1,choice,optrow;
static const int limits[]={5,10,20,30};
static const char *const modes[]={"PHASE 1","PHASE 2","FREEDM"};
static const char *const skill[]={"Recruit","Easy","Normal","Hard","Nightmare"};
static const int bases[]={0,36,68},counts[]={36,32,32};
static uint16_t *pixels;
static uint16_t lut[256];
static uint16_t bg[240*320] __attribute__((aligned(16)));
#define C(r,g,b) ((uint16_t)((((unsigned)(r)&248)<<8)|(((unsigned)(g)&248)<<3)|(((unsigned)(b)&248)>>2)|1))
#define WHITE C(255,248,225)
#define GREY C(173,180,181)
#define GOLD C(255,181,62)
#define HOT C(244,76,32)
#define DARK C(12,13,18)
static void box(int x,int y,int w,int h,uint16_t col) {
    for(int j=y; j<y+h; j++)for(int i=x;i<x+w;i++)pixels[j*320+i]=col;
}
static int text(int x,int y,int size,uint16_t col,const char *s) {
    const unsigned char *font=size==25?bigfont:size==16?medfont:smfont;
    const unsigned char *adv=size==25?bigadv:size==16?medadv:smadv;
    while(*s){
        unsigned a=(unsigned char)*s++-32;
        if(a>=95)continue;
        const uint8_t *p=font+size*size*a;
        for(int j=0;j<size;j++)for(int i=0;i<size;i++){
            int alpha=p[j*size+i];
            if(alpha<30 || (unsigned)(x+i)>=320 || (unsigned)(y+j)>=240)continue;
            uint16_t *dst=pixels+320*(y+j)+x+i;
            if(alpha>196 || size==10) *dst=col;
            else {
                unsigned old=*dst;
                *dst=C(((((col>>11)*alpha+(old>>11)*(256-alpha)))>>5),
                       ((((col>>6)&31)*alpha+((old>>6)&31)*(256-alpha))>>5),
                       ((((col>>1)&31)*alpha+((old>>1)&31)*(256-alpha))>>5));
            }
        }
        x+=adv[a]+(size==10?0:1);
    }
    return x;
}
// Player options, shared by the launcher and the pause menu.
enum { O_SOUND, O_MUSIC, O_BRIGHT, O_RUN, O_SAFE, O_DONE, O_ROWS };
static void options_draw(int x,int y,int w){
    static const char *const names[O_ROWS]={"Sound","Music","Brightness","Auto run","Safe area","Done"};
    static const char *const area[]={"Off","Small","CRT"};
    for(int i=0;i<O_ROWS;i++){
        int yy=y+i*20;
        uint16_t ink=i==optrow?DARK:WHITE;
        if(i==optrow)box(x,yy,w,19,GOLD);
        text(x+6,yy+1,16,ink,names[i]);
        int value=i==O_SOUND?fd_settings.sfx:i==O_MUSIC?fd_settings.music:fd_settings.gamma;
        int ticks=i<=O_MUSIC?FD_VOLUME_MAX:FD_GAMMA_MAX;
        if(i<=O_BRIGHT)for(int j=0;j<ticks;j++){
            int step=90/ticks;
            box(x+w-96+j*step,yy+6,step-2,7,j<value?(i==optrow?DARK:GOLD):(i==optrow?C(190,132,42):C(62,62,64)));
        }
        else if(i<O_DONE)text(x+w-96,yy+1,16,i==optrow?DARK:GOLD,i==O_RUN?(fd_settings.autorun?"On":"Off"):area[fd_settings.safe]);
    }
}
// Returns 1 when the player leaves. dir uses the codes from direction().
static int options_input(int dir,joypad_buttons_t b){
    if(b.b || (b.a && optrow==O_DONE))return 1;
    if(dir==1||dir==-1)optrow=(optrow+O_ROWS+dir)%O_ROWS;
    int d=dir==2||b.a?1:dir==-2?-1:0;
    if(!d)return 0;
    #define STEP(v,max) (v)=b.a?((v)==(max)?0:(v)+1):(v)+d<0?0:(v)+d>(max)?(max):(v)+d
    switch(optrow){
        case O_SOUND: STEP(fd_settings.sfx,FD_VOLUME_MAX);break;
        case O_MUSIC: STEP(fd_settings.music,FD_VOLUME_MAX);break;
        case O_BRIGHT:STEP(fd_settings.gamma,FD_GAMMA_MAX);break;
        case O_RUN:   fd_settings.autorun^=1;break;
        case O_SAFE:  STEP(fd_settings.safe,FD_SAFE_MAX);I_SetSafeArea(fd_settings.safe);break;
    }
    #undef STEP
    return 0;
}
static int resume_target(int *ep,int *map,int *sk){
    // Prefer the episode under the cursor, then the most recent checkpoint.
    if(pick>1)return 0;
    if(stage!=TITLE && !pick && fd_resume_info(0,level[0]/9+1,ep,map,sk))return 1;
    return fd_resume_info(pick,0,ep,map,sk);
}
static void paint(unsigned t,int loading){
    char tmp[64];int ep=0,mp=0,sk=0;
    int save=resume_target(&ep,&mp,&sk);
    pixels=bg;
    if(repaint||loading){
    repaint=0;
    const byte *lift=gammatable[fd_settings.gamma];
    for(int i=0;i<256;i++)lut[i]=C(palt[i*3],palt[i*3+1],palt[i*3+2]);
    // Full bleed crop from the supplied release. Leave the left side dark for text.
    static byte row[320] __attribute__((aligned(16)));
    const pi_addr_t title=dfs_rom_addr("/titles.raw")+(pick==2?64000:0);
    int held_row=-1;
    for(int y=0;y<240;y++)for(int x=0;x<320;x++){
        int k=(stage?24:32)+(x>116?(x-116)*(stage?28:220)/204:0);
        if(y>146)k=k*(202-y>0?202-y:0)/56;
        int u=pick==2?(x+161)*2/3:(x+10)*3/5;
        int v=pick==2?56+y/2:57+y*4/9;
        if(y<45) k=k*(y+8)/53;
        if(v!=held_row){
            held_row=v;
            data_cache_hit_writeback_invalidate(row,sizeof row);
            dma_read(row,title+320*v,sizeof row);
        }
        unsigned i=row[u]*3;
        int r=9+palt[i]*k/256,g=10+palt[i+1]*k/256,b=15+palt[i+2]*k/256;
        pixels[y*320+x]=C(lift[r>255?255:r],lift[g>255?255:g],lift[b>255?255:b]);
    }
    box(16,16,4,10,GOLD);text(26,16,10,WHITE,stage==TITLE?"BUILT WITH FREEDOOM":"HELLPAK 64");
    text(304-6*(int)(sizeof FD_VERSION-1),16,10,GOLD,FD_VERSION);
    if(stage==TITLE){
        for(int j=0;j<40;j++)for(int i=0;i<159;i++){
            int v=logo[j*159+i];if(v>0)pixels[320*(37+j)+16+i]=lut[v];
        }
        for(int i=0;i<3;i++){
            int y=87+i*32;
            if(i==pick){box(16,y,133,28,GOLD);box(16,y,4,28,HOT);}
            text(25,y+2,25,i==pick?DARK:WHITE,modes[i]);
            text(115,y+10,10,i==pick?DARK:GREY,i==2?"2-4P":"1P");
        }
        text(17,187,10,GREY,pick==2?"LOCAL DEATHMATCH  /  2, 3 OR 4 PLAYERS":pick?"CAMPAIGN  /  32 MAPS":"CAMPAIGN  /  4 EPISODES");
    } else {
        text(16,33,25,WHITE,modes[pick]);
        const char *label=fd_names_ui[bases[pick]+level[pick]];
        text(17,63,10,GOLD,label);
        const char *k[FIELDS]={"Launch","Map","Skill","Resume","Options","Controls"};
        if(pick==2){k[F_SKILL]="Players";k[F_RESUME]="Frags";}
        for(int i=0;i<FIELDS;i++){
            int yy=80+i*20;
            if(i==field)box(16,yy,163,19,GOLD);
            text(22,yy+1,16,i==field?DARK:WHITE,k[i]);
            const char *v="";
            if(i==F_MAP){snprintf(tmp,sizeof(tmp),"< %02d / %02d >",level[pick]+1,counts[pick]);v=tmp;}
            if(i==F_SKILL && pick==2){
                for(int n=2;n<=4;n++){
                    int x=95+(n-2)*27;
                    if(n==pcount)box(x,yy+1,24,17,field==i?DARK:GOLD);
                    text(x+4,yy+1,16,field==i?(n==pcount?GOLD:DARK):(n==pcount?DARK:GREY),n==2?"2P":n==3?"3P":"4P");
                }
                continue;
            }
            if(i==F_SKILL)v=skill[fd_skill];
            if(i==F_RESUME){
                if(pick==2)snprintf(tmp,sizeof(tmp),"< %d >",limits[scoreidx]);
                else if(save)snprintf(tmp,sizeof(tmp),pick?"MAP %02d":"E%dM%d",pick?mp:ep,mp);
                else snprintf(tmp,sizeof(tmp),"None yet");
                v=tmp;
            }
            text(95,yy+1,16,i==field?DARK:i==F_RESUME&&pick<2&&!save?GREY:GOLD,i==F_LAUNCH?"A / START":v);
        }
        if(pick==2 && pcount==3 && stage==SETUP){
            // Same 2x2 layout as the live arena. The last pane is a score
            // board, never an extra camera or simulated player.
            text(124,42,10,GOLD,"3P   /   FREE FOR ALL");
            static const uint16_t tint[3]={C(119,255,111),C(255,159,67),C(171,171,255)};
            for(int i=0;i<4;i++){
                int x=193+(i&1)*26, y=169+(i>>1)*13;
                box(x,y,24,12,i==3?DARK:tint[i]);
                if(i==3){
                    for(int row=0;row<3;row++)box(x+4,y+1+4*row,16-row*3,2,tint[row]);
                }else text(x+6,y+1,10,DARK,i==0?"P1":i==1?"P2":"P3");
            }
            text(249,170,10,WHITE,"LIVE FRAG");
            text(249,183,10,GOLD,"STANDINGS");
        }
        if(stage==OPTIONS){
            box(16,56,288,144,DARK);box(16,56,288,2,HOT);
            text(24,62,10,GOLD,"OPTIONS");
            options_draw(24,76,272);
        }
        if(stage==REPLACE){
            box(16,58,288,140,DARK);box(16,58,288,2,HOT);
            text(24,66,25,GOLD,"CHECKPOINT");
            fd_resume_info(pick,pick?1:level[0]/9+1,&ep,&mp,NULL);
            snprintf(tmp,sizeof(tmp),pick?"YOU HAVE A SAVED GAME ON MAP %02d.":"YOU HAVE A SAVED GAME ON E%dM%d.",pick?mp:ep,mp);
            text(25,97,10,WHITE,tmp);
            text(25,111,10,GREY,choice?"THIS GAME WILL SAVE OVER IT.":"THIS GAME WILL NOT AUTOSAVE.");
            static const char *const opts[]={"Keep the saved game","Replace as I play"};
            for(int i=0;i<2;i++){
                if(i==choice)box(22,132+i*24,276,21,GOLD);
                text(28,133+i*24,16,i==choice?DARK:WHITE,opts[i]);
            }
        }
        if(stage==CONTROLS){
            box(12,58,296,145,DARK);
            const char *lines[]={"STICK   MOVE / TURN","Z       FIRE      A   USE / RESPAWN","C L/R   STRAFE    C U/D   WEAPON","B       STRAFE MODIFIER","R       RUN / WALK    L   AUTOMAP","START   PAUSE / SETTINGS","B       CLOSE"};
            for(int i=0;i<7;i++)text(22,67+18*i,10,i==6?GOLD:WHITE,lines[i]);
        }
    }
    box(16,205,288,1,C(114,81,57));
    const char *hint="A SELECT    B BACK    LEFT/RIGHT CHANGE";
    if(loading)hint="LOADING  /  PLEASE WAIT";
    else if(stage==REPLACE)hint="A START GAME    B BACK";
    else if(stage==TITLE && pick==2)hint="A SETUP    START PLAY    C-UP 3P QUICK MATCH";
    else if(stage==TITLE && save){
        snprintf(tmp,sizeof(tmp),pick?"A SELECT     START RESUME MAP %02d":"A SELECT     START RESUME E%dM%d",pick?mp:ep,mp);hint=tmp;
    }else if(stage==TITLE)hint="A SELECT     START QUICK PLAY";
    text(17,213,10,loading?GOLD:WHITE,hint);
    data_cache_hit_writeback(bg,sizeof(bg));
    }
    surface_t *scr=display_get();surface_t src=surface_make(bg,FMT_RGBA16,320,240,640);
    rdpq_attach(scr,NULL);rdpq_set_mode_copy(false);rdpq_tex_blit(&src,0,0,NULL);
    if(stage==SETUP)fd_model(t);
    if(stage==TITLE){
        rdpq_set_mode_fill(RGBA32(255,155,44,255));
        for(int i=0;i<26;i++){
            int x=152+((i*67+t/(3+i%4))%165),y=198-((i*77+t*(1+(i%3))/3)%168);
            rdpq_fill_rectangle(x,y,x+(i%4?1:2),y+1);
        }
    }
    rdpq_detach_wait();display_show(scr);
}
static int direction(joypad_buttons_t b,joypad_inputs_t a){
    int v=(a.stick_y<-42)-(a.stick_y>42),h=(a.stick_x>42)-(a.stick_x<-42);
    if(!v&&!h)held=0;
    if((v||h) && (!held || (held>14 && !(held%5)))){held++;return v?v:h*2;}
    if(v||h)held++;
    return (b.d_down-b.d_up)+2*(b.d_right-b.d_left);
}
void fd_launch(void){
    stage=TITLE;field=held=0;fd_continue=0;fd_autosave=1;repaint=1;
    if(auto_next){pick=auto_next==5?1:0;level[pick]=auto_next==5?0:9*(auto_next-1);stage=SETUP;auto_next=0;}
    for(;;){
        fd_save_step();
        joypad_poll();joypad_buttons_t b=joypad_get_buttons_pressed(0);
        int dir=direction(b,joypad_get_inputs(0)),delta=dir<0?-1:1;
        int ep,mp,sk,go=0,resume=0;
        if(dir||b.a||b.b||b.start)repaint=1;
        if(stage==CONTROLS){if(b.b||b.a||b.start)stage=SETUP;}
        else if(stage==OPTIONS){if(options_input(dir,b)){fd_save_settings();stage=SETUP;}}
        else if(stage==REPLACE){
            if(b.b)stage=SETUP;
            else if(b.a||b.start){fd_autosave=choice;break;}
            else if(dir)choice^=1;
        }
        else if(stage==TITLE){
            if(dir)pick=(pick+3+delta)%3;
            if(pick==2 && b.c_up){pcount=3;break;}
            if(b.start){if(resume_target(&ep,&mp,&sk))resume=1;else go=1;}
            else if(b.a){stage=SETUP;field=resume_target(&ep,&mp,&sk)?F_RESUME:F_LAUNCH;}
        }else{
            if(b.b)stage=TITLE;
            if(dir==1||dir==-1)field=(field+FIELDS+dir)%FIELDS;
            int has=resume_target(&ep,&mp,&sk);
            if((b.start||b.a) && field==F_RESUME && has)resume=1;
            else if(b.start ||(b.a&&field==F_LAUNCH))go=1;
            else if(b.a&&field==F_CONTROLS)stage=CONTROLS;
            else if(b.a&&field==F_OPTIONS){stage=OPTIONS;optrow=0;}
            else if(dir==2||dir==-2||b.a){
                if(field==F_MAP)level[pick]=(level[pick]+delta+counts[pick])%counts[pick];
                if(field==F_SKILL){if(pick==2)pcount=2+(pcount-2+delta+3)%3;else fd_skill=(fd_skill+delta+5)%5;}
                if(field==F_RESUME&&pick==2)scoreidx=(scoreidx+delta+4)%4;
            }
        }
        if(resume){fd_episode=ep;fd_map=mp;fd_skill=sk;fd_continue=1;break;}
        if(go){
            // A new game must not silently take the place of saved progress.
            if(pick==2 || !fd_resume_info(pick,pick?1:level[0]/9+1,NULL,NULL,NULL))break;
            stage=REPLACE;choice=0;repaint=1;
        }
        paint(frame++,0);
    }
    fd_mode=pick;fd_pads=pick==2?pcount:1;fd_fraglimit=limits[scoreidx];
    if(!fd_continue){fd_episode=pick?1:level[pick]/9+1;fd_map=1+(pick?level[pick]:level[pick]%9);}
    else level[pick]=pick?fd_map-1:(fd_episode-1)*9+fd_map-1;
    stage=SETUP;paint(frame++,1);
}

#include "am_map.h"
#include "f_finale.h"
#include "d_items.h"
#include "w_wad.h"
#include "z_zone.h"
extern void R_ExecuteSetViewSize(void);
extern boolean setsizeneeded;
static int victory,cursor,notice,missing;
int fd_options_open;   // read by i_sound.c, which plays music while it is set
#define options fd_options_open
// Map whose checkpoint belongs to this run. Dying there restores its gear.
static int safe_map;
// A single world format. These three globals are also read by diagnostic
// ROMs, which enter gameplay without the front end.
int fd_fast=1;
extern void fd_wall_reset(void);
static int msg_time;
static char msg[48];
void fd_notify(const char *s) {
    if(fd_pads!=1) return;
    snprintf(msg,sizeof msg,"%.47s",s);
    msg_time=gametic+90;
}
void fd_configure(void) {
    fd_wall_reset();
    extern void fd_ripple_reset(void);
    fd_ripple_reset();
    for(int i=0;i<4;i++)playeringame[i]=(i<fd_pads);
    precache=false;
    deathmatch=fd_pads>1 ? 2 : 0;
    nomonsters=netgame=fd_pads>1;
    consoleplayer=displayplayer=0;ticdup=1;
    static const int patches[]={185,419,685,687,689};
    for(int i=0;i<5;i++)states[patches[i]].frame=32773;
    states[47].tics=4;states[48].tics=3;
    static const int pt[]={30,120,150,180,90,390,690,60,240,120,150,180,270,300,150,120,120,360,30,120,240,270,0,180,300,60,570};
    static const int ct[]={30,90,120,120,150,90,150,330,150,120,420,630,180,150,510,120,120,180,210,420,330,420,240,420,600,270,690,450,300,60,60,210};
    for(int j=0;j<27;j++) pars[1+j/9][1+j%9]=pt[j];
    memcpy(cpars,ct,sizeof(ct));
    R_SetViewSize(10,1);
    usegamma=fd_settings.gamma;
    S_SetSfxVolume(fd_settings.sfx);
    S_SetMusicVolume(fd_settings.music);
}
#ifdef FD_LIVE                          // the bot of tests/fights plays
static void bot_play(int i,ticcmd_t *c,int n);
static int live_over(void);
#endif
static void command(int i,joypad_inputs_t pad,joypad_buttons_t edge,int steps_left) {
    ticcmd_t *c=&netcmds[i][gametic%BACKUPTICS];
#ifdef FD_LIVE
    bot_play(i,c,leveltime);
    return;
#endif
    memset(c,0,sizeof *c);
    joypad_buttons_t b=pad.btn;
    int speed=fd_settings.autorun != !!b.r;
    int x=pad.stick_x,y=pad.stick_y;
    if(b.d_up||b.d_down)y=b.d_up?80:-80;
    if(b.d_left||b.d_right)x=b.d_left?-65:65;
    c->forwardmove=fd_scale_axis(y,speed?50:25);
    // The view has already shown this turn. See fdmotion.c.
    int turn;
    if(fd_input_turn(i,steps_left,&turn))c->angleturn=turn;
    else if (!b.b) c->angleturn=-fd_scale_axis(x,speed?1170:795);
    c->sidemove=(b.c_left||b.c_right)?(b.c_right?1:-1)*(speed?40:24):b.b?fd_scale_axis(x,speed?40:24):0;
    if(b.z)c->buttons|=BT_ATTACK;
    if(b.a)c->buttons|=BT_USE;
    if(!automapactive&&(edge.c_up||edge.c_down)){
        player_t *pl=&players[i];
        static const int order[]={wp_fist,wp_chainsaw,wp_pistol,wp_shotgun,wp_supershotgun,wp_chaingun,wp_missile,wp_plasma,wp_bfg};
        int w=pl->pendingweapon!=wp_nochange?pl->pendingweapon:pl->readyweapon;
        int j=0;
        while(j<9&&order[j]!=w)j++;
        for(int k=1;k<=9;k++){
            w=order[(j+(edge.c_up?k:9-k))%9];
            if(!pl->weaponowned[w])continue;
            if(w==wp_fist && pl->weaponowned[wp_chainsaw]&&!pl->powers[pw_strength])continue;
            int am=weaponinfo[w].ammo;
            if(am!=am_noammo && pl->ammo[am]<(w==wp_bfg?40:w==wp_supershotgun?2:1))continue;
            if(w==wp_supershotgun)w=wp_shotgun;
            c->buttons|=BT_CHANGE|(w<<BT_WEAPONSHIFT);break;
        }
    }
}
static int score(int i) {
    int sum=0;
    for(int j=0;j<fd_pads;j++)sum+=(i==j?-1:1)*players[i].frags[j];
    return sum;
}
static void small(int x,int y,int col,const char *s){
    while(*s){
        unsigned a=*s++-32;
        if(a>=95)continue;
        for(int j=0;j<10;j++)for(int i=0;i<10;i++)
            if(smfont[100*a+j*10+i]>70&&x+i<320&&y+j<200)screens[0][(y+j)*320+x+i]=col;
        x+=smadv[a];
    }
}
// An independent CI8 strip for each player. The RDP can reuse unchanged
// text directly. All layouts fit in 7680 bytes (2 x 320 or 4 x 160 columns).
// The board of three-player mode is on the canvas, which play does not use.
byte fd_score_pixels[640*12] __attribute__((aligned(16)));
static struct { int hp, ammo, frags, width; } bars[4];
// Player accents match the three launcher panes and remain separate from
// health warnings. All score values use the same suicide rule as victory.
static const byte trio_accent[3]={112,248,194};
static int trio_second=-1;
// Keep every score and the clock inside the 5% margin that CRTs may hide:
// column 304 of 320 and row 190 of 200 on the canvas.
enum { BOARD_RIGHT=142, BOARD_BAR=72, BOARD_FOOT=178 };
static void trio_fill(int x,int y,int w,int h,byte color){
    for(int j=0;j<h;j++)memset(screens[0]+(100+y+j)*320+160+x,color,w);
}
static void trio_label(int x,int y,byte color,const char *s){
    while(*s){
        unsigned a=(unsigned char)*s++-32;
        if(a>=95)continue;
        const byte *p=medfont+256*a;
        for(int j=0;j<16;j++)for(int i=0;i<16 && x+i<154;i++)
            if(p[16*j+i]>=104)screens[0][(100+y+j)*320+160+x+i]=color;
        x+=medadv[a]+1;
    }
}
static void trio_board(void){
    // The last quadrant belongs exclusively to us for the whole match.
    // A score change repaints the board. Other frames update only its
    // clock region once per second.
    static int last[3],map;
    const int sec=leveltime/TICRATE;
    int redraw=trio_second<0 || map!=gamemap;
    for(int i=0;i<3;i++)redraw|=last[i]!=bars[i].frags;
    if(!redraw && trio_second==sec)return;
    char buf[32];
    if(redraw){
        map=gamemap;
        trio_fill(0,0,160,100,7);
        trio_fill(0,0,160,2,248);
        snprintf(buf,sizeof(buf),"3P  /  DM%02d",gamemap);
        trio_label(8,4,248,buf);
        int best=0;
        for(int i=0;i<3;i++){
            const int f=last[i]=bars[i].frags;
            const int top=23+i*18;
            int n=f>fd_fraglimit?fd_fraglimit:f<0?0:f;
            if(f>last[best])best=i;
            trio_fill(8,top,24,16,trio_accent[i]);
            trio_label(12,top,7,i==0?"P1":i==1?"P2":"P3");
            // Tick marks fit 5, 10, 20 or 30 frags without rounding drift.
            for(int j=0;j<fd_fraglimit;j++){
                int left=j*BOARD_BAR/fd_fraglimit, right=(j+1)*BOARD_BAR/fd_fraglimit;
                trio_fill(37+left,top+5,right-left-1,6,j<n?trio_accent[i]:105);
            }
            snprintf(buf,sizeof(buf),"%d",f);
            int width=0;
            for(const char *c=buf;*c;c++)width+=medadv[*c-32]+1;
            if(width<=30)trio_label(BOARD_RIGHT-width,top,4,buf);
            else small(160+BOARD_RIGHT-(int)strlen(buf)*6,100+top+3,4,buf);
        }
        trio_fill(8,76,BOARD_RIGHT-8,1,105);
        snprintf(buf,sizeof(buf),"FIRST TO %d",fd_fraglimit);
        small(168,BOARD_FOOT,4,buf);
        if(last[best]==last[(best+1)%3]||last[best]==last[(best+2)%3])small(160+BOARD_RIGHT-48,BOARD_FOOT,248,"TIE GAME");
        else {
            snprintf(buf,sizeof(buf),"P%d %s",best+1,last[best]>=fd_fraglimit?"WINS":"LEADS");
            small(160+BOARD_RIGHT-6*(int)strlen(buf),BOARD_FOOT,trio_accent[best],buf);
        }
    }
    trio_second=sec;
    trio_fill(BOARD_RIGHT-52,4,52,16,7);
    if(sec<6000){
        snprintf(buf,sizeof(buf),"%02d:%02d",sec/60,sec%60);
        trio_label(BOARD_RIGHT-39,4,4,buf);
    }else{
        snprintf(buf,sizeof(buf),"%dH %02dM",sec/3600,sec/60%60);
        small(160+BOARD_RIGHT-6*(int)strlen(buf),107,4,buf);
    }
    fd_writeback(screens[0]+100*320,100*320);
}
static void update_strip(int p, int w, int hp, int ammo, int frags) {
    if(bars[p].width==w && bars[p].hp==hp && bars[p].ammo==ammo && bars[p].frags==frags)return;
    bars[p]=(typeof(*bars)){hp,ammo,frags,w};
    char line[48];
    snprintf(line,sizeof(line),"P%d  HP%3d  AM%3d  F%3d",p+1,hp,ammo,frags);
    byte *dst=fd_score_pixels+p*w*12;
    memset(dst,0,w*12);
    int left=fd_strip_left(p,w), x=left;
    for(char *c=line;*c;++c){
        unsigned a=(unsigned char)*c-32;
        if(a>=95)continue;
        if(*c!=' ')for(int j=0;j<10;j++)for(int i=0;i<10 && x+i<w;i++)
            if(smfont[a*100+j*10+i]>70)dst[w*(1+j)+x+i]=hp>25?4:176;
        x+=smadv[a];
    }
    if(fd_pads==3)for(int j=1;j<11;j++){
        byte *tag=dst+w*j;
        for(int i=left-1;i<left+13;i++)tag[i]=tag[i]?0:trio_accent[p];
    }
    data_cache_hit_writeback(dst,w*12);
}
static int pane_left(int p){return fd_pads>2 && (p&1)?160:0;}
static int pane_top(int p){return fd_view_top(fd_lower_pane(fd_pads,p));}
// What a dead player reads, in the first rows of the canvas
static const char respawn[]="A RESPAWN";
enum { RESPAWN_ROWS=10 };
static int respawn_width;
static void write_respawn(void) {
    memset(screens[0],FD_HOLE,320*RESPAWN_ROWS);
    small(0,0,4,respawn);
    respawn_width=0;
    for(const char *c=respawn;*c;c++)respawn_width+=smadv[*c-32];
    respawn_width=(respawn_width+7)&~7;
    fd_writeback(screens[0],320*RESPAWN_ROWS);
}
static void strip(int p) {
    const player_t *pl=&players[p];
    int am=weaponinfo[pl->readyweapon].ammo;
    int hp=pl->health>0?pl->health:0;
    update_strip(p,fd_pads==2?320:160,hp,am==am_noammo?0:pl->ammo[am],score(p));
}
static void split(void) {
    // Walk the map for each player while the RDP draws the previous view.
    fd_canvas_begin();
    for(int p=0;p<fd_pads;p++){
        if(!fd_fresh(p))continue;
        displayplayer=p;
        fd_canvas_place(pane_left(p),pane_top(p));
        // Always the same bank for a player: what a camera at rest keeps points there.
        R_RenderView(&players[p],p&1,2);
    }
    // The picture before this one still shows the scores.
    fd_present_join();
    for(int p=0;p<fd_pads;p++)strip(p);
    // Another match has cleared the canvas.
    if(!respawn_width || leveltime<3)write_respawn();
    if(fd_pads==3)trio_board();
    displayplayer=0;
    I_FinishUpdate();
}
// When four players fight in a large arena, their views can take the CPU more than 30 ms.
// The upper and the lower ones then take turns: each picture draws half of them and
// keeps the others. Every view still changes about as often, but it is on the screen
// after half the time, and every refresh shows something new.
#define TURNS_FROM (TICKS_PER_SECOND/1000*28)
#define TURNS_UNTIL (TICKS_PER_SECOND/1000*24)
static void take_turns(int play) {
    static int effort,playing;
    // Something else was over the last picture, or there is only one to begin with.
    if(!play || !playing){
        playing=play;effort=0;fd_fresh_panes=3;
        return;
    }
    const int turns=fd_fresh_panes!=3;
    effort+=((int)fd_pace_drawn(1+turns)-effort)/8;
    if(effort>(turns?TURNS_UNTIL:TURNS_FROM))fd_fresh_panes=fd_fresh_panes==1?2:1;
    else fd_fresh_panes=3;
}
static void banner(int x,int y,int w,int h) {
    data_cache_hit_writeback(bg,640*h);
    surface_t ui=surface_make(bg,FMT_RGBA16,w,h,640);
    rdpq_set_mode_copy(false);rdpq_tex_blit(&ui,x,y,NULL);
}
void fd_overlay(void){
    if(fd_pads>1)for(int p=0;p<fd_pads;p++)if(players[p].health<=0 && fd_fresh(p))
        fd_label(0,0,respawn_width,RESPAWN_ROWS,pane_left(p)+scaledviewwidth/2-30,pane_top(p)+71);
    pixels=bg;
    char buf[60];
    if(inmenu) {
        box(0,0,220,182,DARK);box(0,0,220,2,HOT);
        if(missing&&!victory){snprintf(buf,sizeof buf,"RECONNECT P%d",missing);text(12,8,25,GOLD,buf);}
        else text(12,8,25,GOLD,victory?"MATCH OVER":options?"OPTIONS":"PAUSED");
        if(victory){
            for(int i=0;i<fd_pads;i++){
                snprintf(buf,sizeof(buf),"PLAYER %d        %3d FRAGS",i+1,score(i));
                text(14,40+13*i,10,WHITE,buf);
            }
        } else if(!options) {
            text(13,37,10,GREY,fd_names_ui[bases[fd_mode]+(fd_mode?gamemap-1:(gameepisode-1)*9+gamemap-1)]);
        }
        const char *s[4]={"Resume","Options",
            fd_mode==2?"Restart match":"Save checkpoint","Title screen"};
        if(victory){s[0]="Next arena";s[1]="Rematch";s[2]="Title screen";}
        if(options)options_draw(11,40,198);
        else for(int i=0;i<(victory?3:4);i++){
            int y=(victory?98:60)+i*23;
            if(i==cursor)box(11,y,198,20,GOLD);
            text(17,y+1,16,i==cursor?DARK:WHITE,s[i]);
        }
        const int state=fd_save_status();
        // Notices: 1 after a checkpoint, 2 if that failed at once, 3 after options
        const char *saved=notice==2||(notice&&state<0)?"SAVE UNAVAILABLE":notice!=1?NULL:state==2?"SAVING":"SAVED / RESTARTS MAP WITH GEAR";
        text(13,165,10,GREY,saved?saved:options?"LEFT/RIGHT CHANGE     B DONE":victory?"A SELECT":"A SELECT     B RESUME");
        banner(48,28,220,182);
    }else if(fd_pads==1&&!automapactive&&gamestate==GS_LEVEL&&gametic<msg_time){
        int w=(strlen(msg)*6+16)&~3;
        box(0,0,w,14,DARK);text(6,2,10,GOLD,msg);banner(18,14,w,14);
    }else if(gamestate==GS_FINALE && finalestage && finalecount>40){
        box(0,0,148,14,DARK);text(6,2,10,GOLD,fd_mode?"A CAST   START FINISH":"A NEXT   START TITLE");banner(84,214,148,14);
    }
}
static void mapkey(int key,int down){
    event_t e={down?ev_keydown:ev_keyup,key,0,0};AM_Responder(&e);
}
static void closemenu(void){
    options=notice=inmenu=paused=0;S_ResumeSound();
}
static int input(uint32_t deadline,int steps_left){
    joypad_buttons_t edge[4];
    joypad_inputs_t pad[4];
    fd_input_poll(deadline,fd_pads,edge,pad);
#ifdef FD_LIVE
    if(live_over())return 1;
#endif
    joypad_buttons_t b=edge[0];
    missing=0;
    for(int p=0;p<fd_pads;p++)if(!joypad_is_connected(p)){missing=p+1;break;}
    if(missing&&!inmenu){inmenu=paused=1;options=cursor=held=notice=0;S_PauseSound();return 0;}
    if(inmenu && options && !missing){
        fd_settings_t old=fd_settings;
        int leave=options_input(direction(b,pad[0]),b);
        if(old.sfx!=fd_settings.sfx){S_SetSfxVolume(fd_settings.sfx);S_StartSound(NULL,sfx_itemup);}
        if(old.music!=fd_settings.music)S_SetMusicVolume(fd_settings.music);
        if(old.gamma!=fd_settings.gamma){usegamma=fd_settings.gamma;I_RefreshPalette();}
        if(leave){options=0;notice=fd_save_settings()?3:2;}
        return 0;
    }
    if(inmenu){
        int n=victory?3:4;
        int dir=direction(b,pad[0]);
        if(dir==2||dir==-2)dir=0;
        if(dir){cursor=(cursor+n+(dir>0?1:-1))%n;notice=0;}
        if(!victory&&(b.b||b.start)&&!missing)closemenu();
        else if(b.a||b.start){
            if(victory){
                if(cursor==2)return 1;
                if(!cursor)gamemap=gamemap%32+1;
                level[2]=gamemap-1;
                victory=0;closemenu();G_InitNew(fd_skill,1,gamemap);
            } else switch(cursor){
                case 0:if(!missing)closemenu();break;
                case 1:options=1;optrow=0;break;
                case 2:if(fd_pads==1){
                    if(gamestate==GS_LEVEL&&players[0].health>0&&fd_save_status()!=0 && fd_store()){notice=1;safe_map=gamemap;}else notice=2;
                }else{closemenu();G_InitNew(fd_skill,1,gamemap);}break;
                case 3:return 1;
            }
        }
        return 0;
    }
    if(gamestate==GS_FINALE){
        if(b.start)return 1;
        if(finalestage==1 && finalecount>40 && b.a){auto_next=gameepisode+1;return 1;}
        if(finalestage==2&&(b.a||b.z)){event_t e={ev_keydown,KEY_ENTER,0,0};F_Responder(&e);}
        if(!finalestage&&!fd_mode && (b.a||b.z)&&finalecount>40)finalecount=100000;
    }
    for(int i=1;i<fd_pads;i++)if(edge[i].start)b.start=1;
    if(b.start){inmenu=paused=1;cursor=held=notice=0;S_PauseSound();return 0;}
    if(gamestate==GS_LEVEL&&fd_pads==1){
        if(b.l)mapkey(KEY_TAB,1);
        if(automapactive){
            joypad_buttons_t h=pad[0].btn;
            mapkey('=',h.c_up);mapkey('-',h.c_down);
        }
    }
    for(int i=0;i<fd_pads;i++)command(i,pad[i],edge[i],steps_left);
    return 0;
}
// How much of a step has passed when the picture appears, in 256ths. Never the
// full 256, which stands for the exact state of the game.
static int step_part(int step){
    const int64_t part=fd_pace_clock()-step*256ll;
    return part<0?0:part>255?255:(int)part;
}
// The step that the game has reached when a picture appears that begins now.
static int step_now(void){return fd_pace_clock()>>8;}
void fd_loop(void){
    inmenu=victory=notice=held=msg_time=options=0;
    memset(bars,0,sizeof bars);
    trio_second=-1;
    fd_light_tick(1);
    safe_map=fd_continue&&fd_apply()?gamemap:0;
    joypad_poll();fd_input_flush();
    I_SetPalette(W_CacheLumpName("PLAYPAL",PU_CACHE));
    if(fd_pads>1)R_ExecuteSetViewSize();
    int last=step_now()-1;
    int entry=gamemap;
    int settled=1;       // no step has led to the current state
    while(1){
        I_SubmitSound();
        // Menus and the automap change with the game. Play is also drawn between
        // two steps, whenever the display has room for another picture.
        const int smooth=!inmenu && !paused && gamestate==GS_LEVEL && !automapactive;
        int now=fd_pace_next(last,smooth);
        if(last==now && !smooth)continue;
        fd_save_step();
        const int before=last;
        if(now-last>5)last=now-5;
        uint32_t stamp=TICKS_READ();
        while(last<now){
            last++;
            int wasmenu=inmenu;
            uint32_t deadline=stamp-(inmenu?0:(now-last)*(TICKS_PER_SECOND/TICRATE));
            if(input(deadline,now-last+1)){fd_input_flush();return;}
            if(inmenu!=wasmenu)fd_input_flush();
            if(inmenu||wasmenu){last=now;settled=1;break;}
            const int down=fd_pads==1 && players[0].playerstate!=PST_LIVE;
            fd_motion_step();
            FD_PHASE(tick,G_Ticker());gametic++;maketic++;settled=0;
            fd_light_tick(gamestate!=GS_LEVEL);
            if(fd_pads>1){
                int over=gameaction==ga_completed;
                for(int i=0;i<fd_pads;i++)if(score(i)>=fd_fraglimit)over=1;
                if(over){
                    victory=inmenu=paused=1;cursor=held=0;S_PauseSound();fd_input_flush();gameaction=ga_nothing;last=now;break;
                }
            }else if(gamestate==GS_LEVEL&&gamemap!=entry){
                entry=gamemap;
                safe_map=fd_autosave&&fd_store()?gamemap:0;
                fd_input_flush();last=now=step_now();
            }else if(down && gamestate==GS_LEVEL && players[0].playerstate==PST_LIVE && safe_map==gamemap){
                // The map has just restarted after a death.
                fd_apply();
            }
        }
        if(last!=before&&!inmenu&&players[0].mo&&gamestate==GS_LEVEL)S_UpdateSounds(players[0].mo);
        I_SubmitSound();
        fd_pace_start();
        fd_motion_draw(settled||inmenu||paused||gamestate!=GS_LEVEL||automapactive?256:step_part(last));
        if(fd_pads>1){take_turns(smooth && last==now && gamestate==GS_LEVEL && !inmenu);split();}
        else D_Display();
        fd_motion_done();
    }
}
#ifdef FD_TEST
#include "fdtest.inc"
#endif
