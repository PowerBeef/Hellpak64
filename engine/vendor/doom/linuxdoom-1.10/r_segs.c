// Emacs style mode select   -*- C++ -*- 
//-----------------------------------------------------------------------------
//
// $Id:$
//
// Copyright (C) 1993-1996 by id Software, Inc.
//
// This source is available for distribution and/or modification
// only under the terms of the DOOM Source Code License as
// published by id Software. All rights reserved.
//
// The source is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// FITNESS FOR A PARTICULAR PURPOSE. See the DOOM Source Code License
// for more details.
//
// $Log:$
//
// DESCRIPTION:
//	All the clipping: columns, horizontal spans, sky columns.
//
//-----------------------------------------------------------------------------


static const char
rcsid[] = "$Id: r_segs.c,v 1.3 1997/01/29 20:10:19 b1 Exp $";





#include <math.h>
#include <stdlib.h>
#include <stddef.h>

#include "i_system.h"

#include "doomdef.h"
#include "doomstat.h"

#include "r_local.h"
#include "r_sky.h"

#ifdef FD_RENDER_FAST
#include "n64_config.h"
#include "fdpixels.h"
#include "fdcache.h"
#include "fdvisibility.h"
#include "fdview.h"
#include "fdlayout.h"
#include "fdtone.h"
extern int fd_sky_rows;
#endif



const fd_tone *fd_wall_tone;



// Lines of the screen in 20.12, where walls begin and end. The scale of a wall
// is in pixels for each map unit, across. Upright it covers 1.2 times as many.
#define HEIGHTBITS		12
#define HEIGHTUNIT		(1<<HEIGHTBITS)

#ifdef FD_RENDER_FAST
// Where the light of a flash can meet this wall. Skip narrow segments which
// have no grid centre and visit only the surviving, clipped part of the wall.
static void __attribute__((noinline)) fd_wall_window(int start,int stop,int topfrac,int topstep,int bottomfrac,int bottomstep)
{
    // The middle column of each cell
    const int wide=10>>detailshift, mid=wide>>1;
    unsigned first=(start-mid+wide-1)/wide;
    unsigned last=(stop-mid+wide)/wide;
    if(first>=last || last>FD_BEAMS)return;
    const mappoint_t v1=curline->v1,v2=curline->v2;
    if((v1.x<fd_capture->left && v2.x<fd_capture->left) || (v1.x>fd_capture->right && v2.x>fd_capture->right) ||
       (v1.y<fd_capture->low && v2.y<fd_capture->low) || (v1.y>fd_capture->high && v2.y>fd_capture->high))return;
    // The way along the wall, for each of its columns
    if(!fd_line.placed)fd_line_place();
    const float length=curline->length,each=1/length,dx=(v2.x-v1.x)*each,dy=(v2.y-v1.y)*each;
    for(unsigned k=first;k<last;k++){
        int x=k*wide+mid, n=x-start;
        int top=(int)((unsigned)topfrac+n*(unsigned)topstep+HEIGHTUNIT-1)>>HEIGHTBITS;
        int bottom=(int)((unsigned)bottomfrac+n*(unsigned)bottomstep)>>HEIGHTBITS;
        if(top<=ceilingclip[x])top=ceilingclip[x]+1;
        if(bottom>=floorclip[x])bottom=floorclip[x]-1;
        if(top>bottom)continue;
        float along=fd_line_column(x<<detailshift)-fd_line.start;
        along=along<0?0:along>length?length:along;
        fd_beam *b=&fd_capture->ray[k];
        b->x=v1.x+(int)(along*dx);
        b->y=v1.y+(int)(along*dy);
        b->scale=fd_line.scale+n*fd_line.step;
        b->face=curline->linedef;
        b->top=top;b->bottom=bottom;
        fd_capture->mask|=1u<<k;
    }
}
#endif

