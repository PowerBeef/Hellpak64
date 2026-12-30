#include "fdclock.h"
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
//	Rendering main loop and setup functions,
//	 utility functions (BSP, geometry, trigonometry).
//	See tables.c, too.
//
//-----------------------------------------------------------------------------


static const char rcsid[] = "$Id: r_main.c,v 1.5 1997/02/03 22:45:12 b1 Exp $";



#include <stdlib.h>
#include <math.h>


#include "doomdef.h"
#include "d_net.h"

#include "m_bbox.h"

#include "fdview.h"
#include "r_local.h"
#include "fdvisibility.h"
#include "r_sky.h"
#include "fdmotion.h"
#include "fdpixels.h"
#include "fdlayout.h"
#include "fdfloor.h"





// Fineangles in the SCREENWIDTH wide window.
#define FIELDOFVIEW		2048	



int			viewangleoffset;

// increment every time a check is made
int			validcount = 1;		


lighttable_t*		fixedcolormap;
int			fd_view_inverse;
#include "fdtone.h"

int			centerx;
int			centery;

fixed_t			centerxfrac;
fixed_t			centeryfrac;
fixed_t			projection;

// just for profiling purposes
int			framecount;	

int			sscount;
int			linecount;
int			loopcount;

fixed_t			viewx;
fixed_t			viewy;
fixed_t			viewz;

angle_t			viewangle;

fixed_t			viewcos;
fixed_t			viewsin;

player_t*		viewplayer;

// 0 = high, 1 = low
int			detailshift;	

//
// precalculated math tables
//
angle_t			clipangle;

// The viewangletox[viewangle + FINEANGLES/4] lookup
// maps the visible view angles to screen X coordinates,
// flattening the arc to a flat projection plane.
// There will be many angles mapped to the same X. 
int			viewangletox[FINEANGLES/2];

// The xtoviewangleangle[] table maps a screen pixel
// to the lowest viewangle that maps back to x ranges
// from clipangle to -clipangle.
angle_t			xtoviewangle[SCREENWIDTH+1];


// UNUSED.
// The finetangentgent[angle+FINEANGLES/4] table
// holds the fixed_t tangent values for view angles,
// ranging from MININT to 0 to MAXINT.
// fixed_t		finetangent[FINEANGLES/2];

// fixed_t		finesine[5*FINEANGLES/4];
fixed_t*		finecosine = &finesine[FINEANGLES/4];



// bumped light from gun blasts
int			extralight;			






//
// R_AddPointToBox
// Expand a given bbox
// so that it encloses a given point.
//
void
R_AddPointToBox
( int		x,
  int		y,
  fixed_t*	box )
{
    if (x< box[BOXLEFT])
	box[BOXLEFT] = x;
    if (x> box[BOXRIGHT])
	box[BOXRIGHT] = x;
    if (y< box[BOXBOTTOM])
	box[BOXBOTTOM] = y;
    if (y> box[BOXTOP])
	box[BOXTOP] = y;
}


//
// R_PointOnSide
// Traverse BSP (sub) tree,
//  check point against partition plane.
// Returns side 0 (front) or 1 (back).
//
int
R_PointOnSide
( fixed_t	x,
  fixed_t	y,
  node_t*	node )
{
    fixed_t	dx;
    fixed_t	dy;
    fixed_t	left;
    fixed_t	right;
	
    if (!(node->dx*FRACUNIT))
    {
	if (x <= (node->x*FRACUNIT))
	    return (node->dy*FRACUNIT) > 0;
	
	return (node->dy*FRACUNIT) < 0;
    }
    if (!(node->dy*FRACUNIT))
    {
	if (y <= (node->y*FRACUNIT))
	    return (node->dx*FRACUNIT) < 0;
	
	return (node->dx*FRACUNIT) > 0;
    }
	
    dx = (x - (node->x*FRACUNIT));
    dy = (y - (node->y*FRACUNIT));
	
    // Try to quickly decide by looking at sign bits.
    if ( ((node->dy*FRACUNIT) ^ (node->dx*FRACUNIT) ^ dx ^ dy)&0x80000000 )
    {
	if  ( ((node->dy*FRACUNIT) ^ dx) & 0x80000000 )
	{
	    // (left is negative)
	    return 1;
	}
	return 0;
    }

    left = FixedMul ( (node->dy*FRACUNIT)>>FRACBITS , dx );
    right = FixedMul ( dy , (node->dx*FRACUNIT)>>FRACBITS );
	
    if (right < left)
    {
	// front side
	return 0;
    }
    // back side
    return 1;			
}


