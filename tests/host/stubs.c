#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "doomdef.h"
#include "doomstat.h"
#include "d_ticcmd.h"
#include "i_system.h"
#include "i_sound.h"
#include "i_video.h"
#include "i_net.h"
#include "d_net.h"
#include "v_video.h"
#include "sounds.h"
#include "w_wad.h"
#include "fdsave.h"
#undef true
#undef false
#include "rdk.h"
#include "fdfloor.h"
#include "fdfx.h"
#include "fdpixels.h"
int mb_used=6;static ticcmd_t emptycmd;char *sndserver_filename="";
fd_settings_t fd_settings={8,8,0,1,0};
int fd_mode,fd_map=1,fd_episode=1,fd_skill=2,fd_pads=1,fd_continue=0,fd_fraglimit=10,fd_autosave=1,fd_bloom=1;
void I_Error(char *f,...){va_list a;va_start(a,f);fprintf(stderr,"I_Error: ");vfprintf(stderr,f,a);fprintf(stderr,"\n");abort();}
void I_Init(void){}byte *I_AllocLow(int n){static byte *m;if(!m)m=aligned_alloc(64,(n+63)&~63);memset(m,0,n);return m;}
int I_GetTime(void){return gametic;}void I_StartFrame(void){}void I_StartTic(void){}void I_Tactile(int a,int b,int c){}ticcmd_t *I_BaseTiccmd(void){return &emptycmd;}
void I_Quit(void){exit(0);}void I_WaitVBL(int n){}void I_BeginRead(void){}void I_EndRead(void){}
void I_InitGraphics(void){}void I_ShutdownGraphics(void){}uint16_t fd_colors[256];unsigned fd_veil;
void I_SetPalette(byte *p){fd_veil=p[1]?0x20408020:0;for(int i=0;i<256;i++)fd_colors[i]=(p[3*i]>>3)<<11|(p[3*i+1]>>3)<<6|(p[3*i+2]>>3)<<1|1;fd_tone_setup();fd_wall_colors();fd_floor_colors();}void I_RefreshPalette(void){}void I_SetSafeArea(int m){}void I_UpdateNoBlit(void){}
extern void fd_overlay(void);
void fd_present_join(void){}
void I_ReadScreen(byte *s){memcpy(s,screens[0],64000);}
void I_InitNetwork(void){static doomcom_t local;doomcom=&local;memset(doomcom,0,sizeof *doomcom);doomcom->id=DOOMCOM_ID;doomcom->numplayers=doomcom->numnodes=1;doomcom->ticdup=1;}
void I_NetCmd(void){I_Error("net");}
// sound: names must resolve, channels end after a while
static int until[8],gen[8];
void I_InitSound(void){}void I_ShutdownSound(void){}void I_SetChannels(void){}void I_UpdateSound(void){}void I_SubmitSound(void){}void I_IdleSound(void){}
int I_GetSfxLumpNum(sfxinfo_t *s){char b[9];snprintf(b,sizeof b,"ds%s",s->name);return W_GetNumForName(b);}
int I_StartSound(int id,int vol,int sep,int pitch,int pri){if(id<1||id>=NUMSFX)I_Error("sfx %d",id);int l=I_GetSfxLumpNum(&S_sfx[id]);if(W_LumpLength(l)<8)I_Error("sfx lump");int k=0;for(int i=0;i<8;i++)if(until[i]<until[k])k=i;until[k]=gametic+20;gen[k]=(gen[k]+1)&2047;return gen[k]<<4|k;}
void I_StopSound(int h){if(h>=0&&gen[h&7]==h>>4)until[h&7]=0;}int I_SoundIsPlaying(int h){return h>=0&&gen[h&7]==h>>4&&until[h&7]>gametic;}void I_UpdateSoundParams(int h,int a,int b,int c){}
void I_InitMusic(void){}void I_ShutdownMusic(void){}void I_SetMusicVolume(int v){}void I_PauseSong(int h){}void I_ResumeSong(int h){}int I_RegisterSong(void *d){return 1;}void I_UnRegisterSong(int h){}void I_StopSong(int h){}void I_PlaySong(int h,int l){}
int fd_save_status(void){return 0;}int fd_resume_info(int a,int b,int *c,int *d,int *e){return 0;}int fd_store(void){return 0;}int fd_apply(void){return 0;}int fd_save_settings(void){return 0;}void fd_save_init(void){}void fd_save_step(void){}
// the cartridge
static FILE *files[16];
int dfs_open(const char *n){char p[256];snprintf(p,sizeof p,"%s%s",getenv("CART")?getenv("CART"):"engine/filesystem/cart",n);FILE *f=fopen(p,"rb");if(!f)return -1;for(int i=1;i<16;i++)if(!files[i]){files[i]=f;return i;}abort();}
int dfs_close(int h){fclose(files[h]);files[h]=NULL;return 0;}
int dfs_size(int h){long a=ftell(files[h]);fseek(files[h],0,SEEK_END);long n=ftell(files[h]);fseek(files[h],a,SEEK_SET);return n;}
int dfs_read(void *b,int s,int n,int h){return fread(b,s,n,files[h]);}
int dfs_seek(int h,int o,int w){return fseek(files[h],o,w);}
static struct { const char *name;byte *data;uint32_t at;long size; } roms[8];static int nroms;
uint32_t dfs_rom_addr(const char *n){for(int i=0;i<nroms;i++)if(!strcmp(roms[i].name,n))return roms[i].at;int h=dfs_open(n);if(h<0)return 0;long z=dfs_size(h);roms[nroms].name=strdup(n);roms[nroms].data=malloc(z);fread(roms[nroms].data,1,z,files[h]);roms[nroms].size=z;roms[nroms].at=(nroms+1)*0x4000000u;dfs_close(h);return roms[nroms++].at;}
uint64_t dma_read_async(void *to,uint32_t page,unsigned long n){for(int i=0;i<nroms;i++)if(page>=roms[i].at&&page<roms[i].at+roms[i].size){if(page-roms[i].at+n>roms[i].size)I_Error("DMA past the end of %s",roms[i].name);memcpy(to,roms[i].data+page-roms[i].at,n);return 1;}I_Error("DMA from %08x",page);return 0;}
void dma_read(void *to,uint32_t page,unsigned long n){dma_read_async(to,page,n);}
void dma_wait_finished(uint64_t t){}int dma_finished(uint64_t t){static int n;return n++&1;}
void data_cache_writeback_invalidate_all(void){}void data_cache_hit_invalidate(void *p,unsigned long n){memset(p,0xaa,n);}void data_cache_hit_writeback(const void *p,unsigned long n){static volatile byte s;for(unsigned long i=0;i<n;i+=16)s^=((byte*)p)[i];}void data_cache_hit_writeback_invalidate(void *p,unsigned long n){}
uint32_t ticks_now(void){static uint32_t t;return t+=1000;}
static void (*later)(void*);static void *later_arg;
void rdpq_detach_cb(void (*f)(void*),void *a){f(a);}void rdpq_detach_wait(void){}void rspq_wait(void){}
unsigned long pieces,words_sent;
void rdpq_exec(uint32_t *p,int bytes){static volatile uint32_t s;for(int i=0;i<bytes/4;i++)s^=p[i];words_sent+=bytes/4;}
void joypad_poll(void){}joypad_inputs_t joypad_get_inputs(int i){return (joypad_inputs_t){0};}joypad_buttons_t joypad_get_buttons_pressed(int i){return (joypad_buttons_t){0};}int joypad_is_connected(int i){return 1;}int joypad_get_style(int i){return 1;}
static uint16_t output[240][320];static surface_t scr={0,320,240,640,output};surface_t *display_get(void){return &scr;}
surface_t *fd_target;const surface_t *fd_finished;void fd_canvas_begin(void){fd_target=&scr;}void fd_label(int s,int t,int w,int h,int x,int y){if(s<0||t<0||w<1||w>160||s+w>320||t+h>200||x<0||y<0||x+w>320||y+h*6/5>240)I_Error("label %d %d %d %d at %d %d",s,t,w,h,x,y);}void display_show(surface_t *s){}
void fd_model(unsigned f){}
void __real_joybus_exec_async(const void *a,joybus_callback_t c,void *d){}
void fd_writeback(const void *p,unsigned n){static volatile byte s;for(unsigned i=0;i<n;i+=4)s^=((const byte*)p)[i];if(n)s^=((const byte*)p)[n-1];}
void I_FinishUpdate(void){static volatile byte s;for(int i=0;i<64000;i+=7)s^=screens[0][i];fd_canvas_begin();if(gamestate==GS_LEVEL&&!automapactive){fd_fx_begin(fd_target);fd_fx();}fd_target=NULL;fd_finished=&scr;fd_overlay();}
void fd_pace_init(void){}void fd_pace_start(void){}void fd_pace_output(void){}void fd_pace_done(void){}uint32_t fd_pace_drawn(int n){return 0;}int fd_fresh_panes=3;int fd_pace_next(int l,int h){return gametic;}int64_t fd_pace_clock(void){return gametic*256;}uint32_t fd_pace_delay(void){return 0;}void fd_pace_view(void){}
uint32_t n64_audio_ticks;
surface_t *rdpq_get_attached(void){return &scr;}
void rdpq_set_color_image(const surface_t *s){}
