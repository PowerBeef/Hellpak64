// SPDX-License-Identifier: GPL-2.0-or-later
// Host test of everything that the RDP draws over walls and floors, run by
// checksprite.py: sprites, spectres, discs on the floor, grates, the crosshair and copies of a view. Random
// ones go through the code of the cartridge. A small software RDP with a
// texture memory like the real one draws the commands, and every pixel must
// show what a plain calculation expects there.
//
// The RDP sees only what the CPU has written back, and pictures arrive from the
// cartridge no earlier than somebody waits for them.
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "fdwall.c"
#include "fdwall_model.inc"
#include "fdtone_model.inc"
#include "fdlayout.h"
#undef up
#undef down
// Few places in the zone, so that pictures have to make room for others
#define SLOTS SPRITE_SLOTS
#define WAYS SPRITE_WAYS
#include "fdsprite.c"
#undef SLOTS
#define SIZE DISC_SIZE
#define MOST DISC_MOST
#define draw draw_disc
#define count floor_count
#include "fdground.c"
#undef draw
#undef count

// ---- The rest of the game ---------------------------------------------------
enum { TEXTURES=24, PICTURES=60 };
int viewwidth,scaledviewwidth,viewheight,centerx,centery,detailshift=1,viewx,viewy,viewz,extralight,skyflatnum=9,skytexture=1,skytexturemid;
int fd_pads=1,firstflat,gametic;
fixed_t pspriteiscale,centerxfrac,centeryfrac;
angle_t viewangle,xtoviewangle[SCREENWIDTH+1];
static int widths[TEXTURES],tall[TEXTURES];
int *texturewidthmask=widths,*textureheight=tall;
lighttable_t *fixedcolormap,*colormaps;const fd_tone *fd_wall_tone;int usegamma,fd_view_inverse;
byte *screens[5];
fd_eye fd_view;fd_line_t fd_line;
static byte dresses[768];byte *translationtables=dresses;
static fixed_t across[PICTURES],middle[PICTURES];fixed_t *spritewidth=across,*spriteoffset=middle;
visplane_t *lastvisplane;static fd_source_t the_light;fd_source_t fd_halo_source(unsigned halo){return the_light;}
static byte maps[34*256] __attribute__((aligned(16)));
// The output, and the layer that keeps the views of cameras at rest
enum { LAYER_LINES=2*FD_PANE_VIEW };
static uint16_t picture_16[FD_LINES][320] __attribute__((aligned(16))),layer[LAYER_LINES][320] __attribute__((aligned(16)));
surface_t *fd_target;uint16_t fd_colors[256];
static unsigned state=20261228;
static unsigned rnd(void){state^=state<<13;state^=state>>17;return state^=state<<5;}
static int range(int a,int b){return a+(int)(rnd()%(b-a+1));}
void I_Error(char *f,...){fprintf(stderr,"%s\n",f);abort();}
void fd_floor_reset(void){}void fd_floor_done(void){}int fd_floor_holds(void){return 0;}
void I_IdleSound(void){}
int R_CheckTextureNumForName(char *n){return -1;}
void fd_line_place(void){fd_line.placed=1;}
float fd_line_column(int x){return (fd_line.u+x*fd_line.du)/(fd_line.w+x*fd_line.dw);}

// ---- The cartridge ------------------------------------------------------------
// Pictures and grates with holes. Every texel depends on its place alone.
static unsigned mix(unsigned a,unsigned b,unsigned c,unsigned d)
{
    unsigned h=a*0x9e3779b1u^b*0x85ebca6bu^(c*0x1003fu+d*0x2c1b3c6du);
    h^=h>>15;h*=0x2c1b3c6d;return h^h>>12;
}
static byte solid(unsigned h){h=h>>24;return h==FD_HOLE?0:h;}
static fd_picture_t table[PICTURES];const fd_picture_t *fd_pictures=table;
static byte picture_texel(int lump,int level,int u,int v)
{
    const unsigned h=mix(lump+100,level,u,v);
    return h%5==0?FD_HOLE:solid(h);
}
static byte grate_texel(int tex,int level,int u,int v)
{
    if((v<<level)>=tall[tex]>>16)return FD_HOLE;
    const unsigned h=mix(tex,level,u,level?v:v/4);
    return h%4==0?FD_HOLE:solid(mix(tex,level,u,v)*7);
}
void fd_walls_open(void){}
void fd_sprites_open(void){}
enum { FROM_WALLS=1<<30 };
uint32_t fd_walls_page(int tex,int level,unsigned column,int grate){assert(grate);return FROM_WALLS|tex<<16|level<<12|column>>(4+2*level);}
uint32_t fd_picture_page(int lump,int level){return lump<<4|level;}
static struct { byte *to;uint32_t page;unsigned n; } coming[512];
static int arriving,first_arriving;static uint64_t earlier;     // transfers no longer in the list
uint64_t dma_read_async(void *to,uint32_t page,unsigned long n)
{
    assert(arriving<512 && !((uintptr_t)to&15) && !(n&15));
    coming[arriving].to=to;coming[arriving].page=page;coming[arriving].n=n;
    return earlier+ ++arriving;
}

