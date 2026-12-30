// SPDX-License-Identifier: GPL-2.0-or-later
// Memory for monsters, items, missiles and effects.
//
// Doom frees a thing one step after its removal, while monsters, players and
// their status faces can still point to it. Here every thing keeps its place
// until nothing points to it anymore. Whoever still looks at a removed thing
// sees it as it was, which is what Doom's code counts on.
//
// Things lie on cache lines, 32 to a block, with what every game step reads
// in their first three lines. See mobj_t.
#include "doomdef.h"
#include "doomstat.h"
#include "p_local.h"
#include "z_zone.h"
#include "fdthings.h"
#ifdef FD_ASAN
#include <sanitizer/asan_interface.h>
#define HIDE(m) ASAN_POISON_MEMORY_REGION(m,sizeof(mobj_t))
#define SHOW(m) ASAN_UNPOISON_MEMORY_REGION(m,sizeof(mobj_t))
#else
#define HIDE(m) ((void)0)
#define SHOW(m) ((void)0)
#endif
enum { BLOCK=32, WAITING=32 };
_Static_assert(__builtin_offsetof(mobj_t,snext)==48,"a step reads three cache lines, drawing one more");
_Static_assert(__builtin_offsetof(mobj_t,x)==__builtin_offsetof(degenmobj_t,x),"sectors make sounds like things");
static mobj_t *unused,*removed;        // linked by snext
static int count;                    // removed
static int limit;                    // look at them again when there are as many
unsigned fd_things_blocks,fd_things_kept;
extern mobj_t *bodyque[];
extern int bodyqueslot;
enum { BODIES=32 };                  // see g_game.c

void fd_things_reset(void)
{
    // Called with the memory of the last level already gone.
    unused=removed=NULL;
    count=limit=fd_things_blocks=fd_things_kept=0;
    for(int i=0;i<MAXPLAYERS;i++)players[i].attacker=NULL;
}
static inline void give(mobj_t *m){m->snext=unused;unused=m;HIDE(m);}
// A removed thing stays, and so does whatever it points to.
static void keep(mobj_t *m)
{
    while(m && m->tics==FD_REMOVED && !m->kept){
        m->kept=1;
        keep(m->tracer);
        m=m->target;
    }
}
static void __attribute__((noinline)) sweep(void)
{
    int players_wait=0;
    for(mobj_t *m=removed;m;m=m->snext){m->kept=0;players_wait|=m->type==MT_PLAYER;}
    for(const thinker_t *t=thinkercap.next;t!=&thinkercap;t=t->next){
        const mobj_t *m=(const mobj_t*)t;
        if(t->function.acp1==(actionf_p1)P_MobjThinker ||
           (t->function.acv==(actionf_v)-1 && m->tics==FD_REMOVED)){keep(m->target);keep(m->tracer);}
    }
    for(int i=0;i<MAXPLAYERS;i++)if(playeringame[i]){keep(players[i].attacker);keep(players[i].mo);}
    for(int i=0;i<BODIES && i<bodyqueslot;i++)keep(bodyque[i]);
    // Only players make noise.
    if(players_wait)for(int i=0;i<numsectors;i++)keep(sectors[i].soundtarget);
    mobj_t *next=removed;
    removed=NULL;count=0;
    while(next){
        mobj_t *const m=next;
        next=m->snext;
        if(m->kept){m->snext=removed;removed=m;count++;}
        else give(m);
    }
    fd_things_kept=count;
}
mobj_t *fd_thing_new(void)
{
    if(!unused && count>=WAITING && count>=limit){
        sweep();
        // Look again when as many others wait.
        limit=2*count;
    }
    if(!unused){
        mobj_t *m=Z_Malloc(BLOCK*sizeof(mobj_t),PU_LEVEL,NULL);
        for(int i=BLOCK-1;i>=0;i--)give(m+i);
        fd_things_blocks++;
        limit=0;
    }
    mobj_t *const m=unused;
    SHOW(m);
    unused=m->snext;
    return m;
}
void fd_thinker_free(thinker_t *t)
{
    mobj_t *const m=(mobj_t*)t;
    if(m->tics!=FD_REMOVED){Z_Free(t);return;}
    // Nothing ever points to a missile, a puff or blood.
    if(m->type==MT_PUFF || m->type==MT_BLOOD || mobjinfo[m->type].flags&MF_MISSILE){give(m);return;}
    m->snext=removed;removed=m;count++;
}
