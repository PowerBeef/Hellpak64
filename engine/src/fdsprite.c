// SPDX-License-Identifier: GPL-2.0-or-later
// Monsters, items, effects and weapons, drawn by the RDP as rectangles of
// texels. The CPU finds out where a sprite is and which of its columns nearer
// walls and floors cut off. Pictures come from sprites.fds in three sizes.
//
// A pixel at column x and line y shows the texel exactly there, as a wall does.
// Doom rounds the left edge of a sprite to a whole column instead.
#include <stdint.h>
#include <string.h>
#define FD_RENDER_FAST 1
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "z_zone.h"
#include "fdcache.h"
#include "fdfloor.h"
#include "fdindex.h"
#include "fdpixels.h"
#include "fdpool.h"
#include "fdsprite.h"
#include "fdstream.h"
#include "fdview.h"
#include "fdlayout.h"
#include <rdk.h>

// ---- Pictures in memory --------------------------------------------------
// They live in the zone, which can throw them out between two views. While an
// unfinished view shows one it is held.
enum { SLOTS=512, WAYS=4, HOLDS=192 };
static void *blocks[SLOTS];
static uint16_t keys[SLOTS],holds[2][HOLDS];
static byte held[SLOTS];             // one bit for each view in the works
static unsigned holding[2],turn;
extern unsigned fd_rdp_uploads;
unsigned fd_rdp_sprites,fd_rdp_sprite_loads,fd_rdp_sprite_bytes,fd_rdp_releases;

void fd_sprite_reset(void)
{
    memset(blocks,0,sizeof blocks);
    memset(held,0,sizeof held);
    holding[0]=holding[1]=0;
    fd_sprites_open();
}
void fd_sprite_done(void)
{
    const int mine=1<<fd_bank;
    while(holding[fd_bank]){
        const int slot=holds[fd_bank][--holding[fd_bank]];
        held[slot]&=~mine;
        if(!held[slot])Z_ChangeTag(blocks[slot],PU_CACHE);
    }
}
// Memory is short. Let the RDP finish what it has, then give everything back
// that only waited for it. Is there any?
int fd_view_release(void)
{
    if(!(holding[0]|holding[1]) && !fd_floor_holds())return 0;
    fd_rdp_releases++;
    fd_stream_drain();
    fd_stream.page=NULL;             // its place may go to another picture
    const int bank=fd_bank;
    for(fd_bank=0;fd_bank<2;fd_bank++){fd_floor_done();fd_sprite_done();}
    fd_bank=bank;
    return 1;
}
static int __attribute__((noinline)) fetch(unsigned set,int lump,int level,unsigned key)
{
    int slot=-1;
    do {
        for(int i=0;i<WAYS && slot<0;i++)if(!blocks[set+i])slot=set+i;
        for(int i=0;i<WAYS && slot<0;i++){
            const int k=set+(turn+i)%WAYS;
            if(!held[k]){Z_Free(blocks[k]);slot=k;}
        }
        turn++;
    }while(slot<0 && fd_view_release());
    const unsigned bytes=fd_picture_size(fd_pictures+lump,level);
    byte *p=Z_Malloc(bytes,PU_STATIC,&blocks[slot]);
    keys[slot]=key;
    data_cache_hit_invalidate(p,bytes);
    fd_stream_wait_for(dma_read_async(p,fd_picture_page(lump,level),bytes));
    fd_rdp_sprite_loads++;fd_rdp_sprite_bytes+=bytes;
    return slot;
}
static const byte *picture(int lump,int level)
{
    const unsigned key=lump*4+level,set=((key*2654435769u)>>25)*WAYS;
    int slot=-1;
    for(unsigned i=set;i<set+WAYS;i++)if(keys[i]==key && blocks[i])slot=i;
    if(slot<0)slot=fetch(set,lump,level,key);
    if(!(held[slot]>>fd_bank&1)){
        if(holding[fd_bank]==HOLDS){
            // The slot in hand is not on the list yet.
            Z_ChangeTag(blocks[slot],PU_STATIC);
            fd_view_release();
        }
        held[slot]|=1<<fd_bank;holds[fd_bank][holding[fd_bank]++]=slot;
        Z_ChangeTag(blocks[slot],PU_STATIC);
    }
    return blocks[slot];
}