// ---- Memory as the RDP sees it -------------------------------------------------
// A second copy of everything that it reads. Only written lines get there.
static byte zone[3<<15] __attribute__((aligned(16)));static void *owner_of[1<<15];static int zone_top;
static struct { byte *at,*copy;size_t size; } parts[12];static int part_count;
static void memory(void *at,size_t size){parts[part_count].at=at;parts[part_count].size=size;parts[part_count++].copy=calloc(1,size);}
static byte *there(const void *p,size_t n)
{
    for(int i=0;i<part_count;i++)if((byte*)p>=parts[i].at && (byte*)p+n<=parts[i].at+parts[i].size)return parts[i].copy+((byte*)p-parts[i].at);
    fprintf(stderr,"the RDP reads elsewhere\n");abort();
}
// The last word of a line can reach past the end of a picture.
static const byte *eight(const byte *p)
{
    static byte last[8];
    for(int i=0;i<part_count;i++){
        const byte *end=parts[i].at+parts[i].size;
        if(p<parts[i].at || p>=end || p+8<=end)continue;
        memset(last,0xee,8);memcpy(last,parts[i].copy+(p-parts[i].at),end-p);
        return last;
    }
    return there(p,8);
}
void fd_writeback(const void *at,unsigned n)
{
    const byte *p=(const byte*)((uintptr_t)at&~(uintptr_t)15),*end=(const byte*)(((uintptr_t)at+n+15)&~(uintptr_t)15);
    for(int i=0;i<part_count;i++){
        const byte *a=p<parts[i].at?parts[i].at:p,*b=end>parts[i].at+parts[i].size?parts[i].at+parts[i].size:end;
        if(a<b)memcpy(parts[i].copy+(a-parts[i].at),a,b-a);
    }
}
void data_cache_writeback_invalidate_all(void){}
void data_cache_hit_invalidate(void *p,unsigned long n){memset(there(p,n),0xaa,n);}
void dma_wait_finished(uint64_t ticket)
{
    for(;earlier+first_arriving<ticket;first_arriving++){
        byte *to=there(coming[first_arriving].to,coming[first_arriving].n);
        const uint32_t page=coming[first_arriving].page;
        if(page&FROM_WALLS){
            const int tex=page>>16&255,level=page>>12&3,number=page&4095,rows=128>>level,columns=2048/rows;
            for(int i=0;i<columns;i++)for(int v=0;v<rows;v++)*to++=grate_texel(tex,level,(number*columns+i)&widths[tex]>>level,v);
            continue;
        }
        const int lump=page>>4,level=page&3,stride=fd_picture_stride(table+lump,level);
        memset(to,0xbb,coming[first_arriving].n);
        // The halves of each word trade places in odd columns.
        for(int i=0;i<fd_picture_columns(table+lump,level);i++)for(int v=0;v<fd_picture_rows(table+lump,level);v++)
            to[i*stride+(i&1?v^4:v)]=picture_texel(lump,level,i,v);
    }
    if(first_arriving==arriving){earlier+=arriving;first_arriving=arriving=0;}
}
bool dma_finished(uint64_t ticket){static unsigned n;if((n++*2654435769u>>16)%3==0)dma_wait_finished(ticket);return earlier+first_arriving>=ticket;}
// A zone with room for few pictures. Blocks come one after another, and all
// that nobody holds are gone when it is full.
typedef memblock_t block;
// As in the real one, what is in a block begins with a cache line.
enum { HEAD=(sizeof(block)+15)&~15 };
#define BLOCK_AT(at) ((block*)(zone+(at)+HEAD)-1)
void *Z_Malloc(int size,int tag,void *user)
{
    size=(size+HEAD+15)&~15;
    if(zone_top+size>(int)sizeof zone){
        // Start again, once nothing here is in use.
        for(;;){
            int used=0;
            for(int at=0;at<zone_top;at+=BLOCK_AT(at)->size){const block *b=BLOCK_AT(at);used|=b->user && b->tag<PU_PURGELEVEL;}
            if(!used)break;
            assert(fd_view_release());
        }
        for(int at=0;at<zone_top;at+=BLOCK_AT(at)->size){const block *b=BLOCK_AT(at);if(b->user)*b->user=NULL;}
        zone_top=0;
    }
    block *b=BLOCK_AT(zone_top);
    *b=(block){.size=size,.user=user,.tag=tag,.id=0x1d4a11};zone_top+=size;
    memset(b+1,0xcc,size-HEAD);
    *(void**)user=b+1;
    return b+1;
}
void Z_Free(void *p){block *b=(block*)p-1;assert(b->user);*b->user=NULL;b->user=NULL;}
void Z_ChangeTag2(void *p,int tag){((block*)p-1)->tag=tag;}

