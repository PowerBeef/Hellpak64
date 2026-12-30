// SPDX-License-Identifier: GPL-2.0-or-later
// Bend the texture of a liquid along two crossing waves. The waves repeat
// with the texture, so neighboring tiles still meet. Rows move sideways and
// blocks of eight texels move up and down, which lets the CPU copy eight
// texels at a time.
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "tables.h"
#include "w_wad.h"
#include "i_system.h"
#include <rdk.h>
#include "fdripple.h"
#include "fdcache.h"
#include "fdpool.h"

extern int numflats;
// A slot stays in use until the RDP has finished the view that shows it.
enum { SLOTS=4 };
#define LATE __attribute__((aligned(16),section("fd_late_bss,\"aw\",@nobits#")))
byte fd_liquid[FD_MAX_FLATS] LATE;
static fd_flat_t surface[SLOTS] LATE;
static unsigned keys[SLOTS],next;
static byte busy[SLOTS];             // one bit for each view in the works

void fd_ripple_reset(void)
{
    static const char names[][8]={"NUKAGE","FWATER","SWATER","LAVA","BLOOD",
        "SLIME01","SLIME02","SLIME03","SLIME04","SLIME05","SLIME06","SLIME07","SLIME08"};
    memset(fd_liquid,0,sizeof fd_liquid);
    memset(keys,0,sizeof keys);
    memset(busy,0,sizeof busy);
#ifndef FD_NO_RIPPLE   // picture comparisons with older versions
    for(int i=0;i<numflats && i<FD_MAX_FLATS;i++)
        for(unsigned k=0;k<sizeof names/sizeof *names;k++)
            if(!strncasecmp(lumpinfo[firstflat+i].name,names[k],strlen(names[k])))fd_liquid[i]=1;
#endif
}
// Whole texels, up to +-size, from an angle in 256ths of a turn.
static inline int wave(unsigned turn,int size)
{
    return (finesine[(turn&255)*(FINEANGLES/256)]*size+FRACUNIT/2)>>FRACBITS;
}
// A new step every other game tic. Nothing here is random, so a replay and
// all four cameras see the same surface.
static inline unsigned step(void){return (unsigned)gametic>>1;}

// Texels have four bits. A row of 64 is eight words and a row of 32 in the
// second level eight halves, one for each block that moves up and down.
static void bend(fd_flat_t *to,const fd_flat_t *from,unsigned t)
{
    int drop[8],drop2[8];
    for(int k=0;k<8;k++){drop[k]=wave(k*32+t*5,2);drop2[k]=wave(k*32+t*5,1);}
    uint32_t *a=(uint32_t*)to->near;
    for(int y=0;y<64;y++){
        const int slide=wave(y*8-t*7,3);
        const int shift=(slide&7)*4,word=slide>>3;
        FD_CLAIM(a);FD_CLAIM(a+4);
        for(int k=0;k<8;k++){
            const uint32_t *row=(const uint32_t*)from->near+((y+drop[k])&63)*8;
            const uint32_t left=row[(k+word)&7];
            *a++=shift?left<<shift|row[(k+word+1)&7]>>(32-shift):left;
        }
    }
    uint16_t *b=(uint16_t*)to->middle;
    for(int y=0;y<32;y++){
        const int slide=wave(y*16-t*7,1);
        const int shift=(slide&3)*4,half=slide>>2;
        FD_CLAIM(b);
        for(int k=0;k<8;k++){
            const uint16_t *row=(const uint16_t*)from->middle+((y+drop2[k])&31)*8;
            const uint32_t pair=(uint32_t)row[(k+half)&7]<<16|row[(k+half+1)&7];
            *b++=pair<<shift>>16;
        }
    }
    // The waves are smaller than one texel in the last level.
    memcpy(to->far,from->far,sizeof to->far+sizeof to->colors);
}
const fd_flat_t *fd_ripple(int flat,const fd_flat_t *source)
{
    const unsigned t=step(),key=(t<<10|flat)+1;
    for(int i=0;i<SLOTS;i++)if(keys[i]==key){busy[i]|=1<<fd_bank;return surface+i;}
    int slot=-1;
    for(int i=0;i<SLOTS && slot<0;i++){
        const int k=(next+i)%SLOTS;
        if(!busy[k])slot=k;
    }
    if(slot<0){
        // More liquids in one view than slots. Let the RDP finish some.
        rspq_wait();
        memset(busy,0,sizeof busy);
        slot=next%SLOTS;
    }
    next=slot+1;
    keys[slot]=key;busy[slot]=1<<fd_bank;
    bend(surface+slot,source,t);
    fd_writeback(surface+slot,sizeof *surface);
    return surface+slot;
}
void fd_ripple_done(void){for(int i=0;i<SLOTS;i++)busy[i]&=~(1<<fd_bank);}