// Narrow split-screen clips often contain just one or two columns.
// Keep small copies in the renderer's hot instruction working set. The
// opening pool and either viewport edge are disjoint arrays of shorts.
static inline __attribute__((always_inline)) void save_clip(short *restrict dest,
                                                          const short *restrict src,
                                                          int width)
{
    if (width <= 8) {
        do { *dest++=*src++; } while (--width);
    } else {
        memcpy(dest, src, width*sizeof(*src));
    }
}

// The line of a wall in this view. All ranges of the wall share it.
fd_line_t fd_line;
static seg_t *faced;
fd_projected fd_facing;
void fd_face_none(void){faced=NULL;fd_facing.seg=NULL;}
static inline __attribute__((always_inline)) void fd_face(seg_t *seg)
{
    faced = seg;
    if (__builtin_expect(fd_facing.seg != seg, 0))
    {
	// Not from the walk through the map, but from a list
	const mappoint_t v1 = seg->v1, v2 = seg->v2;
	const fd_spot a = fd_turn(((unsigned)v1.x<<FRACBITS)-viewx, ((unsigned)v1.y<<FRACBITS)-viewy);
	const fd_spot b = fd_turn(((unsigned)v2.x<<FRACBITS)-viewx, ((unsigned)v2.y<<FRACBITS)-viewy);
	fd_facing = (fd_projected){seg,a,{b.depth-a.depth,b.across-a.across},a.depth*b.across-b.depth*a.across};
    }
    const fd_spot a = fd_facing.from, d = fd_facing.along;
    float area = fd_facing.area;
    if (area < 1/1024.f)
	area = 1/1024.f;
    const float k = fd_view.scale/area;
    fd_line.w = k*(d.across+d.depth);
    fd_line.dw = -k*d.depth*fd_view.pixel;
    fd_line.k = k;
    fd_line.placed = 0;
}
// Where the texture of the line lies. A third of the walls show none.
void __attribute__((noinline)) fd_line_place(void)
{
    const seg_t *const seg = faced;
    const fd_spot a = fd_facing.from;
    const float k = fd_line.k, w = fd_line.w, dw = fd_line.dw, depth = k*a.depth, length = seg->length;
    const float start = ((seg->sidedef->textureoffset&(1024*FRACUNIT-1)) + (seg->offset_units<<FRACBITS))*(1/65536.f);
    const float from = start+1/64.f;
    fd_line.placed = 1;
    fd_line.u = from*w - length*(depth+k*a.across);
    fd_line.du = from*dw + length*depth*fd_view.pixel;
    fd_line.start = start;
    fd_line.length = length;
    // The change of the texture column with every pixel, times w * w, is area * k * k *
    //  length * pixel.
    fd_line.far.f = length*k*fd_view.change;
}
float fd_line_column(int x)
{
    float w = fd_line.w+x*fd_line.dw, along;
    if (w < 1/256.f)
	w = 1/256.f;
    along = (fd_line.u+x*fd_line.du)/w-1/64.f;
    if (along < fd_line.start)
	along = fd_line.start;
    if (along > fd_line.start+fd_line.length)
	along = fd_line.start+fd_line.length;
    return along;
}
static void __attribute__((noinline)) fd_face_again(seg_t *seg){fd_face(seg);}
extern void fd_light_wall(int x1,int x2,int scale,int step);

//
// R_RenderMaskedSegRange
//
void
R_RenderMaskedSegRange
( drawseg_t*	ds,
  int		x1,
  int		x2 )
{
    seg_t *const seg = ds->curline;
    const sector_t *const front = seg->frontsector, *const back = seg->backsector;
    const int texnum = texturetranslation[seg->sidedef->midtexture];
    int lightnum = (front->lightlevel >> LIGHTSEGSHIFT)+extralight+seg->axis_light;
    fixed_t mid;

    // Use different light tables
    //   for horizontal / vertical / diagonal.
    if (lightnum < 0)		
	lightnum = 0;
    else if (lightnum >= LIGHTLEVELS)
	lightnum = LIGHTLEVELS-1;
    fd_wall_tone = fixedcolormap ? &fd_tone_full : fd_tones+lightnum;

    // find positioning
    if (seg->line_flags & ML_DONTPEGBOTTOM)
	mid = (front->floorheight > back->floorheight ? front->floorheight : back->floorheight)
	    + textureheight[texnum];
    else
	mid = front->ceilingheight < back->ceilingheight ? front->ceilingheight : back->ceilingheight;
    mid += seg->sidedef->rowoffset - viewz;

    if (faced != seg)
	fd_face_again (seg);
    fd_wall_grate (ds, x1, x2, texnum, mid);
}

