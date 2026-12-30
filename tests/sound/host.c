// SPDX-License-Identifier: GPL-2.0-or-later
// Plays a song and random sound effects through the mixer on a PC. Linked with
// src/fdmix.c, the RSP is replaced by a model of what rsp_fdmix.S computes.
// Linked with ideal.c, the mixer is one that knows nothing of blocks, straight
// lines or integers. compare.py says how far the two are apart.
//   host FOLDER SONG OUT.s16 SECONDS
#include <malloc.h>
#include <string.h>
#include "rdk.h"
#include <mixer.h>
#include <mid64.h>
#include <sf64_synth.h>
#include "fdbank.h"
#include "fdmix.h"

static const char *folder;
static short out[1024] __attribute__((aligned(16)));
static FILE *result;
static uint8_t *file;
static long file_size;

static uint8_t *slurp(const char *path, long *size)
{
    FILE *f=fopen(path,"rb");
    assertf(f,"no %s",path);
    fseek(f,0,SEEK_END);*size=ftell(f);rewind(f);
    uint8_t *p=malloc(*size);
    assertf(fread(p,1,*size,f)==(size_t)*size,"read %s",path);
    fclose(f);
    return p;
}
pi_addr_t dfs_rom_addr(const char *path) { (void)path; return 0; }
void dma_read(void *to, pi_addr_t from, unsigned long n)
{
    assertf(from%2==0 && (uintptr_t)to%8==0,"DMA alignment");
    memset(to,0x55,n);
    if (from+n>(unsigned long)file_size) n=file_size-from;
    memcpy(to,file+from,n);
}
void *asset_loadf(FILE *f, int *size)
{
    uint8_t *p=malloc(1<<20);
    *size=fread(p,1,1<<20,f);
    return p;
}
void *asset_load(const char *path, int *size)
{
    long n;
    uint8_t *p=slurp(path,&n);
    *size=n;
    return p;
}
int  audio_get_frequency(void) { return 22050; }
int  audio_get_buffer_length(void) { return 512; }
int  audio_get_num_buffers(void) { return 3; }
int  audio_get_queued_buffers(void) { return 2; }
void audio_set_buffer_granularity(int n) { (void)n; }
short *audio_write_begin(void) { return out; }
void audio_write_end(void) { fwrite(out,1,sizeof(out),result); }

// The RSP program ------------------------------------------------------------

static double sum[512][2];
int stretches;
static double sample(const uint32_t *w, uint32_t at)
{
    uint32_t len=w[4]>>12, i=at;
    if (w[0]&1<<16) {
        assertf(i*2<len+64,"reads %u of %u",i*2,len);
        int16_t v;memcpy(&v,(void *)(uintptr_t)(w[6]+i*2),2);
        return v;
    }
    assertf(i<len+64,"reads %u of %u",i,len);
    return (*(uint8_t *)(uintptr_t)(w[6]+i)-128)*256.;
}
void model(int command, const uint32_t *w)
{
    static bool open;
    if (w[0]>>17&1) { assertf(!open,"cleared twice"); memset(sum,0,sizeof(sum)); open=true; }
    assertf(open,"not cleared");
    if (command==1) {
        short *o=(short *)(uintptr_t)w[1];
        assertf((w[0]&0xffff)==512,"block");
        for (int i=0; i<512; i++) for (int c=0; c<2; c++) {
            double v=rint(sum[i][c]);
            o[i*2+c]=v>32767 ? 32767 : v<-32768 ? -32768 : v;
        }
        *(uint32_t *)(uintptr_t)w[3]=w[2];
        open=false;
        return;
    }
    int first=w[0]>>8&0xff, n=w[0]&0xff, shift=w[0]>>16&1;
    assertf(n && first+n<=64,"stretch %d+%d",first,n);
    stretches++;
    uint32_t pos=w[2];
    for (int i=0; i<n*8; i++, pos+=w[3]) {
        while (pos>=w[4]) {
            assertf(w[5],"plays past the end");
            pos-=w[5];
        }
        uint32_t k=pos>>12>>shift;
        double x=(pos&((4096<<shift)-1))/(double)(4096<<shift);
        double a=sample(w,k),b=sample(w,k+1),c=sample(w,k+2),d=sample(w,k+3);
        double y=b+x*(c-a)/2+x*x*(a-2.5*b+2*c-.5*d)+x*x*x*(-.5*a+1.5*b-1.5*c+.5*d);
        for (int side=0; side<2; side++) {
            int s=side ? 0 : 16;
            double v0=(int16_t)(w[1]>>s),by=(int16_t)(w[7]>>s),v1=(int16_t)(w[8]>>s),v=v0+by*i/4;
            if (v0<v1 ? v>v1 : v<v1) v=v1;
            sum[first*8+i][side]+=y*v/32768;
        }
    }
}

