// SPDX-License-Identifier: GPL-2.0-or-later
// Runs random stretches of sound through the mixing program of the RDK and
// through the game's, on the RSP. They must give the same samples, bit for bit,
// as long as the volume stands still. The game's program must put them where
// they belong within the block and touch nothing else. A moving volume is
// compared with the straight line that it should follow.
#include <rdk.h>
#include <stdlib.h>
#include <string.h>

DEFINE_RSP_UCODE(rsp_mixer);
DEFINE_RSP_UCODE(rsp_fdmix);

enum { TESTS=6000, SAMPLES=9000, LOOP=512 };
typedef struct {
    int bits, first, groups;
    uint32_t volume, pos, step, len, loop, by, to;
    const void *theirs, *ours;
} stretch_t;

static uint32_t rdk, game, seed=1, hash=2166136261u;
static int16_t wave[SAMPLES] __attribute__((aligned(16))), loop[LOOP+32] __attribute__((aligned(16)));
static int8_t  bytes[SAMPLES] __attribute__((aligned(16)));
static uint8_t doom[SAMPLES] __attribute__((aligned(16)));
static int16_t theirs[1024] __attribute__((aligned(16))), ours[1024] __attribute__((aligned(16)));
static int16_t full[1024] __attribute__((aligned(16)));
static volatile uint32_t *done;
static unsigned number;

static uint32_t rnd(uint32_t n)
{
    seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
    return seed%n;
}
static uint32_t pair(int l, int r) { return (uint32_t)l<<16|(r&0xffff); }
static int slope(int change, int steps)
{
    int s=(abs(change)+steps-1)/steps;
    return change<0 ? -s : s;
}

static void run_rdk(const stretch_t *s, int16_t *out)
{
    data_cache_hit_invalidate(out,2048);
    rspq_highpri_begin();
    rspq_write_t w=rspq_write_begin(rdk,0,9);
    rspq_write_arg(&w,((s->bits==16 ? 5 : 0)|128)<<11|s->groups*4);
    rspq_write_arg(&w,s->volume);rspq_write_arg(&w,s->pos);rspq_write_arg(&w,s->step);
    rspq_write_arg(&w,s->len);rspq_write_arg(&w,s->loop);rspq_write_arg(&w,PhysicalAddr(s->theirs));
    rspq_write_arg(&w,s->by);rspq_write_arg(&w,s->to);
    rspq_write_end(&w);
    rspq_write(rdk,2,s->groups*8,PhysicalAddr(out),++number,PhysicalAddr((void *)done));
    rspq_highpri_end();
    rspq_highpri_sync();
}

static void run_game(const stretch_t *s, int16_t *out)
{
    data_cache_hit_invalidate(out,2048);
    rspq_highpri_begin();
    rspq_write_t w=rspq_write_begin(game,0,9);
    rspq_write_arg(&w,1<<17|(s->bits==16)<<16|s->first<<8|s->groups);
    rspq_write_arg(&w,s->volume);rspq_write_arg(&w,s->pos);rspq_write_arg(&w,s->step);
    rspq_write_arg(&w,s->len);rspq_write_arg(&w,s->loop);rspq_write_arg(&w,PhysicalAddr(s->ours));
    rspq_write_arg(&w,s->by);rspq_write_arg(&w,s->to);
    rspq_write_end(&w);
    rspq_write(game,1,512,PhysicalAddr(out),++number,PhysicalAddr((void *)done));
    rspq_highpri_end();
    rspq_highpri_sync();
    assertf(done[0]==number,"block %d, not %d",(int)done[0],number);
}

// Largest distance from the straight line, given the samples at full volume.
static int off_line(const int16_t *out, const stretch_t *s)
{
    int worst=0;
    for (int i=0; i<s->groups*16; i++) {
        int shift=i&1 ? 0 : 16, from=(int16_t)(s->volume>>shift), to=(int16_t)(s->to>>shift), by=(int16_t)(s->by>>shift);
        float v=from+by*(i/2)*.25f;
        if (by>0 ? v>to : v<to) v=to;
        int d=abs((int)(out[i]-full[i]*v/32767.f));
        if (d>worst) worst=d;
    }
    return worst;
}