// ---- A software RDP -----------------------------------------------------------
static const byte *addresses[1<<16];static int address_count;
uint32_t physical(const void *p)
{
    for(int i=address_count-1;i>=0 && i>address_count-64;i--)if(addresses[i]==p)return 8*i+8;
    assert(address_count<1<<16);addresses[address_count++]=p;return 8*address_count;
}
static byte tmem[4096];                  // as in the chip: odd lines swapped
static struct { int size,line,at,clamp_s,clamp_t,mask_s,mask_t,shift_s,shift_t,sl,tl,sh,th; } tiles[8];
static struct { const byte *at;int width; } image;static struct { byte *at;int size,lines; } target;
static uint64_t mode;static unsigned combine;static int least_alpha,glow_alpha;static uint32_t fill_color,prim_color;
static int tris,loads;
static int wrap(int c,int clamp,int mask,int shift,int low,int high)
{
    c=shift?c>>shift:c;
    c-=low<<3;                          // to 10.5
    if(clamp || !mask){if(c<0)c=0;else if(c>(high-low)<<3)c=(high-low)<<3;}
    c>>=5;
    return mask?c&((1<<mask)-1):c;
}
// The bytes of a texel in texture memory, 16 bits in the order of this machine.
// S, T in 10.5.
static const byte *fetch_texel(int tile,int s,int t)
{
    const typeof(*tiles) *q=tiles+tile;
    const int u=wrap(s,q->clamp_s,q->mask_s,q->shift_s,q->sl,q->sh),v=wrap(t,q->clamp_t,q->mask_t,q->shift_t,q->tl,q->th);
    int at=q->at*8+v*q->line*8+u*q->size;
    if(v&1)at^=4;
    assert(at>=0 && at<(mode&SOM_TLUT_RGBA16?2048:4096));
    return tmem+at;
}
static int shade(int c,int m){int r=0;for(int k=11;k>0;k-=5){const int v=c>>k&31;r|=((v<<3|v>>2)*m+128>>8)>>3<<k;}return r|1;}
// Mix a color with what is there. The lowest bit stays. Mixing gives the parts of a
// pixel 8 bits, and the pattern decides which way they are rounded.
static int mix_pixel(int was,const int *color,int alpha,int x,int y)
{
    static const uint8_t square[16]={0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0};
    int out=was&1;
    for(int k=0;k<3;k++){
        const int m=was>>(11-5*k)&31;
        int v=(color[k]*alpha+(m<<3|m>>2)*(255-alpha))/255;
        if((v&7)>square[(y&3)<<2|(x&3)])v=v>247?255:(v&0xf8)+8;
        out|=v>>3<<(11-5*k);
    }
    return out;
}
static void lit_color(int *out,int c,int tone){for(int k=0;k<3;k++){const int v=c>>(11-5*k)&31;out[k]=(v<<3|v>>2)*tone+128>>8;}}
static int mixes,mix_color[3],mix_alpha;         // set by sample for a pixel that is mixed
// The color of a pixel, or 0 for a hole. Light is the shade of a triangle, or -1.
static int sample(int tile,int s,int t,int light,int x,int y,int *out)
{
    const unsigned cycle=mode>>52&3;
    mixes=mode&SOM_BLENDING?1:0;
    if(mixes)assert((mode&SOM_COVERAGE_DEST_SAVE)==SOM_COVERAGE_DEST_SAVE && !(mode&SOM_RGBDITHER_NONE) && !(mode&FD_ALPHA_TO_COVERAGE) && !cycle && light<0);
    if(mode&SOM_SAMPLE_BILINEAR){
        // A disc: between four texels, the alpha of one color
        assert(mixes && combine==(unsigned)RDPQ_COMBINER1((0,0,0,PRIM),(TEX0,0,PRIM,0)) && tiles[tile].size==1 && !(mode&(SOM_TLUT_RGBA16|SOM_ALPHACOMPARE_THRESHOLD)));
        const int a=s&31,b=t&31;s&=~31;t&=~31;
        const int v=(*fetch_texel(tile,s,t)*(32-a)+*fetch_texel(tile,s+32,t)*a)*(32-b)+(*fetch_texel(tile,s,t+32)*(32-a)+*fetch_texel(tile,s+32,t+32)*a)*b;
        mix_alpha=(v>>10)*(prim_color&255)/255;
        for(int k=0;k<3;k++)mix_color[k]=prim_color>>(24-8*k)&255;
        return 1;
    }
    const byte *p=fetch_texel(tile,s,t);
    if(cycle==1){
        // A spectre: the shade in one tile, the picture behind it in the next
        const byte *q=fetch_texel(tile+1,s,t);
        assert(tiles[tile].size==1 && tiles[tile+1].size==2 && combine==(unsigned)RDPQ_COMBINER2() && !(mode&SOM_TLUT_RGBA16));
        if(*p<least_alpha)return 0;
        *out=shade(*(const uint16_t*)q,*p);return 1;
    }
    if(cycle==2){assert(tiles[tile].size==2 && !(mode&SOM_ALPHACOMPARE_THRESHOLD));*out=*(const uint16_t*)p;return 1;}
    assert(tiles[tile].size==1 && mode&SOM_TLUT_RGBA16 && mode&SOM_ALPHACOMPARE_THRESHOLD);
    const byte *e=tmem+2048+8**p;        // each color is there four times
    const int c=e[0]<<8|e[1];
    int alpha=c&1?255:0,tone=light;
    if(combine==(unsigned)RDPQ_COMBINER1((TEX0,0,PRIM,0),(TEX0,0,PRIM,0))){
        assert(light<0 && prim_color>>24==(prim_color>>16&255) && prim_color>>24==(prim_color>>8&255));
        tone=prim_color>>24;alpha=alpha*(prim_color&255)/255;
    }else if(combine==(unsigned)RDPQ_COMBINER1((0,0,0,TEX0),(0,0,0,TEX0)))assert(light<0);
    else assert(light>=0 && combine==(unsigned)RDPQ_COMBINER1((TEX0,0,SHADE,0),(0,0,0,TEX0)));
    if(alpha<least_alpha)return 0;
    if(mixes){assert(tone>=0 && (mode&SOM_ALPHADITHER_NONE)==SOM_ALPHADITHER_NONE);lit_color(mix_color,c,tone);mix_alpha=alpha;return 1;}
    if(tone<0){assert(mode&SOM_COVERAGE_DEST_ZAP && (mode&SOM_RGBDITHER_NONE)==SOM_RGBDITHER_NONE);*out=c|1;return 1;}
    // Low alpha leaves the lowest bit of the pixel at 0.
    assert(mode&FD_ALPHA_TO_COVERAGE && !(mode&SOM_COVERAGE_DEST_ZAP) && !(mode&SOM_RGBDITHER_NONE));
    assert(alpha==255 || alpha==FD_GLOW_ALPHA);
    *out=tone_pixel(c&~1|(alpha==255),tone,x,y);return 1;
}
static struct { int x0,y0,x1,y1; } reach_of;
static void put(int x,int y,int c)
{
    if(x<reach_of.x0 || x>=reach_of.x1 || y<reach_of.y0 || y>=reach_of.y1)return;
    assert(x>=0 && x<320 && y>=0 && y<target.lines);
    if(mixes){
        assert(target.at==(byte*)picture_16);
        uint16_t *const at=(uint16_t*)target.at+y*320+x;*at=mix_pixel(*at,mix_color,mix_alpha,x,y);return;
    }
    if(target.size==2)((uint16_t*)target.at)[y*320+x]=c;
    else target.at[y*320+x]=c>>11<<3|c>>13;
}
static void triangle_of(const uint32_t *p)
{
    const int left=p[0]>>23&1,tile=p[0]>>16&7,yl=(int)(p[0]<<18)>>18,ym=(int)(p[1]<<2)>>18,yh=(int)(p[1]<<18)>>18;
    assert(!(yl&3) && !(ym&3) && !(yh&3) && yh<=ym && ym<=yl && mode&SOM_TEXTURE_PERSP);
    const int64_t xh=(int)p[4];
    const int l=JOIN(8,12,1),lx=JOIN(10,14,1);
    const int s=JOIN(24,28,1),t=JOIN(24,28,0),w=JOIN(25,29,1),sx=JOIN(26,30,1),tx=JOIN(26,30,0),wx=JOIN(27,31,1),se=JOIN(32,36,1);
    tris++;
    for(int y=yh/4;y<yl/4;y++){
        const int64_t other=y<ym/4?(int)p[6]+(int64_t)(y-yh/4)*(int)p[7]:(int)p[2]+(int64_t)(y-ym/4)*(int)p[3];
        const int64_t a=left?xh:other,b=left?other:xh;
        for(int x=(a+65535)>>16;((int64_t)x<<16)<b;x++){
            const int dx=x-(int)(xh>>16),dy=y-yh/4;
            const int S=(int)((unsigned)s+(unsigned)dx*sx+(unsigned)dy*se)>>16,T=(int)((unsigned)t+(unsigned)dx*tx)>>16,W=(int)((unsigned)w+(unsigned)dx*wx)>>16;
            assert(W>0);
            double u=T*32768./W,v=S*32768./W;int c;
            u=u<-32768?-32768:u>32767?32767:u;v=v<-32768?-32768:v>32767?32767:v;
            const int L=l+dx*lx;
            assert(L>=0 && L<384<<16);
            if(sample(tile,(int)floor(v),(int)floor(u),L>255<<16?255:L>>16,x,y,&c))put(x,y,c);
        }
    }
}
static void load_words(int at,const byte *from,int words,int dxt,int line,int width,int rows,int swapped)
{
    // Either one long line with a counter, or one line of an image
    unsigned t=0;
    for(int r=0;r<rows;r++)for(int i=0;i<words;i++){
        const byte *src=eight(from+(size_t)r*width+8*i);
        const int odd=dxt?t>>11&1:swapped;
        for(int k=0;k<8;k++)tmem[(at+r*line+i)*8+(odd?k^4:k)]=src[k];
        t+=dxt;
    }
}
enum { PAGES_AT=0x1000000, LUTS=0x2000000 };
static void execute(const uint32_t *p,int words)
{
    const uint32_t *const end=p+words;
    while(p<end){
        const unsigned a=p[0],b=p[1],tile=b>>24&7;
        switch(a>>24&63){
        case 0:case 0x26:case 0x27:case 0x28:p+=2;break;
        case 0x2f:mode=(uint64_t)(a&0xffffff)<<32|b;p+=2;break;
        case 0x39:least_alpha=b&255;p+=2;break;
        case 0x3a:prim_color=b;p+=2;break;
        case 0x3b:glow_alpha=b&255;p+=2;break;
        case 0x3c:assert(a>>24==0xfc);combine=b;p+=2;break;
        case 0x2d:
            reach_of=(typeof(reach_of)){a>>14&1023,a>>2&1023,b>>14&1023,b>>2&1023};p+=2;
            assert(reach_of.x1<=320 && reach_of.y1<=target.lines);break;
        case 0x37:fill_color=b;p+=2;break;
        case 0x3f:{
            byte *const at=(byte*)addresses[b/8-1];
            const int size=a>>19&3;
            assert((a&0x7ffff)==319 && (a>>19&31)==(at==(byte*)mask?FMT_I8:FMT_RGBA16));
            target.at=at;target.size=size;target.lines=at==(byte*)mask?MASK_LINES:at==(byte*)layer?LAYER_LINES:FD_LINES;
            assert(at==(byte*)mask || at==(byte*)layer || at==(byte*)picture_16);
            p+=2;break;
        }
        case 0x3d:assert(b>=8 && !(b&7));image.at=b>=LUTS?(void*)(lut[0]+(b-LUTS)/2):b>=PAGES_AT?(void*)(data[0][0]+(b-PAGES_AT)):addresses[b/8-1];image.width=((a&1023)+1)<<(a>>19&3)>>1;p+=2;break;
        case 0x35:tiles[tile]=(typeof(*tiles)){a>>19&3,a>>9&511,a&511,b>>9&1,b>>19&1,b>>4&15,b>>14&15,b&15,b>>10&15,
            tiles[tile].sl,tiles[tile].tl,tiles[tile].sh,tiles[tile].th};p+=2;break;
        case 0x32:tiles[tile].sl=a>>12&4095;tiles[tile].tl=a&4095;tiles[tile].sh=b>>12&4095;tiles[tile].th=b&4095;p+=2;break;
        case 0x33:{                      // LOAD_BLOCK, 16 bits a texel
            const int n=(b>>12&4095)+1;
            assert(!(a&0xffffff) && !(n&3) && n<=1024 && tiles[tile].size==2);
            load_words(tiles[tile].at,image.at,n/4,b&4095,0,0,1,0);loads++;p+=2;break;
        }
        case 0x34:{                      // LOAD_TILE
            const int sl=a>>12&4095,tl=a&4095,sh=b>>12&4095,th=b&4095,n=tiles[tile].size;
            const int words=((sh>>2)-(sl>>2)+1)*n+7>>3,rows=(th>>2)-(tl>>2)+1;
            assert((n==1 || n==2) && words>0 && rows>0 && words<=tiles[tile].line && tiles[tile].at+rows*tiles[tile].line<=512);
            tiles[tile].sl=sl;tiles[tile].tl=tl;tiles[tile].sh=sh;tiles[tile].th=th;
            for(int r=0;r<rows;r++)load_words(tiles[tile].at+r*tiles[tile].line,image.at+((tl>>2)+r)*image.width+(sl>>2)*n,words,0,0,0,1,r&1);
            loads++;p+=2;break;
        }
        case 0x30:{                      // LOAD_TLUT
            const int n=(b>>14&1023)-(a>>14&1023)+1;
            assert(!(a>>14&1023) && tiles[tile].at>=256 && tiles[tile].at+n<=512);
            for(int i=0;i<n;i++)for(int k=0;k<8;k++){
                const uint16_t v=*(uint16_t*)there(image.at+2*i,2);
                tmem[(tiles[tile].at+i)*8+k]=k&1?v&255:v>>8;
            }
            p+=2;break;
        }
        case 0x0e:triangle_of(p);p+=40;break;
        case 0x24:case 0x25:{
            const int x1=a>>12&4095,y1=a&4095,x0=b>>12&4095,y0=b&4095,flip=a>>24&1;
            const int s=(int16_t)(p[2]>>16),t=(int16_t)p[2],ds=(int16_t)(p[3]>>16),dt=(int16_t)p[3];
            assert(!((x0|x1|y0|y1)&3) && x0<x1 && y0<y1 && !(mode&SOM_TEXTURE_PERSP));
            // In copy mode the last pixel and line count, and a step is four pixels.
            const int copy=(mode>>52&3)==2;
            assert(!copy || (ds==4096 && !flip));
            for(int y=y0/4;y<y1/4+copy;y++)for(int x=x0/4;x<x1/4+copy;x++){
                const int i=flip?y-y0/4:x-x0/4,j=flip?x-x0/4:y-y0/4;int c;
                if(sample(tile,(s*32+i*(copy?ds/4:ds))>>5,(t*32+j*dt)>>5,-1,x,y,&c))put(x,y,c);
            }
            p+=4;break;
        }
        case 0x36:
            assert((mode&SOM_CYCLE_FILL)==SOM_CYCLE_FILL);mixes=0;
            for(int y=(b&4095)/4;y<=(int)(a&4095)/4;y++)for(int x=(b>>12&4095)/4;x<=(int)(a>>12&4095)/4;x++){
                assert(target.size==2?fill_color>>16==(fill_color&65535):!fill_color);
                put(x,y,fill_color&65535);
            }
            p+=2;break;
        default:fprintf(stderr,"command %08x\n",a);abort();
        }
    }
    assert(p==end);
}
static struct { const uint32_t *at;int words;unsigned place,center;int records,flags; } groups[4096];static int waiting;
static wall_state in_place;
static void run_records(int i)
{
    if(groups[i].flags&1)in_place=(wall_state){-1,-1};
    static uint32_t out[1<<16];
    const wall_place o={PAGES_AT,LUTS,groups[i].place>>16,groups[i].place&65535,groups[i].center,groups[i].flags&2?~0:~1};
    const uint32_t *at=(const uint32_t*)there(groups[i].at,4*groups[i].words),*const end=at+groups[i].words;
    while(at<end){
        uint32_t *const stop=wall_model(&at,&in_place,&o,out);
        assert(stop<=out+(1<<16));
        execute(out,stop-out);
    }
    assert(at==end);
}
static void (*finished)(void*);static void *finished_arg;
void rspq_wait(void)
{
    for(int i=0;i<waiting;i++)if(groups[i].records)run_records(i);else execute((uint32_t*)there(groups[i].at,4*groups[i].words),groups[i].words);
    waiting=0;
    if(finished){finished(finished_arg);finished=NULL;}
}
void rspq_flush(void){}
void rdpq_exec(uint32_t *p,int bytes)
{
    assert(!((uintptr_t)p&15) && !(bytes&15) && p>=stream && p+bytes/4<=stream+WORDS && waiting<4096);
    groups[waiting++]=(typeof(*groups)){p,bytes/4};
}
void rspq_records(int command,const unsigned *w)
{
    if(command==CMD_PLACES)return;
    assert(!(w[0]&15) && waiting<4096);
    groups[waiting++]=(typeof(*groups)){addresses[w[1]/8-1],(w[0]&65535)/4,w[2],w[3],1,w[0]>>16};
}
void test_attach(void){target.at=(byte*)picture_16;target.size=2;target.lines=FD_LINES;mode=0;combine=0;reach_of=(typeof(reach_of)){0,0,320,FD_LINES};}
void rdpq_detach_cb(void (*f)(void*),void *arg){finished=f;finished_arg=arg;}
void rdpq_detach_wait(void){rspq_wait();}
uint32_t ticks_now(void){rspq_wait();return 0;}