static inline float fd_limit(float w)
{
    return w < 1/256.f ? 1/256.f : w > 64.f ? 64.f : w;
}
// Heights over the eye, so that lines fit 20.12 at the largest scale
static inline fixed_t fd_height(fixed_t h)
{
    const fixed_t most = FD_MOST_HEIGHT*FRACUNIT;
    if (__builtin_expect((unsigned)h+most > 2u*most, 0))
	h = h < 0 ? -most : most;
    return h;
}

// The rows where a column is still open lie side by side: above and below come from
// one pointer into floorclip.
enum { ABOVE = SCREENWIDTH };
_Static_assert(sizeof(fd_clips) == 2*ABOVE*sizeof(short) && FLOOR_CLIP == 0, "floorclip and ceilingclip");
// Planes that nobody sees leave their rows here.
static byte unseen[2*SCREENWIDTH];

// Changes of light and floors without a texture only leave marks for the
// floor and ceiling.
static void fd_mark_planes(int x, int stop, int tf, int stepT, int bf, int stepB, byte *ceiling, byte *floor)
{
    short *clip = floorclip + x;
    const int to_bottom = fd_rows;
    tf += HEIGHTUNIT - 1 - HEIGHTUNIT;          // rounds up, and one line less
    bf += HEIGHTUNIT;
#define MARK_CEILING \
	{ \
	    const int edge = tf >> HEIGHTBITS; \
	    if (edge >= top) \
	    { \
		if (top <= bottom) \
		{ \
		    ceiling[x] = top; \
		    ceiling[x + to_bottom] = edge < bottom ? edge : bottom; \
		} \
		clip[ABOVE] = edge; \
	    } \
	}
#define MARK_FLOOR \
	{ \
	    const int edge = bf >> HEIGHTBITS; \
	    if (edge <= bottom) \
	    { \
		if (top <= bottom) \
		{ \
		    floor[x] = edge > top ? edge : top; \
		    floor[x + to_bottom] = bottom; \
		} \
		clip[0] = edge; \
	    } \
	}
#define EACH_COLUMN(...) \
	do { \
	    const int top = clip[ABOVE] + 1, bottom = clip[0] - 1; \
	    __VA_ARGS__ \
	    clip++; \
	} while (++x < stop)
    if (ceiling && floor) EACH_COLUMN(MARK_CEILING MARK_FLOOR tf += stepT; bf += stepB;);
    else if (floor) EACH_COLUMN(MARK_FLOOR bf += stepB;);
    else if (ceiling) EACH_COLUMN(MARK_CEILING tf += stepT;);
#undef EACH_COLUMN
#undef MARK_CEILING
#undef MARK_FLOOR
}