int main(void)
{
    debug_init_isviewer();
    display_init(RESOLUTION_320x240,DEPTH_16_BPP,2,GAMMA_NONE,FILTERS_DISABLED);
    display_show(display_get());
    rspq_init();
    rdk=rspq_overlay_register(&rsp_mixer);
    game=rspq_overlay_register(&rsp_fdmix);
    void *state=rspq_overlay_get_state(&rsp_mixer);
    memset(state,0,384);
    data_cache_hit_writeback_invalidate(state,384);
    done=malloc_uncached(8);
    int v=0;
    for (int i=0; i<SAMPLES; i++) {
        v=v*7/8+(int)rnd(9000)-4500;
        wave[i]=v;
        doom[i]=rnd(256);
        bytes[i]=doom[i]^0x80;
    }
    for (int i=0; i<LOOP+32; i++) loop[i]=wave[1000+i%LOOP];
    data_cache_hit_writeback(wave,sizeof(wave));
    data_cache_hit_writeback(doom,sizeof(doom));
    data_cache_hit_writeback(bytes,sizeof(bytes));
    data_cache_hit_writeback(loop,sizeof(loop));

    int different=0, outside=0, moving=0, worst[2]={0};
    long sum[2]={0};
    for (int t=0; t<TESTS; t++) {
        stretch_t s={.groups=1+rnd(64)};
        s.first=rnd(65-s.groups);
        int kind=rnd(3), size=kind==2 ? 1 : 2;
        s.bits=size*8;
        s.step=(uint32_t)((rnd(4) ? .02f+rnd(3000)*.001f : .3f+rnd(700)*.001f)*4096)*size;
        if (kind==0) {
            s.theirs=s.ours=loop;
            s.len=s.loop=LOOP*2<<12;
            s.pos=rnd(s.len);
        } else {
            // A sound that ends at the end of the stretch or some time after.
            uint32_t bytes_needed=(s.step*s.groups*8>>12)+size;
            uint32_t length=(bytes_needed+size-1)/size+(rnd(3) ? 0 : rnd(200));
            int start=rnd(64);
            if (length*size>8800) continue;
            s.theirs=kind==1 ? (void *)(wave+start) : bytes+start;
            s.ours=kind==1 ? (void *)(wave+start) : doom+start;
            s.len=length*size<<12;
            if (rnd(2)) s.pos=rnd(4096*size), s.len+=size<<12;
        }
        // As loud as the game gets with its master volume.
        int l=rnd(19660), r=rnd(19660), l2=l, r2=r;
        if (rnd(2)) {
            int steps=1+rnd(s.groups*2);
            l2=l+(int)rnd(400*steps)-200*steps;l2=l2<0 ? 0 : l2>19660 ? 19660 : l2;
            r2=r+(int)rnd(400*steps)-200*steps;r2=r2<0 ? 0 : r2>19660 ? 19660 : r2;
            s.by=pair(slope(l2-l,steps),slope(r2-r,steps));
        }
        s.volume=pair(l,r);
        s.to=pair(l2,r2);
        run_rdk(&s,theirs);
        run_game(&s,ours);
        const int16_t *mine=ours+s.first*16;
        for (int i=0; i<1024; i++) {
            hash=(hash^(uint16_t)ours[i])*16777619u;
            if ((i<s.first*16 || i>=(s.first+s.groups)*16) && ours[i]) outside++;
        }
        if (s.volume==s.to) {
            for (int i=0; i<s.groups*16; i++) different+=mine[i]!=theirs[i];
        } else {
            stretch_t loud=s;
            loud.first=0;loud.volume=loud.to=pair(32767,32767);loud.by=0;
            run_game(&loud,full);
            int d[2]={off_line(theirs,&s),off_line(mine,&s)};
            for (int i=0; i<2; i++) sum[i]+=d[i], worst[i]=d[i]>worst[i] ? d[i] : worst[i];
            moving++;
        }
    }
    debugf("SOUND,%d tests,%d samples differ,%d outside,%d moving,"
           "off the line RDK %d.%02d (%d) game %d.%02d (%d),hash %08x\n",TESTS,different,outside,moving,
           (int)(sum[0]/moving),(int)(sum[0]*100/moving%100),worst[0],
           (int)(sum[1]/moving),(int)(sum[1]*100/moving%100),worst[1],(unsigned)hash);

    // RSP time for sixteen voices.
    for (int groups=8; groups<=64; groups*=2) {
        uint32_t time[2];
        for (int which=0; which<2; which++) {
            stretch_t s={.bits=16,.groups=groups,.step=5243,.len=LOOP*2<<12,.loop=LOOP*2<<12,.volume=pair(5000,5000),.to=pair(5000,5000),.theirs=loop,.ours=loop};
            for (int pass=0; pass<2; pass++) {
                uint32_t t=TICKS_READ();
                for (int i=0; i<16; i++) s.pos=i*8192, which ? run_game(&s,ours) : run_rdk(&s,theirs);
                time[which]=TICKS_SINCE(t);
            }
        }
        debugf("TIME,%d samples,RDK %d us,game %d us\n",groups*8,(int)(TIMER_MICROS(time[0])/16),(int)(TIMER_MICROS(time[1])/16));
    }
    debugf("END\n");
    while (1) {}
}
