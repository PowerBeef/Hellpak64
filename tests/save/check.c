// SPDX-License-Identifier: GPL-2.0-or-later
// Runs the shipped fdsave.c on this computer against a simulated save chip.
// Covers upgrades from 0.8 to 0.10, five separate checkpoints, saved options,
// saves that overlap, a chip that fails or never gets done, a power cut in
// every state of the chip, and damaged pages.
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include "../../engine/src/fdsave.c"

int fd_mode, gameepisode=1, gamemap=1;
skill_t gameskill=sk_medium;
player_t players[MAXPLAYERS];
int maxammo[NUMAMMO]={200,50,300,50};
void P_SetupPsprites(player_t *p) {(void)p;}
static mobj_t body;
static uint8_t chip[131072];
static int writes;
uint32_t now;

// The chip. A sector holds anything at all while it is erased, and so do the
// bits of a page that turn to 0 while it is written.
enum { READ, STATE, ERASING };
static int mode_of_chip, armed=-1, flags, wait, takes=3, stuck, spoiled;
// Where the power goes out: 0 nowhere, 1 before the erase, 2 during the erase,
// 3 when it is done, 4 during the write, 5 when that is done
static int cut; static jmp_buf dark;
static void blank(int all)
{
    for (int i=0;i<16384;i++) {
        const int r=rand()&3;
        if (all || !r) chip[armed*128+i]=255; else if (r==1) chip[armed*128+i]=rand();
    }
}
static void ends_at(int place) {if (cut==place) longjmp(dark,1);}
bool flashram_init(void *c, flashram_info_t *i)
{
    (void)c; *i=(flashram_info_t){131072,16384,128}; return true;
}
int flashram_read(void *to, uint32_t at, int n)
{
    assert(mode_of_chip!=ERASING && at+n<=sizeof chip); mode_of_chip=READ;
    memcpy(to,chip+at,n); return n;
}
void io_write(uint32_t at, uint32_t what)
{
    assert(at==0x08010000 && mode_of_chip!=ERASING);
    if (what>>24==0x4b) {armed=what&0xffffff; assert(armed%128==0 && armed<1024);}
    else {
        assert(what==0x78000000 && armed>=0);
        ends_at(1); if (cut==2) {blank(0); ends_at(2);}
        mode_of_chip=ERASING; wait=takes; flags=0; writes++;
    }
}
uint32_t io_read(uint32_t at)
{
    assert(at==0x08000000 && mode_of_chip!=READ);
    now+=TICKS_PER_SECOND/60;
    if (mode_of_chip==ERASING) {
        if (stuck || wait-->0) return 0x11118002;
        blank(1); mode_of_chip=STATE; flags=8; ends_at(3);
    }
    return 0x11118000|flags;
}
void flashram_clear_status(void) {if (mode_of_chip==ERASING) mode_of_chip=STATE; flags=0;}
bool flashram_program_page(unsigned page, const void *data)
{
    const uint8_t *from=data; uint8_t *to=chip+page*128;
    assert(page<1024 && mode_of_chip==STATE);
    // Writing can only turn a 1 into a 0.
    for (int i=0;i<128;i++) to[i]&=cut==4 ? from[i]|rand() : from[i];
    ends_at(4);
    if (spoiled) to[rand()&127]^=1<<(rand()&7);
    ends_at(5);
    return true;
}
// Pictures go by until the save is done.
static int done(int begun)
{
    for (int i=0;begun && fd_save_status()==2;i++) {assert(i<1000); fd_save_step();}
    return begun && fd_save_status()==1;
}
static int store(void) {return done(fd_store());}
static int save_settings(void) {return done(fd_save_settings());}
static void power_on(void)
{
    memset(current,0,sizeof current); initialized=status=busy=0; active=-1;
    fd_settings=(fd_settings_t){8,8,0,1,0}; cut=0; mode_of_chip=READ;
    fd_save_init();
}
static void stand(int mode, int ep, int map, int health)
{
    fd_mode=mode; gameepisode=ep; gamemap=map;
    player_t *p=players; memset(p,0,sizeof *p); p->mo=&body;
    p->playerstate=PST_LIVE; p->health=health; p->readyweapon=wp_pistol;
    p->weaponowned[wp_fist]=p->weaponowned[wp_pistol]=1; p->ammo[am_clip]=50;
}
static int at(int mode, int ep)
{
    int e,m,s; return fd_resume_info(mode,ep,&e,&m,&s) ? e*100+m : 0;
}
// A page exactly as 0.8 to 0.10 wrote it.
static void old_page(uint8_t *b, unsigned generation, int p1ep, int p1map, int p2map)
{
    memset(b,0,PAGE); memcpy(b,"FD64",4); b[4]=1; b[5]=PAGE; put32(b+8,generation);
    for (int m=0;m<2;m++) {
        if (!(m?p2map:p1map)) continue;
        uint8_t r[]={1,m?1:p1ep,m?p2map:p1map,2,77,0,0,0,0,wp_pistol,0,3,0,50,0,0,0,0,0,0};
        memcpy(b+16+40*m,r,sizeof r);
    }
    put32(b+CRC_POS,crc_page(b));
}
int main(void)
{
    // An empty chip.
    memset(chip,0xff,sizeof chip); power_on();
    assert(fd_save_status()==1 && !at(0,0) && !at(1,0));

    // Every episode keeps its own checkpoint.
    for (int ep=1;ep<=4;ep++) {stand(0,ep,ep+1,100-ep); assert(store());}
    stand(1,1,12,55); assert(store());
    power_on();
    for (int ep=1;ep<=4;ep++) assert(at(0,ep)==ep*100+ep+1);
    assert(at(0,0)==405 && at(1,0)==112);
    stand(0,2,3,100); assert(fd_apply() && players->health==98);
    stand(0,2,4,100); assert(!fd_apply() && players->health==100);
    stand(0,2,3,98); assert(store()); power_on(); assert(at(0,0)==203);

    // Options persist, do not disturb checkpoints, and cost no write if unchanged.
    fd_settings=(fd_settings_t){3,15,4,0,2}; assert(save_settings());
    int n=writes; assert(save_settings() && writes==n);
    power_on();
    assert(fd_settings.sfx==3 && fd_settings.music==15 && fd_settings.gamma==4 &&
           !fd_settings.autorun && fd_settings.safe==2 && at(0,4)==405 && at(1,0)==112);
    fd_settings.gamma=9; assert(!save_settings());

    // Upgrade from every combination an earlier version could leave.
    int upgrades=0;
    for (int ep=1;ep<=4;ep++) for (int map=0;map<=9;map++) for (int two=0;two<=32;two++) {
        if (!map && !two) continue;
        memset(chip,0xff,sizeof chip);
        old_page(chip,6,ep,map?1:0,two?1:0); old_page(chip+BANK,7,ep,map,two);
        uint8_t before[PAGE]; memcpy(before,chip+BANK,PAGE);
        power_on();
        assert(at(0,0)==(map?ep*100+map:0) && at(1,0)==(two?100+two:0));
        assert(!memcmp(before,chip+BANK,PAGE)); // nothing is written by loading
        stand(0,ep%4+1,2,90); assert(store());
        assert(!memcmp(before,chip+BANK,PAGE)); // nor by the first new save
        power_on();
        assert(at(0,ep)==(map?ep*100+map:0) && at(1,0)==(two?100+two:0));
        assert(at(0,0)==(ep%4+1)*100+2);
        upgrades++;
    }

    // Cut the power in every state of the chip, writing to either bank and to
    // that next to an old-version page. Either the old or the new set must come
    // back whole.
    int cuts=0;
    for (int kind=0;kind<3;kind++) for (int place=1;place<=5;place++) for (int n=0;n<2000;n++) {
        memset(chip,0xff,sizeof chip);
        if (kind==2) old_page(chip,9,1,4,8);
        power_on();
        if (kind<2) {
            stand(1,1,8,60); assert(store()); stand(0,1,4,60); assert(store());
            if (kind) {stand(0,3,3,60); assert(store());}
        }
        cut=place; stand(0,1,5,61);
        if (!setjmp(dark)) {store(); assert(0);}
        power_on();
        assert(at(1,0)==108);
        assert(place==4 ? at(0,1)==104 || at(0,1)==105 : at(0,1)==(place==5?105:104));
        if (kind==1) assert(at(0,3)==303);
        cuts++;
    }

    // Saves that come while the chip is still erasing go into the same page.
    memset(chip,0xff,sizeof chip); power_on();
    for (int n=0;n<200;n++) {
        const int first=writes,ep=1+n%4,map=1+n%8;
        takes=n%7;
        stand(0,ep,map,100); assert(fd_store() && fd_save_status()==2 && at(0,ep)==ep*100+map && at(0,0)==ep*100+map);
        for (int i=n%5;i--;) fd_save_step();
        stand(1,1,1+n%32,50); assert(fd_store() && at(1,0)==101+n%32);
        fd_settings.music=n%16; assert(fd_save_settings());
        assert(done(1) && writes-first<=2);
        power_on(); assert(at(0,ep)==ep*100+map && at(1,0)==101+n%32 && fd_settings.music==n%16);
    }
    takes=3;

    // A chip that never gets done, or that keeps something else: the old set
    // stays, and the next save can succeed.
    memset(chip,0xff,sizeof chip); power_on(); stand(0,1,2,100); assert(store());
    const uint32_t start=now;
    stuck=1; stand(0,1,3,100); assert(!store() && fd_save_status()==-1 && at(0,1)==102);
    assert(now-start>=3u*TICKS_PER_SECOND && now-start<4u*TICKS_PER_SECOND);
    stuck=0; assert(store() && at(0,1)==103);
    spoiled=1; stand(0,1,4,100); assert(!store() && at(0,1)==103);
    spoiled=0; power_on(); assert(at(0,1)==103);
    stand(0,1,4,100); assert(store()); power_on(); assert(at(0,1)==104);

    // Any single flipped bit in the newest page falls back to the previous one.
    memset(chip,0xff,sizeof chip); power_on();
    stand(0,1,2,100); store(); stand(0,1,3,100); store();
    int newest=active, flips=0;
    for (int bit=0;bit<PAGE*8;bit++) {
        chip[newest*BANK+bit/8]^=1<<(bit&7); power_on(); assert(at(0,1)==102);
        chip[newest*BANK+bit/8]^=1<<(bit&7); flips++;
    }
    // Random pages with a correct checksum must be rejected or be safe to load.
    srand(64); int loaded=0;
    for (int i=0;i<200000;i++) {
        memset(chip,0xff,sizeof chip); memset(chip,0,PAGE);
        memcpy(chip,"FD64",4); chip[4]=2; chip[5]=PAGE;
        for (int j=0;j<1+rand()%4;j++) chip[6+rand()%110]=rand();
        put32(chip+CRC_POS,crc_page(chip)); power_on();
        assert(fd_settings_valid(&fd_settings));
        int e,m,s; for (int q=0;q<6;q++) if (fd_resume_info(q==5,q==5?0:q,&e,&m,&s))
            assert(e>=1 && e<=4 && m>=1 && m<=(q==5?32:9));
        loaded+=active>=0;
    }
    // The generation counter may wrap.
    memset(chip,0xff,sizeof chip); old_page(chip,0xffffffffu,1,2,0); power_on();
    stand(0,1,6,100); assert(store()); power_on(); assert(at(0,1)==106);
    printf("%d upgrades, %d power cuts, %d flipped bits, 200000 random pages (%d loadable): pass\n",
           upgrades,cuts,flips,loaded);
}
