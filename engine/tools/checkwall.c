// SPDX-License-Identifier: GPL-2.0-or-later
// Host test of the wall drawer, run by checkwall.py. Random walls go through
// the map walk, the clipping and the command builder of the cartridge. A small
// software RDP then draws the commands, and every pixel must show the texture
// that a plain calculation expects there.
//
// Memory and data cache are separate: the simulated RDP sees only what was
// written back, and texture pages arrive from the cartridge as late as they
// can. Two views overlap, and each group of commands runs as late as the
// hardware could possibly run it.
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
#include "fdvisibility.h"
#include "r_plane.h"
#include "r_segs.h"
#include "fdfloor_layout.h"
#include "fdwall_model.inc"
#include "fdlayout.h"

// ---- The rest of the game ---------------------------------------------------
enum { TEXTURES=40 };

int viewwidth,scaledviewwidth,viewheight,centerx,centery,detailshift,viewx,viewy,viewz,extralight,skyflatnum=9,skytexture=1,skytexturemid=100*FRACUNIT;
int numnodes,numsubsectors=1,sscount,validcount,fd_pads=1,fd_alpha=256,gametic;
fixed_t pspriteiscale,centerxfrac,centeryfrac,projection;
angle_t viewangle,xtoviewangle[SCREENWIDTH+1];
node_t *nodes;
static subsector_t subsector;subsector_t *subsectors=&subsector;
static seg_t the_seg;seg_t *segs=&the_seg;
static int widths[TEXTURES],tall[TEXTURES],same[TEXTURES];
int *texturewidthmask=widths,*textureheight=tall,*texturetranslation=same,*flattranslation=same;
lighttable_t *fixedcolormap,*colormaps;int usegamma,fd_view_inverse;
int *finecosine=finesine+FINEANGLES/4;
player_t players[MAXPLAYERS],*viewplayer=players;
short screenheightarray[SCREENWIDTH],negonearray[SCREENWIDTH];
byte *screens[5],fd_liquid[256];unsigned fd_live_lights;
fd_window fd_windows[4],*fd_capture;
fd_eye fd_view;
static byte maps[34*256],picture[SCREENWIDTH*FD_LINES];
// The output. A color of it is the number of the one in the palette.
surface_t *fd_target;uint16_t fd_colors[256];
static unsigned state=20261227;
static unsigned rnd(void){state^=state<<13;state^=state>>17;return state^=state<<5;}
static int range(int a,int b){return a+rnd()%(b-a+1);}
void I_Error(char *f,...){fprintf(stderr,"%s\n",f);abort();}
void R_AddSprites(sector_t *s){}void R_ProjectThings(sector_t *s){}
int R_PointOnSide(fixed_t x,fixed_t y,node_t *n){return 0;}
void fd_light_wall(int a,int b,int scale,int step){}
void fd_sprite_reset(void){}
static byte dresses[768];byte *translationtables=dresses;
void fd_floor_reset(void){}void fd_floor_begin(void){}void fd_floor_done(void){}
void fd_floor_plane(const byte *t,int a,int b,fixed_t h,int f,int l){}
int fd_scene_armed(int s){return 0;}
void I_IdleSound(void){}
int R_CheckTextureNumForName(char *n){return !strcmp(n,"SFALL2")?5:!strcmp(n,"FIREBLU1")?6:-1;}
extern void R_RenderBSPNode(int),R_ClearClipSegs(void),R_ClearDrawSegs(void),R_ClearPlanes(void),R_BeginSky(int),R_DrawSky(int),fd_face_none(void);
extern int viewangletox[];int viewangletox[FINEANGLES/2];fixed_t rw_distance;
int firstflat;
int fd_bloom;

// ---- Textures -----------------------------------------------------------------
// Any function of texture, size and texel will do.
static byte texel(int tex,int level,int u,int v)
{
    unsigned h=tex*0x9e3779b1u^level*0x85ebca6bu^(u*0x1003fu+v*0x2c1b3c6du);
    h^=h>>15;h*=0x2c1b3c6d;h^=h>>12;
    return h>>24==FD_HOLE?0:h>>24;
}
static byte want_texel(int tex,int level,int u,int v)
{
    u&=widths[tex];v&=127;
    return texel(tex,level,u>>level,v>>level);
}
void fd_walls_open(void){}
uint32_t fd_walls_page(int tex,int level,unsigned column,int grate){assert(!grate);return tex<<16|level<<12|column>>(4+2*level);}

