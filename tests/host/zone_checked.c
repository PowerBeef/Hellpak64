// Z_* on top of malloc, so that AddressSanitizer sees every block. Purgable
// blocks leave at random times, and all of them now and then.
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "z_zone.h"
#include "i_system.h"
typedef struct node { struct node *prev,*next; } node;
static node all={&all,&all};
typedef struct { node n; int bytes; void *pad; memblock_t m; } block;
extern int fd_view_release(void);
static unsigned seed=1;unsigned long z_live;int z_blocks,z_purged;long z_static,z_max;
int z_purge=7;   // one in this many allocations throws out what it can
static unsigned rnd(void){seed^=seed<<13;seed^=seed>>17;return seed^=seed<<5;}
void Z_Init(void){while(all.next!=&all){block *b=(block*)all.next;all.next=b->n.next;free(b);}all.prev=all.next=&all;z_live=0;}
void Z_Free(void *p){
    block *b=(block*)((char*)p-sizeof(block));
    if(b->m.id!=0x1d4a11)I_Error("Z_Free: no id");
    if(b->m.user>(void**)0x100)*b->m.user=0;
    b->m.id=0;b->n.prev->next=b->n.next;b->n.next->prev=b->n.prev;z_live-=b->bytes;z_blocks--;
    free(b);
}
static void purge(int one){for(node *n=all.next;n!=&all;){block *b=(block*)n;n=n->next;if(b->m.tag>=PU_PURGELEVEL && rnd()%one==0){Z_Free(b+1);z_purged++;}}}
void *Z_Malloc(int size,int tag,void *user){
    if(z_purge && rnd()%z_purge==0){if(rnd()%64==0)fd_view_release();purge(rnd()%16==0?1:4);}
    block *b=malloc(sizeof(block)+size);
    memset(b+1,0xd5,size);
    b->bytes=size;b->m.id=0x1d4a11;b->m.tag=tag;b->m.size=size;
    if(user){b->m.user=user;*(void**)user=b+1;}else{if(tag>=PU_PURGELEVEL)I_Error("Z_Malloc: owner");b->m.user=(void*)2;}
    b->n.next=all.next;b->n.prev=&all;all.next->prev=&b->n;all.next=&b->n;z_live+=size;z_blocks++;
    long s=0;if(tag<PU_PURGELEVEL){z_static=0;}
    return b+1;
}
void Z_FreeTags(int lo,int hi){for(node *n=all.next;n!=&all;){block *b=(block*)n;n=n->next;if(b->m.tag>=lo && b->m.tag<=hi)Z_Free(b+1);}}
void Z_ChangeTag2(void *p,int tag){block *b=(block*)((char*)p-sizeof(block));if(b->m.id!=0x1d4a11)I_Error("Z_ChangeTag: no id");if(tag>=PU_PURGELEVEL && b->m.user<(void**)0x100)I_Error("Z_ChangeTag: owner");b->m.tag=tag;}
void Z_CheckHeap(void){}int Z_FreeMemory(void){return 1<<20;}void Z_DumpHeap(int a,int b){}void Z_FileDumpHeap(FILE*f){}
long z_kept(void){long s=0;for(node *n=all.next;n!=&all;n=n->next){block *b=(block*)n;if(b->m.tag<PU_PURGELEVEL)s+=b->bytes+24;}return s;}
