// The picture. It is 320 x 240 with 16 bits per pixel, and there are three of
// them: one is on the screen, and another can wait for its turn while a third
// is being drawn. During play the RDP draws the views straight into it. Menus,
// the map and the end screens still come from Doom's canvas of 320 x 200 with
// 8 bits, and so do the status bar and the scores.
#include "fdclock.h"
#include <stdlib.h>
#include <string.h>

#include "doomdef.h"
#include "doomstat.h"
#include "d_event.h"
#include "d_main.h"
#include "i_system.h"
#include "i_video.h"
#include "i_sound.h"
#include "v_video.h"

#include "n64_config.h"
#include "fddisplay.h"
#include "fdcache.h"
#include "fdfloor.h"
#include "fdfx.h"
#include "fdlayout.h"
#include "fdpace.h"
#include "fdpixels.h"
#include "fdtone.h"
#include "fdstream.h"

// NOTE: the Doom headers must come before <rdk.h>. libdragon pulls in
// <stdbool.h>, which defines false/true as macros, and doomtype.h declares
// "typedef enum {false, true} boolean" -- get the order wrong and that enum
// parses as {0, 1}. Do not "tidy" these includes.
#include <rdk.h>

extern int fd_pads,fd_bloom;
static boolean  initialised;
surface_t *fd_target;                   // the picture in the works
int fd_fresh_panes=3;                   // see fdlayout.h
const surface_t *fd_finished;           // the newest one that is complete, for the tests
static volatile unsigned presenting;    // the RDP still has the last picture
// For the tests: pictures that went on the screen, and moment and view direction
// of the one that is there, and at which refresh it came. A finished picture may
// have to wait for its refresh.
unsigned fd_rdp_presents,fd_rdp_present_waits,fd_rdp_shown,fd_rdp_yaw,fd_rdp_refresh;
static struct { unsigned shown,yaw; } next_up[4];
static volatile unsigned finished;
static void on_refresh(void)
{
    static unsigned refreshes;
    refreshes++;
    if(fd_rdp_presents==finished)return;
    fd_rdp_shown=next_up[fd_rdp_presents%4].shown;
    fd_rdp_yaw=next_up[fd_rdp_presents%4].yaw;
    fd_rdp_refresh=refreshes;
    fd_rdp_presents++;
}
extern unsigned fd_shown_time,fd_shown_yaw;
static void present_done(void *p) {
    display_show((surface_t*)p);
    fd_pace_done();
    finished++;
    presenting=0;
}
// Wait until the RDP has finished the picture before this one. Its scores, its
// status bar and its light are then free to change. Views in the works go on.
void fd_present_join(void)
{
    if(!presenting)return;
    FD_BEGIN(presentjoin);
    fd_rdp_present_waits++;
    I_IdleSound();
    const unsigned start=TICKS_READ();
    while(presenting)
        // Something is wrong after half a second. Let the SDK report it.
        if(TICKS_SINCE(start)>TICKS_PER_SECOND/2)rspq_wait();
    FD_END(presentjoin);
}

// Borders of the untouched output, in dots on the VI's virtual 640 x 480
// (NTSC) or 640 x 576 (PAL) screen. The VI scales the framebuffer to fit
// inside whatever borders are set, so the whole picture stays visible.
static vi_borders_t full_output;
void I_SetSafeArea(int mode)
{
    static const float margin[]={0.0f,0.025f,VI_CRT_MARGIN};
    if (!initialised || (unsigned)mode>=sizeof margin/sizeof margin[0]) return;
    const int x=640*margin[mode];
    const int y=(get_tv_type()==TV_PAL?576:480)*margin[mode];
    vi_borders_t b=full_output;
    b.left+=x; b.right+=x; b.up+=y; b.down+=y;
    vi_set_borders(b);
}

// ---- Colors ----------------------------------------------------------------
// The palette of the canvas follows Doom, which turns all of it red or gold for
// a moment. The RDP reads it from memory. The world keeps the plain colors, and
// the light over the view adds the tint, see fdfx.c.
static uint16_t canvas_colors[256] __attribute__((aligned(16)));
uint16_t fd_colors[256] __attribute__((aligned(16)));
unsigned fd_veil;                       // red, green, blue and strength
// The last palettes from the game, before brightness correction
#define LATE __attribute__((section("fd_late_bss,\"aw\",@nobits#")))
static byte raw_palette[768] LATE,plain_palette[768] LATE;

