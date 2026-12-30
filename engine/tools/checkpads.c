// SPDX-License-Identifier: GPL-2.0-or-later
// cc -std=c11 -Wall -Wextra -Werror -O2 tools/checkpads.c -o /tmp/checkpads && /tmp/checkpads
#define FD_PAD_HOST
#include "../src/fdinput.h"
#include <stdio.h>
#include <assert.h>

static fd_sample_t frame(uint32_t t, unsigned ports, uint16_t keys) {
    fd_sample_t s={.timestamp=t,.connected=ports};
    for(int i=0;i<4;i++)s.buttons[i]=(ports>>i & 1u)?keys:0;
    return s;
}
int main(void) {
    uint16_t edge[4];
    const uint16_t buttons[]={0x8000,0x2000,0x1000,0x20,0x08,0x04};
    unsigned tests=0;
    for(int pad=0;pad<4;pad++)for(unsigned b=0;b<sizeof buttons/sizeof buttons[0];b++){
        for(int width=1;width<=3;width++) for(int phase=0;phase<12;phase++){
            fd_history_t h={0};
            uint32_t t=UINT32_MAX-20;
            fd_push(&h,frame(t,15,0));
            fd_flush(&h);
            // Queue completed samples in advance, at the 60:35 cadence, then
            // simulate a delayed group of game ticks spanning CP0 count wrap.
            for(int v=0;v<10;v++){
                fd_sample_t s=frame(t+phase+v*7,15,0);
                if(v>=2 && v<2+width)s.buttons[pad]=buttons[b];
                fd_push(&h,s);
            }
            int n=0;
            for(int k=0;k<=7;k++){
                fd_drain(&h,t+12*k,edge);
                for(int i=0;i<4;i++){
                    assert(!edge[i] || (i==pad && edge[i]==buttons[b]));
                    n+=!!edge[i];
                }
            }
            assert(n==1);
            tests++;
        }
    }
    fd_history_t h={0};
    // No menu confirm lobbed into gameplay. Release arms a genuine new press.
    fd_push(&h,frame(1,15,0xa000));
    fd_flush(&h);
    fd_push(&h,frame(2,15,0xa000));
    assert(fd_drain(&h,2,edge).buttons[3]==0 && !edge[3]);
    fd_push(&h,frame(3,15,0));
    fd_push(&h,frame(4,15,0x2000));
    assert(fd_drain(&h,4,edge).buttons[3]==0x2000 && edge[3]==0x2000);
    for(int i=5;i<55;i++){
        fd_push(&h,frame(i,15,0x2000));
        assert(fd_drain(&h,i,edge).buttons[3]==0x2000 && !edge[3]);
    }
    // Loss of a pad cancels its edges. Replug with a held key needs release.
    fd_push(&h,frame(55,15,0x8000));
    fd_push(&h,frame(56,7,0));
    fd_push(&h,frame(57,15,0x8000));
    fd_sample_t s=fd_drain(&h,57,edge);
    assert(!s.buttons[3] && !edge[3] && s.buttons[2]==0x8000 && edge[2]==0x8000);
    // Fill and wrap both sequence counters. Discard oldest on overflow.
    h.read=h.write=UINT32_MAX-5;
    for(int i=58;i<98;i++)fd_push(&h,frame(i,15,i==96?0x20:0));
    assert(h.lost==24);
    fd_drain(&h,97,edge);
    assert(edge[3]==0x20 && h.read==h.write);
    fd_drain(&h,98,edge);
    assert(!edge[3]);
    // Turning. Whatever the timing of readings, steps and pictures, nothing is
    // lost and every picture shows the turn of its own moment.
    enum { STEP=1339285, READING=782000 };
    unsigned seed=7,pictures=0;
#define RND(n) ((seed=seed*1664525u+1013904223u)>>8)%(n)
    for(int run=0;run<200;run++){
        fd_turning_t t={0};
        uint32_t now=run&1?UINT32_MAX-5000000:RND(1000000);
        static int64_t total[4096];static uint32_t at[4096];static int rate[4096];int n=0;
        int64_t sum=0,taken=0;
        fd_turn_reading(&t,now,1,0);fd_turn_reading(&t,now,1,0);
        at[0]=now;total[0]=0;rate[0]=0;n=1;
        for(int k=0;k<1000;k++){
            const uint32_t d=RND(READING);
            sum+=(int64_t)rate[n-1]*(int32_t)d;now+=d;
            switch(RND(4)){
                case 0:rate[n]=RND(3)?(int)(RND(2341))-1170:0;at[n]=now;total[n]=sum;n++;
                    fd_turn_reading(&t,now,1,rate[n-1]);break;
                case 1:for(int m=1+RND(3);m;m--){
                    const int turn=fd_turn_take(&t,now,m,STEP);taken+=(int64_t)turn*STEP;
                    assert(turn>-32768 && turn<32768);
                }break;
                default:{
                    // As far back as three refreshes, within the readings kept.
                    uint32_t age=RND(3*READING);
                    const uint32_t oldest=t.last[(t.n+1)%FD_READINGS].since;
                    if(t.n<FD_READINGS || (int32_t)(now-age-oldest)<0)age=0;
                    int j=n-1;while(j && (int32_t)(now-age-at[j])<0)j--;
                    const int64_t then=total[j]+(int64_t)rate[j]*(int32_t)(now-age-at[j]);
                    assert(fd_turn_since(&t,now,age)==then-taken);pictures++;
                }
            }
            assert(t.sum+(int64_t)t.last[t.n%FD_READINGS].rate*(int32_t)(now-t.last[t.n%FD_READINGS].since)==sum-taken);
        }
    }
    printf("%u turning pictures. ",pictures);
    printf("%u tap cases, 50 held ticks, context reset, reconnect, overflow and wrap passed. Ring %zu bytes.\n",tests,sizeof(h));
    return 0;
}
