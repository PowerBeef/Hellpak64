// SPDX-License-Identifier: GPL-2.0-or-later
// See fdpace.h. When a picture will appear follows from the newest times. How late
// it may begin follows from what the next six pictures will need: the newest
// drawing time with the largest jump of late, the game steps that fall on them, and
// two and a half milliseconds to spare, since a refresh that is missed shows. So one
// picture after the other keeps its refresh, also when some take longer than one.
//
// Up to 0.19 a picture had to fit into the longest of the last 32, and every
// picture began at once for as long as one of them took almost a whole refresh.
// That was the case most of the time in a fight. See research/Release-020.md.
#include <rdk.h>
#include "fdpace.h"
enum { STEPS_PER_SECOND=35, MOST_STEPS=5, TRIES=8, AHEAD=6, DRAWN=9, STEPPED=16, FINISHED=8 };
#define MARGIN (TICKS_PER_SECOND/400)
static volatile uint32_t refresh,period;
// The newest times, the last one first: the CPU's part of drawing, one game step
// with everything around it, and what the RDP needs after the CPU.
static uint32_t drawing[DRAWN],stepping[STEPPED];
static volatile uint32_t finishing[FINISHED];
// The picture in the works, then the one that the RDP has: when it was begun, its
// drawing was started and the CPU was done, the refresh that it was drawn for, and
// the one that will show it. Time without a free buffer does not count.
typedef struct { uint32_t begun,started,given,moment,at; int steps,held; } picture;
static picture work,out;
static volatile int waiting;            // the RDP has one
static volatile uint32_t shown;         // when the newest finished picture appears
static uint32_t latest,longest;
#ifdef FD_LIVE
// For tests/fights: of each picture the times above, when the RDP was done, the refresh
// before that, and whether it waited, its steps and its panes
unsigned (*fd_pace_log)[8],fd_pace_logged,fd_pace_room;
static int log_panes;
extern int fd_fresh_panes;
#endif
#ifdef FD_LAG
// For tests/ranges/lag.py: from the look at the pads to the refresh that shows
// the picture, and how many appear at another refresh than they were drawn for
unsigned fd_lag_sum,fd_lag_count,fd_lag_most,fd_lag_missed;
static struct { uint32_t begun,at; } queue[4];
static volatile unsigned queued;
static void appeared(void)
{
    if(fd_lag_count==queued)return;
    const uint32_t lag=refresh-queue[fd_lag_count%4].begun,off=refresh-queue[fd_lag_count%4].at+period/2;
    fd_lag_count++;
    fd_lag_sum+=lag/64;
    if(lag>fd_lag_most)fd_lag_most=lag;
    if(off>period)fd_lag_missed++;
}
#endif