int
R_PointOnSegSide
( fixed_t	x,
  fixed_t	y,
  seg_t*	line )
{
    fixed_t	lx;
    fixed_t	ly;
    fixed_t	ldx;
    fixed_t	ldy;
    fixed_t	dx;
    fixed_t	dy;
    fixed_t	left;
    fixed_t	right;
	
    lx = line->v1.x*FRACUNIT;
    ly = line->v1.y*FRACUNIT;
	
    ldx = line->v2.x*FRACUNIT - lx;
    ldy = line->v2.y*FRACUNIT - ly;
	
    if (!ldx)
    {
	if (x <= lx)
	    return ldy > 0;
	
	return ldy < 0;
    }
    if (!ldy)
    {
	if (y <= ly)
	    return ldx < 0;
	
	return ldx > 0;
    }
	
    dx = (x - lx);
    dy = (y - ly);
	
    // Try to quickly decide by looking at sign bits.
    if ( (ldy ^ ldx ^ dx ^ dy)&0x80000000 )
    {
	if  ( (ldy ^ dx) & 0x80000000 )
	{
	    // (left is negative)
	    return 1;
	}
	return 0;
    }

    left = FixedMul ( ldy>>FRACBITS , dx );
    right = FixedMul ( dy , ldx>>FRACBITS );
	
    if (right < left)
    {
	// front side
	return 0;
    }
    // back side
    return 1;			
}


//
// R_PointToAngle
// To get a global angle from cartesian coordinates,
//  the coordinates are flipped until they are in
//  the first octant of the coordinate system, then
//  the y (<=x) is scaled and divided by x to get a
//  tangent (slope) value which is looked up in the
//  tantoangle[] table.

//




angle_t
R_PointToAngle
( fixed_t	x,
  fixed_t	y )
{	
    // Fold all octants into one division. Preserve SlopeDiv's exact
    // rounding, including the near-origin saturation and one-unit biases.
    unsigned dx = (unsigned)x - viewx, dy = (unsigned)y - viewy;
    if (!(dx | dy)) return 0;
    unsigned ax = (int)dx < 0 ? -dx : dx;
    unsigned ay = (int)dy < 0 ? -dy : dy;
    unsigned major = ax > ay ? ax : ay;
    unsigned minor = ax > ay ? ay : ax;
    unsigned slope = major < 512 ? SLOPERANGE : (minor << 3) / (major >> 8);
    angle_t a = tantoangle[slope > SLOPERANGE ? SLOPERANGE : slope];
    if (ax > ay)
    {
        if ((int)dx < 0)
            return (int)dy < 0 ? ANG180 + a : ANG180 - 1 - a;
        return (int)dy < 0 ? -a : a;
    }
    if ((int)dy < 0)
        return (int)dx < 0 ? ANG270 - 1 - a : ANG270 + a;
    return (int)dx < 0 ? ANG90 + a : ANG90 - 1 - a;
}


angle_t
R_PointToAngle2
( fixed_t	x1,
  fixed_t	y1,
  fixed_t	x2,
  fixed_t	y2 )
{	
    viewx = x1;
    viewy = y1;
    
    return R_PointToAngle (x2, y2);
}


//
// R_InitPointToAngle
//
void R_InitPointToAngle (void)
{
    // UNUSED - now getting from tables.c
#if 0
    int	i;
    long	t;
    float	f;
//
// slope (tangent) to angle lookup
//
    for (i=0 ; i<=SLOPERANGE ; i++)
    {
	f = atan( (float)i/SLOPERANGE )/(3.141592657*2);
	t = 0xffffffff*f;
	tantoangle[i] = t;
    }
#endif
}


