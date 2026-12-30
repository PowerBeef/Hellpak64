// SPDX-License-Identifier: GPL-2.0-or-later
// Sound mixing.
//
// The RDK's mixer works in rounds. A round ends wherever anything happens to
// any voice, and also after every 70 samples or so, because voices are fed
// through small buffers. Then all voices are set up again. This one keeps a
// time for each voice instead. A voice is sent to the RSP up to the present
// just before something about it changes, and at the end of a block of 512
// samples. Voices to which nothing happens take one command per block.
//
// Samples are never copied. Sound effects are played from the cached lump and
// instruments are loaded with the song (see fdbank.c), so the RSP fetches what
// it needs by itself, loops included.
//
// Everything happens on a grid of 8 samples, 0.36 ms. Lengths and positions
// are fixed point with 12 fractional bits, in bytes, as rsp_fdmix.S wants them.

#include <math.h>
#include <string.h>
#include <rdk.h>
#include <mixer.h>
#include "fdmix.h"

enum { VOICES=20, EVENTS=4, BLOCK=512, GRID=8, STRETCHES=128, WORDS=9, DECLICK=128 };
enum { CMD_VOICE, CMD_FINISH, IS_16BIT=1<<16, CLEAR=1<<17 };

// A fade to silence covers 80 dB, as in the RDK's mixer.
#define SILENCE (-9.226f*1.44269504f)
// An exponential fade is drawn in straight lines, each no longer than it takes
// to fade by this many powers of two. That keeps it within 0.3 dB.
#define BEND    .75f
// Three samples per output sample, far above what any song plays.
#define FASTEST 65536.f

typedef struct {
    float from, to;
    float rate;         // 1 / length, or for an exponential log2(to/from) / length
    uint32_t start;
    int length;         // 0: at "to"
    int bend;           // length of a straight piece, 0: all of it is straight
} ramp_t;

typedef struct {
    uint32_t data;      // physical address, 0: silent
    uint32_t time;      // sent up to here
    uint32_t pos, step, len, loop;
    uint32_t kind;
    unsigned block;     // last part of this one
    uint32_t volume;    // for the RSP
    bool known;         // volume is up to date and will stay
    int priority;
    uint32_t born;
    uint32_t whole;
    ramp_t left, right, gain;
} voice_t;

typedef struct { int64_t time; MixerEvent call; void *with; } event_t;
typedef struct { MixerSoftEvent call; void *with; } soft_t;

DEFINE_RSP_UCODE(rsp_fdmix);

static uint32_t overlay;
static int rate;
static int64_t now, again;
static float volume, level;             // level: volume in units of the RSP
static voice_t voices[VOICES];
static event_t events[EVENTS];
static soft_t softs[EVENTS];
static int event_count, soft_count;
static unsigned block;                  // the one being made
static uint32_t block_start;
static volatile uint32_t *finished;     // the last one the RSP completed
static uint32_t stretches[STRETCHES][WORDS];
static int stretch_count;

// Levels over time -----------------------------------------------------------

float mixer_ramp_linear(float a, float b, float u)
{
    return a+(b-a)*u;
}

// 2^x to six digits. The synthesizer calls powf(2, x) four times per note.
static float power2(float x)
{
    int n=(int)(x+(x<0 ? -.5f : .5f));
    x-=n;
    float y=1.f+x*(.69314718f+x*(.24022651f+x*(.05550411f+x*(.00961813f+x*.00133336f))));
    union { int i; float f; } scale={(n<-126 ? 0 : n+127)<<23};
    return y*scale.f;
}

float __real_powf(float, float);
float __wrap_powf(float base, float x)
{
    return base==2.f ? power2(x) : __real_powf(base,x);
}

float mixer_ramp_exp(float a, float b, float u)
{
    if (a<=0) return b*u;
    return a*power2(u*(b<=0 ? SILENCE : log2f(b/a)));
}

static float value(const ramp_t *r, uint32_t time)
{
    int t=(int)(time-r->start);
    if (!r->length || t>=r->length) return r->to;
    if (t<0) t=0;
    return r->bend ? r->from*power2(t*r->rate) : r->from+(r->to-r->from)*(t*r->rate);
}

static void set(ramp_t *r, float to, int length, bool exponential, int ago)
{
    uint32_t start=(uint32_t)now-ago;
    float from=value(r,start);
    r->to=to;
    r->length=0;
    if (!length || from==to) return;
    r->from=from;
    r->start=start;
    r->length=length;
    r->rate=1.f/length;
    r->bend=0;
    if (exponential && from>0) {
        float powers=to>0 ? log2f(to/from) : SILENCE;
        r->rate*=powers;
        float piece=BEND*length/fabsf(powers);
        r->bend=piece<BLOCK ? (int)piece&-GRID : BLOCK;
        if (r->bend<GRID) r->bend=GRID;
    }
}

