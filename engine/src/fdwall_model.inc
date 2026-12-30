// SPDX-License-Identifier: GPL-2.0-or-later
// What rsp_walls.S does, in plain C and equal to the last bit. For the tests on a
// PC and for the check with -DFD_CHECK_WALLS. Never part of a delivered image.
typedef struct { int whole[2][8],top[2],topstep[2],bottom[2],bottomstep[2],x,level,power,light,back; } wall_parts;
typedef struct { int page,light; wall_parts parts; } wall_state;
typedef struct { uint32_t data,lut;int left,top,center,mask; } wall_place;    // see rsp_walls.S
static int wall_sat(int64_t v){return v>INT32_MAX?INT32_MAX:v<INT32_MIN?INT32_MIN:(int)v;}
// The reciprocal of the RSP: about 2^31/x, with nine bits of a table
static int wall_rcp(int x)
{
    const int mask=x>>31;
    unsigned d=x^mask;
    if(x>-32768)d-=mask;
    if(!d)return 0x7fffffff;
    if(x==-32768)return (int)0xffff0000;
    const int shift=__builtin_clz(d),index=(d<<shift&0x7fc00000)>>22;
    const unsigned r=index?(unsigned)(((uint64_t)1<<34)/(index+512)+1>>8)&0xffff:0xffff;
    return (int)((0x10000|r)<<14)>>(31-shift)^mask;
}
// 2^29/step in 16.16: pixels for each line
static int wall_across(int step)
{
    const int x=wall_sat(2*(int64_t)step),y=wall_rcp(x);
    const unsigned v=(unsigned)((int64_t)x*y>>16)&0xffff;
    return (int)((int64_t)y*(-v&0xffff)>>16);
}
static int wall_ceil(int v){const int64_t n=v+65535ll>>16;return n>32767?32767:(int)n;}
typedef struct { int at[2][4],step[4],shift;unsigned op;int down,x[2]; } wall_piece;
static uint32_t *wall_triangle(uint32_t *p,const wall_place *o,const wall_piece *q,int right,int yh,int ym,int yl,int xm,int dxm,int xl,int dxl)
{
    p[0]=q->op|(right?0:0x800000)|((yl+o->top)<<2&0x3fff);
    p[1]=(ym+o->top)<<18|((yh+o->top)<<2&0x3fff);
    p[2]=xl;p[3]=dxl;p[4]=(q->x[right]+o->left)<<16;p[5]=0;p[6]=xm;p[7]=dxm;
    const int s=wall_sat(((int64_t)q->at[right][0]<<q->shift)+(int64_t)(yh-o->center)*q->down);
    const int t=wall_sat((int64_t)q->at[right][1]<<q->shift),w=wall_sat((int64_t)q->at[right][2]<<q->shift);
    const int *d=q->step;
#define WHOLE(a,b) (((unsigned)(a)&0xffff0000u)|(unsigned)(b)>>16)
#define PART(a,b) ((unsigned)(a)<<16|((unsigned)(b)&0xffff))
    // The light, the same for red, green and blue. It does not change from line to line.
    const int l=q->at[right][3];
    p[8]=p[9]=WHOLE(l,l);p[10]=p[11]=WHOLE(d[3],d[3]);
    p[12]=p[13]=PART(l,l);p[14]=p[15]=PART(d[3],d[3]);
    for(int i=16;i<24;i++)p[i]=0;
    // The place in the texture. The RDP does not look at the last lane.
    p[24]=WHOLE(s,t);p[25]=WHOLE(w,l);p[26]=WHOLE(d[0],d[1]);p[27]=WHOLE(d[2],d[3]);
    p[28]=PART(s,t);p[29]=PART(w,l);p[30]=PART(d[0],d[1]);p[31]=PART(d[2],d[3]);
    p[32]=p[34]=WHOLE(q->down,0);p[36]=p[38]=PART(q->down,0);
    p[33]=p[35]=p[37]=p[39]=0;
    return p+40;
}
// One record, a sheet or a range, from *at. Returns the end of the commands.
static uint32_t *wall_model(const uint32_t **at,wall_state *state,const wall_place *o,uint32_t *p)
{
    wall_parts *const m=&state->parts;
    const uint32_t *const r=*at;
    if(!(r[0]>>31)){
        const fd_wall_sheet *const h=(const fd_wall_sheet*)r;
        *at+=SHEET_BYTES/4;
        const int from[8]={0,h->t,h->w,h->tone,0,h->dt,h->dw,h->dtone};
        for(int i=0;i<2;i++){
            memcpy(m->whole[i],from,sizeof from);
            // Down the texture: w times the texel at the height of the eye, by 1,024
            m->whole[i][0]=wall_sat((int64_t)h->w*h->mid[i]>>26);
            m->whole[i][4]=wall_sat((int64_t)h->dw*h->mid[i]>>26);
            m->top[i]=h->edge[i].top;m->topstep[i]=h->edge[i].topstep;
            m->bottom[i]=h->edge[i].bottom;m->bottomstep[i]=h->edge[i].bottomstep;
        }
        m->x=h->x;m->level=h->level;m->power=h->power;m->light=h->light;m->back=h->back;
        return p;
    }
    // In words, so that it works with either order of bytes
    const int pages=(r[0]>>28&7)+1,given=r[1]>>8&255,lower=given&WALL_LOWER?1:0,origin=m->x;
    const int above=r[0]>>8&255,below=r[0]&255,highest=r[1]>>24,lowest=r[1]>>16&255,skipped=r[1]&255;
    *at+=(pages>4?2*RANGE_BYTES:RANGE_BYTES)/4;
    int base[8],from=r[0]>>16&511;
    memcpy(base,m->whole[lower],sizeof base);
    int top=m->top[lower],topstep=m->topstep[lower],bottom=m->bottom[lower],bottomstep=m->bottomstep[lower];
    if(given&WALL_CUT_TOP){top=above<<12;topstep=0;}
    if(given&WALL_CUT_BOTTOM){bottom=below<<12;bottomstep=0;}
    // A page counts from its own first column: its width times w goes off t.
#define TURN(n) for(int c=1;c<8;c+=4){ \
        const int by=(int)(((int64_t)((n)<<(10+2*m->level))*base[c+1])>>16); \
        base[c]=(int)((unsigned)base[c]+(m->back?by:-by)); \
    }
    if(skipped)TURN(skipped);
    for(int k=0;k<pages;k++){
        const int page=r[RANGE_PAGES/4+k/2]>>(k&1?0:16)&0xffff,slot=page>>9,stop=page&511;
        if(slot!=state->page || m->light!=state->light){
            *p++=0xe7000000u;*p++=0;*p++=0xe6000000u;*p++=0;        // SYNC_PIPE, SYNC_LOAD
            if(slot!=state->page){
                *p++=0xfd10003fu;*p++=o->data+slot*2048;
                *p++=0xf3000000u;*p++=1<<24|1023<<12|128<<m->level;     // LOAD_BLOCK
            }
            if(m->light!=state->light){
                *p++=0xfd1000ffu;*p++=o->lut+m->light*512;
                *p++=0xf0000000u;*p++=2<<24|255<<14;                    // LOAD_TLUT
            }
            state->page=slot;state->light=m->light;
        }
        int flags=given,to=stop;
        while(from<stop){
            const int a=(from&o->mask)-origin,b=(to-1&o->mask)-origin;
            int lines[2][2],row[2][2],across[2]={0,0};    // edges at both ends, 16.16
            for(int e=0;e<2;e++){
                const int64_t v=16*(int64_t)(e?bottom:top);
                const int step=e?bottomstep:topstep,exact=flags>>e&1;
                for(int i=0;i<2;i++){
                    const int l=wall_sat(v+8*(int64_t)(i?b:a)*step);
                    row[e][i]=e?l>>16==32767?32767:(l>>16)+1:wall_ceil(l);
                }
                // An edge that may cover more reaches a pixel further in pairs.
                const int far=!exact && (e?step<0:step>0)?-(o->mask+1):0,more=e?exact?1:1024:exact?0:-1024;
                for(int i=0;i<2;i++)lines[e][i]=wall_sat(v+8*(int64_t)((i?to:from)-origin-far)*step+more);
            }
            int t0,t1,b0,b1;
            const int first=row[0][0]<row[0][1]?row[0][0]:row[0][1],last=row[1][0]>row[1][1]?row[1][0]:row[1][1];
            if(!(flags&WALL_EXACT_TOP) && (abs(row[0][0]-row[0][1])<2 || first>=highest))t0=t1=first;
            else{t0=wall_ceil(lines[0][0]);t1=wall_ceil(lines[0][1]);}
            if(!(flags&WALL_EXACT_BOTTOM) && (abs(row[1][0]-row[1][1])<2 || last<=lowest))b0=b1=last;
            else{b0=wall_ceil(lines[1][0]);b1=wall_ceil(lines[1][1]);}
            const int low=t0>t1?t0:t1,high=b0<b1?b0:b1;
            if(low>high && (t0!=t1 || b0!=b1)){
                // No line crosses the whole piece. Go on column by column.
                flags&=~(WALL_EXACT_TOP|WALL_EXACT_BOTTOM);
                to=(from&o->mask)-o->mask<stop?(from&o->mask)-o->mask:stop;
                continue;
            }
            wall_piece q;
            q.x[0]=from;q.x[1]=to;
            for(int i=0;i<2;i++)for(int c=0;c<4;c++)
                q.at[i][c]=wall_sat(base[c]+(int64_t)(q.x[i]-origin)*base[c+4]);
            // W uses as much as it can of its 31 bits.
            const int most=(q.at[0][2]>q.at[1][2]?q.at[0][2]:q.at[1][2])>>16;
            int shift=0;
            while(shift<14 && !(most<<shift&0x4000))shift++;
            q.shift=shift;
            for(int c=0;c<4;c++)q.step[c]=wall_sat((int64_t)base[c+4]<<(c<3?shift:0));
            q.down=1<<(m->power+shift);
            q.op=0x0e000000u|(m->level?m->level+2:0)<<16;
            for(int e=0;e<2;e++)across[e]=wall_across(e?bottomstep:topstep);
            // Where an edge crosses its first whole line, counted from its upper end
#define CROSS(e,i) wall_sat(((int64_t)(q.x[i]+o->left)<<16)+((int64_t)across[e]*(-lines[e][i]&0xffff)>>16))
            const int left=(from+o->left)<<16,right=(to+o->left)<<16;
            if(t0==t1){
                if(b0==b1){if(t0<b0)p=wall_triangle(p,o,&q,0,t0,b0,b0,right,0,right,0);}
                else if(b0>b1)p=wall_triangle(p,o,&q,0,t0,b1,b0,right,0,CROSS(1,1),across[1]);
                else p=wall_triangle(p,o,&q,1,t0,b0,b1,left,0,CROSS(1,0),across[1]);
            }else{
                const int m=b0==b1?b0:low;
                if(t0<t1)p=wall_triangle(p,o,&q,0,t0,t1,m,CROSS(0,0),across[0],right,0);
                else p=wall_triangle(p,o,&q,1,t1,t0,m,CROSS(0,1),across[0],left,0);
                if(b0>b1)p=wall_triangle(p,o,&q,0,m,b1,b0,right,0,CROSS(1,1),across[1]);
                else if(b0<b1)p=wall_triangle(p,o,&q,1,m,b0,b1,left,0,CROSS(1,0),across[1]);
            }
            from=to;
            to=(from&o->mask)-o->mask<stop?(from&o->mask)-o->mask:stop;
        }
        TURN(1);
    }
#undef TURN
    return p;
}
