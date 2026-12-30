// SPDX-License-Identifier: GPL-2.0-or-later
// The tables of the banks on the cartridge. The FDI2 index has what the renderer
// needs to know of textures and sprites at startup, see tools/fdindex.py.
#include <stdint.h>
#include <string.h>
#include "doomtype.h"
#include "doomdef.h"
#include "m_fixed.h"
#include "i_system.h"
#include "z_zone.h"
#include "fdpack.h"
#include "fdindex.h"
#include <dragonfs.h>

extern int numtextures,*texturewidthmask,numspritelumps;
static uint8_t *body;
static const uint8_t *cursor, *end;

static unsigned u16(const uint8_t *p) {
    return (unsigned)p[0] * 256 + p[1];
}
static unsigned u32(const uint8_t *p) {
    return (u16(p) << 16) | u16(p + 2);
}

static uint32_t crc32_bytes(const uint8_t *p, unsigned len) {
    // Small nibble table, no permanent scratch buffer.
    static const uint32_t tab[16] = {
        0,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,
        0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c
    };
    uint32_t v = ~0u;
    while (len--) {
        v ^= *p++;
        v = (v >> 4) ^ tab[v & 15];
        v = (v >> 4) ^ tab[v & 15];
    }
    return ~v;
}

int fd_index_open(void) {
    uint8_t h[64] __attribute__((aligned(16)));
    uint8_t bank[64] __attribute__((aligned(16)));
    int file = dfs_open("/render.fdi");
    if (file < 0) I_Error("FDI2: no index");
    int src = dfs_open("/games.fdp");
    if (src < 0 || dfs_read(bank, 1, sizeof bank, src) != sizeof bank)
        I_Error("FDI2: no bank header");
    dfs_close(src);
    unsigned size = dfs_size(file);
    if ((unsigned)fd_mode >= 3 || size < sizeof h ||
        dfs_read(h, 1, sizeof h, file) != sizeof h ||
        memcmp(h, "FDI2", 4) || u32(h+4) != size || u32(h+8) != u32(bank+12) ||
        u32(h+12) != crc32_bytes(h+16, 48))
        I_Error("FDI2: index and bank mismatch");
    const uint8_t *d = h + 16 + fd_mode * 16;
    unsigned pos = u32(d), n = u32(d+4);
    if (u32(d+12) != u32(bank+24+fd_mode*12) || pos < sizeof h ||
        pos > size || n < 16 || n > 262144 || n > size-pos || ((pos | n) & 15))
        I_Error("FDI2: bad section");
    body = Z_Malloc(n, PU_STATIC, NULL);
    if (dfs_seek(file, pos, SEEK_SET) < 0 || dfs_read(body, 1, n, file) != (int)n ||
        crc32_bytes(body, n) != u32(d+8))
        I_Error("FDI2: invalid section CRC");
    dfs_close(file);
    const unsigned textures = u32(body);
    if (!textures || textures > 4096 || 12*textures > n-16 || u32(body+8) > (n-16-12*textures)/6)
        I_Error("FDI2: invalid renderer counts");
    cursor = body + 16;
    end = cursor + 12*textures;
    return textures;
}

void fd_index_texture(char name[8], int *width, int *height) {
    if (cursor >= end) I_Error("FDI2: too few textures");
    memcpy(name, cursor, 8);
    *width = u16(cursor+8);
    *height = u16(cursor+10);
    if (!*width || !*height) I_Error("FDI2: empty texture");
    cursor += 12;
}

void fd_index_sprites(int first, int count, int *width, int *left, int *top) {
    if (cursor != end || (unsigned)first != u32(body+4) || (unsigned)count != u32(body+8))
        I_Error("FDI2: sprite directory mismatch");
    for (int i = 0; i < count; ++i, cursor += 6) {
        width[i] = (int16_t)u16(cursor) * FRACUNIT;
        left[i] = (int16_t)u16(cursor+2) * FRACUNIT;
        top[i] = (int16_t)u16(cursor+4) * FRACUNIT;
    }
    Z_Free(body);
    body = NULL;
    cursor = end = NULL;
}

