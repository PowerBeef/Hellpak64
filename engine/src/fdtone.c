// SPDX-License-Identifier: GPL-2.0-or-later
// See fdtone.h.
#include "doomdef.h"
#include "doomstat.h"
#include "r_local.h"
#include "v_video.h"
#include "fdpixels.h"
#include "fdtone.h"
// By the brightness option: value at the darkest level, then place and value of the
// bend. The full brightness stays as it is.
static const float curves[5][3]={{1/32.f,.5f,.5f},{.057f,.34f,.4f},{.095f,.34f,.46f},{.139f,.3f,.495f},{.218f,.3f,.575f}};
enum { DARKEST=32 };
fd_tone fd_tones[16];
const fd_tone fd_tone_full={{1e9f,1e9f,1e9f},1e9f,{255*65536.f,255*65536.f,255*65536.f,255*65536.f},{0,0,0,0}};
uint8_t fd_tone_level[33];
int fd_tone_least,fd_glow_from=24,fd_glow_gain;
static float base[2],gain[2];       // of the two lines, by a brightness from 0 to 1
static float bend;
static int16_t floor_base[16][2];
static float floor_gain[2];
static float pick(float t)
{
    if(t<1/32.f)t=1/32.f;
    if(t>1)t=1;
    return t<bend?base[0]+gain[0]*t:base[1]+gain[1]*t;
}
void fd_tone_setup(void)
{
    const float *const c=curves[usegamma<0 || usegamma>4?0:usegamma];
    bend=c[1];
    gain[0]=(c[2]-c[0])/(bend-1/32.f);base[0]=c[2]-gain[0]*bend;
    gain[1]=(1-c[2])/(1-bend);base[1]=1-gain[1];
    for(int l=0;l<32;l++)fd_tone_level[l]=(int)(pick((32-l)/32.f)*255+.5f);
    fd_tone_level[32]=255;
    fd_tone_least=(int)(c[0]*255*64);
    // A full color stops to glow about six levels down.
    fd_glow_from=(int)(pick(.78f)*31);
    fd_glow_gain=7*128*65536/(31*31)/(31-fd_glow_from);
    const int half=viewwidth<<detailshift>>1;
    if(!half)return;
    const float each=1280.f/32/half;                        // brightness for each pixel of scale
    for(int k=0;k<2;k++){
        // 1280 / distance / 32, and the middle of line i is (i+1/2)/1.2 pixels off.
        floor_gain[k]=255*64*gain[k]*(40.f*65536/(2.4f*half));
        for(int i=0;i<16;i++)floor_base[i][k]=(int)(255*64*(base[k]+gain[k]*(DARKEST-.5f-4*i)/32));
    }
    for(int i=0;i<16;i++){
        // Doom rounds the level down, so half a level is lost on average.
        const float dark=(DARKEST-.5f-(LIGHTLEVELS-1-i)*2*NUMCOLORMAPS/LIGHTLEVELS)/32;
        fd_tone *const t=fd_tones+i;
        // It grows no further than this close to the eye.
        const float most=MAXLIGHTSCALE*(1<<LIGHTSCALESHIFT)/65536.f;
        const float at[3]={(1/32.f-dark)/each,(bend-dark)/each,(1-dark)/each};
        for(int k=0;k<3;k++)t->bound[k]=at[k]<0?0:at[k]>most?most:at[k];
        t->base[0]=255*pick(dark+each*t->bound[0]);t->gain[0]=0;
        for(int k=0;k<2;k++){t->base[k+1]=255*(base[k]+gain[k]*dark);t->gain[k+1]=255*gain[k]*each;}
        t->base[3]=255*pick(dark+each*t->bound[2]);t->gain[3]=0;
        // The RDP itself cuts off what is over 255, as long as it is under 384.
        t->over=t->base[3]>254?(380-t->base[2])/t->gain[2]:t->bound[2];
        for(int k=0;k<4;k++){t->base[k]*=65536;t->gain[k]*=65536;}
    }
}
fd_tone_floor fd_floor_tone(int level,int height)
{
    if(level>=128)return (fd_tone_floor){{32767,32767},{0,0}};
    if(height<0)height=-height;
    const float each=1/((float)height+1);
    fd_tone_floor f={{floor_base[level>>2][0],floor_base[level>>2][1]},{32767,32767}};
    for(int k=0;k<2;k++){
        const float g=floor_gain[k]*each;
        if(g<32767)f.gain[k]=(int)g;
    }
    return f;
}
static int among(int i,const byte (*ramps)[2],int n)
{
    while(n--)if(i>=ramps[n][0] && i<=ramps[n][1])return 1;
    return 0;
}
int fd_is_hot(int i)
{
    static const byte ramps[][2]={{4,4},{16,24},{48,63},{80,85},{112,115},{160,162},{168,177},{192,195},{208,220},{224,231},{248,251}};
    return among(i,ramps,sizeof ramps/sizeof *ramps);
}
uint16_t fd_glow_mark(int i)
{
    // The bright ends of the colored ramps, by the palette of Freedoom 0.13.0. Light
    // skin, wood and stone are as bright, but they do not shine.
    static const byte ramps[][2]={{4,4},{80,81},{112,115},{160,161},{168,178},{192,201},{208,218},{224,231},{248,251}};
    return among(i,ramps,sizeof ramps/sizeof *ramps)?fd_colors[i]&~1:fd_colors[i];
}