// The same glue as in i_sound.c -----------------------------------------------

static const midi_target_ops_t *synth_ops;
static int64_t music_time;
static int64_t process(midi_target_t *t, int64_t at)
{
    if (at<music_time) at=music_time;
    music_time=at;
    int64_t next=synth_ops->process(t,at);
    if (next!=INT64_MAX) fdmix_again(next-at);
    return next;
}
static void reset(midi_target_t *t, int64_t at) { music_time=at; synth_ops->reset(t,at); }
static void gm_reset(midi_target_t *t, midi_system_t s, int64_t at) { music_time=at; synth_ops->system_reset(t,s,at); }

static uint32_t seed=1;
static unsigned rnd(unsigned n) { seed=seed*1664525+1013904223;return (seed>>8)%n; }

int main(int argc, char **argv)
{
    mallopt(M_MMAP_THRESHOLD,1<<30);
    mallopt(M_MMAP_MAX,0);
    assertf(argc==5,"host FOLDER SONG OUT SECONDS");
    folder=argv[1];
    char path[512];
    snprintf(path,sizeof(path),"%s/bank.sf64",folder);
    file=slurp(path,&file_size);
    result=fopen(argv[3],"wb");
    mixer_init(20);
    mixer_set_vol(.6f);
    sf64_bank_t *bank=fdbank_open(path);
    sf64_synth_t *synth=sf64_synth_create(bank);
    midi_target_t *target=sf64_synth_midi_target(synth);
    synth_ops=target->ops;
    midi_target_ops_t ops=*synth_ops;
    ops.process=process;ops.reset=reset;ops.system_reset=gm_reset;
    target->ops=&ops;
    sf64_synth_set_mode(synth,SF64_MODE_GM1);
    sf64_synth_set_channels(synth,8,12,100);
    snprintf(path,sizeof(path),"%s/%s",folder,argv[2]);
    mid64player_t *song=mid64player_load(path);
    fdbank_load(song);
    mid64player_set_loop(song,true);
    mid64player_play(song,target);

    // Noise with a hum for sound effects.
    static uint8_t noise[30000];
    int s=0;
    for (int i=0; i<30000; i++) { s=s*3/4+(int)rnd(41)-20; int v=128+s+40*sin(i*.05)*exp(-i/9000.);noise[i]=v<0?0:v>255?255:v; }
    static waveform_t wave[8];
    int blocks=atof(argv[4])*22050/512;
    for (int b=0; b<blocks; b++) {
        if (!rnd(40)) {
            int ch=rnd(8), len=200+rnd(24000);
            mixer_ch_stop(ch);
            wave[ch]=(waveform_t){.name="fx",.bits=8,.channels=1,.frequency=11025,.len=len,.mem=noise+rnd(5000)};
            mixer_ch_play(ch,wave+ch);
            float v=rnd(100)*.01f,p=rnd(100)*.01f;
            mixer_ch_set_vol_ramp(ch,v*(1-p),v*p,0);
            mixer_ch_set_freq(ch,11025*(.8f+rnd(100)*.005f));
        }
        for (int ch=0; ch<8; ch++)
            if (mixer_ch_playing(ch) && !rnd(6)) mixer_ch_set_vol_pan(ch,rnd(100)*.01f,rnd(100)*.01f);
        mixer_try_play();
    }
    fprintf(stderr,"%.2f stretches per block\n",(double)stretches/blocks);
    fclose(result);
    return 0;
}