static void on_refresh(void)
{
    const uint32_t now=TICKS_READ();
    // Skip the gap after a change of the video mode.
    if(now-refresh<TICKS_PER_SECOND/20)period=now-refresh;
    refresh=now;
#ifdef FD_LAG
    appeared();
#endif
}
void fd_pace_init(void)
{
    period=TICKS_PER_SECOND/60;
    refresh=shown=TICKS_READ();
    register_VI_handler(on_refresh);
}
static uint32_t next_refresh(uint32_t t)
{
    disable_interrupts();
    const uint32_t last=refresh,each=period;
    enable_interrupts();
    const int32_t past=t-last;
    return last+(past<=0?0:(past+each-1)/each*each);
}
// Pictures appear one after the other, each at a refresh of its own.
static uint32_t after(uint32_t before,uint32_t at)
{
    return before+period/2-at<TICKS_PER_SECOND?before+period:at;
}
static uint32_t first_refresh(uint32_t ready)
{
    disable_interrupts();
    const uint32_t before=waiting?out.at:shown;
    enable_interrupts();
    return after(before,next_refresh(ready));
}
static int64_t game_time(uint32_t at)
{
    const uint64_t clock=get_ticks();
    return (int64_t)((clock+(int32_t)(at-(uint32_t)clock))*(STEPS_PER_SECOND*256)/TICKS_PER_SECOND);
}
static uint32_t most(const volatile uint32_t *times,int n)
{
    uint32_t m=0;
    for(int i=0;i<n;i++)if(times[i]>m)m=times[i];
    return m;
}
static void keep(volatile uint32_t *times,int n,uint32_t newest)
{
    // A picture that loads a map tells nothing about the next ones.
    if(newest>=TICKS_PER_SECOND/8)return;
    while(--n)times[n]=times[n-1];
    times[0]=newest;
}
// The newest time tells most about the next one. But where all pictures fit, one
// that takes much longer than the one before it is an exception.
static uint32_t expected(int held)
{
    return held && drawing[1]<drawing[0]?drawing[1]:drawing[0];
}
// Drawing seldom takes longer than this: the newest time with the largest jump
// from one to the next, but no more than the longest one.
static uint32_t careful(void)
{
    int jump=0;
    for(int i=1;i<DRAWN;i++){
        const int more=(int)(drawing[i-1]-drawing[i]);
        if(more>jump)jump=more;
    }
    const uint32_t sum=drawing[0]+jump,longest=most(drawing,DRAWN-1);
    return sum<longest?sum:longest;
}
uint32_t fd_pace_drawn(int pictures)
{
    uint32_t sum=0;
    for(int i=0;i<pictures;i++)sum+=drawing[i];
    return sum;
}
static int steps_until(uint32_t at,int last)
{
    const int steps=(int)(game_time(at)>>8)-last;
    return steps<0?0:steps>MOST_STEPS?MOST_STEPS:steps;
}
// How long the next picture can wait if it shall appear at a given time and the
// ones after it at the refreshes that follow. Negative if that is too much.
static int spare(uint32_t now,uint32_t at,int last)
{
    const uint32_t draw=careful(),step=most(stepping,STEPPED),rest=most(finishing,FINISHED)+MARGIN;
    int least=TICKS_PER_SECOND,need=rest;
    for(int i=0;i<AHEAD;i++,at+=period){
        const int steps=steps_until(at,last);
        last+=steps;
        need+=draw+steps*step;
        const int left=(int)(at-now)-need;
        if(left<least)least=left;
    }
    return least;
}
int fd_pace_next(int last,int hold)
{
    extern void I_IdleSound(void);
    const uint32_t now=TICKS_READ();
    uint32_t at=first_refresh(now);
    int steps=0;
    for(int i=0;i<TRIES;i++,at+=period){
        steps=(int)(game_time(at)>>8)-last;
        const int due=steps<0?0:steps<MOST_STEPS?steps:MOST_STEPS;
        if(at-now>=expected(work.held)+finishing[0]+due*stepping[0])break;
    }
    work.held=0;
    if(hold){
        const int wait=spare(now,at,last);
        work.held=wait>=0;
        while((int)(TICKS_READ()-now)<wait)I_IdleSound();
    }
    work.begun=TICKS_READ();
    work.steps=steps>0?steps:0;
    return last+work.steps;
}
void fd_pace_start(void)
{
    work.started=TICKS_READ();
    if(work.steps)keep(stepping,STEPPED,(work.started-work.begun)/(work.steps<MOST_STEPS?work.steps:MOST_STEPS));
}
int64_t fd_pace_clock(void)
{
    const uint32_t now=TICKS_READ();
    work.at=first_refresh(now+expected(work.held)+finishing[0]);
    latest=work.at-now;
    return game_time(work.at);
}
void fd_pace_view(void)
{
    // Follow the longest delay at once and shorter ones slowly.
    if(latest>longest || longest>TICKS_PER_SECOND/8)longest=latest;
    else longest-=(longest-latest)/32;
}
uint32_t fd_pace_delay(void)
{
    return longest-latest;
}
void fd_pace_blocked(uint32_t ticks){work.begun+=ticks;work.started+=ticks;}
void fd_pace_output(void)
{
    const uint32_t now=TICKS_READ();
#ifdef FD_LIVE
    log_panes=fd_fresh_panes;
#endif
    out=work;
    out.given=now;
    out.moment=work.at;
    keep(drawing,DRAWN,now-out.started);
    // The picture before this one is finished, so it is known when that appears.
    out.at=after(shown,next_refresh(now+finishing[0]));
    waiting=1;
}
void fd_pace_done(void)
{
    const uint32_t now=TICKS_READ();
    keep(finishing,FINISHED,now-out.given);
    shown=after(shown,next_refresh(now));
    waiting=0;
#ifdef FD_LIVE
    if(fd_pace_logged<fd_pace_room){
        unsigned *const l=fd_pace_log[fd_pace_logged++];
        l[0]=out.begun;l[1]=out.started;l[2]=out.given;l[3]=now;l[4]=out.moment;l[5]=refresh;
        l[6]=out.held|out.steps<<1|log_panes<<8;
    }
#endif
#ifdef FD_LAG
    queue[queued%4].begun=out.begun;
    queue[queued%4].at=out.moment;
    queued++;
#endif
}