// ---- Memory as the RDP and the cartridge see it -------------------------------
static uint8_t mem_data[PAGES][16][128];
static uint16_t mem_lut[LUT_COUNT][256];
static uint32_t mem_stream[WORDS];
static struct { int slot;uint32_t page;uint64_t ticket; } coming[256];
static int arriving;static uint64_t tickets;
static void publish(void *to,const void *from,size_t size,const byte *p,const byte *end)
{
    const byte *a=from,*b=a+size;
    if(p<a)p=a;
    if(end>b)end=b;
    if(p<end)memcpy((byte*)to+(p-a),p,end-p);
}
void fd_writeback(const void *at,unsigned n)
{
    const byte *p=(const byte*)((uintptr_t)at&~(uintptr_t)15),*end=(const byte*)(((uintptr_t)at+n+15)&~(uintptr_t)15);
    publish(mem_data,data,sizeof data,p,end);
    publish(mem_lut,lut,sizeof lut,p,end);
    publish(mem_stream,stream,sizeof stream,p,end);
}
void data_cache_writeback_invalidate_all(void){}
void data_cache_hit_invalidate(void *p,unsigned long n){assert(p>=(void*)data && n==2048);memset(mem_data+((byte(*)[16][128])p-data),0xaa,2048);}
uint64_t dma_read_async(void *to,uint32_t page,unsigned long n)
{
    assert(n==2048 && arriving<256);
    coming[arriving].slot=(byte(*)[16][128])to-data;coming[arriving].page=page;
    return coming[arriving++].ticket=++tickets;
}
void dma_wait_finished(uint64_t ticket)
{
    // Transfers finish in order, and none earlier than somebody waits for it.
    int done=0;
    for(;done<arriving && coming[done].ticket<=ticket;done++){
        const int tex=coming[done].page>>16,level=coming[done].page>>12&15,number=coming[done].page&4095;
        byte *to=mem_data[coming[done].slot][0];
        const int rows=128>>level,columns=2048/rows;
        for(int i=0;i<columns;i++)for(int v=0;v<rows;v++)
            *to++=texel(tex,level,(number*columns+i)&widths[tex]>>level,v);
    }
    memmove(coming,coming+done,sizeof *coming*(arriving-=done));
}
// Whoever only asks may find it there.
bool dma_finished(uint64_t ticket)
{
    if(rnd()%3==0)dma_wait_finished(ticket);
    return !arriving || coming[0].ticket>ticket;
}