static uint16_t color16(const byte *rgb)
{
    const byte *gamma=gammatable[usegamma];
    return (gamma[rgb[0]]>>3)<<11 | (gamma[rgb[1]]>>3)<<6 | (gamma[rgb[2]]>>3)<<1 | 1;
}
void I_SetPalette(byte *palette)
{
    enum { BLACK=0, WHITE=3*4 };
    fd_present_join();
    if (palette!=raw_palette) memcpy(raw_palette,palette,sizeof raw_palette);
    // Doom has mixed every color with another one, so black and white tell
    // which one and how much of it.
    int most=255;
    for(int i=0;i<3;i++){
        const int left=palette[WHITE+i]-palette[BLACK+i];
        if(left<most)most=left;
    }
    const int strength=255-most;
    if(strength){
        const byte *gamma=gammatable[usegamma];
        fd_veil=strength;
        for(int i=0;i<3;i++){
            const int c=palette[BLACK+i]*255/strength;
            fd_veil|=(unsigned)gamma[c>255?255:c]<<(24-8*i);
        }
    }else{
        fd_veil=0;
        memcpy(plain_palette,raw_palette,sizeof plain_palette);
    }
    for(int i=0;i<256;i++)canvas_colors[i]=color16(raw_palette+3*i);
    canvas_colors[FD_HOLE]=0;
    data_cache_hit_writeback(canvas_colors,sizeof canvas_colors);
    // The world is only affected by another brightness.
    int changed=0;
    for(int i=0;i<256;i++){
        const uint16_t c=color16(plain_palette+3*i);
        changed|=c!=fd_colors[i];
        fd_colors[i]=c;
    }
    if(changed){
        rspq_wait();
        fd_tone_setup();
        fd_wall_colors();
        fd_floor_colors();
    }
}
void I_RefreshPalette(void)
{
    I_SetPalette(raw_palette);
}

void I_InitGraphics(void)
{
    if (initialised)
        return;

    static const resolution_t output = {
        .width           = 320,
        .height          = FD_LINES,
        .interlaced      = INTERLACE_OFF,
        .overscan_margin = 0.0f,
    };
    display_init(output, DEPTH_16_BPP, 3, GAMMA_NONE, N64_VI_FILTERS);
    rdpq_init();
    fd_floor_init();
    fd_light_init();
    fd_wall_init();
    fd_pace_init();
    register_VI_handler(on_refresh);
    joypad_init();

    initialised = true;
    full_output = vi_get_borders();
}

void I_ShutdownGraphics(void)
{
    if (!initialised)
        return;

    fd_present_join();
    joypad_close();
    rdpq_close();
    display_close();

    initialised = false;
}

void I_UpdateNoBlit(void)
{
}