// Sending a voice to the RSP -------------------------------------------------

static inline uint32_t pair(int l, int r)
{
    return (uint32_t)l<<16|(r&0xffff);
}

// What the RSP adds every four samples. Rounded away from zero: it stops at
// the target by itself, but would never reach it otherwise.
static inline int slope(int change, int steps)
{
    return change<0 ? -((steps-1-change)/steps) : (steps-1+change)/steps;
}

static void stretch(const voice_t *v, uint32_t time, int n, uint32_t from, uint32_t by, uint32_t to)
{
    if (!(from|to) || stretch_count==STRETCHES) return;
    uint32_t *w=stretches[stretch_count++];
    w[0]=v->kind|(time-block_start)/GRID<<8|n/GRID;
    w[1]=from;
    w[2]=v->pos;
    w[3]=v->step;
    w[4]=v->len;
    w[5]=v->loop;
    w[6]=v->data;
    w[7]=by;
    w[8]=to;
}

// Time that is left in a ramp.
static inline int remaining(ramp_t *r, uint32_t time)
{
    if (!r->length) return 0;
    int t=(int)(r->start+r->length-time);
    if (t>0) return t;
    return r->length=0;
}

// Send a voice up to the present, the way it was until now.
static void catch_up(voice_t *v)
{
    uint32_t time=v->time;
    int n=(int)((uint32_t)now-time);
    v->time=now;
    if (!v->data || n<=0) return;
    bool ends=false;
    if (!v->loop && v->pos+n*v->step>=v->len) {
        uint32_t left=v->len>v->pos ? v->len-v->pos : 0;
        n=((left+v->step-1)/v->step)&-GRID;
        ends=true;
    }
    if (!v->known) {
        v->known=!(v->gain.length|v->left.length|v->right.length);
        if (v->known) {
            float g=v->gain.to*level;
            v->volume=pair((int)(v->left.to*g),(int)(v->right.to*g));
        }
    }
    v->block=block;
    if (v->known) {
        // By far the most common case.
        if (n) stretch(v,time,n,v->volume,0,v->volume);
        v->pos+=n*v->step;
        if (v->loop)
            while (v->pos>=v->len) v->pos-=v->loop;
        if (ends) v->data=0;
        return;
    }
    float gain=value(&v->gain,time);
    int l=(int)(value(&v->left,time)*gain*level), r=(int)(value(&v->right,time)*gain*level);
    while (n) {
        int fade=remaining(&v->gain,time), pan=remaining(&v->left,time), pan2=remaining(&v->right,time);
        int m=n, l1=l, r1=r;
        uint32_t by=0;
        if (fade|pan|pan2) {
            if (fade && v->gain.bend) {
                // Below -40 dB nobody hears the difference.
                int most=gain>.01f && stretch_count<STRETCHES/2 ? v->gain.bend : 4*v->gain.bend;
                if (stretch_count<STRETCHES*3/4 && m>most) m=most;
            }
            int last=fade>pan ? fade : pan;
            if (last<pan2) last=pan2;
            if (last>m) last=m;
            gain=value(&v->gain,time+last);
            l1=(int)(value(&v->left,time+last)*gain*level);
            r1=(int)(value(&v->right,time+last)*gain*level);
            int steps=(last+3)>>2;
            by=pair(slope(l1-l,steps),slope(r1-r,steps));
        }
        stretch(v,time,m,pair(l,r),by,pair(l1,r1));
        v->pos+=m*v->step;
        if (v->loop)
            while (v->pos>=v->len) v->pos-=v->loop;
        l=l1;r=r1;
        time+=m;
        n-=m;
    }
    if (ends) v->data=0;
}

// Voices ---------------------------------------------------------------------

static inline bool still(const ramp_t *r, float at) { return r->to==at && !r->length; }

static inline voice_t *changing(int ch)
{
    voice_t *v=voices+ch;
    if (v->time!=(uint32_t)now) catch_up(v);
    return v;
}

void mixer_ch_set_freq(int ch, float hz)
{
    voice_t *v=voices+ch;
    if (hz>FASTEST) hz=FASTEST;
    uint32_t step=(uint32_t)(hz/rate*4096.f)<<(v->kind ? 1 : 0);
    if (step==v->step) return;
    changing(ch)->step=step;
}