// FDM3 pages are immutable. The page ID identifies the combination of source
// bytes and palette across all three games.
#include "fdmip.h"
enum { PAGE_BYTES=sizeof(fd_flat_t), HEADER_BYTES=784, DIR_BYTES=256*8 };
_Static_assert(PAGE_BYTES==2704,"floor page");
static byte flat_index[HEADER_BYTES+DIR_BYTES] __attribute__((aligned(16)));
static int flat_file=-1;
static void open_flats(void){
    uint8_t bank[16] __attribute__((aligned(16)));
    int src=dfs_open("/games.fdp");
    if(src<0 || dfs_read(bank,1,16,src)!=16) I_Error("FDM3: bank unavailable");
    dfs_close(src);
    flat_file=dfs_open("/flats.fdm");
    if(flat_file<0 || dfs_read(flat_index,1,HEADER_BYTES,flat_file)!=HEADER_BYTES ||
        memcmp(flat_index,"FDM3",4) || u32(flat_index+4)!=u32(bank+12)) {
        I_Error("FDM3: index mismatch");
        return;
    }
    unsigned count=u32(flat_index+8), bytes=(count*8+15)&~15u;
    int size=dfs_size(flat_file);
    if(!count || count>255 || size<HEADER_BYTES ||
       dfs_read(flat_index+HEADER_BYTES,1,bytes,flat_file)!=(int)bytes ||
       u32(flat_index+12)!=crc32_bytes(flat_index+16,768+bytes)) {
        I_Error("FDM3: bad directory");
        return;
    }
    for(unsigned i=16;i<HEADER_BYTES;++i)
        if(flat_index[i]>count)I_Error("FDM3: invalid page");
    unsigned end=HEADER_BYTES+bytes;
    for(unsigned i=0;i<count;++i){
        const byte *entry=flat_index+HEADER_BYTES+8*i;
        unsigned start=16*u16(entry), n=u16(entry+2);
        if(start!=end || !n || n>PAGE_BYTES || (n>PAGE_BYTES-16 && n!=PAGE_BYTES))
            I_Error("FDM3: invalid page extent");
        end+=(n+15)&~15u;
    }
    if(end!=(unsigned)size)I_Error("FDM3: invalid file length");
}
void fd_flat_load(int flat,fd_flat_t *to){
    if((unsigned)fd_mode>=3 || (unsigned)flat>=256)I_Error("FDM3: no flat %d",flat);
    if(flat_file<0)open_flats();
    unsigned page=flat_index[16+256*fd_mode+flat];
    if(!page)I_Error("FDM3: flat %d is empty",flat);
    const byte *entry=flat_index+HEADER_BYTES+8*(page-1);
    if(dfs_seek(flat_file,16*u16(entry),SEEK_SET)<0 ||
       fdpack_page(flat_file,u16(entry+2),(unsigned char*)to,PAGE_BYTES,u32(entry+4)))
        I_Error("FDM3: corrupt flat");
}

// These banks go straight from the cartridge to where they are used. Only their tables
// are checked. Open one and read its head of 64 bytes.
static int open_bank(const char *name,const char *magic,uint8_t *h){
    uint8_t bank[16] __attribute__((aligned(16)));
    int src=dfs_open("/games.fdp");
    if(src<0 || dfs_read(bank,1,16,src)!=16)I_Error("%s: bank unavailable",magic);
    dfs_close(src);
    int file=dfs_open(name);
    if(file<0 || dfs_read(h,1,64,file)!=64 || memcmp(h,magic,4) || u32(h+4)!=u32(bank+12) ||
       u32(h+12)!=crc32_bytes(h+16,48) || (unsigned)fd_mode>=3)
        I_Error("%s: index mismatch",magic);
    return file;
}
// FDW3: the wall textures at three sizes.
static const uint16_t *wall_first,*wall_numbers;
static unsigned wall_count;
static pi_addr_t wall_rom;
void fd_walls_open(void){
    uint8_t h[64] __attribute__((aligned(16)));
    int file=open_bank("/walls.fdw","FDW3",h);
    const byte *d=h+16+16*fd_mode;
    const unsigned at=u32(d),numbers=u32(d+8),pages=u32(h+8);
    wall_count=u32(d+4);
    const unsigned bytes=(2*(2*wall_count+numbers)+15)&~15u,first=dfs_size(file)-2048*pages;
    if(wall_count!=(unsigned)numtextures || numbers>65535 || pages>65535 || at<sizeof h || (at|first)&15 || at+bytes>first)
        I_Error("FDW3: bad directory");
    uint16_t *body=Z_Malloc(bytes,PU_STATIC,NULL);
    if(dfs_seek(file,at,SEEK_SET)<0 || dfs_read(body,1,bytes,file)!=(int)bytes ||
       crc32_bytes((byte*)body,bytes)!=u32(d+12))I_Error("FDW3: corrupt directory");
    dfs_close(file);
    // Each texture as a wall, then each as a grate
    wall_first=body;wall_numbers=body+2*wall_count;
    for(unsigned i=0;i<2*wall_count;i++){
        const int mask=texturewidthmask[i%wall_count];
        if(wall_first[i]+(mask>>4)+(mask>>6)+(mask>>8)+3>numbers)I_Error("FDW3: texture %u",i);
    }
    for(unsigned i=0;i<numbers;i++)if(wall_numbers[i]>=pages)I_Error("FDW3: page %u",i);
    wall_rom=dfs_rom_addr("/walls.fdw")+first;
}
uint32_t fd_walls_page(int tex,int level,unsigned column,int grate){
    const unsigned mask=texturewidthmask[tex];
    if((unsigned)tex>=wall_count)I_Error("FDW3: no texture %d",tex);
    unsigned i=wall_first[grate?tex+wall_count:tex];
    // All pages of one size, then those of the next
    if(level)i+=(mask>>4)+1;
    if(level>1)i+=(mask>>6)+1;
    i+=(column&mask)>>(4+2*level);
    return wall_rom+2048*wall_numbers[i];
}

