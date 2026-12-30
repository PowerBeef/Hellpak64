// SPDX-License-Identifier: GPL-2.0-or-later
// See fdpace.h. A picture with a game step takes longer than one between two
// steps, so there is an estimate for each kind. When a picture will appear
// follows from the newest times. How late it may begin follows from the longest of
// the last 32 and two milliseconds to spare, since a refresh that is missed shows.
//
// Measured in live play with one player (tests/ranges/lag.py, console costs):
// 24 ms from the look at the pads to the screen, and a refresh without a new
// picture every seven seconds. With eight times and one millisecond it is 17 ms, but
// two such refreshes every second.
#include <rdk.h>
#include "fdpace.h"
enum { STEPS_PER_SECOND=35, KEPT=32, MOST_STEPS=5, TRIES=8 };
#define MARGIN (TICKS_PER_SECOND/500)
static volatile uint32_t refresh,period;
// Of the last pictures: from the start to the end of the RDP, and the part of it
// that takes the CPU. Of the newest two: that part, and the same from the start of
// drawing. What the RDP needs after it.
typedef struct { uint32_t whole[KEPT],cpu[KEPT],newest[2],drawing[2],rest; unsigned next; } times;
static volatile times kinds[2];
// The picture in the works, then the one that the RDP has: when it was begun, its
// drawing was started and the CPU was done, the refresh that it was drawn for, and
// the one that will show it. Time without a free buffer does not count.
typedef struct { uint32_t begun,started,given,moment,at; int kind,held; } picture;
static picture work,out;
static volatile int waiting;            // the RDP has one
static volatile uint32_t shown;         // when the newest finished picture appears
static uint32_t step_cost,latest,longest;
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
static uint32_t most(const volatile uint32_t *times)
{
    uint32_t m=0;
    for(int i=0;i<KEPT;i++)if(times[i]>m)m=times[i];
    return m;
}
// The newest time tells most about the next one. But where all pictures fit, one
// that takes much longer than the one before it is an exception.
static uint32_t expected(const volatile uint32_t time[2],int held)
{
    return held && time[1]<time[0]?time[1]:time[0];
}
static void keep(volatile uint32_t time[2],uint32_t newest)
{
    time[1]=time[0];time[0]=newest;
}
int fd_pace_next(int last,int hold)
{
    extern void I_IdleSound(void);
    // Begin late only while the CPU has time to spare in every refresh. If not,
    // that would make the pictures after this one late as well.
    hold=hold && most(kinds[0].cpu)+MARGIN<period && most(kinds[1].cpu)+MARGIN<period;
    const uint32_t now=TICKS_READ();
    uint32_t at=first_refresh(now),more=0;
    int steps=0;
    for(int i=0;i<TRIES;i++,at+=period){
        steps=(int)(game_time(at)>>8)-last;
        more=steps>1?((steps<MOST_STEPS?steps:MOST_STEPS)-1)*step_cost:0;
        const volatile times *const t=kinds+(steps>0);
        if(at-now>=expected(t->newest,hold)+t->rest+more)break;
    }
    if(hold){
        const uint32_t need=most(kinds[steps>0].whole)+more+MARGIN;
        while((int32_t)(at-need-TICKS_READ())>0)I_IdleSound();
    }
    work.begun=TICKS_READ();
    work.kind=steps>0;
    work.held=hold;
    return steps>0?last+steps:last;
}
void fd_pace_step(uint32_t ticks){step_cost=ticks;}
void fd_pace_start(void){work.started=TICKS_READ();}
int64_t fd_pace_clock(void)
{
    const uint32_t now=TICKS_READ();
    const volatile times *const t=kinds+work.kind;
    work.at=first_refresh(now+expected(t->drawing,work.held)+t->rest);
    latest=work.at-now;
    return game_time(work.at);
}
void fd_pace_view(void)
{
    // Follow the longest delay at once and shorter ones slowly.
    if(latest>longest || longest>TICKS_PER_SECOND/8)longest=latest;
    else longest-=(longest-latest)/64;
}
uint32_t fd_pace_delay(void)
{
    return longest-latest;
}
void fd_pace_blocked(uint32_t ticks){work.begun+=ticks;work.started+=ticks;}
void fd_pace_output(void)
{
    const uint32_t now=TICKS_READ();
    volatile times *const t=kinds+work.kind;
    out=work;
    out.given=now;
    out.moment=work.at;
    // A picture that loads a map tells nothing about the next ones.
    if(now-out.begun<TICKS_PER_SECOND/8){
        keep(t->newest,now-out.begun);
        keep(t->drawing,now-out.started);
    }
    // The picture before this one is finished, so it is known when that appears.
    out.at=after(shown,next_refresh(now+t->rest));
    waiting=1;
}
void fd_pace_done(void)
{
    const uint32_t now=TICKS_READ();
    volatile times *const t=kinds+out.kind;
    if(now-out.begun<TICKS_PER_SECOND/8){
        t->whole[t->next%KEPT]=now-out.begun;
        t->cpu[t->next++%KEPT]=out.given-out.begun;
        t->rest=now-out.given;
    }
    shown=after(shown,next_refresh(now));
    waiting=0;
#ifdef FD_LAG
    queue[queued%4].begun=out.begun;
    queue[queued%4].at=out.moment;
    queued++;
#endif
}