void mixer_ch_set_freq_ramp(int ch, float hz, int length, mixer_ramp_fn_t curve, int ago)
{
    // The instruments have no pitch envelopes (tools/fd_music.py).
    (void)length;(void)curve;(void)ago;
    mixer_ch_set_freq(ch,hz);
}

void mixer_ch_set_vol_ramp(int ch, float l, float r, int length)
{
    voice_t *v=voices+ch;
    if (still(&v->left,l) && still(&v->right,r)) return;
    changing(ch)->known=false;
    set(&v->left,l,length,false,0);
    set(&v->right,r,length,false,0);
}

void mixer_ch_set_vol_pan(int ch, float vol, float pan)
{
    // A sudden change of volume is heard as a click.
    mixer_ch_set_vol_ramp(ch,vol*(1.f-pan),vol*pan,DECLICK);
}

void mixer_ch_set_gain_ramp(int ch, float gain, int length, mixer_ramp_fn_t curve, int ago)
{
    if (still(&voices[ch].gain,gain)) return;
    voice_t *v=changing(ch);
    v->known=false;
    set(&v->gain,gain,length,curve==mixer_ramp_exp,ago);
}

void mixer_ch_set_gain(int ch, float gain)
{
    mixer_ch_set_gain_ramp(ch,gain,0,NULL,0);
}

void mixer_ch_set_priority(int ch, int priority)
{
    voices[ch].priority=priority;
}

void mixer_ch_play(int ch, waveform_t *wave)
{
    voice_t *v=changing(ch);
    if (!wave->mem) { v->data=0; return; }
    int shift=wave->bits==16 ? 13 : 12;
    v->kind=wave->bits==16 ? IS_16BIT : 0;
    v->pos=0;
    v->whole=v->len=(uint32_t)wave->len<<shift;
    v->loop=(uint32_t)wave->loop_len<<shift;
    v->data=PhysicalAddr(wave->mem);
    v->born=now;
    v->priority=MIXER_PRIORITY_MAX;
    v->step=0;
    mixer_ch_set_freq(ch,wave->frequency);
}

void mixer_ch_set_loop(int ch, bool on)
{
    voice_t *v=changing(ch);
    if (!on) v->loop=0, v->len=v->whole;
}

void mixer_ch_stop(int ch)
{
    voice_t *v=changing(ch);
    v->data=0;
    v->left.length=v->right.length=v->gain.length=0;
    v->gain.to=1;
    v->known=false;
    v->priority=MIXER_PRIORITY_MIN;
}

bool mixer_ch_playing(int ch)
{
    const voice_t *v=voices+ch;
    return v->data && (v->loop || v->pos+((uint32_t)now-v->time)*v->step<v->len);
}

// Choose voices for a note: free ones first, then the least important, the
// quietest and the oldest, in that order.
int mixer_ch_alloc(int first, int n, int count, bool stereo, int priority, waveform_t *wave, int *out)
{
    (void)stereo;(void)wave;
    uint32_t taken=0;
    int found=0;
    for (; found<count; found++) {
        uint64_t best=UINT64_MAX;
        int pick=-1;
        for (int ch=first; ch<first+n; ch++) {
            const voice_t *v=voices+ch;
            uint64_t key=0;
            if (taken>>ch&1) continue;
            if (mixer_ch_playing(ch)) {
                if (v->priority>priority) continue;
                float l=value(&v->left,now), r=value(&v->right,now);
                if (r>l) l=r;
                key=1ull<<63|(uint64_t)v->priority<<48|(uint64_t)(l>0 ? l*32767.f : 0)<<32|(uint32_t)~((uint32_t)now-v->born);
            }
            if (key<best) best=key, pick=ch;
        }
        if (pick<0) break;
        taken|=1u<<pick;
        out[found]=pick;
    }
    return found;
}

// Events ---------------------------------------------------------------------

void mixer_add_event(int64_t delay, MixerEvent call, void *with)
{
    assertf(event_count<EVENTS,"Too many sound events");
    events[event_count++]=(event_t){now+delay,call,with};
}

void mixer_remove_event(MixerEvent call, void *with)
{
    for (int i=0; i<event_count; i++)
        if (events[i].call==call && events[i].with==with) {
            events[i]=events[--event_count];
            return;
        }
}

void mixer_add_soft_event(MixerSoftEvent call, void *with)
{
    assertf(soft_count<EVENTS,"Too many sound events");
    softs[soft_count++]=(soft_t){call,with};
}

void mixer_remove_soft_event(MixerSoftEvent call, void *with)
{
    for (int i=0; i<soft_count; i++)
        if (softs[i].call==call && softs[i].with==with) {
            softs[i]=softs[--soft_count];
            return;
        }
}

