// SPDX-License-Identifier: GPL-2.0-or-later
// Checkpoints and player options share one atomic generation. Each bank owns its
// own 16 KiB erase sector. Only one 128-byte page is non-erased per bank.
// Erasing takes the chip up to half a second or more, so the game goes on
// meanwhile. fd_save_step looks once per picture whether the chip is done, then
// writes the page and checks it.
// No pointers, compiler-specific enum layout, or live map state on disk.
#include <stdint.h>
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "p_local.h"
#include "fdsave.h"
#include <n64sys.h>
#include <flashram.h>
// The steps that flashram_write consists of, from the same file of the SDK
void flashram_clear_status(void);
bool flashram_program_page(unsigned int page, const void *data);

enum {
    BANK = 65536, SECTOR = 16384, PAGE = 128, CRC_POS = 124,
    // Version 2: five 20-byte records and the player options.
    FDS_VERSION = 2, SLOTS = 5, RECORD = 20, PAYLOAD = 16,
    LAST_EPISODE = 6, OPTIONS = 12,
    // Version 1 (0.8 to 0.10): one 40-byte record per campaign.
    V1_RECORD = 40
};
_Static_assert(NUMAMMO==4 && NUMWEAPONS==9, "Change checkpoint schema and version");
_Static_assert(PAYLOAD+SLOTS*RECORD<=CRC_POS, "Checkpoint page overflow");
fd_settings_t fd_settings={.sfx=8,.music=8,.gamma=0,.autorun=1,.safe=0};
typedef uint8_t block_t[PAGE];
// What the bank in use holds, and what is on its way to the other one
static block_t current __attribute__((aligned(16)));
static block_t coming __attribute__((aligned(16)));
static int initialized, status, active = -1, busy;
static uint32_t begun;
// Commands and state of the chip
enum { FLASH=0x08000000, FLASH_COMMAND=0x08010000, ERASE_SECTOR=0x4b000000, EXECUTE=0x78000000,
       ERASE_BUSY=2, ERASE_OK=8 };
#define ERASE_LIMIT (3*TICKS_PER_SECOND)

static uint32_t get32(const uint8_t *p)
{
    return ((uint32_t)p[0]<<24) | ((uint32_t)p[1]<<16) | ((uint32_t)p[2]<<8) | p[3];
}
static void put32(uint8_t *p, uint32_t x)
{
    p[0]=x>>24; p[1]=x>>16; p[2]=x>>8; p[3]=x;
}
static uint32_t crc_page(const uint8_t *p)
{
    uint32_t v=~0u;
    for (int i=0;i<CRC_POS;i++) {
        v ^= p[i];
        for (int j=0;j<8;j++) v=(v>>1) ^ (0xedb88320u & (0u-(v&1)));
    }
    return ~v;
}
static int valid_record(const uint8_t *r, int mode)
{
    if (r[0]!=1 || r[1]<1 || r[1]>(mode?1:4) || r[2]<1 ||
        r[2]>(mode?32:9) || r[3]>sk_nightmare || !r[4] || r[4]>200 ||
        r[5]>200 || r[6]>2 || r[7]>1 || r[8]>1 || r[9]>=NUMWEAPONS)
        return 0;
    unsigned weapons=((unsigned)r[10]<<8)|r[11];
    if (weapons >= (1u<<NUMWEAPONS) || !(weapons & (1u<<r[9])) ||
        !(weapons & (1u<<wp_fist)) || (!mode && (weapons & (1u<<wp_supershotgun))))
        return 0;
    for (int i=0;i<NUMAMMO;i++)
        if ((((int)r[12+i*2]<<8) | r[13+i*2]) > maxammo[i]*(1+r[7])) return 0;
    return 1;
}
// Phase 1 episodes use slots 0 to 3. Phase 2 uses slot 4.
static int slot_of(int mode, int episode)
{
    if (mode==1) return 4;
    return mode==0 && episode>=1 && episode<=4 ? episode-1 : -1;
}
static int slot_mode(int slot) {return slot==4;}
static uint8_t *record_at(uint8_t *page, int slot) {return page+PAYLOAD+slot*RECORD;}