// ---- A software RDP -----------------------------------------------------------
static struct { uint32_t at;int words;unsigned place,center;int records,flags; } groups[4096];
static int waiting,longest,triangles;
static const void *images[4096];static int image_count;
uint32_t physical(const void *p)
{
    for(int i=0;i<image_count;i++)if(images[i]==p)return 8*i+8;
    assert(image_count<4096);images[image_count++]=p;return 8*image_count;
}
static const byte *tmem;static const uint16_t *palette;static uint16_t held[256];static byte tmem_copy[2048];
static int tmem_level;
static struct { int number,row,column,level;float u,v,tone; } seen[SCREENWIDTH*FD_LINES];
enum { PAGES_AT=0x1000000, LUTS=0x2000000 };
static void draw(const uint32_t *p)
{
    const int left=p[0]>>23&1,tile=p[0]>>16&7,yl=(int)(p[0]<<18)>>18,ym=(int)(p[1]<<2)>>18,yh=(int)(p[1]<<18)>>18;
    const int level=tile?tile-2:0;
    if((yl&3)||(ym&3)||(yh&3)||yh>ym||ym>yl||level>2||level!=tmem_level||!tmem){
        fprintf(stderr,"bad triangle: rows %d %d %d, size %d, page of size %d\n",yh,ym,yl,level,tmem_level);
        for(int i=0;i<40;i++)fprintf(stderr,"%08x%c",p[i],i%8==7?'\n':' ');
        abort();
    }
    assert(p[5]==0);
    const int64_t xh=(int)p[4];
#define JOIN(a,b,hi) ((int)((hi)?((p[a]&0xffff0000u)|(p[b]>>16)):((p[a]<<16)|(p[b]&0xffff))))
    // The same shade for red, green and blue, which only changes from pixel to pixel
    const int l=JOIN(8,12,1),lx=JOIN(10,14,1);
    assert(l==JOIN(8,12,0) && l==JOIN(9,13,1) && lx==JOIN(10,14,0) && lx==JOIN(11,15,1));
    for(int i=16;i<24;i++)assert(!p[i]);
    const int s=JOIN(24,28,1),t=JOIN(24,28,0),w=JOIN(25,29,1);
    const int sx=JOIN(26,30,1),tx=JOIN(26,30,0),wx=JOIN(27,31,1);
    const int se=JOIN(32,36,1),te=JOIN(32,36,0),we=JOIN(33,37,1);
    assert(!te && !we && p[32]==p[34] && p[36]==p[38]);
    triangles++;
    for(int y=yh/4;y<yl/4;y++){
        const int64_t other=y<ym/4?(int)p[6]+(int64_t)(y-yh/4)*(int)p[7]:(int)p[2]+(int64_t)(y-ym/4)*(int)p[3];
        const int64_t a=left?xh:other,b=left?other:xh;
        for(int x=(a+65535)>>16;((int64_t)x<<16)<b;x++){
            assert(x>=0 && x<320 && y>=0 && y<FD_LINES);
            const int dx=x-(int)(xh>>16),dy=y-yh/4;
            const int S=(int)((unsigned)s+(unsigned)dx*sx+(unsigned)dy*se)>>16,T=(int)((unsigned)t+(unsigned)dx*tx)>>16;
            const int W=(int)((unsigned)w+(unsigned)dx*wx)>>16;
            assert(W>0);
            // The RDP takes 256 to 383 for 255, and more for nothing at all.
            const int L=l+dx*lx;
            if(L<0 || L>=384<<16){fprintf(stderr,"brightness %.2f\n",L/65536.);abort();}
            double u=T*32768./W,v=S*32768./W;
            u=u<-32768?-32768:u>32767?32767:u;v=v<-32768?-32768:v>32767?32767:v;
            int row=(int)floor(u)>>5>>level,column=((int)floor(v)>>5>>level)&(127>>level);
            const int last=level==0?15:level==1?31:63;
            row=row<0?0:row>last?last:row;
            seen[y*320+x]=(typeof(*seen)){triangles,row,column,level,u/32,v/32,L>=255<<16?255:L/65536.};
            picture[y*320+x]=held[tmem_copy[row*(128>>level)+column]]>>8;
        }
    }
}
static void execute(const uint32_t *p,int words)
{
    const uint32_t *end=p+words;const void *image=NULL;
    while(p<end){
        const unsigned a=p[0],b=p[1];
        switch(a>>24&63){
        case 0:case 0x26:case 0x27:case 0x28:case 0x35:case 0x32:case 0x39:case 0x2d:case 0x3b:p+=2;break;
        case 0x2f:assert((a&0xffffff)>>19==1);p+=2;break;                       // one cycle, in perspective
        case 0x3c:assert(b==(unsigned)RDPQ_COMBINER1((TEX0,0,SHADE,0),(1,ENV,TEX0,ENV)));p+=2;break;
        case 0x3d:
            assert(b>=8 && !(b&7));
            image=b>=LUTS?(const void*)(lut[0]+(b-LUTS)/2):b>=PAGES_AT?(const void*)(data[0][0]+(b-PAGES_AT)):images[b/8-1];
            p+=2;break;
        case 0x33:{
            const int slot=(const byte(*)[16][128])image-data,dxt=b&4095;
            assert(slot>=0 && slot<PAGES && (b>>12&4095)==1023);
            tmem=mem_data[slot][0];tmem_level=dxt==128?0:dxt==256?1:2;
            memcpy(tmem_copy,tmem,2048);p+=2;break;
        }
        case 0x30:palette=mem_lut[(const uint16_t(*)[256])image-lut];memcpy(held,palette,sizeof held);p+=2;break;
        case 0x0e:draw(p);p+=40;break;
        default:fprintf(stderr,"command %08x\n",a);abort();
        }
    }
    assert(p==end);
}
static struct { int groups;void (*call)(void*);void *arg; } finished[4];static int ends;
static wall_state in_place;static unsigned records_drawn;
static void run_group(int i)
{
    if(!groups[i].records){execute(mem_stream+groups[i].at,groups[i].words);return;}
    if(groups[i].flags&1)in_place=(wall_state){-1,-1};
    static uint32_t out[1<<16];
    const wall_place o={PAGES_AT,LUTS,groups[i].place>>16,groups[i].place&65535,groups[i].center,groups[i].flags&2?~0:~1};
    const uint32_t *at=mem_stream+groups[i].at,*const end=at+groups[i].words;
    while(at<end){
        uint32_t *const stop=wall_model(&at,&in_place,&o,out);
        assert(stop<=out+(1<<16));
        execute(out,stop-out);
        records_drawn++;
    }
    assert(at==end);
}
static void run_to(int n){for(int i=0;i<n;i++)run_group(i);memmove(groups,groups+n,sizeof *groups*(waiting-=n));}
static void finish_one(void)
{
    assert(ends);
    run_to(finished[0].groups);
    finished[0].call(finished[0].arg);
    for(int i=1;i<ends;i++)finished[i].groups-=finished[0].groups;
    memmove(finished,finished+1,sizeof *finished*--ends);
}
void rspq_wait(void){while(ends)finish_one();run_to(waiting);}
void rspq_flush(void){}
void rdpq_exec(uint32_t *p,int bytes)
{
    assert(p>=stream && !(bytes&15) && p+bytes/4<=stream+WORDS && waiting<4096);
    groups[waiting]=(typeof(*groups)){p-stream,bytes/4};waiting++;
    if(waiting>longest)longest=waiting;
}
void rspq_records(int command,const unsigned *w)
{
    if(command==CMD_PLACES)return;
    const uint32_t *const p=images[w[1]/8-1];
    assert(p>=stream && !(w[0]&15) && p+(w[0]&65535)/4<=stream+WORDS && waiting<4096);
    groups[waiting++]=(typeof(*groups)){p-stream,(w[0]&65535)/4,w[2],w[3],1,w[0]>>16};
    if(waiting>longest)longest=waiting;
}
void rdpq_detach_cb(void (*f)(void*),void *arg){finished[ends].groups=waiting;finished[ends].call=f;finished[ends++].arg=arg;}
void rdpq_detach_wait(void){rspq_wait();}
// The wait loop of fd_wall_join asks for the time. Let the RDP get on.
uint32_t ticks_now(void){if(ends)finish_one();return 0;}