//
// R_InitTables
//
void R_InitTables (void)
{
    // UNUSED: now getting from tables.c
#if 0
    int		i;
    float	a;
    float	fv;
    int		t;
    
    // viewangle tangent table
    for (i=0 ; i<FINEANGLES/2 ; i++)
    {
	a = (i-FINEANGLES/4+0.5)*PI*2/FINEANGLES;
	fv = FRACUNIT*tan (a);
	t = fv;
	finetangent[i] = t;
    }
    
    // finesine table
    for (i=0 ; i<5*FINEANGLES/4 ; i++)
    {
	// OPTIMIZE: mirror...
	a = (i+0.5)*PI*2/FINEANGLES;
	t = FRACUNIT*sin (a);
	finesine[i] = t;
    }
#endif

}



//
// R_InitTextureMapping
//
void R_InitTextureMapping (void)
{
    int			i;
    int			x;
    int			t;
    fixed_t		focallength;
    // For each pixel, however wide a column is. Only the sky asks.
    const int		width = scaledviewwidth;
    const fixed_t	middle = width<<(FRACBITS-1);
    
    // Use tangent table to generate viewangletox:
    //  viewangletox will give the next greatest x
    //  after the view angle.
    //
    // Calc focallength
    //  so FIELDOFVIEW angles covers SCREENWIDTH.
    focallength = FixedDiv (middle,
			    finetangent[FINEANGLES/4+FIELDOFVIEW/2] );
	
    for (i=0 ; i<FINEANGLES/2 ; i++)
    {
	if (finetangent[i] > FRACUNIT*2)
	    t = -1;
	else if (finetangent[i] < -FRACUNIT*2)
	    t = width+1;
	else
	{
	    t = FixedMul (finetangent[i], focallength);
	    t = (middle - t+FRACUNIT-1)>>FRACBITS;

	    if (t < -1)
		t = -1;
	    else if (t>width+1)
		t = width+1;
	}
	viewangletox[i] = t;
    }
    
    // Scan viewangletox[] to generate xtoviewangle[]:
    //  xtoviewangle will give the smallest view angle
    //  that maps to x.	
    // The smallest qualifying index can only increase as x drops.
    i = 0;
    for (x=width; x>=0; --x)
    {
	while (viewangletox[i]>x)
	    i++;
	xtoviewangle[x] = (i<<ANGLETOFINESHIFT)-ANG90;
    }
    
    // Take out the fencepost cases from viewangletox.
    for (i=0 ; i<FINEANGLES/2 ; i++)
    {
	if (viewangletox[i] == -1)
	    viewangletox[i] = 0;
	else if (viewangletox[i] == width+1)
	    viewangletox[i]  = width;
    }
	
    clipangle = xtoviewangle[0];
}



//
// R_SetViewSize
// Do not really change anything here,
//  because it might be in the middle of a refresh.
// The change will take effect next refresh.
//
boolean		setsizeneeded;
int		setblocks;
int		setdetail;


void
R_SetViewSize
( int		blocks,
  int		detail )
{
    setsizeneeded = true;
    setblocks = blocks;
    setdetail = detail;
}


//
// R_SetColumns
// Columns of one pixel (0) or two (1). With several players they are pairs. A
//  single one gets the finer ones, except where a view has so many walls that the
//  picture would take too long. The number of walls in the last picture decides,
//  not the time, so that the same game shows the same pictures everywhere.
//
extern int	fd_pads;
enum { HEAVY_VIEW = 110, LIGHT_VIEW = 95 };
static int	walls_seen;

static void R_SetColumns (int shift)
{
#ifdef FD_PAIRS
    shift = 1;                                  // to compare the two
#endif
    detailshift = shift;
    viewwidth = scaledviewwidth>>detailshift;
    centerx = viewwidth/2;
    centerxfrac = centerx<<FRACBITS;
    projection = centerxfrac;
    // psprite scales. Split views show a weapon at half its size.
    pspritescale = (fd_pads > 1 ? FRACUNIT/2 : FRACUNIT)>>detailshift;
    pspriteiscale = FixedDiv (FRACUNIT, pspritescale);
}