static void put_options(uint8_t *p)
{
    p[0]=fd_settings.sfx; p[1]=fd_settings.music; p[2]=fd_settings.gamma;
    p[3]=fd_settings.autorun | fd_settings.safe<<1;
}
static fd_settings_t get_options(const uint8_t *p)
{
    return (fd_settings_t){p[0],p[1],p[2],p[3]&1,p[3]>>1};
}
static int sealed(const uint8_t *b, int version)
{
    return !memcmp(b,"FD64",4) && b[4]==version && b[5]==PAGE &&
           get32(b+CRC_POS)==crc_page(b);
}
static int valid_page(uint8_t *b)
{
    if (!sealed(b,FDS_VERSION)) return 0;
    fd_settings_t o=get_options(b+OPTIONS);
    if (!fd_settings_valid(&o) || b[LAST_EPISODE]>4) return 0;
    for (int i=0;i<SLOTS;i++) {
        const uint8_t *r=record_at(b,i);
        if (!r[0]) continue;
        if (!valid_record(r,slot_mode(i)) || slot_of(slot_mode(i),r[1])!=i) return 0;
    }
    return !b[LAST_EPISODE] || record_at(b,b[LAST_EPISODE]-1)[0];
}
// Convert a checkpoint page from 0.8 to 0.10 in place. The flash copy is
// left alone: the first new save goes to the other bank.
static int upgrade_page(uint8_t *b)
{
    if (!sealed(b,1)) return 0;
    uint8_t page[PAGE]={0};
    int any=0;
    memcpy(page,b,12);
    page[4]=FDS_VERSION; page[LAST_EPISODE]=page[7]=0;
    for (int m=0;m<2;m++) {
        const uint8_t *r=b+PAYLOAD+m*V1_RECORD;
        if (!r[0]) continue;
        if (!valid_record(r,m)) return 0;
        memcpy(record_at(page,slot_of(m,r[1])),r,RECORD);
        if (!m) page[LAST_EPISODE]=r[1];
        any=1;
    }
    put_options(page+OPTIONS);
    put32(page+CRC_POS,crc_page(page));
    memcpy(b,page,PAGE);
    return any;
}
int fd_save_status(void) {return busy?2:status;}
static const uint8_t *latest(void) {return busy?coming:current;}
void fd_save_init(void)
{
    if (initialized) return;
    initialized=1;
    flashram_info_t info;
    if (!flashram_init(NULL,&info) || info.total_size<2u*BANK ||
        info.sector_size!=SECTOR || info.page_size!=PAGE) return;
    status=1;
    for (int i=0;i<2;i++) {
        if (flashram_read(coming,i*BANK,PAGE)!=PAGE) {status=-1;continue;}
        if (!valid_page(coming) && !upgrade_page(coming)) continue;
        uint32_t distance=get32(coming+8)-get32(current+8);
        if (active<0 || (distance && distance<0x80000000u)) {
            active=i;
            memcpy(current,coming,PAGE);
        }
    }
    if (active>=0) fd_settings=get_options(current+OPTIONS);
}
int fd_resume_info(int mode, int episode, int *ep, int *map, int *skill)
{
    if ((unsigned)mode>=2 || (active<0 && !busy)) return 0;
    if (!mode && !episode) episode=latest()[LAST_EPISODE];
    int slot=slot_of(mode,episode);
    if (slot<0) return 0;
    const uint8_t *r=latest()+PAYLOAD+slot*RECORD;
    if (!valid_record(r,mode)) return 0;
    if (ep) *ep=r[1];
    if (map) *map=r[2];
    if (skill) *skill=r[3];
    return 1;
}
// Write a complete new generation to the bank that is not in use. The old
// bank stays valid until this one has been read back and checked.
static int spare(void) {return active==0?1:0;}
static void commit(uint8_t *page)
{
    memcpy(page,"FD64",4);
    page[4]=FDS_VERSION; page[5]=PAGE;
    put32(page+8,get32(current+8)+1);
    put_options(page+OPTIONS);
    put32(page+CRC_POS,crc_page(page));
    // If the chip is still erasing, the page takes the place of the one before.
    memcpy(coming,page,PAGE);
    if (busy) return;
    busy=1; begun=TICKS_READ();
    io_write(FLASH_COMMAND,ERASE_SECTOR|spare()*(BANK/PAGE));
    io_write(FLASH_COMMAND,EXECUTE);
}
static int finish(int erased)
{
    block_t verify __attribute__((aligned(16)));
    flashram_clear_status();
    return erased && flashram_program_page(spare()*(BANK/PAGE),coming) &&
           flashram_read(verify,spare()*BANK,PAGE)==PAGE &&
           !memcmp(verify,coming,PAGE) && valid_page(verify);
}
void fd_save_step(void)
{
    if (!busy) return;
    const uint8_t state=io_read(FLASH);
    if ((state&ERASE_BUSY) && TICKS_SINCE(begun)<ERASE_LIMIT) return;
    if (finish((state&(ERASE_BUSY|ERASE_OK))==ERASE_OK)) {
        memcpy(current,coming,PAGE);
        active=spare(); status=1;
    } else status=-1;
    busy=0;
}
int fd_save_settings(void)
{
    if (!status || !fd_settings_valid(&fd_settings)) return 0;
    block_t page;
    memcpy(page,latest(),PAGE);
    put_options(page+OPTIONS);
    if ((busy || active>=0) && !memcmp(page+OPTIONS,latest()+OPTIONS,4)) return 1;
    commit(page);
    return 1;
}
int fd_store(void)
{
    if (!status || (unsigned)fd_mode>=2) return 0;
    const player_t *p=players;
    if (!p->mo || p->playerstate!=PST_LIVE || p->health<1 || p->health>200 ||
        p->armorpoints<0 || p->armorpoints>200 || (unsigned)p->armortype>2 ||
        (unsigned)p->readyweapon>=NUMWEAPONS || (unsigned)gameskill>sk_nightmare ||
        gamemap<1 || gamemap>(fd_mode?32:9) || (!fd_mode && (gameepisode<1 || gameepisode>4))) return 0;
    uint8_t record[RECORD]={1,fd_mode?1:gameepisode,gamemap,gameskill,p->health,
                            p->armorpoints,p->armortype,!!p->backpack,!!p->didsecret,p->readyweapon};
    unsigned mask=0;
    for (int i=0;i<NUMWEAPONS;i++) if (p->weaponowned[i]) mask|=1u<<i;
    record[10]=mask>>8; record[11]=mask;
    for (int i=0;i<NUMAMMO;i++) {
        if (p->ammo[i]<0 || p->ammo[i]>maxammo[i]*(1+record[7])) return 0;
        record[12+i*2]=p->ammo[i]>>8;
        record[13+i*2]=p->ammo[i];
    }
    if (!valid_record(record,fd_mode)) return 0;
    block_t page;
    memcpy(page,latest(),PAGE);
    memcpy(record_at(page,slot_of(fd_mode,gameepisode)),record,RECORD);
    if (!fd_mode) page[LAST_EPISODE]=gameepisode;
    if ((busy || (status==1 && active>=0)) && !memcmp(page,latest(),PAGE)) return 1;
    commit(page);
    return 1;
}
int fd_apply(void)
{
    int ep,map,skill;
    if (!fd_resume_info(fd_mode,fd_mode?1:gameepisode,&ep,&map,&skill) || map!=gamemap ||
        skill!=(int)gameskill) return 0;
    player_t *p=players;
    if (!p->mo || p->playerstate!=PST_LIVE) return 0;
    const uint8_t *r=latest()+PAYLOAD+slot_of(fd_mode,ep)*RECORD;
    p->health=p->mo->health=r[4];
    p->armorpoints=r[5]; p->armortype=r[6];
    p->backpack=r[7]; p->didsecret=r[8];
    unsigned mask=((unsigned)r[10]<<8)|r[11];
    for (int i=0;i<NUMWEAPONS;i++) p->weaponowned[i]=(mask>>i)&1;
    for (int i=0;i<NUMAMMO;i++) {
        p->maxammo[i]=maxammo[i]*(1+r[7]);
        p->ammo[i]=((int)r[12+i*2]<<8)|r[13+i*2];
    }
    // Fresh map, so no keys, temporary powers, attacks or world mutations.
    p->readyweapon=(weapontype_t)r[9];
    p->pendingweapon=wp_nochange;
    p->refire=0;
    P_SetupPsprites(p);
    return 1;
}
