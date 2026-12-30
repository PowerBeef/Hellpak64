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
//	BSP traversal, handling of LineSegs for rendering.
//
//-----------------------------------------------------------------------------


static const char
rcsid[] = "$Id: r_bsp.c,v 1.4 1997/02/03 22:45:12 b1 Exp $";


#include "doomdef.h"

#include "m_bbox.h"

#include "i_system.h"

#include "r_main.h"
#include "r_plane.h"
#include "r_things.h"

// State.
#include "doomstat.h"
#include "r_state.h"

//#include "r_local.h"



seg_t*		curline;
sector_t*	frontsector;
sector_t*	backsector;



void
R_StoreWallRange
( int	start,
  int	stop );




//
// R_ClearDrawSegs
//
void R_ClearDrawSegs (void)
{
    ds_p = drawsegs;
}



//
// ClipWallSegment
// Clips the given range of columns
// and includes it in the new clip list.
//
typedef	struct
{
    int	first;
    int last;
    
} cliprange_t;


// Ranges coalesce whenever adjacent. Each interior range costs at least
// one covered and one uncovered column, plus two endpoint sentinels.
#define MAXSEGS ((SCREENWIDTH + 1) / 2 + 2)

// newend is one past the last valid seg
cliprange_t*	newend;
cliprange_t	solidsegs[MAXSEGS];




//
// R_ClipSolidWallSegment
// Does handle solid walls,
//  e.g. single sided LineDefs (middle texture)
//  that entirely block the view.
// 
void
R_ClipSolidWallSegment
( int			first,
  int			last )
{
    cliprange_t*	next;
    cliprange_t*	start;

    // Find the first range that touches the range
    //  (adjacent pixels are touching).
    start = solidsegs;
    while (start->last < first-1)
	start++;

    if (first < start->first)
    {
	if (last < start->first-1)
	{
	    // Post is entirely visible (above start),
	    //  so insert a new clippost.
	    R_StoreWallRange (first, last);
	    next = newend;
	    newend++;
	    
	    while (next != start)
	    {
		*next = *(next-1);
		next--;
	    }
	    next->first = first;
	    next->last = last;
	    return;
	}
		
	// There is a fragment above *start.
	R_StoreWallRange (first, start->first - 1);
	// Now adjust the clip size.
	start->first = first;	
    }

    // Bottom contained in start?
    if (last <= start->last)
	return;			
		
    next = start;
    while (last >= (next+1)->first-1)
    {
	// There is a fragment between two posts.
	R_StoreWallRange (next->last + 1, (next+1)->first - 1);
	next++;
	
	if (last <= next->last)
	{
	    // Bottom is contained in next.
	    // Adjust the clip size.
	    start->last = next->last;	
	    goto crunch;
	}
    }
	
    // There is a fragment after *next.
    R_StoreWallRange (next->last + 1, last);
    // Adjust the clip size.
    start->last = last;
	
    // Remove start+1 to next from the clip list,
    // because start now covers their area.
  crunch:
    if (next == start)
    {
	// Post just extended past the bottom of one post.
	return;
    }
    

    // newend is exclusive. Copying its contents leaves a phantom range
    // after the sentinel on every merge, eventually overrunning the pool.
    while (++next < newend)
	*++start = *next;

    newend = start+1;
}



//
// R_ClipPassWallSegment
// Clips the given range of columns,
//  but does not includes it in the clip list.
// Does handle windows,
//  e.g. LineDefs with upper and lower texture.
//
void
R_ClipPassWallSegment
( int	first,
  int	last )
{
    cliprange_t*	start;

    // Find the first range that touches the range
    //  (adjacent pixels are touching).
    start = solidsegs;
    while (start->last < first-1)
	start++;

    if (first < start->first)
    {
	if (last < start->first-1)
	{
	    // Post is entirely visible (above start).
	    R_StoreWallRange (first, last);
	    return;
	}
		
	// There is a fragment above *start.
	R_StoreWallRange (first, start->first - 1);
    }

    // Bottom contained in start?
    if (last <= start->last)
	return;			
		
    while (last >= (start+1)->first-1)
    {
	// There is a fragment between two posts.
	R_StoreWallRange (start->last + 1, (start+1)->first - 1);
	start++;
	
	if (last <= start->last)
	    return;
    }
	
    // There is a fragment after *next.
    R_StoreWallRange (start->last + 1, last);
}



