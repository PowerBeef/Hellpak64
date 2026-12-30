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
static inline __attribute__((always_inline)) void R_AddLines (seg_t *line, int count)
{
    const fd_eye eye = fd_view;
    const unsigned vx = viewx, vy = viewy;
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
int	checkcoord[12][4] =
{
    {3,0,2,1},
    {3,0,2,0},
    {3,1,2,0},
    {0},
    {2,0,2,1},
    {0,0,0,0},
    {3,1,3,0},
    {0},
    {2,0,3,1},
    {2,1,3,1},
    {2,1,3,0}
};


boolean R_CheckBBox (const short*	bspcoord)
{
    int			boxx;
    int			boxy;
    int			boxpos;

    cliprange_t*	start;

    int			sx1;
    int			sx2;
    
    // Find the corners of the box
    // that define the edges from current viewpoint.
    if (viewx <= (bspcoord[BOXLEFT]*FRACUNIT))
	boxx = 0;
    else if (viewx < (bspcoord[BOXRIGHT]*FRACUNIT))
	boxx = 1;
    else
	boxx = 2;
		
    if (viewy >= (bspcoord[BOXTOP]*FRACUNIT))
	boxy = 0;
    else if (viewy > (bspcoord[BOXBOTTOM]*FRACUNIT))
	boxy = 1;
    else
	boxy = 2;
		
    boxpos = (boxy<<2)+boxx;
    if (boxpos == 5)
	return true;
	
    const int *corner = checkcoord[boxpos];
    const fd_spot a = fd_turn((unsigned)(bspcoord[corner[0]]*FRACUNIT)-viewx, (unsigned)(bspcoord[corner[1]]*FRACUNIT)-viewy);
    const fd_spot b = fd_turn((unsigned)(bspcoord[corner[2]]*FRACUNIT)-viewx, (unsigned)(bspcoord[corner[3]]*FRACUNIT)-viewy);

    // Sitting on a line?
    const float area = a.depth*b.across - b.depth*a.across;
    if (area <= 0)
	return true;

    // A little wider than the box, so that rounding never hides a line that
    // touches its border.
    const float wide = 1+1/512.f;
    const boolean left = a.depth > 0 && a.across <= a.depth*wide && a.across >= -a.depth*wide;
    const boolean right = b.depth > 0 && b.across <= b.depth*wide && b.across >= -b.depth*wide;
    if (!left && !right && (a.across >= 0 || b.across <= 0))
	return false;
    // The outside occluders grow monotonically. Is the box behind one of them? This
    // and the next question need no division.
    const float half = fd_view.half;
    if (right && half*b.across <= (solidsegs[0].last+1-1/128.f-half)*b.depth)
	return false;
    if (left && half*a.across > (newend[-1].first-1+1/128.f-half)*a.depth)
	return false;
    // Inside of a single opening, everything that is wider than a column shows.
    if (newend == solidsegs+2 && !(left && right && half*area < (1+1/32.f)*a.depth*b.depth))
	return true;
    sx1 = 0;
    sx2 = viewwidth;
    if (left)
	sx1 = fd_up(fd_view.half - 1/128.f + fd_view.half*a.across/a.depth);
    if (right)
    {
	const int x = fd_up(fd_view.half + 1/128.f + fd_view.half*b.across/b.depth);
	if (x < sx2) sx2 = x;
    }
    if (sx1 < 0)
	sx1 = 0;

    // Does not cross a pixel.
    if (sx1 >= sx2)
	return false;
    if (sx2 <= solidsegs[0].last+1 || sx1 >= newend[-1].first) return false;
    if (newend == solidsegs+2) return true;
    sx2--;
	
    start = solidsegs;
    while (start->last < sx2)
	start++;
    
    if (sx1 >= start->first
	&& sx2 <= start->last)
    {
	// The clippost contains the new span.
	return false;
    }

    return true;
}



//
// R_Subsector
// Determine floor/ceiling planes.
// Add sprites of things in sector.
// Draw one or more line segments.
//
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
    R_AddSprites (frontsector);	

}
void R_Subsector (int num)
{
    int			count;
    seg_t*		line;
    subsector_t*	sub;
	
#ifdef RANGECHECK
    if (num>=numsubsectors)
	I_Error ("R_Subsector: ss %i with numss = %i",
		 num,
		 numsubsectors);
#endif

    sscount++;
    sub = &subsectors[num];
    frontsector = sub->sector;
    count = sub->numlines;
    line = &segs[sub->firstline];

#ifdef FD_RENDER_FAST
    if(recording) record_projection(frontsector,0,0);
#endif
    R_VisitSector();
    R_AddLines(line, count);
}




//
// RenderBSPNode
// Renders all subsectors below a given node,
//  traversing subtree recursively.
// Just call with BSP root.
void R_RenderBSPNode (int bspnum)
{
    node_t*	bsp;
    int		side;

    // Found a subsector?
    if (bspnum & NF_SUBSECTOR)
    {
	if (bspnum == -1)			
	    R_Subsector (0);
	else
	    R_Subsector (bspnum&(~NF_SUBSECTOR));
	return;
    }
		
    bsp = &nodes[bspnum];
    
    // Decide which side the view point is on.
    // Axis-aligned partitions need only one coordinate. Preserve Doom's
    // exact on-partition tie rule. Diagonal partitions still use the
    // complete signed fixed-point routine.
    if(!(bsp->dx*FRACUNIT))
        side=viewx<=(bsp->x*FRACUNIT) ? (bsp->dy*FRACUNIT)>0 : (bsp->dy*FRACUNIT)<0;
    else if(!(bsp->dy*FRACUNIT))
        side=viewy<=(bsp->y*FRACUNIT) ? (bsp->dx*FRACUNIT)<0 : (bsp->dx*FRACUNIT)>0;
    else
        side=R_PointOnSide(viewx,viewy,bsp);

    // Recursively divide front space.
    R_RenderBSPNode (bsp->children[side]); 

    // Possibly divide back space.
    // The sentinels coalesce when every screen column is occluded.
    if (newend != solidsegs + 1 && R_CheckBBox (bsp->bbox[side^1]))	
	R_RenderBSPNode (bsp->children[side^1]);
}



#ifdef FD_RENDER_FAST
// Capture after two consecutive uses of the same horizontal camera.
// The first moving frame pays only a key check. BSP visibility depends
// on horizontal position and FOV, and on which portals are closed.
// Eye height, weapons, actors and dynamic lights are evaluated every view.
void R_RenderCamera(int root,int slot)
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
#endif