void fdmix_again(int64_t samples)
{
    if (samples<1) samples=1;
    if (again>now+samples) again=now+samples;
}

static void run_softs(int elapsed)
{
    again=INT64_MAX;
    for (int i=soft_count-1; i>=0; i--)
        if (i<soft_count) softs[i].call(softs[i].with,elapsed);
}

static event_t *next_event(void)
{
    event_t *next=NULL;
    for (int i=0; i<event_count; i++)
        if (!next || events[i].time<next->time) next=events+i;
    return next;
}

// Blocks ---------------------------------------------------------------------

unsigned fdmix_used(int ch) { return voices[ch].block; }
unsigned fdmix_last(void) { return block; }
unsigned fdmix_position(int ch)
{
    const voice_t *v=voices+ch;
    return (v->pos+((uint32_t)now-v->time)*v->step)>>(v->kind ? 13 : 12);
}
bool fdmix_done(unsigned b) { return !finished || (int)(*finished-b)>=0; }
void fdmix_wait(unsigned b)
{
    if (fdmix_done(b)) return;
    rspq_flush();
    while (!fdmix_done(b)) {}
}

static void mix(int32_t *out)
{
    block++;
    block_start=now;
    stretch_count=0;
    level=volume*32767.f;
    uint32_t pressed=exception_reset_time();
    if (pressed) {
        // Fade out before the console resets.
        float left=1.f-(float)pressed/RESET_TIME_LENGTH;
        level*=left>0 ? left : 0;
        for (int i=0; i<VOICES; i++) voices[i].known=false;
    }

    const int64_t end=now+BLOCK;
    while (now<end) {
        event_t *e;
        bool any=false;
        while ((e=next_event()) && e->time<=now) {
            MixerEvent call=e->call;
            void *with=e->with;
            int wait=call(with);
            any=true;
            if (wait) e->time+=wait;
            else mixer_remove_event(call,with);
        }
        // What the event started may be due before what was waiting so far.
        if (any) run_softs(0);
        int64_t next=e && e->time<again ? e->time : again;
        next=next>=end ? end : end-((end-next)&-GRID);
        int n=(int)(next-now);
        now=next;
        run_softs(n);
    }
    for (voice_t *v=voices; v<voices+VOICES; v++) {
        if (v->data) catch_up(v);
        else v->time=now;
    }

    // The RSP holds up all drawing until it has seen the end of this.
    rspq_highpri_begin();
    uint32_t clear=CLEAR;
    for (int i=0; i<stretch_count; i++, clear=0) {
        const uint32_t *w=stretches[i];
        rspq_write_t q=rspq_write_begin(overlay,CMD_VOICE,WORDS);
        rspq_write_arg(&q,w[0]|clear);
        for (int k=1; k<WORDS; k++) rspq_write_arg(&q,w[k]);
        rspq_write_end(&q);
    }
    rspq_write(overlay,CMD_FINISH,clear|BLOCK,PhysicalAddr(out),block,PhysicalAddr((void *)finished));
    rspq_highpri_end();
}

void mixer_try_play(void)
{
    int queued=audio_get_queued_buffers(), room=audio_get_num_buffers()-queued;
    if (room<=0) return;
    for (int n=room>1 ? room-1 : 1; n>0; n--, queued++) {
        // Leave the rest for later if the RSP is behind and there is no hurry.
        if (queued>1 && !fdmix_done(block-1)) break;
        int32_t *out=(int32_t *)audio_write_begin();
        for (int i=0; i<audio_get_buffer_length(); i+=BLOCK) mix(out+i);
        audio_write_end();
    }
    rspq_flush();
}

void mixer_set_vol(float v)
{
    volume=v;
    for (int i=0; i<VOICES; i++) voices[i].known=false;
}

void mixer_init(int count)
{
    assertf(count<=VOICES,"At most %d voices",VOICES);
    rate=audio_get_frequency();
    audio_set_buffer_granularity(BLOCK);
    memset(voices,0,sizeof(voices));
    for (int i=0; i<VOICES; i++)
        voices[i].left.to=voices[i].right.to=voices[i].gain.to=1;
    event_count=soft_count=0;
    now=0;
    again=INT64_MAX;
    volume=1;
    block=0;
    finished=malloc_uncached(8);
    finished[0]=finished[1]=0;
    rspq_init();
    overlay=rspq_overlay_register(&rsp_fdmix);
}

void mixer_close(void)
{
    fdmix_wait(block);
    rspq_overlay_unregister(overlay);
    free_uncached((void *)finished);
    finished=NULL;
}