// ---- What a plain calculation expects --------------------------------------------
// Every pixel can show one of a few colors: the texel under it, or one next to
// it if the place is that close to an edge.
enum { ANY=40 };
typedef struct { int n,c[ANY]; } choice;                 // -1: whatever was there
static choice want[FD_VIEW_LINES][320];
static struct { int kind;double a,b,c,d;int light,color; } by[FD_VIEW_LINES][320];   // who drew last, for a report
static unsigned mixed_pixels,mixed_count,disc_count,disc_pixels;
static unsigned pixels,open_pixels,close_calls,by_size[3],sprite_count,grate_count,spectre_count,spectre_pixels;
static void allow(choice *w,int c){for(int i=0;i<w->n;i++)if(w->c[i]==c)return;if(w->n<ANY)w->c[w->n++]=c;}
enum { MIXED_ONE=1<<16 };             // a color of the palette that is mixed with what is there
static int mix_tone,mix_part;
static void over(int x,int y,const choice *now)
{
    // Drawn on top of what is there: holes leave the old choices.
    choice *w=&want[y][x],r={0};
    int any=0;
    for(int i=0;i<now->n;i++)any|=now->c[i]>=0 && now->c[i]&MIXED_ONE;
    if(any){
        if(w->n<0 || w->n==ANY || now->n<0){w->n=-1;return;}
        for(int i=0;i<now->n;i++){
            const int c=now->c[i];int lit[3];
            if(c>=0 && !(c&MIXED_ONE)){allow(&r,c);continue;}
            if(c>=0)lit_color(lit,c&65535,mix_tone);
            for(int k=0;k<w->n;k++)allow(&r,c<0?w->c[k]:mix_pixel(w->c[k],lit,mix_part,fd_place_left+x,fd_place_top+y));
        }
        *w=r;pixels++;mixed_pixels++;if(r.n==ANY)w->n=-1;
        return;
    }
    if(w->n<0){for(int i=0;i<now->n;i++)if(now->c[i]<0)return;*w=*now;return;}
    for(int i=0;i<now->n;i++)if(now->c[i]>=0)allow(&r,now->c[i]);
    for(int i=0;i<now->n;i++)if(now->c[i]<0)for(int k=0;k<w->n;k++)allow(&r,w->c[k]);
    *w=r;pixels++;if(r.n>1)close_calls++;
}
static char report[400];
static short above[SCREENWIDTH],below[SCREENWIDTH];
static void clips(void)
{
    int a=-1,b=viewheight;const int kind=rnd()%4;
    for(int x=0;x<viewwidth;x++){
        if(kind==1 && !(rnd()%8)){a=range(-1,viewheight);b=range(-1,viewheight);}
        if(kind==2)a=x*viewheight/viewwidth/2-1,b=viewheight-x/3;
        if(kind==3 && !(rnd()%3))a=range(-1,20);
        above[x]=a;below[x]=b;
    }
}
static void one_sprite(void)
{
    vissprite_t v={0};
    const int lump=rnd()%PICTURES;const fd_picture_t *pic=table+lump;
    const double far=pow(2,(rnd()%1000)/1000.*9);
    v.scale=(int)(65536*40/far)+(rnd()&255)+50;
    if(rnd()%5==0)v.scale=FRACUNIT/2<<rnd()%2;             // weapons
    v.left=range(-300,scaledviewwidth+60)*65536+(rnd()&65535);
    v.texturemid=range(-100,200)*65536+(rnd()&65535);
    v.xiscale=rnd()&1?1:-1;v.patch=lump;
    const int light=rnd()%8?rnd()&255:255,color=rnd()%4,glows=rnd()%3==0;
    v.light=light|color<<MF_TRANSSHIFT|(glows?FD_SPRITE_GLOWS:0);
    // Fire and smoke
    const int thin=rnd()%4?0:rnd()%3?FD_SPRITE_FIRE:FD_SPRITE_SMOKE,part=range(60,200),mix=thin && !fd_view_inverse;
    if(thin){v.light=light|(glows?FD_SPRITE_GLOWS:0)|thin|part<<FD_SPRITE_PART;mixed_count++;mix_tone=light;mix_part=part;}
    // As in R_PlaceSprite
    const double size=v.scale/65536.,left=v.left/65536.,right=left+(across[lump]>>16)*size;
    int x1=(int)ceil(left),x2=(int)ceil(right)-1;
    if(x1>=scaledviewwidth || x2<0 || x2<x1)return;
    v.x1=x1<0?0:x1>>detailshift;v.x2=x2>=scaledviewwidth?viewwidth-1:x2>>detailshift;
    const int first=v.x1<<detailshift,behind=v.x2+1<<detailshift;
    clips();
    fd_sprite_draw(&v,above,below);sprite_count++;
    const double per=1/size,top=centery-v.texturemid/65536.*size*1.2;
    const int level=(per>1.5)+(per>3);by_size[level]++;
    for(int y=0;y<viewheight;y++)for(int x=first;x<behind;x++){
        if(y<=above[x>>detailshift] || y>=below[x>>detailshift])continue;
        double s=(y-top)*per/1.2-pic->top,t=(x-left)*per;
        if(v.xiscale<0)t=(across[lump]>>16)-t;
        t-=pic->left;
        const double reach=.02*per+1e-3*(1+fabs(s)+fabs(t));
        choice c={0};
        for(int a=-1;a<=1;a++)for(int b=-1;b<=1;b++){
            // The edges of the picture are exact. Inside, the last bits count.
            double S=s+a*reach,T=t+b*reach;
            if(v.xiscale<0)T-=1e-9;
            if(S<0 || T<0 || S>=pic->height || T>pic->last+1-(v.xiscale<0?0:1e-9)){allow(&c,-1);continue;}
            for(int e=-1;e<=1;e++)for(int f=-1;f<=1;f++){
                double q=S/(1<<level)+e*(1/32.+viewheight/2048.),r=T/(1<<level)+f*(1/32.+(behind-first)/2048.);
                int i=(int)floor(q),j=(int)floor(r);
                const int rows=fd_picture_rows(pic,level),columns=fd_picture_columns(pic,level);
                i=i<0?0:i>=rows?rows-1:i;j=j<0?0:j>=columns?columns-1:j;
                byte g=picture_texel(lump,level,j,i);
                if(g==FD_HOLE){allow(&c,-1);continue;}
                if(!thin && color && g>=FD_GREEN && g<FD_GREEN+16)g=dresses[(color-1)*256+g];
                if(mix && (thin==FD_SPRITE_SMOKE || !fd_is_hot(g))){allow(&c,MIXED_ONE|fd_colors[g]);continue;}
                allow(&c,tone_pixel(fd_colors[fd_view_inverse?maps[32*256+g]:g]&~1|!glows,light,fd_place_left+x,fd_place_top+y));
            }
        }
        over(x,y,&c);
        int any=0;for(int i=0;i<c.n;i++)any|=c.c[i]>=0;
        if(any)by[y][x]=(typeof(**by)){lump,s,t,per,(v.xiscale<0?-1:1)*(level+1),light,color};
    }
}
// A spectre takes its colors from what is really there, so it is drawn and
// checked at once. Every pixel of its shape shows the line above or below, which
// may belong to the spectre already, in one of the shades of the texel.
static int one_spectre(void)
{
    static uint16_t before[FD_LINES][320];
    vissprite_t v={0};
    const int lump=rnd()%PICTURES;const fd_picture_t *pic=table+lump;
    v.scale=(int)(65536*pow(2,(rnd()%1000)/1000.*7-4))+(rnd()&255);
    v.left=range(-200,scaledviewwidth+30)*65536+(rnd()&65535);v.texturemid=range(-100,200)*65536+(rnd()&65535);
    v.xiscale=rnd()&1?1:-1;v.patch=lump;v.light=255|FD_SPRITE_SHADOW;
    const double size=v.scale/65536.,left=v.left/65536.,right=left+(across[lump]>>16)*size,per=1/size,top=centery-v.texturemid/65536.*size*1.2;
    int x1=(int)ceil(left),x2=(int)ceil(right)-1,bad=0;
    if(x1>=scaledviewwidth || x2<0 || x2<x1)return 0;
    v.x1=x1<0?0:x1>>detailshift;v.x2=x2>=scaledviewwidth?viewwidth-1:x2>>detailshift;
    const int first=v.x1<<detailshift,behind=v.x2+1<<detailshift;
    clips();gametic=rnd()&1023;
    fd_wall_submit();rspq_wait();memcpy(before,picture_16,sizeof before);
    fd_sprite_draw(&v,above,below);spectre_count++;
    fd_wall_submit();rspq_wait();
    const int level=(per>1.5)+(per>3);
    for(int y=0;y<FD_LINES;y++)for(int x=0;x<320;x++){
        const int got=picture_16[y][x],was=before[y][x],X=x-fd_stream.left,Y=y-fd_stream.top;
        const int in=X>=first && X<behind && Y>=0 && Y<viewheight && Y>above[X<0?0:X>>detailshift] && Y<below[X<0?0:X>>detailshift];
        if(!in){bad+=got!=was;continue;}
        double s=(Y-top)*per/1.2-pic->top,t=(X-left)*per;
        if(v.xiscale<0)t=(across[lump]>>16)-t;
        t-=pic->left;
        const double reach=.02*per+1e-3*(1+fabs(s)+fabs(t));
        int ok=0;
        for(int a=-1;a<=1 && !ok;a++)for(int b=-1;b<=1 && !ok;b++){
            const double S=s+a*reach,T=t+b*reach;
            if(S<0 || T<0 || S>=pic->height || T>=pic->last+1){ok|=got==was;continue;}
            for(int e=-1;e<=1;e++)for(int f=-1;f<=1;f++){
                int i=(int)floor(S/(1<<level)+e*(1/32.+viewheight/2048.)),j=(int)floor(T/(1<<level)+f*(1/32.+(behind-first)/2048.));
                const int rows=fd_picture_rows(pic,level),columns=fd_picture_columns(pic,level);
                i=i<0?0:i>=rows?rows-1:i;j=j<0?0:j>=columns?columns-1:j;
                const byte g=picture_texel(lump,level,j,i);
                if(g==FD_HOLE){ok|=got==was;continue;}
                const int m=fd_shade(g,gametic&(FD_SHADES-1)),m8=m<<3|m>>2;
                if(Y>0)ok|=got==shade(before[y-1][x],m8) || got==shade(picture_16[y-1][x],m8);
                if(Y<viewheight-1)ok|=got==shade(before[y+1][x],m8);
            }
        }
        if(!ok){if(!bad++ && getenv("VERBOSE"))fprintf(stderr,"spectre %u: pixel %d %d shows %04x over %04x, above %04x, below %04x\n",spectre_count,X,Y,got,was,before[y-1][x],before[y+1][x]);}
        spectre_pixels+=got!=was;
        want[Y][X]=(choice){1,{got}};
    }
    return bad;
}
// A soft disc on the floor under a thing, or on what shows of it. Also drawn and checked
// at once.
static int one_disc(void)
{
    static uint16_t before[FD_LINES][320];
    static byte rows[4][2][SCREENWIDTH];
    const double ahead=(double)(centerx<<detailshift),eye=range(20,120),far=pow(2,4+(rnd()%1000)/1000.*6);
    vissprite_t *const v=vissprites;*v=(vissprite_t){0};vissprite_p=v+1;
    viewz=range(-50,50)*65536;
    const fixed_t floor=viewz-(int)eye*65536;v->floor=floor;
    v->scale=(int)(65536*ahead/far);v->patch=rnd()%PICTURES;
    v->gz=floor+(rnd()%3?0:range(0,140)*65536);
    const int lit=rnd()%3==0;
    the_light=lit?(fd_source_t){range(12,128),range(40,150),rnd()&0xffffff}:(fd_source_t){0};
    v->halo=lit;v->shadow=range(100,1200);
    const double size=v->scale/65536.,X=range(-60,scaledviewwidth+60)+(rnd()%64)/64.;
    v->left=(int)(X*65536)-FixedMul(middle[v->patch],v->scale);
    const double r=lit?the_light.radius:v->shadow/16.;
    const double x0=X-r*size,x1=X+r*size,y0=centery+eye*ahead*1.2/(ahead/size+r),y1=centery+eye*ahead*1.2/(ahead/size-r),high=(v->gz-floor)/65536.;
    const double alpha=(lit?the_light.alpha:DARKEST)*(high>0?1-high/HIGHEST:1);
    const int color[3]={lit?the_light.color>>16:0,lit?the_light.color>>8&255:0,lit?the_light.color&255:0};
    // Up to four planes, one of them of another floor
    fd_ground_begin();
    int owner[SCREENWIDTH],n=range(1,4);
    for(int x=0;x<viewwidth;x++)owner[x]=-1;
    for(int i=0,at=rnd()%8;i<n && at<viewwidth;i++){
        const int first=at,last=range(first,viewwidth-1),other=rnd()%4==0;
        int a=centery+range(0,30),b=range(a,viewheight-1);
        for(int x=first;x<=last;x++){
            if(!(rnd()%6)){a=centery+range(0,30);b=range(a,viewheight-1);}
            const int none=rnd()%10==0;
            rows[i][0][x]=none?255:a;rows[i][1][x]=none?0:b;
            if(!none && !other)owner[x]=i;
        }
        fd_writeback(rows[i],sizeof rows[i]);
        fd_ground_add(floor+(other?65536*8:0),first,last,rows[i][0],rows[i][1]);
        at=last+1;
    }
    fd_wall_submit();rspq_wait();memcpy(before,picture_16,sizeof before);
    fd_ground_draw(1);disc_count++;
    fd_wall_submit();rspq_wait();
    vissprite_p=vissprites;
    int bad=0,drawn=0;
    for(int y=0;y<FD_LINES;y++)for(int x=0;x<320;x++){
        const int got=picture_16[y][x],was=before[y][x],U=x-fd_stream.left,V=y-fd_stream.top;
        const int o=U>=0 && U<scaledviewwidth && V>=0 && V<viewheight?owner[U>>detailshift]:-1;
        const int in=o>=0 && V>=rows[o][0][U>>detailshift] && V<=rows[o][1][U>>detailshift];
        drawn+=got!=was;
        if(U>=0 && U<scaledviewwidth && V>=0 && V<viewheight)want[V][U]=(choice){1,{got}};
        if(!in || fd_view_inverse){bad+=got!=was;continue;}
        if(got==was)continue;                                       // small ones are left out
        // The same place on a disc of size one. Edges count to a line and a pixel.
        double least=1e9,most=-1;
        for(int a=-1;a<=1;a++)for(int b=-1;b<=1;b++){
            const double p=(U+.5+a*.6-x0)/(x1-x0)*2-1,q=(V+.5+b*.6-y0)/(y1-y0)*2-1,d=(p*p+q*q)*(32*32)/(29.*29),f=d<1?1-d:0,g=f*(2-f)*f;
            if(g<least)least=g;if(g>most)most=g;
        }
        int ok=0;
        for(int a=(int)(least*alpha)-6;a<=(int)(most*alpha)+6;a++)ok|=a>=0 && a<256 && got==mix_pixel(was,color,a,x,y);
        if(!ok && !bad++ && getenv("VERBOSE"))fprintf(stderr,"disc %u: pixel %d %d shows %04x over %04x, alpha %.1f-%.1f, %g %g to %g %g\n",disc_count,U,V,got,was,least*alpha,most*alpha,x0,y0,x1,y1);
    }
    disc_pixels+=drawn;
    return bad;
}
static side_t side;static line_t line;static seg_t the_seg;static sector_t room;
static short marks[SCREENWIDTH];
static void one_grate(void)
{
    // A line across the view with room for the whole texture or less
    drawseg_t d={0};
    const int x1=rnd()%viewwidth,x2=range(x1,viewwidth-1),tex=rnd()%TEXTURES;
    const float w1=pow(2,-4+(rnd()%1000)/1000.*8),w2=rnd()%3?w1*range(5,20)/10.f:w1;
    const int pair=detailshift,last=(x2-x1+1<<pair)-1;       // pixels to the last one
    const float dw=last?(w2-w1)/last:0,wide=range(-300,300);
    // Texture columns at both ends of the view
    const float c1=range(0,2000),c2=c1+wide*(x2-x1+1)/viewwidth/(w1<1?w1:1);
    const float du=last?(c2*w2-c1*w1)/last:0;
    fd_line.dw=dw;fd_line.w=w1-(x1<<pair)*dw;fd_line.du=du+dw/64;fd_line.u=c1*w1-(x1<<pair)*du+fd_line.w/64;
    fd_line.far.f=fabsf(fd_line.du*fd_line.w-fd_line.u*fd_line.dw)/3;
    d.x1=x1;d.x2=x2;d.scale1=(int)(w1*65536);d.scalestep=(int)(dw*(65536<<pair));d.scale2=d.scale1+(x2-x1)*d.scalestep;
    clips();
    d.sprtopclip=above+x1;d.sprbottomclip=below+x1;d.maskedtexturecol=marks;
    const int skip=rnd()%4?0:rnd()%8;
    for(int x=x1;x<=x2;x++)marks[x-x1]=skip && (x/8+skip)%5==0?MAXSHORT:0;
    static short was[SCREENWIDTH];memcpy(was,marks,sizeof was);
    sprintf(report,"columns %d-%d w %g dw %g u %g du %g texture %d x %d",x1,x2,fd_line.w,dw,fd_line.u,du,widths[tex]+1,tall[tex]>>16);
    const int light=rnd()%16;
    fd_wall_tone=fd_view_inverse?&fd_tone_full:fd_tones+light;
    const fixed_t mid=range(-60,200)*65536;
    fd_wall_grate(&d,x1,x2,tex,mid);grate_count++;
    for(int x=x1;x<=x2;x++){
        assert(marks[x-x1]==MAXSHORT);
        if(was[x-x1]==MAXSHORT)continue;
        const int level=size_at(fd_line.w+(x<<pair)*fd_line.dw);
        for(int i=0;i<1<<pair;i++){
            const int px=(x<<pair)+i;
            const double w=fd_line.w+px*(double)fd_line.dw,u=(fd_line.u+px*(double)fd_line.du)/w;
            const double top=centery-mid/65536.*w*1.2,bottom=top+(tall[tex]>>16)*w*1.2;
            const double along=fabs(fd_line.du*(double)fd_line.w-fd_line.u*(double)fd_line.dw)/(w*w);
            const double slope=(fabs(fd_line.dw*(mid/65536.))*2+fabs(fd_line.dw*128)*2)*1.2+1.1;
            for(int y=0;y<viewheight;y++){
                if(y<=above[x]-1 || y>=below[x]+1 || y<top-slope || y>bottom+slope)continue;
                const double v=(y-top)/(w*1.2);
                const int sure=y>top+slope && y<bottom-slope && y>above[x]+1 && y<below[x]-1;
                choice c={0};
                const int tone=fd_tone_at(fd_wall_tone,w);
                if(!sure || along>8)allow(&c,-1);
                const double a=1/16.+.02*along,b=1/16.+.02/w;
                for(int e=-1;e<=1;e++)for(int f=-1;f<=1;f++){
                    const int g=grate_texel(tex,level,((int)floor(u+e*a)&widths[tex])>>level,((int)floor(v+1/64.+f*b)&127)>>level);
                    if(g==FD_HOLE){allow(&c,-1);continue;}
                    // The brightness is linear between the bends, and its last bit counts.
                    for(int k=-1;k<=1;k++)if(tone+k>=0 && tone+k<256)
                        allow(&c,tone_pixel(fd_colors[fd_view_inverse?maps[32*256+g]:g]|1,tone+k,fd_place_left+px,fd_place_top+y));
                }
                if(along>8)c.n=-1;                         // nearly edge-on: any color
                if(c.n<0)want[y][px]=c;else over(px,y,&c);
                by[y][px]=(typeof(**by)){-1-tex,v,u,along,w,tone,level};
            }
        }
    }
}
int main(void)
{
    const int verbose=getenv("VERBOSE")!=NULL;
    static surface_t output;output.buffer=picture_16;fd_target=&output;
    for(int i=0;i<256;i++)fd_colors[i]=i<<8|((i*37^0x5a)&0xfe)|1;
    colormaps=maps;screens[3]=(byte*)layer;
    for(unsigned i=0;i<sizeof maps;i++)maps[i]=i<256?i:rnd()>>24;    // full light changes nothing
    for(int c=0;c<3;c++)for(int i=0;i<256;i++)dresses[c*256+i]=rnd()>>24;
    for(int i=0;i<TEXTURES;i++){
        static const int w[]={8,16,32,64,64,128,128,256},h[]={128,128,128,72,32,112,64};
        widths[i]=w[rnd()%8]-1;tall[i]=h[rnd()%7]<<16;
    }
    for(int i=0;i<PICTURES;i++){
        const int w=i<4?range(130,256):range(1,90),h=i<4?range(100,200):range(1,120),x=rnd()%20,y=rnd()%20;
        table[i]=(fd_picture_t){i,x,y,w-1,h};across[i]=(x+w+rnd()%20)<<16;middle[i]=across[i]/2;
    }
    memory(zone,sizeof zone);memory(data,sizeof data);memory(lut,sizeof lut);memory(dress,sizeof dress);memory(stream,sizeof stream);
    // The pictures are the RDP's own.
    parts[part_count].at=(byte*)picture_16;parts[part_count].size=sizeof picture_16;parts[part_count++].copy=(byte*)picture_16;
    parts[part_count].at=(byte*)layer;parts[part_count].size=sizeof layer;parts[part_count++].copy=(byte*)layer;
    memory(disc,sizeof disc);
    parts[part_count].at=(byte*)mask;parts[part_count].size=sizeof mask;parts[part_count++].copy=(byte*)mask;
    fd_wall_reset();
    int views=0,bad=0,copies=0,bad_spectres=0,bad_discs=0;
    for(int game=0;game<2500;game++){
        const int pads=1+game%4,p=rnd()%pads,w=pads<3?320:160,ox=p%(320/w)*w,oy=pads==1?0:fd_view_top(fd_lower_pane(pads,p)),kept_at=oy?FD_PANE_VIEW:0;
        fd_pool_use(pads>1?rnd()&1:0,pads>1?2:1);
        detailshift=pads>1;scaledviewwidth=w;viewwidth=w>>detailshift;viewheight=pads==1?FD_VIEW_LINES:FD_PANE_VIEW;centerx=viewwidth/2;centery=pads==1?FD_VIEW_MIDDLE:FD_PANE_MIDDLE;
        fd_canvas_place(ox,oy);
        fd_view_inverse=game%11==10;usegamma=game/97%5;fd_tone_setup();
        address_count=0;
        fd_sprite_done();
        for(int y=0;y<FD_LINES;y++)for(int x=0;x<320;x++)picture_16[y][x]=rnd()>>16|1;
        for(int y=0;y<LAYER_LINES;y++)for(int x=0;x<320;x++)layer[y][x]=rnd()>>16|1;
        static uint16_t kept[FD_LINES][320],kept_layer[LAYER_LINES][320];
        memcpy(kept,picture_16,sizeof kept);memcpy(kept_layer,layer,sizeof layer);
        fd_wall_begin();
        const int restore=rnd()%3;
        if(!restore){fd_canvas_restore();copies++;}
        fd_wall_submit();
        fd_masked_begin();
        if(restore==1){fd_canvas_store();copies++;}
        for(int y=0;y<viewheight;y++)for(int x=0;x<w;x++)
            want[y][x]=(choice){1,{restore?kept[oy+y][ox+x]:kept_layer[kept_at+y][ox+x]}};
        const int n=range(1,40);
        for(int i=0;i<n;i++){
            const int kind=rnd()%4;
            if(!(rnd()%24)){bad_spectres+=one_spectre()!=0;continue;}
            if(!(rnd()%16)){bad_discs+=one_disc()!=0;continue;}
            if(kind)one_sprite();else one_grate();
            if(!getenv("EACH"))continue;
            // Draw at once, to tell which one went wrong.
            fd_wall_submit();rspq_wait();
            for(int y=0;y<viewheight;y++)for(int x=0;x<w;x++){
                const choice *c=&want[y][x];int ok=c->n<0 || c->n==ANY;const int got=picture_16[oy+y][ox+x];
                for(int i=0;i<c->n;i++)ok|=c->c[i]==got;
                if(!ok){fprintf(stderr,"view %d: %s, pixel %d %d of %d x %d, by %d at %.3f %.3f: %s\n",game,kind?"sprite":"grate",x,y,w,viewheight,by[y][x].kind,by[y][x].a,by[y][x].b,report);want[y][x].n=-1;}
            }
        }
        const short dots[4][2]={{w/2-2,centery},{w/2+2,centery},{w/2,centery-2},{w/2,centery+2}};
        fd_canvas_dots(dots,4);
        for(int i=0;i<4;i++)want[dots[i][1]][dots[i][0]]=(choice){1,{fd_colors[4]}};
        fd_wall_submit();
        fd_canvas_finish();
        fd_wall_join();
        views++;
        for(int y=0;y<LAYER_LINES;y++)for(int x=0;x<320;x++){
            const int copied=restore==1 && x>=ox && x<ox+w && y>=kept_at && y<kept_at+viewheight;
            if(layer[y][x]!=(copied?kept[oy+y-kept_at][x]:kept_layer[y][x]) && bad++<40 && verbose)fprintf(stderr,"copy wrong at %d %d\n",x,y);
        }
        for(int y=0;y<FD_LINES;y++)for(int x=0;x<320;x++){
            const int got=picture_16[y][x],in=x>=ox && x<ox+w && y>=oy && y<oy+viewheight;
            if(!in){if(got!=kept[y][x] && bad++<40 && verbose)fprintf(stderr,"drawn outside the view at %d %d\n",x,y);continue;}
            const choice *c=&want[y-oy][x-ox];int ok=c->n<0 || c->n==ANY;
            for(int i=0;i<c->n;i++)ok|=c->c[i]==got;
            if(c->n<0 || c->n==ANY)open_pixels++;
            if(!ok && bad++<40 && verbose)fprintf(stderr,"view %d (%d players) pixel %d %d shows %d instead of %d (%d choices), %s %d at %.3f %.3f, %.3f, %.3f\n",game,pads,x-ox,y-oy,got,c->c[0],c->n,
                by[y-oy][x-ox].kind<0?"grate":"sprite",by[y-oy][x-ox].kind,by[y-oy][x-ox].a,by[y-oy][x-ox].b,by[y-oy][x-ox].c,by[y-oy][x-ox].d);
            if(!ok && verbose && bad<40 && by[y-oy][x-ox].kind<0){
                const typeof(**by) *q=&by[y-oy][x-ox];const int level=q->color,tex=-1-q->kind;
                fprintf(stderr,"   level %d light %d texture %d x %d:",level,q->light,widths[tex]+1,tall[tex]>>16);
                for(int i=-3;i<=3;i++)for(int j=-3;j<=3;j++){
                    const int g=grate_texel(tex,level,((int)floor(q->b)+(j<<level)&widths[tex])>>level,((int)floor(q->a)+(i<<level)&127)>>level);
                    if(g!=FD_HOLE && tone_pixel(fd_colors[g],q->light,x,y)==got)fprintf(stderr," [%d %d]",j,i);
                }
                fprintf(stderr,"\n");
            }
            if(!ok && verbose && bad<40 && by[y-oy][x-ox].kind>=0){
                const typeof(**by) *q=&by[y-oy][x-ox];const int level=abs((int)q->d)-1;
                fprintf(stderr,"   level %d %s light %d color %d picture %d x %d:",level,q->d<0?"flipped":"",q->light,q->color,table[q->kind].last+1,table[q->kind].height);
                for(int i=-3;i<=3;i++)for(int j=-3;j<=3;j++){
                    int g=picture_texel(q->kind,level,((int)floor(q->b)>>level)+j,((int)floor(q->a)>>level)+i);
                    if(q->color && g>=FD_GREEN && g<FD_GREEN+16)g=dresses[(q->color-1)*256+g];
                    if(g!=FD_HOLE && tone_pixel(fd_colors[g],q->light,x,y)==got)fprintf(stderr," [%d %d]",j,i);
                }
                fprintf(stderr,"\n");
            }
        }
    }
    fprintf(stderr,"%d views, %u sprites (%u, %u, %u by size), %u grates, %d copies, %u pixels, %u close to an edge, %u could show anything, %d loads, %u pictures fetched\n",
        views,sprite_count,by_size[0],by_size[1],by_size[2],grate_count,copies,pixels,close_calls,open_pixels,loads,fd_rdp_sprite_loads);
    if(bad_spectres){fprintf(stderr,"%d spectres of %u are wrong\n",bad_spectres,spectre_count);return 1;}
    if(bad_discs){fprintf(stderr,"%d discs of %u are wrong\n",bad_discs,disc_count);return 1;}
    // Where the line of a grate is very steep or far from the largest W of a
    // piece, the odd pixel is a texel further off than allowed for here.
    if(bad>pixels/500000){fprintf(stderr,"%d wrong. VERBOSE=1 shows some, EACH=1 finds the sprite or grate\n",bad);return 1;}
    assert(fd_rdp_sprite_loads>5*PICTURES && by_size[1] && by_size[2]);
    assert(spectre_count>500 && spectre_pixels>100000);
    assert(mixed_count>3000 && mixed_pixels>1000000 && disc_count>500 && disc_pixels>100000);
    printf("PASS %u pixels of %u sprites and %u grates, %u of them seen through, %u of %u spectres and %u of %u discs, in %d views\n",pixels,sprite_count,grate_count,mixed_pixels,spectre_pixels,spectre_count,disc_pixels,disc_count,views);
    return 0;
}