//
// R_ExecuteSetViewSize
//
void R_ExecuteSetViewSize (void)
{
    int		i;

    setsizeneeded = false;

    scaledviewwidth = SCREENWIDTH;
    
    // The RDP draws the view straight into the output, line by line.
    if (fd_pads > 1)
        scaledviewwidth = fd_pads == 2 ? 320 : 160;
    viewheight = fd_pads > 1 ? FD_PANE_VIEW : FD_VIEW_LINES;
    centery = fd_pads > 1 ? FD_PANE_MIDDLE : FD_VIEW_MIDDLE;
    centeryfrac = centery<<FRACBITS;
    walls_seen = 0;
    R_SetColumns (fd_pads > 1);
    R_InitTextureMapping ();
    // thing clipping
    for (i=0 ; i<SCREENWIDTH ; i++)
	screenheightarray[i] = viewheight;
	
    fd_tone_setup ();
}



//
// R_Init
//
extern int	detailLevel;
extern int	screenblocks;



void R_Init (void)
{
    R_InitData ();
    printf ("\nR_InitData");
    R_InitPointToAngle ();
    printf ("\nR_InitPointToAngle");
    R_InitTables ();
    // viewwidth / viewheight / detailLevel are set by the defaults
    printf ("\nR_InitTables");

    R_SetViewSize (screenblocks, detailLevel);
    R_InitPlanes ();
    printf ("\nR_InitPlanes");
    R_InitSkyMap ();
    printf ("\nR_InitSkyMap");
    R_InitTranslationTables ();
    printf ("\nR_InitTranslationsTables");
	
    framecount = 0;
}


//
// R_PointInSubsector
//
subsector_t*
R_PointInSubsector
( fixed_t	x,
  fixed_t	y )
{
    node_t*	node;
    int		side;
    int		nodenum;

    // single subsector is a special case
    if (!numnodes)				
	return subsectors;
		
    nodenum = numnodes-1;

    while (! (nodenum & NF_SUBSECTOR) )
    {
	node = &nodes[nodenum];
	side = R_PointOnSide (x, y, node);
	nodenum = node->children[side];
    }
	
    return &subsectors[nodenum & ~NF_SUBSECTOR];
}



// Turning has many more steps than the sine table.
fd_eye fd_view;
void fd_view_setup (void)
{
    const float angle = (int)viewangle*(6.2831853f/4294967296.f);
    const float sine = sinf(angle), cosine = cosf(angle);
    viewsin = (int)(sine*65536.f);
    viewcos = (int)(cosine*65536.f);
    // Columns count from the middle, as in R_InitTextureMapping. The screen
    // ends a hair beyond 45 degrees.
    const float focal = FixedDiv(centerxfrac, finetangent[FINEANGLES/4+FIELDOFVIEW/2])*(1/65536.f);
    const float wide = focal/centerx;
    fd_view.depth_x = cosine*(1/65536.f);
    fd_view.depth_y = sine*(1/65536.f);
    fd_view.across_x = sine*(wide/65536.f);
    fd_view.across_y = -cosine*(wide/65536.f);
    fd_view.half = centerx;
    fd_view.pixel = 1.f/(centerx<<detailshift);
    fd_view.scale = centerx<<detailshift;
    fd_view.change = fd_view.pixel*fd_view.scale*(1/3.f);
}

//
// R_SetupFrame
//
void R_SetupFrame (player_t* player)
{		
    viewplayer = player;
    fd_motion_view(player,&viewx,&viewy,&viewz,&viewangle);
    viewangle += viewangleoffset;
    extralight = player->extralight;
    
    fd_view_setup();
	
    sscount = 0;
	
    if (player->fixedcolormap)
    {
	fixedcolormap =
	    colormaps
	    + player->fixedcolormap*256*sizeof(lighttable_t);
	
	fd_wall_tone = &fd_tone_full;
    }
    else
	fixedcolormap = 0;
    // Goggles show the full light, too. Doom takes one level less.
    fd_view_inverse = player->fixedcolormap == NUMCOLORMAPS;
		
    framecount++;
    validcount++;
}