//
// R_ClearClipSegs
//
#include "fdview.h"
#ifdef FD_RENDER_FAST
#define VIEW_DATA __attribute__((section(".bss.fd_views"),aligned(16)))
static unsigned view_stamp VIEW_DATA;
// The plane hash holds only the first plane of a key, even after a split.
// Save that pair, never the split returned by R_CheckPlane. All cameras
// share this small scratch table, but only the current traversal can hit.
enum { BASE_PLANE_SLOTS=16 };
typedef struct {
    sector_t *sector;
    unsigned stamp;
    visplane_t *floor, *ceiling;
} base_planes_t;
static base_planes_t base_planes[BASE_PLANE_SLOTS] VIEW_DATA;
static inline void begin_planes(void){
    if(!++view_stamp){
        __builtin_memset(base_planes,0,sizeof base_planes);
        view_stamp=1;
    }
}
#endif

void R_ClearClipSegs (void)
{
    solidsegs[0].first = -0x7fffffff;
    solidsegs[0].last = -1;
    solidsegs[1].first = viewwidth;
    solidsegs[1].last = 0x7fffffff;
    newend = solidsegs+2;
#ifdef FD_RENDER_FAST
    begin_planes();
#endif
}

//
// R_AddLine
// Clips the given segment
// and adds any visible pieces to the line list.
//
// Projection only. Every replay reads current sector textures, light,
// sprite lists and wall openings. No texture pointer or pixel survives.
#ifdef FD_RENDER_FAST
#include "fdcamera.h"
static fd_camera_t cameras[MAXPLAYERS] __attribute__((section(".bss.fd_views")));
static fd_camera_t *recording;
static unsigned geometry_epoch;
const fd_camera_t *fd_camera_record(int slot)
{
    const fd_camera_t *c=&cameras[slot];
    return c->epoch==geometry_epoch && c->count && c!=recording ? c : NULL;
}
unsigned fd_rdp_replays,fd_rdp_recordings,fd_rdp_overflows;
void R_InvalidateProjections(void) { geometry_epoch++; }
static inline void record_projection(void *object,int x1,int x2)
{
    if(recording->count<PROJECTION_LIMIT)
        recording->list[recording->count++]=(fd_projection_t){object,x1,x2};
    else {
        // Continue the normal traversal and discard the partial recording.
        recording->count=0;
        recording=NULL;
        fd_rdp_overflows++;
    }
}
#endif
static void R_ClassifyLine(seg_t *line,int x1,int x2)
{
    // The first and last clip ranges extend to infinity. Never
    // classify an opening already hidden by one of these ranges.
    if (x2-1 <= solidsegs[0].last || x1 >= newend[-1].first)
        return;
    backsector = line->backsector;

    // Single sided line?
    if (!backsector)
	goto clipsolid;		

    // Closed door.
    if (backsector->ceilingheight <= frontsector->floorheight
	|| backsector->floorheight >= frontsector->ceilingheight)
	goto clipsolid;		

    // Window.
    if (backsector->ceilingheight != frontsector->ceilingheight
	|| backsector->floorheight != frontsector->floorheight)
	goto clippass;	
		
    // Reject empty lines used for triggers
    //  and special events.
    // Identical floor and ceiling on both sides,
    // identical light levels on both sides,
    // and no middle texture.
    if (backsector->ceilingpic == frontsector->ceilingpic
	&& backsector->floorpic == frontsector->floorpic
	&& backsector->lightlevel == frontsector->lightlevel
	&& curline->sidedef->midtexture == 0)
    {
	return;
    }
    
				
  clippass:
#ifdef FD_RENDER_FAST
    // With only the two outer sentinels there is precisely one opening.
    // The early test above already proved this intersection nonempty.
    if (newend==solidsegs+2) {
        if (x1<=solidsegs[0].last) x1=solidsegs[0].last+1;
        if (x2>solidsegs[1].first) x2=solidsegs[1].first;
        R_StoreWallRange(x1,x2-1);
        return;
    }
#endif
    R_ClipPassWallSegment (x1, x2-1);	
    return;
		
  clipsolid:
    R_ClipSolidWallSegment (x1, x2-1);
}

