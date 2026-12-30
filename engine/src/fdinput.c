// SPDX-License-Identifier: GPL-2.0-or-later
#include <rdk.h>
#include "fdinput.h"
#include "fdsettings.h"

// Observe the SDK's existing four-port reads. No extra SI requests, no SDK
// state changes and no polling from interrupts. Different command layouts,
// including iQue, keep the regular SDK snapshot path.
static fd_history_t history;
static joybus_callback_t volatile forward;
static unsigned char offset[4];
unsigned fd_pad_short[4],fd_pad_actions[4];

static fd_turning_t turning[4];
static int64_t step_ticks(void){return TICKS_PER_SECOND/35;}
static void turn_reading(int i,uint32_t now,int valid,joypad_buttons_t b,int x){
    if(b.d_left||b.d_right)x=b.d_left?-65:65;
    const int fast=fd_settings.autorun != !!b.r;
    fd_turn_reading(turning+i,now,valid,b.b||!valid?0:-fd_scale_axis(x,fast?1170:795));
}
int fd_input_turning(int pad,uint32_t age,int *turn){
    disable_interrupts();
    const int valid=turning[pad].valid;
    *turn=fd_turn_since(turning+pad,TICKS_READ(),age)/step_ticks();
    enable_interrupts();
#ifdef FD_LIVE
    return 0;                           // the bot has no stick
#endif
    return valid;
}
int fd_input_turn(int pad,int steps_left,int *turn){
    disable_interrupts();
    const int valid=turning[pad].valid;
    *turn=fd_turn_take(turning+pad,TICKS_READ(),steps_left,step_ticks());
    enable_interrupts();
    return valid;
}

static void observe(uint64_t *out,void *ctx) {
    const unsigned char *p=(const unsigned char *)out;
    fd_sample_t s={.timestamp=TICKS_READ()};
    for(int i=0;i<4;i++){
        unsigned k=offset[i];
        const int valid=k!=255 && !(p[k+1]&0xc0);
        joypad_buttons_t b={.raw=valid?(p[k+3]<<8)|(p[k+4]&0x3f):0};
        turn_reading(i,s.timestamp,valid,b,valid?(int8_t)p[k+5]:0);
        if(!valid)continue;
        s.buttons[i]=b.raw;
        s.connected|=1u<<i;
    }
    fd_push(&history,s);
    joybus_callback_t cb=forward;
    forward=NULL;
    cb(out,ctx);
}
static int layout(const unsigned char *p,unsigned char *positions){
    unsigned k=0;
    for(int i=0;i<4;i++){
        positions[i]=255;
        if(!p[k])k++;
        else if(p[k]==1 && p[k+1]==4 && p[k+2]==1){positions[i]=k;k+=7;}
        else if(p[k]==3 && p[k+1]==8 && p[k+2]==0x40)k+=13;
        else return 0;
    }
    return p[k]==0xfe;
}
void __real_joybus_exec_async(const void *,joybus_callback_t,void *);
void __wrap_joybus_exec_async(const void *input,joybus_callback_t callback,void *ctx) {
    // joypad_read_pending serializes all SDK controller reads. Origin and
    // accessory commands keep their own callbacks and cannot change offsets.
    unsigned char positions[4];
    if(callback && !ctx && !forward && layout(input,positions)){
        for(int i=0;i<4;i++)offset[i]=positions[i];
        forward=callback;
        callback=observe;
    }
    __real_joybus_exec_async(input,callback,ctx);
}

void fd_input_flush(void) {
    disable_interrupts();
    fd_flush(&history);
    for(int i=0;i<4;i++)fd_turn_reset(turning+i,TICKS_READ());
    enable_interrupts();
}
void fd_input_poll(uint32_t deadline,int count,joypad_buttons_t *edge,joypad_inputs_t *pad){
    uint16_t pressed[4];
    joypad_poll();
    disable_interrupts();
    fd_sample_t sample=fd_drain(&history,deadline,pressed);
    enable_interrupts();
    for(int i=0;i<count;i++){
        pad[i]=joypad_get_inputs(i);
        if((sample.connected & (1u<<i)) && joypad_get_style(i)==JOYPAD_STYLE_N64) {
            edge[i].raw=pressed[i];
            // A tap that ended before this tick still issues one command.
            // Rebuild only A and Z held state on catch-up tics. All movement
            // axes, strafing and run controls still use the latest snapshot.
            unsigned buttons=sample.buttons[i]|pressed[i];
            pad[i].btn.raw=(pad[i].btn.raw & ~0xa000u) | (buttons & 0xa000u);
            if(pressed[i] & 0xb02cu)fd_pad_actions[i]++;
            if(pressed[i] & ~sample.buttons[i] & 0xb02cu)fd_pad_short[i]++;
        } else {
            edge[i]=joypad_get_buttons_pressed(i);
        }
    }
}