// ---- What a plain calculation expects --------------------------------------------
// One entry per pixel: the wall, if one owns it.
typedef struct { short tex;byte level,kind,by_sky; int range; float u,v,room,tone; } pixel;
static int range_number;
enum { NOTHING, WALL, FLAT, SKY };
static pixel expected[2][FD_VIEW_LINES][320];
static unsigned edge_on,walls_checked,sky_checked,edge_pixels,close_walls,by_level[3];
// Every wall has rooms of its own, since the map walk remembers their planes.
static sector_t rooms[128];static int room_number;
#define front rooms[2*room_number]
#define behind rooms[2*room_number+1]
// The light of the wall at hand, 0 to 255: Doom's level is a linear function of the
// scale, half a level is lost when it is rounded, and each level takes 1/32.
static int room_light;
static double tone_of(double w)
{
    if(fixedcolormap)return 255;
    if(w>MAXLIGHTSCALE/16.)w=MAXLIGHTSCALE/16.;             // it grows no further than that
    const double level=(LIGHTLEVELS-1-room_light)*4+.5-2560*w/scaledviewwidth;
    return 255/32.*(32-(level<0?0:level>31?31:level));
}
static void expect(int bank,int x,int y0,int y1,int tex,double mid,int slope)
{
    // The scale of this column, as in R_StoreWallRange
    for(int i=0;i<1<<detailshift;i++){
        const int px=(x<<detailshift)+i;
        double w=fd_line.w+px*(double)fd_line.dw,u;
        const int scale=fd_line.scale+(x-fd_line.first)*fd_line.step;
        if(fd_line.limited){w=scale/65536.;u=fd_line_column(px);}
        else u=(fd_line.u+px*(double)fd_line.du)/w;
        // Texels per pixel, to judge how far rounding can go
        const double along=fabs(fd_line.du*(double)fd_line.w-fd_line.u*(double)fd_line.dw)/(w*w);
        for(int y=y0;y<=y1;y++){
            pixel *p=&expected[bank][y][px];
            // The RDP stops counting 1,024 texels away from the eye. That shows
            // on walls more than 1,900 high.
            const int beyond=(front.ceilingheight-front.floorheight)>>FRACBITS>1900 && fabs((y-centery)/(w*1.2))>1000;
            // Behind a closed door the floor covers a part of the wall.
            if(p->kind==FLAT && p->range==range_number)continue;
            assert(p->kind==NOTHING);
            // The edge towards the sky follows the wall within a column too.
            const int near_sky=y>0 && (p[-320].kind==SKY || (p[-320].by_sky && y-y0<=slope));
            *p=(pixel){tex,255,WALL,near_sky,range_number,u,mid+(y-centery)/(w*1.2),beyond?1e9:along,tone_of(w)};
        }
    }
}
static const byte *plain;             // colors in full light
static int same_texel(const pixel *p,int bank,int px,int y,int got)
{
    // One texel to either side, more where the wall runs away steeply. S and T
    // have 16 bits and lose some of them far from the largest W of a piece.
    const int spread=1<<p->level,reach=p->room>8?(int)(p->room/8)+1:1;
    for(int a=-reach;a<=reach;a++)for(int b=-1;b<=1;b++)
        if(got==plain[want_texel(p->tex,p->level,(int)floorf(p->u+1/64.f)+a*spread,(int)floorf(p->v+1/64.f)+b*spread)])return 1;
    return 0;
}