// Between the two edges of the screen. Never at the eye itself.
static inline __attribute__((always_inline)) boolean fd_ahead(float depth, float across)
{
    return depth > 1/1024.f && across <= depth && across >= -depth;
}
// The first column whose left edge is not to the left of a vertex
#define COLUMN_OF(across,depth) fd_up(eye.half + eye.half*(across)/(depth))
#define TURN_X(v) (float)(int)(((unsigned)(v).x<<FRACBITS)-vx)
#define TURN_Y(v) (float)(int)(((unsigned)(v).y<<FRACBITS)-vy)
// All lines of a subsector. Neighbors share a vertex most of the time, so its place
// and column stay for the next one.
static inline __attribute__((always_inline)) void R_AddLines (seg_t *line, int count, const fd_eye eye, const unsigned vx, const unsigned vy)
{
    float depth1 = 0, across1 = 0;
    int column1 = -1, known = ~line->v1.both;

    for (; count > 0 ; count--, line++)
    {
	if (known != line->v1.both)
	{
	    const float x = TURN_X(line->v1), y = TURN_Y(line->v1);
	    depth1 = x*eye.depth_x + y*eye.depth_y;
	    across1 = x*eye.across_x + y*eye.across_y;
	    column1 = -1;
	}
	const float x = TURN_X(line->v2), y = TURN_Y(line->v2);
	const float depth2 = x*eye.depth_x + y*eye.depth_y;
	const float across2 = x*eye.across_x + y*eye.across_y;
	const float area = depth1*across2 - depth2*across1;
	int column2 = -1;

	known = line->v2.both;
	// Back side? From the front, the first vertex is on the left.
	if (area > 0)
	{
	    const boolean left = fd_ahead(depth1, across1), right = fd_ahead(depth2, across2);
	    // With both ends off the screen, the line crosses all of it or none.
	    if (left | right || (across1 < 0 && across2 > 0))
	    {
		int x1 = 0, x2 = viewwidth;
		if (left)
		{
		    if (column1 < 0) column1 = COLUMN_OF(across1, depth1);
		    x1 = column1;
		}
		if (right) x2 = column2 = COLUMN_OF(across2, depth2);
		// Does it cross a column?
		if (x1 < x2)
		{
		    curline = line;
		    fd_facing.seg = line;
		    fd_facing.from.depth = depth1; fd_facing.from.across = across1;
		    fd_facing.along.depth = depth2-depth1; fd_facing.along.across = across2-across1;
		    fd_facing.area = area;
		    if (recording) record_projection(line, x1, x2);
		    R_ClassifyLine(line, x1, x2);
		}
	    }
	}
	depth1 = depth2; across1 = across2; column1 = column2;
    }
}