// ---- From the canvas ---------------------------------------------------------
// Draw w x h texels as tall as h1 lines. Texture memory holds 2 KiB beside the
// palette, so the picture goes out in strips. Each strip also loads the row
// below it, because the filter reads one row ahead. The RDP looks up the
// palette first and then blends the two nearest rows, so no row comes out twice
// as tall as its neighbors. Columns map one to one and stay sharp.
static void stretch(const surface_t *from,int s,int t,int w,int h,int x,int y,int h1)
{
    const int rows=w>160?5:10;
    const float tall=(float)h1/h;
    for(int r=0;r<h;r+=rows){
        const int n=h-r<rows?h-r:rows, ahead=r+n<h;
        rdpq_tex_upload_sub(TILE0,from,NULL,s,t+r,s+w,t+r+n+ahead);
        rdpq_texture_rectangle_scaled(TILE0,x,y+r*tall,x+w,y+(r+n)*tall,s,t+r,s+w,t+r+n);
    }
}
static void canvas_mode(void)
{
    rdpq_set_mode_copy(false);
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_tex_upload_tlut(canvas_colors,0,256);
    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_RGBA16);
}
static surface_t canvas(void)
{
    return surface_make(screens[0],FMT_CI8,SCREENWIDTH,SCREENHEIGHT,SCREENWIDTH);
}
// Everything around the views: the status bar, or the scores and the board that
// takes the fourth place. The CPU has written it back. The commands stay the
// same for as long as the layout does.
static void panels(void)
{
    extern byte fd_score_pixels[];
    static rspq_block_t *block;
    static byte *input;
    static int layout;
    if(block && (layout!=fd_pads || input!=screens[0])){
        rspq_block_free(block);
        block=NULL;
    }
    if(!block){
        layout=fd_pads;input=screens[0];
        const surface_t field=canvas();
        rspq_block_begin();
        canvas_mode();
        rdpq_mode_filter(FILTER_BILINEAR);
        if(fd_pads==1)stretch(&field,0,SCREENHEIGHT-32,320,32,0,FD_VIEW_LINES,FD_STATUS_LINES);
        else {
            const int w=fd_pads==2?320:160;
            for(int p=0;p<fd_pads;p++){
                const surface_t strip=surface_make(fd_score_pixels+p*w*12,FMT_CI8,w,12,w);
                stretch(&strip,0,0,w,12,p%(320/w)*w,fd_strip_top(fd_lower_pane(fd_pads,p)),FD_STRIP_LINES);
            }
            if(fd_pads==3)stretch(&field,160,100,160,100,160,FD_PANE_LINES,FD_PANE_LINES);
        }
        block=rspq_block_end();
    }
    rspq_block_run(block);
}
// The panes that this picture does not draw again, from the one before it, which is
// complete by then. The commands stay the same for each pair of pictures.
static void old_panes(const surface_t *from,const surface_t *to)
{
    static rspq_block_t *blocks[3][3][2];
    static const surface_t *known[3];
    int at[2];
    for(int i=0;i<2;i++){
        const surface_t *const s=i?to:from;
        for(at[i]=0;at[i]<2 && known[at[i]] && known[at[i]]!=s;at[i]++);
        known[at[i]]=s;
    }
    const int lower=fd_fresh_panes==1,top=fd_view_top(lower);
    rspq_block_t **const block=&blocks[at[0]][at[1]][lower];
    if(!*block){
        rspq_block_begin();
        rdpq_set_mode_copy(false);
        rdpq_tex_blit(from,0,top,&(rdpq_blitparms_t){.t0=top,.height=FD_PANE_VIEW});
        *block=rspq_block_end();
    }
    rspq_block_run(*block);
}
// A word over a view, from the canvas. Texels of FD_HOLE stay open.
void fd_label(int s,int t,int w,int h,int x,int y)
{
    const surface_t field=canvas();
    rdpq_mode_push();
    canvas_mode();
    rdpq_mode_alphacompare(1);
    stretch(&field,s,t,w,h,x,y,(h*6+4)/5);
    rdpq_mode_pop();
}

// ---- One picture ---------------------------------------------------------------
// Before the first view of a picture. Waits until one of the three is free.
void fd_canvas_begin(void)
{
    if(fd_target)return;
    FD_BEGIN(display);
    fd_target=display_try_get();
    if(!fd_target){
        const uint32_t from=TICKS_READ();
        fd_target=display_get();
        fd_pace_blocked(TICKS_READ()-from);
    }
    FD_END(display);
}
void I_FinishUpdate(void)
{
    if (!initialised)
        return;

    extern void fd_overlay(void);
    const int active = gamestate==GS_LEVEL && !automapactive;
    fd_present_join();
    fd_canvas_begin();
    surface_t *const to=fd_target;
    const surface_t *const before=fd_finished;
    fd_target=NULL;
    fd_finished=to;
    if(!active){
        fd_writeback(screens[0],SCREENWIDTH*SCREENHEIGHT);
        const surface_t field=canvas();
        rdpq_attach(to,NULL);
        canvas_mode();
        stretch(&field,0,0,320,200,0,0,FD_LINES);
        FD_PHASE(overlay,fd_overlay());
        fd_pace_output();
        rdpq_detach_wait();
        display_show(to);
        fd_pace_done();
        return;
    }
    // The RSP makes the light from the finished views, while the RDP draws what
    // is around them.
    if(fd_pads==1)fd_writeback(screens[0]+(SCREENHEIGHT-32)*SCREENWIDTH,32*SCREENWIDTH);
    rdpq_fence();
    rdpq_attach(to,NULL);
    if(fd_pads>1 && fd_fresh_panes!=3)old_panes(before,to);
    panels();
    fd_fx_begin(to);
    FD_PHASE(overlay,fd_fx();fd_overlay());
    // The CPU goes on with the game while the RDP finishes the picture.
    presenting=1;
    fd_pace_output();
    next_up[finished%4].shown=fd_shown_time;
    next_up[finished%4].yaw=fd_shown_yaw;
    rdpq_detach_cb(present_done,to);
    rspq_flush();
}

void I_ReadScreen(byte *scr)
{
    memcpy(scr, screens[0], SCREENWIDTH * SCREENHEIGHT);
}

void I_WaitVBL(int count)
{
    while (count-- > 0)
        wait_ms(1000 / 60);
}

void I_BeginRead(void)
{
}

void I_EndRead(void)
{
}

// fd_loop samples the pads itself, once per game step. See fdinput.c.
void I_StartTic(void)
{
}
