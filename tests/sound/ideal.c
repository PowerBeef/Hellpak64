// SPDX-License-Identifier: GPL-2.0-or-later
// The mixer as it would be if time cost nothing: one sample at a time, every
// level from its formula, all in double precision. Only the times at which
// something may happen are shared with src/fdmix.c.
#include <string.h>
#include "rdk.h"
#include <mixer.h>
#include "fdmix.h"

typedef struct { double from,to;int64_t start;int length;bool exponential; } ramp_t;
typedef struct { const waveform_t *w;double pos,step;bool loop;ramp_t l,r,g;int priority;int64_t born; } voice_t;
static voice_t voices[32];
static int64_t now;
static double volume;
static MixerEvent hard;static void *hard_with;static int64_t hard_time;static bool hard_on;
static MixerSoftEvent soft;static void *soft_with;

float mixer_ramp_linear(float a,float b,float u){return a+(b-a)*u;}
float mixer_ramp_exp(float a,float b,float u){return a<=0?b*u:b<=0?a*exp(-9.226*u):a*pow(b/a,u);}
static double value(const ramp_t *r,double t)
{
    double d=t-r->start;
    if(!r->length||d>=r->length)return r->to;
    if(d<0)d=0;
    d/=r->length;
    if(!r->exponential||r->from<=0)return r->from+(r->to-r->from)*d;
    return r->to<=0?r->from*exp(-9.226*d):r->from*pow(r->to/r->from,d);
}
static void set(ramp_t *r,double to,int length,bool e,int ago)
{
    if(r->to==to&&!r->length)return;
    double from=value(r,now-ago);
    *r=(ramp_t){from,to,now-ago,from==to?0:length,e};
}
void mixer_ch_set_vol_ramp(int c,float l,float r,int n){set(&voices[c].l,l,n,false,0);set(&voices[c].r,r,n,false,0);}
void mixer_ch_set_vol_pan(int c,float v,float p){mixer_ch_set_vol_ramp(c,v*(1.f-p),v*p,128);}
void mixer_ch_set_gain(int c,float g){set(&voices[c].g,g,0,false,0);}
void mixer_ch_set_gain_ramp(int c,float g,int n,mixer_ramp_fn_t f,int ago){set(&voices[c].g,g,n,f==mixer_ramp_exp,ago);}
// The steps of the console's fixed point, or the two would drift apart in time.
void mixer_ch_set_freq(int c,float f){voices[c].step=floor((float)(f/22050)*4096.f)/4096.;}
void mixer_ch_set_freq_ramp(int c,float f,int n,mixer_ramp_fn_t g,int a){(void)n;(void)g;(void)a;mixer_ch_set_freq(c,f);}
void mixer_ch_set_priority(int c,int p){voices[c].priority=p;}
void mixer_ch_play(int c,waveform_t *w)
{
    voice_t *v=voices+c;
    assertf(w->mem,"%s is not loaded",w->name);
    v->w=w;v->pos=0;v->loop=w->loop_len;v->born=now;v->priority=MIXER_PRIORITY_MAX;
    mixer_ch_set_freq(c,w->frequency);
}
void mixer_ch_set_loop(int c,bool on){voices[c].loop=on;}
void mixer_ch_stop(int c){voice_t *v=voices+c;v->w=NULL;v->l.length=v->r.length=v->g.length=0;v->g.to=1;v->priority=MIXER_PRIORITY_MIN;}
bool mixer_ch_playing(int c){return voices[c].w;}
int mixer_ch_alloc(int first,int n,int count,bool stereo,int priority,waveform_t *w,int *out)
{
    (void)stereo;(void)w;assertf(count==1,"one note, one voice");
    int best=-1;
    for(int c=first;c<first+n;c++)if(!voices[c].w){out[0]=c;return 1;}
    int bl=0;
    for(int c=first;c<first+n;c++){
        voice_t *v=voices+c;if(v->priority>priority)continue;
        double l=value(&v->l,now),r=value(&v->r,now);int loud=(float)(l>r?l:r)*32767.f;
        voice_t *b=voices+best;
        if(best<0||v->priority<b->priority||(v->priority==b->priority&&(loud<bl||(loud==bl&&v->born<b->born))))best=c,bl=loud;
    }
    out[0]=best;return best>=0;
}
void mixer_add_event(int64_t d,MixerEvent f,void *w){hard=f;hard_with=w;hard_time=now+d;hard_on=true;}
void mixer_remove_event(MixerEvent f,void *w){(void)f;(void)w;hard_on=false;}
void mixer_add_soft_event(MixerSoftEvent f,void *w){soft=f;soft_with=w;}
void mixer_remove_soft_event(MixerSoftEvent f,void *w){(void)f;(void)w;soft=NULL;}
void fdmix_again(int64_t n){(void)n;}
void fdmix_wait(unsigned b){(void)b;}
static double at(const voice_t *v,int64_t i)
{
    const waveform_t *w=v->w;
    if(v->loop)while(i>=w->len)i-=w->loop_len;
    // Past the end the console finds what lies there: padding or silence.
    if(w->bits==8)return (((uint8_t*)w->mem)[i]-128)*256.;
    return ((int16_t*)w->mem)[i];
}
void mixer_try_play(void)
{
    short *out=audio_write_begin();
    for(int t=0;t<512;t+=8){
        while(hard_on&&hard_time<=now){int n=hard(hard_with);if(n)hard_time+=n;else hard_on=false;if(soft)soft(soft_with,0);}
        double sum[8][2]={0};
        for(int c=0;c<20;c++){
            voice_t *v=voices+c;
            for(int i=0;i<8&&v->w;i++){
                double g=value(&v->g,now+i)*volume*32767/32768,l=value(&v->l,now+i)*g,r=value(&v->r,now+i)*g;
                int64_t k=v->pos;double x=v->pos-k,a=at(v,k),b=at(v,k+1),d=at(v,k+2),e=at(v,k+3);
                double y=b+x*(d-a)/2+x*x*(a-2.5*b+2*d-.5*e)+x*x*x*(-.5*a+1.5*b-1.5*d+.5*e);
                sum[i][0]+=y*l;sum[i][1]+=y*r;
                v->pos+=v->step;
                if(v->pos>=v->w->len){if(v->loop)while(v->pos>=v->w->len)v->pos-=v->w->loop_len;else v->w=NULL;}
            }
        }
        for(int i=0;i<8;i++)for(int s=0;s<2;s++){double y=rint(sum[i][s]);out[(t+i)*2+s]=y>32767?32767:y<-32768?-32768:y;}
        now+=8;
        if(soft)soft(soft_with,8);
    }
    audio_write_end();
}
void mixer_set_vol(float v){volume=v;}
void mixer_init(int n){(void)n;for(int i=0;i<32;i++)voices[i].l.to=voices[i].r.to=voices[i].g.to=1;}
