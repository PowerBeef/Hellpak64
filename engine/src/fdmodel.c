/* Spinning ammo cell. Orthographic, depth-sorted, flat lit RDP triangles.
 * Artist source and deterministic offline exporter are provided alongside.
 * No runtime geometry allocation or matrix library needed for this prop. */
#include <stdint.h>
#include <math.h>
#include <rdk.h>
#include "fdmodel.h"
#include "../art/reactor.inc"

#define FDM_COUNT(a) ((int)(sizeof(a)/sizeof((a)[0])))
typedef struct { float x, y, depth; } ScreenPoint;
typedef struct { uint16_t face; int16_t depth; } Visible;
typedef struct { float ca,sa,cb,sb,cr,sr; } Pose;

static ScreenPoint transform(Pose p, float x, float y, float z) {
    float u=p.ca*x-p.sa*y, v=p.sa*x+p.ca*y;
    float w=p.cb*z+p.sb*v;
    return (ScreenPoint){p.cr*u-p.sr*w, p.sr*u+p.cr*w, p.sb*z-p.cb*v};
}

static unsigned char sat8(float k) {
    return k>255 ? 255 : (k<0 ? 0 : (unsigned char)k);
}

static color_t light(ScreenPoint n, int mat, float pulse) {
    const float dot=n.depth*.54f+n.y*.68f-n.x*.49f;
    float d=dot>0 ? dot : 0;
    float s=n.depth*.87f+n.y*.39f-n.x*.30f;
    s=s<0 ? 0 : s; s*=s;s*=s;s*=s;s*=s;
    float edge=(1.f-n.depth)*(1.f-n.depth);
    float r,g,b;
    if(mat==0) {
        r=22+105*d+108*s+80*edge;
        g=26+109*d+111*s+38*edge;
        b=34+118*d+110*s+26*edge;
    } else if(mat==1) {
        r=129+140*d+120*s+58*edge;
        g=61+131*d+114*s+30*edge;
        b=15+55*d+116*s;
    } else if(mat==2) {
        r=182+77*n.depth+18*pulse;
        g=12+44*d+31*pulse;
        b=7+13*n.depth;
    } else {
        r=255;g=161+70*pulse;b=37+49*pulse;
    }
    return RGBA32(sat8(r),sat8(g),sat8(b),255);
}

void fd_model(unsigned frame) {
    /* Single render-thread scratch, about 5.5 KiB. */
    static ScreenPoint projected[FDM_COUNT(verts)];
    static Visible order[FDM_COUNT(tris)];
    static color_t color[FDM_COUNT(shades)];
    static uint8_t facing[FDM_COUNT(shades)];
    float t=(float)(frame%720)*(6.283185307f/720.f);
    float a=3*t+.41f,b=.35f+.13f*sinf(2*t),r=.31f+.09f*cosf(2*t);
    float pulse=.5f+.5f*sinf(15*t);
    Pose p={cosf(a),sinf(a),cosf(b),sinf(b),cosf(r),sinf(r)};
    for(int j=0;j<FDM_COUNT(verts);j++) {
        const int16_t *v=verts[j];
        ScreenPoint q=transform(p,v[0],v[1],v[2]);
        q.x=244.f+q.x*(42.f/8192.f);
        q.y=112.f-q.y*(42.f/8192.f);
        projected[j]=q;
    }
    for(int j=0;j<FDM_COUNT(shades);j++) {
        const int8_t *v=shades[j];
        ScreenPoint n=transform(p,v[0]/127.f,v[1]/127.f,v[2]/127.f);
        facing[j]=(n.depth>0.f);
        if(facing[j])color[j]=light(n,v[3],pulse);
    }
    int count=0;
    for(int j=0;j<FDM_COUNT(tris);j++) {
        const uint16_t *f=tris[j];
        if(!facing[f[3]])continue;
        int depth=(int)(projected[f[0]].depth+projected[f[1]].depth+projected[f[2]].depth);
        int pos=count++;
        while(pos && order[pos-1].depth>depth) {
            order[pos]=order[pos-1];
            --pos;
        }
        order[pos]=(Visible){(uint16_t)j,(int16_t)depth};
    }
    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    int last=-1;
    for(int j=0;j<count;j++) {
        const uint16_t *f=tris[order[j].face];
        if(last!=f[3]) {
            last=f[3];
            rdpq_set_prim_color(color[last]);
        }
        const ScreenPoint *v0=&projected[f[0]],*v1=&projected[f[1]],*v2=&projected[f[2]];
        float a0[]={v0->x,v0->y},a1[]={v1->x,v1->y},a2[]={v2->x,v2->y};
        rdpq_triangle(&TRIFMT_FILL,a0,a1,a2);
    }
    rdpq_mode_pop();
}
