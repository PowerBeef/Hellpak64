// SPDX-License-Identifier: GPL-2.0-or-later
// Included by fdwall.c with -DFD_CHECK_WALLS. Lets the RSP write the commands for
// each group of records into memory first, and compares every word with what the C
// version makes of them. Slow. Never part of a delivered image.
#include "fdwall_model.inc"
enum { CHECK_WORDS=40960 };
static uint32_t check_rsp[CHECK_WORDS] __attribute__((aligned(16))),check_c[CHECK_WORDS];
static unsigned check_records,check_words,check_wrong,check_groups,check_most;
static void check_group(const uint32_t *p,int bytes)
{
    data_cache_hit_writeback_invalidate(check_rsp,sizeof check_rsp);
    rspq_write(overlay,CMD_COPY,0,PhysicalAddr(check_rsp));
    rspq_write(overlay,CMD_WALLS,(fd_line.pair?0:1<<17)|1<<16|bytes,PhysicalAddr(p),view_x<<16|view_y,centery);
    rspq_write(overlay,CMD_COPY,0,0);
    rspq_wait();
    static wall_state state;
    state.page=state.light=-1;
    const wall_place o={PhysicalAddr(data),PhysicalAddr(lut),view_x,view_y,centery,fd_line.pair?~1:~0};
    uint32_t *to=check_c;
    const uint32_t *at=p,*const end=at+bytes/4;
    while(at<end){
        const uint32_t *const r=at;
        uint32_t *const from=to;
        to=wall_model(&at,&state,&o,to);
        check_records++;
        for(int i=from-check_c;i<to-check_c;i++){
            check_words++;
            if(check_rsp[i]==check_c[i])continue;
            if(check_wrong++<12){
                debugf("WALL word %d of a record that begins at %d: %08lx instead of %08lx\n",i,(int)(from-check_c),check_rsp[i],check_c[i]);
                for(int k=0;k<at-r;k++)debugf("%08lx%c",r[k],k%8==7?'\n':' ');
                for(int k=0;k<8;k++)debugf("%08x ",state.parts.whole[0][k]);
                for(int k=from-check_c;k<to-check_c;k++)debugf("%08lx %08lx%s",check_rsp[k],check_c[k],check_rsp[k]==check_c[k]?" | ":" # ");
                debugf("\n");
            }
            break;
        }
    }
    if(to-check_c>check_most)check_most=to-check_c;
    if(check_most>CHECK_WORDS)debugf("WALLS wrong: a group needs %u words\n",check_most);
    if(!(++check_groups%1000))debugf("WALLS %u records, %u words, %u wrong, most %u\n",check_records,check_words,check_wrong,check_most);
}
#define WALL_CHECK(p,n) (check_group(p,n),batch.fresh=1)
