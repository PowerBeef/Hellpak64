// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FDINPUT_H
#define FDINPUT_H
#include <stdint.h>

// Four N64 ports in one SI reply. Keep a private, bounded history of complete
// replies. The latest SDK stick and movement modifiers remain authoritative.
typedef struct {
    uint32_t timestamp;
    uint16_t buttons[4];
    uint8_t connected;
} fd_sample_t;
enum { FD_SAMPLES = 16 };
typedef struct {
    fd_sample_t slots[FD_SAMPLES],previous;
    uint32_t read,write,lost;
    uint16_t blocked[4];
} fd_history_t;

// All operations run in interrupt context or under a short interrupt guard.
static inline void fd_push(fd_history_t *h, fd_sample_t s) {
    if(h->write-h->read==FD_SAMPLES){
        h->previous=h->slots[h->read++ % FD_SAMPLES];
        h->lost++;
    }
    h->slots[h->write++ % FD_SAMPLES]=s;
}
static inline void fd_flush(fd_history_t *h) {
    if(h->read!=h->write)h->previous=h->slots[(h->write-1)%FD_SAMPLES];
    h->read=h->write;
    // A menu confirm must not be a use command on the following game tick.
    for(int i=0;i<4;i++)h->blocked[i]=h->previous.buttons[i]&0xa000u;
}
static inline fd_sample_t fd_drain(fd_history_t *h,uint32_t deadline,uint16_t edge[4]) {
    for(int i=0;i<4;i++)edge[i]=0;
    while(h->read!=h->write){
        const fd_sample_t *s=&h->slots[h->read%FD_SAMPLES];
        if((int32_t)(deadline-s->timestamp)<0)break;
        unsigned valid=s->connected & h->previous.connected;
        for(int i=0;i<4;i++){
            if(valid & (1u<<i)){
                h->blocked[i]&=s->buttons[i];
                edge[i]|=s->buttons[i] & ~h->previous.buttons[i];
            } else {
                // Disconnect cancels stale input. A reconnect establishes a baseline.
                edge[i]=0;
                h->blocked[i]=s->buttons[i]&0xa000u;
            }
        }
        h->previous=*s;
        h->read++;
    }
    fd_sample_t held=h->previous;
    for(int i=0;i<4;i++)held.buttons[i]&=~h->blocked[i];
    return held;
}
// Response of the stick, in turning units per game step.
static inline int fd_scale_axis(int n,int max){
    if(n<0)return -fd_scale_axis(-n,max);
    return n<11?0:n>=78?max:(n-10)*max/68;
}
// The stick is read about 60 times a second. Its turning speed holds from one
// reading to the next, and the sum over time is what the player has turned.
enum { FD_READINGS=8 };
typedef struct { int32_t rate; uint32_t since; } fd_reading_t;
typedef struct { int64_t sum; fd_reading_t last[FD_READINGS]; unsigned n; int valid; } fd_turning_t;
// Add what has been turned up to now.
static inline void fd_turn_advance(fd_turning_t *t,uint32_t now){
    const fd_reading_t r=t->last[t->n%FD_READINGS];
    t->sum+=(int64_t)r.rate*(int32_t)(now-r.since);
    t->last[++t->n%FD_READINGS]=(fd_reading_t){r.rate,now};
}
static inline void fd_turn_reset(fd_turning_t *t,uint32_t now){fd_turn_advance(t,now);t->sum=0;}
static inline void fd_turn_reading(fd_turning_t *t,uint32_t now,int valid,int rate){
    fd_turn_advance(t,now);
    if(!valid || !t->valid)t->sum=0;
    t->valid=valid;
    t->last[t->n%FD_READINGS].rate=rate;
}
// The sum as it was some time ago, taking back the newest readings.
static inline int64_t fd_turn_since(const fd_turning_t *t,uint32_t now,uint32_t age){
    const fd_reading_t *r=t->last+t->n%FD_READINGS;
    const uint32_t then=now-age;
    int64_t sum=t->sum+(int64_t)r->rate*(int32_t)(now-r->since);
    for(int i=0;i<FD_READINGS && (int32_t)(now-then)>0;i++){
        r=t->last+(t->n-i)%FD_READINGS;
        const uint32_t from=(int32_t)(r->since-then)>0?r->since:then;
        sum-=(int64_t)r->rate*(int32_t)(now-from);
        now=from;
    }
    return sum;
}
// The turn for the next game step. More than one step may be due, each with an
// equal share. What does not make a whole unit stays for the next one.
static inline int fd_turn_take(fd_turning_t *t,uint32_t now,int steps_left,int64_t step){
    fd_turn_advance(t,now);
    const int turn=t->sum/(steps_left*step);
    t->sum-=turn*step;
    return turn;
}
#ifndef FD_PAD_HOST
// What a player has turned since the last game step, as it was some ticks ago.
// The view shows it at once, and fd_input_turn hands the full amount to the
// next step. Both return 0 for controllers that the history does not cover.
int fd_input_turning(int pad,uint32_t age,int *turn);
int fd_input_turn(int pad,int steps_left,int *turn);
void fd_input_flush(void);
void fd_input_poll(uint32_t deadline,int count,joypad_buttons_t *edge,joypad_inputs_t *pad);
#endif
#endif
