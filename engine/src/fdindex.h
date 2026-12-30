// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_INDEX_H
#define FD_INDEX_H
#include <stdint.h>

// During R_InitData only, in this order. Index storage is released by
// fd_index_sprites. The first call returns the number of textures.
int fd_index_open(void);
void fd_index_texture(char name[8], int *width, int *height);
void fd_index_sprites(int first, int count, int *width, int *left, int *top);
// The wall textures at full (0), half (1) and quarter size (2). Open after the
// textures of a campaign are known. A page has 2,048 bytes and covers 16, 64 or
// 256 columns. A grate is a texture with its holes. The result is the address on
// the cartridge.
void fd_walls_open(void);
uint32_t fd_walls_page(int tex,int level,unsigned column,int grate);

// Monsters, items, effects and weapons at full, half and quarter size, by the
// number of their lump. The empty border is cut off: the first texel is at
// (left,top) of the original. Columns fill whole words of texture memory.
typedef struct { uint32_t place; uint8_t left,top,last,height; } fd_picture_t;
extern const fd_picture_t *fd_pictures;
static inline int fd_picture_columns(const fd_picture_t *p,int level){return (p->last>>level)+1;}
static inline int fd_picture_rows(const fd_picture_t *p,int level){return ((p->height-1)>>level)+1;}
static inline int fd_picture_stride(const fd_picture_t *p,int level){return (fd_picture_rows(p,level)+7)&~7;}
static inline unsigned fd_picture_size(const fd_picture_t *p,int level)
{
    return (fd_picture_columns(p,level)*fd_picture_stride(p,level)+15)&~15u;
}
void fd_sprites_open(void);
uint32_t fd_picture_page(int lump,int level);       // its address on the cartridge

// Sound effects by their number in S_sfx. A sound that the campaign does not
// have is of length 0. See tools/FDA1.md.
typedef struct { uint32_t rom; int length,rate,same; } fd_sound_t;
extern fd_sound_t fd_sounds[];
void fd_sounds_open(void);
#endif