// ---- Scenes -----------------------------------------------------------------------
static side_t side;static line_t line;static vertex_t va,vb;
static void set_view(int pads,int player)
{
    fd_pads=pads;
    const int w=pads<3?320:160;
    detailshift=pads>1 || rnd()%4==0;scaledviewwidth=w;viewwidth=w>>detailshift;viewheight=pads==1?FD_VIEW_LINES:FD_PANE_VIEW;
    centerx=viewwidth/2;centery=pads==1?FD_VIEW_MIDDLE:FD_PANE_MIDDLE;centerxfrac=centerx<<16;centeryfrac=centery<<16;
    pspriteiscale=FRACUNIT*320/viewwidth;
    fd_canvas_place(player%(320/w)*w,pads==1?0:fd_view_top(fd_lower_pane(pads,player)));
    for(int i=0;i<SCREENWIDTH;i++){screenheightarray[i]=viewheight;negonearray[i]=-1;}
    for(int i=0;i<=w;i++)xtoviewangle[i]=(unsigned)(int)(atan2(w/2-i,w/2)*2147483648./M_PI);
    viewx=range(-2000,2000)<<16|(rnd()&65535);viewy=range(-2000,2000)<<16|(rnd()&65535);viewz=range(-50,200)<<16;
    viewangle=rnd()*2u;
    extern void fd_view_setup(void);fd_view_setup();
    fixedcolormap=rnd()%9?NULL:colormaps+32*256;
    fd_view_inverse=fixedcolormap!=NULL;fd_wall_tone=&fd_tone_full;fd_tone_setup();
}
static int outdoors;                 // of 8 rooms
static int row_up(int f){return (f+4095)>>12;}
static short kept_top[320],kept_bottom[320];
// Called in place of the drawer's own entry for each wall of the view.
static void remember(void){memcpy(kept_top,ceilingclip,sizeof kept_top);memcpy(kept_bottom,floorclip,sizeof kept_bottom);}
static void mark(pixel *p,int kind){assert(p->kind==NOTHING || p->range==range_number);p->kind=kind;p->range=range_number;}
static void add_wall(int bank)
{
    room_number=(room_number+1)&63;
    // Somewhere in view, at any distance and angle
    const double dir=viewangle*M_PI/2147483648.+((int)(rnd()%2000)-1000)/1000.;
    const double far=pow(2,2+(rnd()%1000)/1000.*9);
    const double turn=(rnd()%6283)/1000.,size=pow(2,3+(rnd()%1000)/1000.*7);
    double cx=viewx/65536.+cos(dir)*far,cy=viewy/65536.+sin(dir)*far;
    va.x=(int)floor(cx-cos(turn)*size)<<16;va.y=(int)floor(cy-sin(turn)*size)<<16;
    vb.x=(int)floor(cx+cos(turn)*size)<<16;vb.y=(int)floor(cy+sin(turn)*size)<<16;
    // Facing the eye
    const double cross=(vb.x-va.x)/65536.*(viewy-va.y)/65536.-(vb.y-va.y)/65536.*(viewx-va.x)/65536.;
    if(cross>0){vertex_t t=va;va=vb;vb=t;}
    front=(sector_t){.floorheight=viewz-range(1,300)*FRACUNIT,.ceilingheight=viewz+range(1,300)*FRACUNIT,.lightlevel=rnd()&255,
        .floorpic=rnd()%4,.ceilingpic=rnd()%8<outdoors?skyflatnum:rnd()%4};
    if(!(rnd()%12))front.ceilingheight+=range(200,7000)*FRACUNIT;
    if(!(rnd()%12))front.floorheight=viewz+range(0,60)*FRACUNIT,front.ceilingheight=front.floorheight+range(1,200)*FRACUNIT;
    behind=front;behind.lightlevel=rnd()&255;
    if(rnd()%4)behind.floorheight+=range(-60,90)*FRACUNIT;
    if(rnd()%4)behind.ceilingheight+=range(-150,60)*FRACUNIT;
    if(rnd()%3)behind.ceilingpic=rnd()%8<outdoors?skyflatnum:rnd()%4;
    side=(side_t){.textureoffset=range(-600,600)*FRACUNIT,.rowoffset=range(-200,200)*FRACUNIT,
        .toptexture=rnd()%9?1+rnd()%(TEXTURES-1):0,.bottomtexture=rnd()%9?1+rnd()%(TEXTURES-1):0,.midtexture=1+rnd()%(TEXTURES-1)};
    const int solid=rnd()%3==0;
    if(!solid)side.midtexture=rnd()%6?0:side.midtexture;
    line.flags=rnd()&(ML_DONTPEGTOP|ML_DONTPEGBOTTOM);line.sidenum[0]=0;line.sidenum[1]=-1;
    the_seg=(seg_t){.v1={{va.x>>16,va.y>>16}},.v2={{vb.x>>16,vb.y>>16}},.length=hypot((vb.x-va.x)/65536.,(vb.y-va.y)/65536.),.offset_units=range(0,500),.axis_light=range(-1,1),.line_flags=line.flags,.sidedef=&side,.linedef=&line,.frontsector=&front,.backsector=solid?NULL:&behind};
    subsector=(subsector_t){&front,1,0};
    remember();
    drawseg_t *const before=ds_p;
    validcount++;
    fd_face_none();
    R_RenderBSPNode(-1);          // the only subsector
    room_light=(front.lightlevel>>LIGHTSEGSHIFT)+the_seg.axis_light;
    room_light=room_light<0?0:room_light>=LIGHTLEVELS?LIGHTLEVELS-1:room_light;
    // R_StoreWallRange left the ranges in the records. Repeat Doom's columns.
    for(drawseg_t *d=before;d<ds_p;d++){
        const int n=d->x2-d->x1;
        range_number++;
        // The numbers of each range, found again the same way
        float scale=fd_line.w+(d->x1<<detailshift)*fd_line.dw,step=fd_line.dw*(1<<detailshift);
        const float end=scale+n*step;
        fd_line.limited=scale>64||end>64||scale<1/256.f||end<1/256.f||end+detailshift*fd_line.dw<1/256.f;
        if(fd_line.limited){
#define LIMIT(v) ((v)<1/256.f?1/256.f:(v)>64?64:(v))
            close_walls++;
            const float a=LIMIT(scale),b=LIMIT(end);scale=a;step=n?(b-a)/n:0;
        }
        fd_line.first=d->x1;fd_line.scale=d->scale1;fd_line.step=d->scalestep;
        const float rows=scale*(FD_TALL/16),rowstep=step*(FD_TALL/16);
        const int middle=centery<<12;
        int top=front.ceilingheight-viewz,bottom=front.floorheight-viewz;
        const int high=behind.ceilingheight-viewz,low=behind.floorheight-viewz;
        if(!solid && front.ceilingpic==skyflatnum && behind.ceilingpic==skyflatnum)top=high;
#define REACH(h) (float)((h)>FD_MOST_HEIGHT*FRACUNIT?FD_MOST_HEIGHT*FRACUNIT:(h))
#define EDGE(h) (middle-(int)(rows*REACH(h))-i*(int)(rowstep*REACH(h)))
        const int mark_top=!(front.ceilingheight<=viewz && front.ceilingpic!=skyflatnum) &&
            (solid || behind.ceilingheight<=front.floorheight || behind.floorheight>=front.ceilingheight ||
             high!=top || behind.ceilingpic!=front.ceilingpic || behind.lightlevel!=front.lightlevel);
        const int mark_floor=front.floorheight<viewz &&
            (solid || behind.ceilingheight<=front.floorheight || behind.floorheight>=front.ceilingheight ||
             low!=bottom || behind.floorpic!=front.floorpic || behind.lightlevel!=front.lightlevel);
        for(int x=d->x1;x<=d->x2;x++){
            const int i=x-d->x1;
            int t=kept_top[x]+1;const int b=kept_bottom[x]-1;
            int yl=row_up(EDGE(top)),yh=EDGE(bottom)>>12;
            if(yl<t)yl=t;
            if(yh>b)yh=b;
            // Whatever a later floor or ceiling will cover
            if(mark_top)for(int y=t;y<yl && y<=b;y++)for(int k=0;k<1<<detailshift;k++)mark(&expected[bank][y][(x<<detailshift)+k],front.ceilingpic==skyflatnum?SKY:FLAT);
            if(mark_floor)for(int y=yh+1>t?yh+1:t;y<=b;y++)for(int k=0;k<1<<detailshift;k++)mark(&expected[bank][y][(x<<detailshift)+k],FLAT);
            const int slope=(abs((int)(rowstep*REACH(top)))>>13)+1;
            if(solid){
                double mid=top;
                if(line.flags&ML_DONTPEGBOTTOM)mid=bottom+tall[side.midtexture];
                expect(bank,x,yl,yh,side.midtexture,(mid+side.rowoffset)/65536.,slope);
                continue;
            }
            if(high<top && side.toptexture){
                int m=EDGE(high)>>12;if(m>b)m=b;
                const double mid=line.flags&ML_DONTPEGTOP?top:(double)high+tall[side.toptexture];
                if(m>=yl){expect(bank,x,yl,m,side.toptexture,(mid+side.rowoffset)/65536.,slope);t=m+1;}else t=yl;
            }else if(mark_top)t=yl;
            if(low>bottom && side.bottomtexture){
                int m=row_up(EDGE(low));if(m<t)m=t;
                const double mid=line.flags&ML_DONTPEGBOTTOM?top:low;
                if(m<=yh)expect(bank,x,m,yh,side.bottomtexture,(mid+side.rowoffset)/65536.,slope);
            }
        }
        // Which size the drawer chose follows from numbers that it left.
        for(int y=0;y<viewheight;y++)for(int x=d->x1<<detailshift;x<d->x2+1<<detailshift;x++){
            pixel *p=&expected[bank][y][x];
            if(p->kind!=WALL || p->level!=255)continue;
            // The first pixel of a column decides.
            p->level=size_at(fd_line.limited?(fd_line.scale+((x>>detailshift)-fd_line.first)*fd_line.step)*(1/65536.f):fd_line.w+(x&~detailshift)*fd_line.dw);
        }
    }
}
static int bad;
static struct { int w,h,cx,cy,inverse;fixed_t iscale;angle_t angle,table[SCREENWIDTH+1]; } was[2];
static byte identity[256];
static void complain(const char *what,int bank,int x,int y,int got)
{
    if(bad++>=20)return;
    const pixel *p=&expected[bank][y][x];
    fprintf(stderr,"%s at %d %d of view %d, %d players: range %d, texture %d (%d wide), size %d, brightness %.1f, at %.3f %.3f, %.2f per pixel",
        what,x,y,bank,fd_pads,p->range,p->tex,widths[p->tex]+1,p->level,p->tone,p->u,p->v,p->room);
    const typeof(*seen) *q=&seen[(fd_place_top+y)*320+fd_place_left+x];
    fprintf(stderr,", drawn by %d at column %d row %d of size %d (%.2f %.2f), brightness %.1f",q->number,q->row,q->column,q->level,q->u,q->v,q->tone);
    for(int a=-40;a<=40;a++)for(int b=-3;b<=3;b++)
        if(got==plain[want_texel(p->tex,p->level,(int)floorf(p->u)+a,(int)floorf(p->v)+b)])fprintf(stderr," [%d %d]",a,b);
    fprintf(stderr,"\n");
}
static int sky_texel(int x,int y,int got)
{
    const int scale=pspriteiscale>>detailshift,level=scale>FRACUNIT*3/2;
    const unsigned angle=viewangle+xtoviewangle[x];
    const int u=angle>>22,v=(int)floor(100+(y-centery)*scale/(65536.*1.2)+1/64.);
    for(int a=-1;a<=1;a++)for(int b=-1;b<=1;b++)
        if(got==want_texel(skytexture,level,u+a*(1<<level),v+b*(1<<level)))return 1;
    return 0;
}
// Is there a wall next to this pixel? A steep edge passes several lines in one
// column, so look further up and down.
static int near_wall(int bank,int x,int y,int other_than)
{
    for(int a=-10;a<=10;a++)for(int b=-2;b<=2;b++)
        if(y+a>=0 && y+a<viewheight && x+b>=0 && x+b<scaledviewwidth){
            const pixel *p=&expected[bank][y+a][x+b];
            if(p->kind==WALL && p->range!=other_than)return 1;
        }
    return 0;
}
static double worst_tone;
static void check(int bank,int ox,int oy)
{
    plain=was[bank].inverse?colormaps+32*256:identity;
    for(int y=0;y<viewheight;y++)for(int x=0;x<scaledviewwidth;x++){
        const pixel *p=&expected[bank][y][x];
        const int got=picture[(oy+y)*320+ox+x];
        if(p->kind==WALL){
            // One pixel is over a thousand texels wide. Any color will do.
            if(p->room>1000){edge_on++;continue;}
            walls_checked++;by_level[p->level]++;
            // In front of the sky every pixel has an edge of its own.
            // Where a nearer wall touches that edge, it can take the pixel.
            if(p->by_sky && sky_texel(x,y,got))continue;
            if(same_texel(p,bank,x,y,got)){
                const double off=fabs(seen[(oy+y)*320+ox+x].tone-p->tone);
                if(off>worst_tone)worst_tone=off;
                if(off>1.1)complain("wrong light",bank,x,y,got);
                continue;
            }
            if(p->by_sky && near_wall(bank,x,y,p->range))edge_pixels++;
            else complain("wrong texel",bank,x,y,got);
        }else if(p->kind==SKY){
            // The finer edge of a wall may take a part of the odd pixel.
            sky_checked++;
            if(sky_texel(x,y,got))continue;
            // An edge of a wall can be off by a line or a column here.
            const int touches=near_wall(bank,x,y,0);
            edge_pixels++;
            if(!touches)complain("wall in the sky",bank,x,y,got);
        }
    }
}
int main(void)
{
    static surface_t target;fd_target=&target;
    for(int i=0;i<256;i++){fd_colors[i]=i<<8|1;identity[i]=i;}
    colormaps=maps;
    for(unsigned i=0;i<sizeof maps;i++)maps[i]=rnd()>>24;
    for(int i=0;i<TEXTURES;i++){
        static const int w[]={8,16,32,64,64,128,128,256,512,1024},h[]={128,128,128,128,72,56,16,96};
        same[i]=i;widths[i]=w[rnd()%10]-1;tall[i]=h[rnd()%8]<<16;
    }
    widths[skytexture]=255;tall[skytexture]=128<<16;
    fd_wall_reset();
    memset(emit_tex,0,sizeof emit_tex);
    // Two views overlap as in split-screen play, one after the other alone.
    int views=0,ranges=0;
    static struct { int x,y; } open[2];
    for(int game=0;game<900;game++){
        const int pads=1+game%4,banks=pads>1?2:1;
        for(int p=0;p<=pads;p++){
            if(p<pads){
                const int bank=banks>1?p&1:0;
                set_view(pads,p);
                fd_pool_use(bank,banks);
                memset(expected[bank],0,sizeof expected[bank]);
                R_ClearClipSegs();R_ClearDrawSegs();R_ClearPlanes();
                fd_wall_begin();
                R_BeginSky(p);
                const int n=range(5,60);
                outdoors=2+rnd()%2*5;
                for(int i=0;i<n;i++)add_wall(bank);
                ranges+=ds_p-drawsegs;
                R_DrawSky(p);
                fd_wall_submit();
                if(!attached)fd_canvas_attach();
                fd_canvas_finish();
                open[bank]=(typeof(*open)){fd_place_left,fd_place_top};
                was[bank].inverse=fd_view_inverse;was[bank].w=viewwidth;was[bank].h=viewheight;was[bank].cx=centerx;was[bank].cy=centery;was[bank].iscale=pspriteiscale;
                was[bank].angle=viewangle;memcpy(was[bank].table,xtoviewangle,sizeof xtoviewangle);
                views++;
            }
            const int q=banks>1?p-1:p;
            if(q<0 || q>=pads)continue;
            const int bank=banks>1?q&1:0;
            fd_pool_use(bank,banks);
            viewangle=was[bank].angle;
            fd_wall_join();
            check(bank,open[bank].x,open[bank].y);
        }
    }
    fprintf(stderr,"%d views, %d ranges, %u triangles, %u wall pixels (%u, %u, %u by size), %u limited ranges, %u pixels edge-on, %u sky pixels, %u of them at the edge of a wall, up to %d groups late, light at most %.2f of 255 off\n",
        views,ranges,triangles,walls_checked,by_level[0],by_level[1],by_level[2],close_walls,edge_on,sky_checked,edge_pixels,longest,worst_tone);
    if(bad){fprintf(stderr,"%d of %u wrong\n",bad,walls_checked);return 1;}
    assert(edge_pixels<sky_checked/200 && edge_on<walls_checked/1000 && by_level[1] && by_level[2] && close_walls);
    printf("PASS %u wall pixels of %d ranges in %d overlapping views, drawn with %u triangles from %u records\n",walls_checked,ranges,views,triangles,records_drawn);
    return 0;
}