// A run of columns with the same kind of edges is under way while above is not
// NO_RUN. Its last column is always the one before the current one. A column where
// nothing shows ends it like one of another kind.
enum { NO_RUN = -9 };
#define RUN(n) int n##_from = 0, n##_above = NO_RUN, n##_below = 0, n##_highest = 0, n##_lowest = 0
#define END_RUN(n, part) \
    if (n##_above != NO_RUN) \
    { \
	const fd_run run = {n##_from, x-1, n##_above, n##_below, n##_highest, n##_lowest}; \
	fd_wall_run(part, &run); \
    }
#define EXTEND_RUN(n, part, a, b, top, bottom) \
    if (a != n##_above || b != n##_below) \
    { \
	END_RUN(n, part) \
	n##_from = x; n##_above = a; n##_below = b; \
	n##_highest = top; n##_lowest = bottom; \
    } \
    else \
    { \
	if (top > n##_highest) n##_highest = top; \
	if (bottom < n##_lowest) n##_lowest = bottom; \
    }

//
// R_StoreWallRange
// A wall segment will be drawn
//  between start and stop pixels (inclusive).
//
void
R_StoreWallRange
( int	start,
  int	stop )
{
    if ((unsigned)start > (unsigned)stop || stop >= viewwidth)
	return;

    // Always draw opaque surfaces. Beyond the deferred pool limit we
    // can still rasterize now without publishing a sprite or mask record.
    static drawseg_t overflow;
    boolean defer = ds_p < drawsegs_end;
    drawseg_t *const ds = defer ? ds_p : &overflow;
    const int width = stop - start + 1;
    seg_t *const seg = curline;
    const sector_t *const front = frontsector, *const back = backsector;
    const side_t *const side = seg->sidedef;
    // Every field of the record is written below.
    FD_CLAIM(ds);FD_CLAIM((byte*)ds+16);FD_CLAIM((byte*)ds+32);

    // calculate scale at both ends and step
    if (faced != seg)
	fd_face(seg);
    const int pair = detailshift;               // two pixels in a column
    float scale = fd_line.w + (start<<pair)*fd_line.dw, step = (1<<pair)*fd_line.dw;
    const float end = scale + (width-1)*step, last = end + pair*fd_line.dw;
    fd_line.limited = 0;
    if (__builtin_expect(scale > 64.f || end > 64.f || scale < 1/256.f || end < 1/256.f || last < 1/256.f, 0))
    {
	fd_line.limited = 1;
	scale = fd_limit(scale);
	step = width > 1 ? (fd_limit(end)-scale)/(width-1) : 0;
    }
    const int scale1 = (int)(scale*65536.f), scalestep = (int)(step*65536.f);
    ds->scale1 = scale1;
    ds->scale2 = scale1 + (width-1)*scalestep;
    ds->x1 = start;
    ds->x2 = stop;
    ds->curline = seg;
    ds->scalestep = scalestep;
    fd_line.first = start;
    fd_line.last = stop;
    fd_line.begun = fd_line.tiers = 0;
    fd_line.light = fd_view_inverse;
    fd_line.scale = scale1;
    fd_line.step = scalestep;

    // calculate texture boundaries
    //  and decide if floor / ceiling marks are needed
    const fixed_t eye = viewz;
    const fixed_t floor = front->floorheight, ceiling = front->ceilingheight;
    fixed_t worldtop = ceiling - eye, worldhigh = 0, worldlow = 0;
    const fixed_t worldbottom = floor - eye;
    int single = 0, upper = 0, lower = 0, masked = 0;
    fixed_t mid = 0, mid2 = 0;                  // texels at the height of the eye
    boolean mark_floor = true, mark_top = true;
    int silhouette = 0;
    fixed_t bsil = 0, tsil = 0;
    short *topclip = NULL, *bottomclip = NULL;

    // mark the segment as visible for auto map
    const int flags = seg->line_flags;
    if (__builtin_expect(!(flags & SEG_MAPPED), 0))
    {
	seg->line_flags = flags | SEG_MAPPED;
	seg->linedef->flags |= ML_MAPPED;
    }

    if (!back)
    {
	// single sided line
	single = texturetranslation[side->midtexture];
	// a single sided line is terminal, so it must mark ends
	mid = worldtop;                         // top of texture at top
	if (flags & ML_DONTPEGBOTTOM)           // bottom of texture at bottom
	    mid = worldbottom + textureheight[side->midtexture];
	mid += side->rowoffset;

	silhouette = SIL_BOTH;
	topclip = screenheightarray;
	bottomclip = negonearray;
	bsil = MAXINT;
	tsil = MININT;
    }
    else
    {
	// two sided line
	const fixed_t floor2 = back->floorheight, ceiling2 = back->ceilingheight;
	if (floor > floor2)
	{
	    silhouette = SIL_BOTTOM;
	    bsil = floor;
	}
	else if (floor2 > eye)
	{
	    silhouette = SIL_BOTTOM;
	    bsil = MAXINT;
	}
	if (ceiling < ceiling2)
	{
	    silhouette |= SIL_TOP;
	    tsil = ceiling;
	}
	else if (ceiling2 < eye)
	{
	    silhouette |= SIL_TOP;
	    tsil = MININT;
	}
	if (ceiling2 <= floor)
	{
	    bottomclip = negonearray;
	    bsil = MAXINT;
	    silhouette |= SIL_BOTTOM;
	}
	if (floor2 >= ceiling)
	{
	    topclip = screenheightarray;
	    tsil = MININT;
	    silhouette |= SIL_TOP;
	}

	worldhigh = ceiling2 - eye;
	worldlow = floor2 - eye;
	// hack to allow height changes in outdoor areas
	if (front->ceilingpic == skyflatnum && back->ceilingpic == skyflatnum)
	    worldtop = worldhigh;

	// Without a closed door, the same plane on both sides needs no mark.
	if (ceiling2 > floor && floor2 < ceiling)
	{
	    const boolean light = back->lightlevel != front->lightlevel;
	    mark_floor = light || worldlow != worldbottom || back->floorpic != front->floorpic;
	    mark_top = light || worldhigh != worldtop || back->ceilingpic != front->ceilingpic;
	}

	if (worldhigh < worldtop)
	{
	    // top texture
	    upper = texturetranslation[side->toptexture];
	    mid = flags & ML_DONTPEGTOP ? worldtop      // top of texture at top
		: worldhigh + textureheight[side->toptexture];
	    mid += side->rowoffset;
	}
	if (worldlow > worldbottom)
	{
	    // bottom texture
	    lower = texturetranslation[side->bottomtexture];
	    // bottom of texture at bottom, or top of texture at top
	    mid2 = (flags & ML_DONTPEGBOTTOM ? worldtop : worldlow) + side->rowoffset;
	}
	masked = side->midtexture != 0;
    }

    // Reserve the exact combined footprint before writing even the first
    // masked column. A partial reservation leaves unusable clip pointers.
    const boolean save_top = ((silhouette & SIL_TOP) || masked) && !topclip;
    const boolean save_bottom = ((silhouette & SIL_BOTTOM) || masked) && !bottomclip;
    if (width * (masked + save_top + save_bottom) >
	openings_end - lastopening)
	defer = false;
    if (!defer)
	masked = 0;
    short *columns = NULL;
    if (masked)
    {
	// A mark for each column that is still to be drawn
	columns = lastopening;
	memset(columns, 0, width*sizeof *columns);
	lastopening += width;
    }
    ds->maskedtexturecol = columns;

    // calculate light table
    //  use different light tables
    //  for horizontal / vertical / diagonal
    if ((single | upper | lower) && !fixedcolormap)
    {
	int lightnum = (front->lightlevel >> LIGHTSEGSHIFT)+extralight+seg->axis_light;
	if (lightnum < 0)
	    lightnum = 0;
	else if (lightnum >= LIGHTLEVELS)
	    lightnum = LIGHTLEVELS-1;
	fd_wall_tone = fd_tones+lightnum;
    }

    // if a floor / ceiling plane is on the wrong side
    //  of the view plane, it is definitely invisible
    //  and doesn't need to be marked.
    if (floor >= eye)
	mark_floor = false;                     // above view plane
    if (ceiling <= eye && front->ceilingpic != skyflatnum)
	mark_top = false;                       // below view plane

    // calculate incremental stepping values for texture edges
    // Lines in 20.12. 1/16 turns 16.16 units into them.
    const float rows = scale*(FD_TALL/16), rowstep = step*(FD_TALL/16);
    const int middle = centery<<HEIGHTBITS;
    float h = fd_height(worldtop);
    const int stepT = -(int)(rowstep*h);
    int tf = middle - (int)(rows*h);
    h = fd_height(worldbottom);
    const int stepB = -(int)(rowstep*h);
    int bf = middle - (int)(rows*h);
    // Where the floor touches the ceiling, that line can lie exactly on a line of the
    // picture. Neither of the two would draw it, and nothing is in between.
    tf += worldtop <= worldbottom;

    // render it
    byte *plane_top = NULL, *plane_floor = NULL;
    int sky = -1;                               // lines of sky that are already there
    if (mark_top)
    {
	ceilingplane = R_CheckPlane (ceilingplane, start, stop);
	plane_top = ceilingplane->top;
	if (ceilingplane->picnum == skyflatnum)
	    sky = fd_sky_rows;
    }
    if (mark_floor)
    {
	floorplane = R_CheckPlane (floorplane, start, stop);
	plane_floor = floorplane->top;
    }

    // Only the clipping happens for each column. A run of columns with the
    // same kind of edges goes to fd_wall_run, which draws it in one piece.
    // An edge drawn by the RDP can cover this many lines more than Doom's. In a column
    // of two pixels it goes on for one.
#define ROOM(step) (((abs(step) & -pair) + 128 + 8191) >> 13)
    int x = start;
    short *clip = floorclip + start;
    const int to_bottom = fd_rows;              // from the first line of a floor to its last
    const int up = HEIGHTUNIT-1;                // to round up
    if (single)
    {
	const int room_top = ROOM(stepT), room_bottom = ROOM(stepB), closed = viewheight;
#ifdef FD_RENDER_FAST
	if (fd_capture) fd_wall_window(start, stop, tf, stepT, bf, stepB);
	fd_light_wall(start, stop, scale1, scalestep);
#endif
	fd_wall_tier(0, single, mid, worldtop, worldbottom, tf, stepT, bf, stepB);
	if (!plane_top) plane_top = unseen;
	if (!plane_floor) plane_floor = unseen;
	RUN(it);
	tf += up;
	do
	{
	    const int top = clip[ABOVE] + 1, bottom = clip[0] - 1;
	    const int first = tf >> HEIGHTBITS, last = bf >> HEIGHTBITS;
	    int a = NO_RUN, b = 0;
	    clip[ABOVE] = closed;
	    clip[0] = -1;
	    if (__builtin_expect(top <= bottom, 1))
	    {
		int yl = top, yh = bottom;
		if (first > top)
		{
		    yl = first;
		    plane_top[x] = top;
		    plane_top[x + to_bottom] = yl - 1 < bottom ? yl - 1 : bottom;
		}
		if (last < bottom)
		{
		    yh = last;
		    plane_floor[x] = yh + 1 > top ? yh + 1 : top;
		    plane_floor[x + to_bottom] = bottom;
		}
		if (yl <= yh)
		{
		    a = first - top < room_top ? yl : first >= sky ? FD_OPEN : first + room_top <= sky ? FD_SKY : FD_NEAR;
		    b = bottom - last < room_bottom ? yh : FD_OPEN;
		}
	    }
	    EXTEND_RUN(it, 0, a, b, top, bottom)
	    clip++; tf += stepT; bf += stepB;
	} while (++x <= stop);
	END_RUN(it, 0)
    }
    else if (!(upper | lower))
	fd_mark_planes(start, stop+1, tf, stepT, bf, stepB, plane_top, plane_floor);
    else
    {
	RUN(high);
	RUN(low);
	int ph = 0, stepH = 0, pl = 0, stepL = 0;
	int room_top = 0, room_upper = 0, room_lower = 0, room_bottom = 0;
	const int sky_rows = fd_sky_rows;       // the sky may show through the opening
	if (upper)
	{
	    h = fd_height(worldhigh);
	    stepH = -(int)(rowstep*h);
	    ph = middle - (int)(rows*h);
	    room_top = ROOM(stepT);
	    room_upper = ROOM(stepH);
	    fd_wall_tier(0, upper, mid, worldtop, worldhigh, tf, stepT, ph, stepH);
	}
	if (lower)
	{
	    h = fd_height(worldlow);
	    stepL = -(int)(rowstep*h);
	    pl = middle - (int)(rows*h);
	    room_lower = ROOM(stepL);
	    room_bottom = ROOM(stepB);
	    fd_wall_tier(1, lower, mid2, worldlow, worldbottom, pl, stepL, bf, stepB);
	    pl += up;
	}
	tf += up;
	if (!plane_floor) plane_floor = unseen;
	// A step alone is the most frequent and gets a loop of its own.
#define COLUMNS(upper, lower, mark_top) \
	do \
	{ \
	    int top = clip[ABOVE] + 1; \
	    const int bottom = clip[0] - 1; \
	    const int last = bf >> HEIGHTBITS; \
	    int yl = top, yh = bottom, first = 0; \
	    if (upper || mark_top) \
	    { \
		first = tf >> HEIGHTBITS; \
		if (first > top) \
		{ \
		    yl = first; \
		    if (mark_top && top <= bottom) \
		    { \
			plane_top[x] = top; \
			plane_top[x + to_bottom] = yl - 1 < bottom ? yl - 1 : bottom; \
		    } \
		} \
	    } \
	    if (last < bottom) \
	    { \
		yh = last; \
		if (top <= bottom) \
		{ \
		    plane_floor[x] = yh + 1 > top ? yh + 1 : top; \
		    plane_floor[x + to_bottom] = bottom; \
		} \
	    } \
	    const int step_row = lower ? pl >> HEIGHTBITS : bottom + 1; \
	    if (upper) \
	    { \
		const int edge = ph >> HEIGHTBITS; \
		const int under = edge > bottom ? bottom : edge; \
		const int next = step_row <= bottom ? step_row - 1 : bottom, begin = top; \
		int a = NO_RUN, b = 0; \
		if (under >= yl) \
		{ \
		    a = first - top < room_top ? yl : first >= sky ? FD_OPEN : first + room_top <= sky ? FD_SKY : FD_NEAR; \
		    b = next - edge < room_upper ? under : edge + 1 >= sky_rows ? FD_OPEN : FD_NEAR; \
		    top = under + 1; \
		} \
		else top = yl; \
		EXTEND_RUN(high, 0, a, b, begin, next) \
		clip[ABOVE] = top - 1; \
	    } \
	    else if (mark_top) \
	    { \
		top = yl; \
		clip[ABOVE] = top - 1; \
	    } \
	    if (lower) \
	    { \
		const int begin = step_row < top ? top : step_row; \
		int a = NO_RUN, b = 0; \
		if (begin <= yh) \
		{ \
		    a = step_row - top < room_lower ? begin : step_row >= sky_rows ? FD_OPEN : FD_NEAR; \
		    b = bottom - last < room_bottom ? yh : FD_OPEN; \
		    clip[0] = begin; \
		} \
		else clip[0] = yh + 1; \
		EXTEND_RUN(low, 1, a, b, top, bottom) \
	    } \
	    else if (mark_floor) \
		clip[0] = yh + 1; \
	    clip++; tf += stepT; bf += stepB; ph += stepH; pl += stepL; \
	} while (++x <= stop)
	if (upper)
	{
	    if (!plane_top) plane_top = unseen;
	    COLUMNS(1, lower, 1);
	}
	else COLUMNS(0, 1, mark_top);
#undef COLUMNS
	END_RUN(high, 0)
	END_RUN(low, 1)
    }
#undef ROOM

    // Clip tables are indexed by screen x minus the first column.
    if (defer)
    {
	if (save_top)
	{
	    save_clip(lastopening, ceilingclip + start, width);
	    topclip = lastopening;
	    lastopening += width;
	}
	if (save_bottom)
	{
	    save_clip(lastopening, floorclip + start, width);
	    bottomclip = lastopening;
	    lastopening += width;
	}
	if (masked && !(silhouette&SIL_TOP))
	{
	    silhouette |= SIL_TOP;
	    tsil = MININT;
	}
	if (masked && !(silhouette&SIL_BOTTOM))
	{
	    silhouette |= SIL_BOTTOM;
	    bsil = MAXINT;
	}
	ds_p++;
    }
    ds->silhouette = silhouette;
    ds->bsilheight = bsil;
    ds->tsilheight = tsil;
    ds->sprtopclip = topclip;
    ds->sprbottomclip = bottomclip;
}