// FDS1: monsters, items, effects and weapons.
const fd_picture_t *fd_pictures;
static unsigned picture_count;
static pi_addr_t picture_rom;
void fd_sprites_open(void){
    uint8_t h[64] __attribute__((aligned(16)));
    int file=open_bank("/sprites.fds","FDS1",h);
    const byte *d=h+16+16*fd_mode;
    const unsigned at=u32(d),whole=dfs_size(file),size=u32(h+8),first=whole-size;
    picture_count=u32(d+4);
    const unsigned bytes=(8*picture_count+15)&~15u;
    if(picture_count!=(unsigned)numspritelumps || size>whole || at<sizeof h || (at|first|size)&15 || at+bytes>first)
        I_Error("FDS1: bad directory");
    fd_picture_t *body=Z_Malloc(bytes,PU_STATIC,NULL);
    if(dfs_seek(file,at,SEEK_SET)<0 || dfs_read(body,1,bytes,file)!=(int)bytes ||
       crc32_bytes((byte*)body,bytes)!=u32(d+8))I_Error("FDS1: corrupt directory");
    dfs_close(file);
    for(unsigned i=0;i<picture_count;i++){
        const fd_picture_t *p=body+i;
        if(p->height && 16ull*p->place+fd_picture_size(p,0)+fd_picture_size(p,1)+fd_picture_size(p,2)>size)
            I_Error("FDS1: picture %u",i);
    }
    fd_pictures=body;
    picture_rom=dfs_rom_addr("/sprites.fds")+first;
}
uint32_t fd_picture_page(int lump,int level){
    if((unsigned)lump>=picture_count)I_Error("FDS1: no picture %d",lump);
    const fd_picture_t *p=fd_pictures+lump;
    unsigned at=16*p->place;
    for(int i=0;i<level;i++)at+=fd_picture_size(p,i);
    return picture_rom+at;
}

// FDA1: sound effects.
#include "sounds.h"
fd_sound_t fd_sounds[NUMSFX];
void fd_sounds_open(void){
    uint8_t h[64] __attribute__((aligned(16)));
    int file=open_bank("/sounds.fda","FDA1",h);
    const byte *d=h+16+16*fd_mode;
    const unsigned at=u32(d),count=u32(d+4),whole=dfs_size(file),size=u32(h+8),first=whole-size;
    const unsigned bytes=(20*count+15)&~15u;
    if(count>1024 || size>whole || at<sizeof h || (at|first|size)&15 || at+bytes>first)
        I_Error("FDA1: bad directory");
    byte *table=Z_Malloc(bytes,PU_STATIC,NULL);
    if(dfs_seek(file,at,SEEK_SET)<0 || dfs_read(table,1,bytes,file)!=(int)bytes ||
       crc32_bytes(table,bytes)!=u32(d+8))I_Error("FDA1: corrupt directory");
    dfs_close(file);
    const uint32_t rom=dfs_rom_addr("/sounds.fda")+first;
    memset(fd_sounds,0,sizeof fd_sounds);
    for(int i=1;i<NUMSFX;i++)for(const byte *e=table;e<table+20*count;e+=20){
        if(strncasecmp((const char*)e,S_sfx[i].name,8))continue;
        const unsigned place=u32(e+8),length=u32(e+12),rate=u32(e+16);
        if(!length || length>size || place>size-length-16 || place&15 || !rate || rate>51200)
            I_Error("FDA1: sound %d",i);
        fd_sound_t *const s=fd_sounds+i;
        *s=(fd_sound_t){rom+place,length,rate,i};
        for(int j=1;j<i;j++)if(fd_sounds[j].length && fd_sounds[j].rom==s->rom){s->same=j;break;}
        break;
    }
    Z_Free(table);
}