//
// R_CheckBBox
// Checks BSP node/subtree bounding box.
// Returns true
//  if some part of the bbox might be visible.
//
static inline __attribute__((always_inline)) boolean R_CheckBBox (const short *bspcoord, const fd_eye eye, const int vx, const int vy)
{
    // Find the corners of the box
    // that define the edges from current viewpoint.
    const int x0 = bspcoord[BOXLEFT]*FRACUNIT, x1 = bspcoord[BOXRIGHT]*FRACUNIT;
    const int y0 = bspcoord[BOXBOTTOM]*FRACUNIT, y1 = bspcoord[BOXTOP]*FRACUNIT;
    int ax, ay, bx, by;
    if (vy >= y1)
    {
	ax = x1; bx = x0;
	ay = vx > x0 && vx >= x1 ? y0 : y1;
	by = vx <= x0 ? y0 : y1;
    }
    else if (vy > y0)
    {
	if (vx <= x0)
	{
	    ax = bx = x0; ay = y1; by = y0;
	}
	else if (vx < x1)
	    return true;
	else
	{
	    ax = bx = x1; ay = y0; by = y1;
	}
    }
    else
    {
	ax = x0; bx = x1;
	ay = vx <= x0 ? y1 : y0;
	by = vx > x0 && vx >= x1 ? y1 : y0;
    }
#define TURN(name, px, py) \
    const float name##_x = (float)(int)((unsigned)(px)-(unsigned)vx), name##_y = (float)(int)((unsigned)(py)-(unsigned)vy); \
    const fd_spot name = {name##_x*eye.depth_x+name##_y*eye.depth_y, name##_x*eye.across_x+name##_y*eye.across_y}
    TURN(a, ax, ay);
    TURN(b, bx, by);
#undef TURN

    // Sitting on a line?
    const float area = a.depth*b.across - b.depth*a.across;
    if (area <= 0)
	return true;

    // A little wider than the box, so that rounding never hides a line that
    // touches its border.
    const float wide = 1+1/512.f, widea = a.depth*wide, wideb = b.depth*wide;
    const boolean left = a.depth > 0 && a.across <= widea && a.across >= -widea;
    const boolean right = b.depth > 0 && b.across <= wideb && b.across >= -wideb;
    if (!left && !right && (a.across >= 0 || b.across <= 0))
	return false;
    // The outside occluders grow monotonically. Is the box behind one of them? This
    // and the next question need no division.
    const float half = eye.half;
    const int first = solidsegs[0].last+1;
    cliprange_t *const end = newend;
    const int last = end[-1].first;
    if (right && half*b.across <= ((float)first-1/128.f-half)*b.depth)
	return false;
    if (left && half*a.across > ((float)(last-1)+1/128.f-half)*a.depth)
	return false;
    // Inside of a single opening, everything that is wider than a column shows.
    if (end == solidsegs+2 && !(left && right && half*area < (1+1/32.f)*a.depth*b.depth))
	return true;
    int sx1 = 0, sx2 = viewwidth;
    if (left)
    {
	sx1 = fd_up(half - 1/128.f + half*a.across/a.depth);
	if (sx1 < 0)
	    sx1 = 0;
    }
    if (right)
    {
	const int x = fd_up(half + 1/128.f + half*b.across/b.depth);
	if (x < sx2) sx2 = x;
    }

    // Does not cross a pixel.
    if (sx1 >= sx2)
	return false;
    if (sx2 <= first || sx1 >= last) return false;
    if (end == solidsegs+2) return true;
    sx2--;

    const cliprange_t *start = solidsegs;
    while (start->last < sx2)
	start++;
    // Does one range cover all of it?
    return !(sx1 >= start->first && sx2 <= start->last);
}



//
// R_Subsector
// Determine floor/ceiling planes.
// Add sprites of things in sector.
// Draw one or more line segments.
//
enum { CROWDS=1024 };
static sector_t *crowded[CROWDS] VIEW_DATA;     // seen in this view, with things in them
static int crowds;
static void R_VisitSector(void)
{
#ifdef FD_RENDER_FAST
    unsigned key=((unsigned long)frontsector >> 4) & (BASE_PLANE_SLOTS-1);
    base_planes_t *pair=&base_planes[key];
    if (pair->stamp==view_stamp && pair->sector==frontsector) {
        floorplane=pair->floor;
        ceilingplane=pair->ceiling;
        // R_AddSprites also visits a sector only once per camera.
        return;
    }
#endif
    if (frontsector->floorheight < viewz)
    {
	// A sector can have the sky over and under it. Both can show in one
	//  column, so they need a plane each.
	floorplane = R_FindPlane (frontsector->floorheight,
				  frontsector->floorpic,
				  frontsector->floorpic == skyflatnum ? -1 : frontsector->lightlevel);
    }
    else
	floorplane = NULL;
    
    if (frontsector->ceilingheight > viewz 
	|| frontsector->ceilingpic == skyflatnum)
    {
	ceilingplane = R_FindPlane (frontsector->ceilingheight,
				    frontsector->ceilingpic,
				    frontsector->lightlevel);
    }
    else
	ceilingplane = NULL;
		
#ifdef FD_RENDER_FAST
    *pair=(base_planes_t){frontsector,view_stamp,floorplane,ceilingplane};
#endif
    // Things wait for the end of the walk, so that their code does not push that of
    // the walls out of the instruction cache.
    if (frontsector->validcount != validcount)
    {
	if (crowds == CROWDS)
	    R_AddSprites (frontsector);
	else
	{
	    frontsector->validcount = validcount;
	    if (frontsector->thinglist)
		crowded[crowds++] = frontsector;
	}
    }
}



//
// RenderBSPNode
// Renders all subsectors below a given node, front to back.
// Just call with BSP root.
//
// The far sides that are still to come wait in a list. As calls within calls, the walk
// took 80 bytes of stack for each level, and its place there went up and down through
// a quarter of the data cache.
enum { DEEPEST=96 };                    // 57 in the maps of Freedoom
typedef struct { const short *box; int node; } far_side_t;
static far_side_t far_sides[DEEPEST] VIEW_DATA;
void R_RenderBSPNode (int node)
{
    far_side_t *top = far_sides;
    const fd_eye eye = fd_view;
    const int vx = viewx, vy = viewy;

    for (;;)
    {
	while (!(node & NF_SUBSECTOR))
	{
	    // Decide which side the view point is on.
	    // Axis-aligned partitions need only one coordinate. Preserve Doom's
	    // exact on-partition tie rule. Diagonal partitions still use the
	    // complete signed fixed-point routine.
	    const node_t *const bsp = nodes+node;
	    const int dx = bsp->dx, dy = bsp->dy;
	    int side;
	    if (!dx)
		side = vx <= bsp->x*FRACUNIT ? dy > 0 : dy < 0;
	    else if (!dy)
		side = vy <= bsp->y*FRACUNIT ? dx < 0 : dx > 0;
	    else
		side = R_PointOnSide (vx, vy, (node_t*)bsp);
	    // Recursively divide front space, and possibly divide back space.
	    if (top < far_sides+DEEPEST)
		*top++ = (far_side_t){bsp->bbox[side^1], bsp->children[side^1]};
	    node = bsp->children[side];
	}

	//
	// A subsector: determine floor/ceiling planes, add sprites of things in
	// sector and draw one or more line segments.
	//
	{
	    const subsector_t *const sub = subsectors+(node == -1 ? 0 : node&~NF_SUBSECTOR);
	    sscount++;
	    frontsector = sub->sector;
#ifdef FD_RENDER_FAST
	    if (recording) record_projection(frontsector,0,0);
#endif
	    R_VisitSector ();
	    R_AddLines (segs+sub->firstline, sub->numlines, eye, vx, vy);
	}

	do
	{
	    // The sentinels coalesce when every screen column is occluded.
	    if (top == far_sides || newend == solidsegs+1)
		return;
	    top--;
	} while (!R_CheckBBox (top->box, eye, vx, vy));
	node = top->node;
    }
}



#ifdef FD_RENDER_FAST
// Capture after two consecutive uses of the same horizontal camera.
// The first moving frame pays only a key check. BSP visibility depends
// on horizontal position and FOV, and on which portals are closed.
// Eye height, weapons, actors and dynamic lights are evaluated every view.
static void walk(int root,int slot)
{
    fd_camera_t *c=&cameras[slot];
    if(c->width==viewwidth && c->yaw==viewangle &&
       c->x==viewx && c->y==viewy && c->epoch==geometry_epoch) {
        if(c->count) {
            fd_rdp_replays++;
            const fd_projection_t *last=c->list+c->count;
            for(const fd_projection_t *r=c->list;r<last;r++){
                if(!r->end) {
                    sscount++;
                    frontsector=r->object;
                    R_VisitSector();
                } else {
                    curline=r->object;
                    R_ClassifyLine(curline,r->first,r->end);
                }
            }
            return;
        }
        recording=c;
        fd_rdp_recordings++;
    } else {
        c->x=viewx;c->y=viewy;c->yaw=viewangle;c->width=viewwidth;
        c->epoch=geometry_epoch;c->count=0;
    }
    R_RenderBSPNode(root);
    recording=NULL;
}
void R_RenderCamera(int root,int slot)
{
    crowds=0;
    walk(root,slot);
    for(int i=0;i<crowds;i++)R_ProjectThings(crowded[i]);
}
#endif