// ---- Drawing ---------------------------------------------------------------
// Texture coordinates have 5 bits below one, their steps 10. The first step goes
// down the lines and the second one across.
static inline uint32_t *rectangle(uint32_t *p,int x0,int x1,int y0,int y1,float s,float t,int down,int along)
{
    x0+=fd_stream.left;x1+=fd_stream.left;y0+=fd_stream.top;y1+=fd_stream.top;
    p[0]=0xe5000000u|x1<<14|y1<<2;                          // TEXTURE_RECTANGLE_FLIP
    p[1]=5<<24|x0<<14|y0<<2;
    p[2]=(uint32_t)(int)(s*32.f)<<16|((int)(t*32.f)&0xffff);
    p[3]=(uint32_t)down<<16|(along&0xffff);
    return p+4;
}
// A sprite on the screen
typedef struct {
    int x0,x1,y0,y1;                 // pixels of the view that it can cover
    int level,flip,columns,rows,stride,each;        // texels, and columns in a page
    int down,along;                  // steps
    float left,right,top,wide,unit,lines;           // see fd_sprite_draw
    const byte *texels;
    const short *above,*below;
} sprite;
// Lines y0 to y1-1 of it
static void __attribute__((noinline)) draw(const sprite *o,int y0,int y1,int mode,unsigned light,uint32_t tone)
{
    const int flip=o->flip,each=o->each,last=(o->columns-1)/each;
    // From left to right. A flipped sprite starts at its last page.
    for(int k=0;k<=last;k++){
        const int page=flip?last-k:k,first=page*each;
        const int n=o->columns-first<each?o->columns-first:each;
        int a=o->x0,b=o->x1;
        if(k)a=fd_up(flip?o->right-(first+n)*o->wide:o->left+first*o->wide);
        if(k<last)b=fd_up(flip?o->right-first*o->wide:o->left+(first+n)*o->wide);
        if(a<o->x0)a=o->x0;
        if(b>o->x1)b=o->x1;
        if(a>=b)continue;
        fd_stream_room(36+(4>>detailshift)*(b-a)+4);
        uint32_t *p=fd_stream_mode(fd_stream.p,mode);
        const byte *const at=o->texels+first*o->stride;
        p[0]=0xe6000000u;p[1]=0;p[2]=0xe8000000u;p[3]=0;    // SYNC_LOAD, SYNC_TILE
        p+=4;
        if(fd_stream.page!=at){
            fd_stream.page=at;
            FD_COUNT(fd_rdp_uploads++);
            p[0]=0xfd10003fu;p[1]=PhysicalAddr(at);
            p[2]=0xf3000000u;p[3]=1<<24|(n*o->stride/2-1)<<12;      // LOAD_BLOCK
            p+=4;
        }
        p=fd_stream_light(p,light);
        p[0]=0xf5000000u|FMT_CI8<<19|(o->stride/8)<<9;p[1]=5<<24|1<<19|1<<9;
        p[2]=0xf2000000u;p[3]=5<<24|(o->rows-1)<<14|(n-1)<<2;
        p[4]=0xfa000000u;p[5]=tone;p[6]=p[7]=0;             // SET_PRIM_COLOR
        p+=8;
        // Round to the nearest step of a coordinate.
        const float s0=(1/64.f)-o->top*o->lines;
        const float t0=flip?o->right*o->unit-first-1/64.f:(1/64.f)-o->left*o->unit-first;
        const float t1=flip?-o->unit:o->unit;
        const int pair=detailshift;
        for(int x=a;x<b;){
            int c=o->above[x>>pair]+1,d=o->below[x>>pair],end=(x|pair)+1;
            if(c<y0)c=y0;
            if(d>y1)d=y1;
            for(;end<b;end+=1<<pair){
                int e=o->above[end>>pair]+1,f=o->below[end>>pair];
                if(e<y0)e=y0;
                if(f>y1)f=y1;
                if(e!=c || f!=d)break;
            }
            if(end>b)end=b;
            if(c<d){
                const float t=x*t1+t0;
                p=rectangle(p,x,end,c,d,c*o->lines+s0,t>0?t:0,o->down,o->along);
            }
            x=end;
        }
        fd_stream.p=p;
        fd_stream_count();
    }
}
// A spectre is made of the picture behind it, a line higher or lower and
// darker. First the RDP draws its shape in shades of gray into a mask, some lines
// at a time. Then it reads what is there already and draws that again through
// the mask. Both fit into texture memory for 64 pixels of a line. Pattern and
// shades change with every game step.
enum { MASK_LINES=20, MASK_PIXELS=64, MASK_LINE=MASK_PIXELS/8, BACK_LINE=MASK_PIXELS/4, BACK=MASK_LINE*MASK_LINES };
_Static_assert(BACK+BACK_LINE*(MASK_LINES+2)<=512,"a spectre fits into texture memory");
static uint8_t mask[MASK_LINES][SCREENWIDTH] __attribute__((aligned(64),section("fd_late_bss,\"aw\",@nobits#")));
static void __attribute__((noinline)) shadow(const sprite *o)
{
    const int left=fd_stream.left,top=fd_stream.top,width=o->x1-o->x0;
    const unsigned turn=gametic;
    uint32_t *p;
    for(int y0=o->y0;y0<o->y1;y0+=MASK_LINES){
        const int y1=o->y1-y0<MASK_LINES?o->y1:y0+MASK_LINES,lines=y1-y0;
        // The shape. All commands of these lines have to follow each other.
        fd_stream_room(2400);
        p=fd_stream_target(fd_stream.p,mask,FMT_I8,left+o->x0,0,width,lines);
        p=fd_stream_mode(p,FD_MODE_FILL);
        p[0]=0xf7000000u;p[1]=0;                            // SET_FILL_COLOR
        p[2]=0xf6000000u|(left+o->x1-1)<<14|(lines-1)<<2;p[3]=(left+o->x0)<<14;     // FILL_RECTANGLE
        fd_stream.p=p+4;
        fd_stream.top=-y0;
        draw(o,y0,y1,FD_MODE_MASKS,FD_LUT_SHADES+(turn&(FD_SHADES-1)),~0u);
        fd_stream.top=top;
        // The picture behind it
        p=fd_stream_target_view(fd_stream.p);
        fd_stream.p=fd_stream_mode(p,FD_MODE_SHADOWS);
        const int from=y0>0?y0-1:0,to=y1<viewheight?y1+1:viewheight;
        for(int x0=o->x0;x0<o->x1;x0+=MASK_PIXELS){
            const int x1=o->x1-x0<MASK_PIXELS?o->x1:x0+MASK_PIXELS;
            const int a=left+x0,b=left+x1;
            p=fd_stream.p;
            *p++=0xe6000000u;*p++=0;*p++=0xe8000000u;*p++=0;                        // SYNC_LOAD, SYNC_TILE
            *p++=0xfd000000u|FMT_I8<<19|(SCREENWIDTH-1);*p++=PhysicalAddr(mask);    // SET_TEXTURE_IMAGE
            *p++=0xf5000000u|FMT_I8<<19|MASK_LINE<<9;*p++=6<<24;                    // SET_TILE
            *p++=0xf4000000u|a<<14;*p++=6<<24|(b-1)<<14|(lines-1)<<2;               // LOAD_TILE
            *p++=0xfd000000u|FMT_RGBA16<<19|(SCREENWIDTH-1);*p++=PhysicalAddr(fd_target->buffer);
            *p++=0xf5000000u|FMT_RGBA16<<19|BACK_LINE<<9|BACK;*p++=7<<24;
            *p++=0xf4000000u|a<<14|(top+from)<<2;*p++=7<<24|(b-1)<<14|(top+to-1)<<2;
            // Tiles 0 and 1 show the mask over the lines above, 2 and 3 over those
            // below. Texture coordinates are places on the output, one line down.
            for(int k=0;k<2;k++){
                const int s=top+y0+1,t=top+from+(k?0:2);
                *p++=0xf5000000u|FMT_I8<<19|MASK_LINE<<9;*p++=(2*k)<<24;
                *p++=0xf2000000u|a<<14|s<<2;*p++=(2*k)<<24|(b-1)<<14|(s+lines-1)<<2;
                *p++=0xf5000000u|FMT_RGBA16<<19|BACK_LINE<<9|BACK;*p++=(2*k+1)<<24;
                *p++=0xf2000000u|a<<14|t<<2;*p++=(2*k+1)<<24|(b-1)<<14|(t+to-from-1)<<2;
            }
            for(int y=y0;y<y1;){
                const unsigned mix=(y+turn*7)*2654435769u;
                const int end=y+1+(mix>>30&1)<y1?y+1+(mix>>30&1):y1;
                // The first and the last line of a view have nothing on one side.
                int k=mix>>31;
                if(!k && y==0)k=1;
                if(k && end==viewheight)k=0;
                *p++=0xe4000000u|b<<14|(top+end)<<2;*p++=(2*k)<<24|a<<14|(top+y)<<2;    // TEXTURE_RECTANGLE
                *p++=a<<21|(top+y+1)<<5;*p++=1<<26|1<<10;
                y=end;
            }
            *p++=0xe7000000u;*p++=0;*p++=0;*p++=0;
            fd_stream.p=p;
            fd_stream_count();
        }
        // Texture memory and the tiles have to be filled again.
        fd_masked_begin();
    }
}
// One sprite, back to front. Above and below are the lines next to what shows
// in each column.
void fd_sprite_draw(const vissprite_t *v,const short *above,const short *below)
{
    const fd_picture_t *const pic=fd_pictures+v->patch;
    if(!pic->height)return;
    sprite o;
    // Pixels for each texel, and the other way round
    const float size=v->scale*(1/65536.f),per=1.f/size;
    const int level=(per>1.5f)+(per>3.f);
    const int width=pic->last+1;
    o.level=level;o.flip=v->xiscale<0;o.above=above;o.below=below;
    o.left=v->left*(1/65536.f)+(o.flip?(spritewidth[v->patch]>>FRACBITS)-pic->left-width:pic->left)*size;
    o.right=o.left+width*size;
    o.top=centery-(v->texturemid*(1/65536.f)-pic->top)*(size*FD_TALL);
    o.x0=fd_up(o.left);o.x1=fd_up(o.right);o.y0=fd_up(o.top);o.y1=fd_up(o.top+pic->height*(size*FD_TALL));
    if(o.x0<v->x1<<detailshift)o.x0=v->x1<<detailshift;
    if(o.x1>v->x2+1<<detailshift)o.x1=v->x2+1<<detailshift;
    if(o.y0<0)o.y0=0;
    if(o.y1>viewheight)o.y1=viewheight;
    if(o.x0>=o.x1 || o.y0>=o.y1)return;

    o.columns=fd_picture_columns(pic,level);o.rows=fd_picture_rows(pic,level);o.stride=(o.rows+7)&~7;
    o.each=2048/o.stride&~1;
    // Texels of this size for each pixel and each line, and back
    static const float half[3]={1,.5f,.25f};
    o.unit=per*half[level];
    if(o.unit>31.f)o.unit=31.f;      // far less than a pixel is left of it
    o.lines=o.unit*(1/FD_TALL);
    o.wide=size*(1<<level);
    o.down=(int)(o.lines*1024.f+.5f);
    o.along=(int)(o.unit*1024.f+.5f);
    if(o.flip)o.along=-o.along;
    o.texels=picture(v->patch,level);
    fd_rdp_sprites++;
    if(v->light&FD_SPRITE_SHADOW){shadow(&o);return;}
    if(v->light&(FD_SPRITE_FIRE|FD_SPRITE_SMOKE) && !fd_view_inverse){
        // The hot parts of fire are solid.
        const uint32_t color=(v->light&255)*0x01010100u,part=v->light>>FD_SPRITE_PART&255;
        draw(&o,o.y0,o.y1,FD_MODE_SMOKE,v->light&FD_SPRITE_FIRE?FD_LUT_DIM:FD_LUT_SPRITES,color|part);
        if(v->light&FD_SPRITE_SMOKE)return;
        draw(&o,o.y0,o.y1,FD_MODE_SPRITES,FD_LUT_HOT,color|(v->light&FD_SPRITE_GLOWS?FD_GLOW_ALPHA:255));
        return;
    }
    draw(&o,o.y0,o.y1,FD_MODE_SPRITES,FD_LUT_SPRITES+fd_view_inverse+((v->light&MF_TRANSLATION)>>MF_TRANSSHIFT<<8),
         (v->light&255)*0x01010100u|(v->light&FD_SPRITE_GLOWS?FD_GLOW_ALPHA:255));
}
// How far the middle of a sprite is below its top, in texels
int fd_sprite_middle(int lump)
{
    const fd_picture_t *p=fd_pictures+lump;
    return p->top+p->height/2;
}
