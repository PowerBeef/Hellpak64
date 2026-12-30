// SPDX-License-Identifier: GPL-2.0-or-later
// Included by fdfx.c with -DFD_CHECK_LIGHT. Works out every cell of the light
// again in plain C and compares it with what the RSP has left in memory. Slow.
// Never part of a delivered image.
static unsigned light_cells,light_wrong,light_views,light_lit,light_veiled;
static int limit(int v,int most){return v<most?v:most;}
static uint32_t glow_of(uint16_t color)
{
    const int c[3]={color>>11,color>>6&31,color>>1&31};
    int most=c[0]>c[1]?c[0]:c[1];
    if(c[2]>most)most=c[2];
    uint32_t sum=0;
    if(!(color&1))for(int i=0;i<3;i++)sum|=(uint32_t)fd_glow_part(c[i],most,fd_glow_from,fd_glow_gain)<<10*i;
    return sum;
}
static void check_cells(const fd_light_t *v,const uint16_t *picture,int lines,const uint32_t *out,const uint8_t (*stop)[COLS],const fd_spot_row *shot)
{
    static uint32_t taps[ROWS+2][COLS];
    const int w=v->width,h=v->height;
    memset(taps,0,sizeof taps);
    for(int j=0;j<h;j++){
        uint32_t line[COLS+2]={0};
        const uint16_t *q=picture+j*lines/h*SCREENWIDTH,*r=q+7*SCREENWIDTH;
        for(int i=0;i<w;i++,q+=10,r+=10)line[i+1]=glow_of(q[1])+glow_of(q[7])+glow_of(r[3])+glow_of(r[9]);
        for(int i=0;i<w;i++){
            const int c=stop?stop[j][i]:0;
            taps[j+1][i]=(c&CUT_LEFT?0:line[i])+2*line[i+1]+(c&CUT_RIGHT?0:line[i+2]);
        }
    }
    for(int j=0;j<h;j++)for(int i=0;i<w;i++){
        const fd_light_line *l=v->line+j;
        const int c=stop?stop[j][i]:0;
        const uint32_t sum=(c&CUT_ABOVE?0:taps[j][i])+2*taps[j+1][i]+(c&CUT_BELOW?0:taps[j+2][i]);
        const int red=sum&1023,green=sum>>10&1023,blue=sum>>20;
        int peak=red>green?red:green;
        if(blue>peak)peak=blue;
        const int glow=limit((peak+1)>>1,48);
        const int k=peak<=96?128:limit((65535/(peak>>1))*6150>>16,128);
        const int near=v->depth[i],across=v->across[i];
        const int fog=v->exposure+((160-near)*l->horizon>>9);
        const int middle=l->near-across>0?l->near-across:0;
        const int pulse=middle*4*((near+24)*v->strength)>>16;
        const int edge=limit(across+l->away,1550)>>4;
        const int hit=(edge+18)*v->damage>>6,add=edge*v->pickup>>6;
        const int s=shot?shot[j].weight[i]:0;
        const int cover=limit(glow+fog+pulse+hit+add+s,125),veil=(256-cover)*(fd_veil&255)>>8;
        const int all=glow+fog+pulse+hit+add+s+veil,gain=65535/all;
        const unsigned r=fog*l->red+red*k+pulse*v->flash[0]+(hit+add)*255+(s?s*shot[j].red[i]:0)+veil*(fd_veil>>24);
        const unsigned g=fog*l->green+green*k+pulse*v->flash[1]+hit*25+add*191+(s?s*shot[j].green[i]:0)+veil*(fd_veil>>16&255);
        const unsigned b=fog*l->blue+blue*k+pulse*v->flash[2]+hit*11+add*38+(s?s*shot[j].blue[i]:0)+veil*(fd_veil>>8&255);
        const uint32_t want=(r*gain>>16)<<24|(g*gain>>16)<<16|(b*gain>>16)<<8|(cover+veil);
        const uint32_t got=out[j*w+i];
        light_cells++;light_lit+=sum!=0;light_veiled+=veil!=0;
        if(want!=got && light_wrong++<20)debugf("LIGHT cell %d %d of %d: %08lx instead of %08lx (peak %d all %d)\n",i,j,(int)(v-views),got,want,peak,all);
    }
}
static void check_light(const surface_t *picture)
{
    static unsigned cut,shots;
    rspq_wait();
    for(int player=0;player<fd_pads;player++){
        const fd_grid g=grid(player);
        const fd_light_t *v=views+player;
        cut+=v->cuts!=0;shots+=v->spots!=0;
        check_cells(v,(const uint16_t*)picture->buffer+g.y*SCREENWIDTH+g.x,g.lines,(const uint32_t*)UncachedAddr(g.image),
            v->cuts?cuts+player*VIEW_ROWS:NULL,v->spots?spots+player*VIEW_ROWS:NULL);
        if(++light_views%64==0)debugf("LIGHT %u views, %u cells, %u with glow, %u under a tint, %u views with cuts, %u with shots, %u wrong\n",
            light_views,light_cells,light_lit,light_veiled,cut,shots,light_wrong);
    }
}