extern player_t players[];
extern void fd_face_none(void),R_RenderCamera(int,int),R_BeginSky(int),R_DrawSky(int);
#include "fdsprite.h"
extern int fd_scene_try(int);
extern void fd_scene_store(int),fd_light_begin(int),fd_light_view(player_t*);
// Everything but sprites and grates. The CPU walks the map and clips. The RDP
// and the RSP draw, and are still at it when this returns.
static void fd_draw_world(int slot)
{
    fd_face_none();
    R_ClearClipSegs();
    R_ClearDrawSegs();
    R_ClearPlanes();
    fd_wall_begin();
    R_BeginSky(slot);
    FD_PHASE(bsp,R_RenderCamera(numnodes-1,slot));
    FD_PHASE(submit,R_DrawSky(slot);fd_wall_submit());
    FD_PHASE(planes,R_DrawPlanes());
}
#ifdef FD_CHECK_GAPS
#include "fdgaps.inc"
#endif

// Wait until the RDP has finished the view of a bank. Its half of the pools
// and its textures are free again.
void R_FinishView (int bank)
{
    const int now=fd_bank;
    fd_bank=bank;
    FD_PHASE(walljoin,fd_wall_join());
    fd_floor_done();
    fd_sprite_done();
    fd_bank=now;
}

//
// The CPU gives the RDP all of a view and goes on, while the RDP still draws.
//  With several players two views are in the works at a time. Each has a bank:
//  half of the pools and of the command memory.
//
void R_RenderView (player_t* player, int bank, int banks)
{
    FD_BEGIN(camera);
    R_FinishView (bank);
    if (banks == 1)
    {
	const int pairs = walls_seen > (detailshift ? LIGHT_VIEW : HEAVY_VIEW);
	if (pairs != detailshift)
	    R_SetColumns (pairs);
    }
    fd_pool_use(bank, banks);
    R_SetupFrame (player);

    // Clear buffers.
    R_ClearSprites ();
    
    // check for new console commands.
    NetUpdate ();

    const int slot=(int)(player-players);
    fd_begin_visibility(slot);
    const int reused=fd_scene_try(slot);
    if(fd_scene_armed(slot))fd_capture_all();
#ifdef FD_CHECK_GAPS
    if(!reused)fd_check_gaps(slot);
#endif
    if(!reused){fd_light_begin(slot);fd_draw_world(slot);}
#ifdef FD_CHECK_FLOORS
    extern void fd_floor_check(void);
    fd_canvas_rest();fd_floor_check();
#endif
    fd_masked_begin();
    if(!reused)fd_scene_store(slot);
    fd_capture=NULL;
    walls_seen = ds_p-drawsegs;
    NetUpdate ();
    FD_PHASE(sort,R_SortVisSprites());
    FD_PHASE(depth,fd_light_view(player));
#ifdef FD_SWEEP
    {
        extern unsigned fd_sweep[16];
        extern visplane_t *lastvisplane;
        const unsigned used[]={ds_p-drawsegs,lastopening-openings,vissprite_p-vissprites,lastvisplane-visplanes};
        for(int i=0;i<4;i++)if(used[i]>fd_sweep[4+i])fd_sweep[4+i]=used[i];
    }
#endif
    FD_PHASE(masked,R_DrawMasked(reused));
    if(banks>1)
    {
	const short x=centerx<<detailshift,y=centery;
	const short dots[4][2]={{x-2,y},{x+2,y},{x,y-2},{x,y+2}};
	fd_canvas_dots(dots,4);
    }
    fd_wall_submit();
    fd_canvas_finish();
    FD_END(camera);

    // Check for new console commands.
    NetUpdate ();				
}

//
// R_RenderPlayerView
//
void R_RenderPlayerView (player_t* player)
{	
    fd_canvas_begin ();
    fd_canvas_place (0, 0);
    R_RenderView (player, 0, 1);
}
