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
//	Here is a core component: drawing the floors and ceilings,
//	 while maintaining a per column clipping list only.
//	Moreover, the sky areas have to be determined.
//
//-----------------------------------------------------------------------------


static const char
rcsid[] = "$Id: r_plane.c,v 1.4 1997/02/03 16:47:55 b1 Exp $";

#include <stdlib.h>
#include <stddef.h>

#include "i_system.h"
#include "z_zone.h"
#include "w_wad.h"

#include "doomdef.h"
#include "doomstat.h"

#include "r_local.h"
#include "r_sky.h"

#include "fdpixels.h"
#include "fdcache.h"
#include "fdfloor.h"
#include "fdripple.h"
#include "fdfloor_layout.h"

planefunction_t		floorfunc;
planefunction_t		ceilingfunc;

//
// opening
//

// Here comes the obnoxious "visplane".
visplane_t*		lastvisplane;
visplane_t*		floorplane;
visplane_t*		ceilingplane;

// Never submit this plane to the span pass. It retains clipping semantics
// for the rest of a view if either plane allocation path exhausts the pool.
static byte skipped_rows[2*SCREENWIDTH] __attribute__((aligned(16)));
static visplane_t skippedplane = {.top = skipped_rows};

// Only first occurrences belong to this index. Split planes share a key
// and stay out, preserving the exact first-match rule of the linear walk.
enum { PLANE_BUCKETS = 32 };
static unsigned short plane_head[PLANE_BUCKETS];
static unsigned short plane_link[MAXVISPLANES];


//
// Clip values are the solid pixel bounding the range.
//  floorclip starts out SCREENHEIGHT
//  ceilingclip starts out -1
//
short			fd_clips[2][SCREENWIDTH];

//
// R_InitPlanes
// Only at game startup.
//
void R_InitPlanes (void)
{
  // Doh!
}


// The liquids of a stored view, whole planes at a time. Their surface keeps
// moving while the camera stands still and everything else comes from the
// stored picture. One player has room for the widest rows, four for theirs.
enum { WET_PLANES=12, WET_ROWS=12 };
typedef struct { fixed_t height; short flat,first,last,light; } wet_plane;
typedef struct { unsigned count; wet_plane plane[WET_PLANES]; } wet_view;
#define LATE __attribute__((aligned(16),section("fd_late_bss,\"aw\",@nobits#")))
static wet_view wet[4] LATE;
static byte wet_rows[WET_ROWS*2*SCREENWIDTH] LATE;
static byte *wet_place(int slot,int i)
{
    return wet_rows+(slot*WET_PLANES+i)*2*fd_rows;
}
static void wet_record(int slot,const visplane_t *pl,int flat,int light)
{
    wet_view *w=wet+slot;
    // A count past the end tells fd_wet_stored that the record is unusable.
    if(w->count<WET_PLANES){
        w->plane[w->count]=(wet_plane){pl->height,flat,pl->minx,pl->maxx,light};
        byte *rows=wet_place(slot,w->count);
        const int n=pl->maxx-pl->minx+1;
        memcpy(rows+pl->minx,pl->top+pl->minx,n);
        memcpy(rows+fd_rows+pl->minx,pl->top+fd_rows+pl->minx,n);
    }
    w->count++;
}
// Can this view be stored? Not when its liquids overflowed the record.
int fd_wet_stored(int slot){return wet[slot].count<=WET_PLANES;}
int fd_wet_count(int slot){return wet[slot].count;}
// Draw the liquids of a restored view again. The caller has set up the view.
void fd_wet_redraw(int slot)
{
    const wet_view *w=wet+slot;
    fd_wall_submit();
    fd_canvas_attach();
    fd_floor_begin();
    for(unsigned i=0;i<w->count;i++){
        const wet_plane *p=w->plane+i;
        fd_floor_plane(wet_place(slot,i),p->first,p->last,abs(p->height-viewz),p->flat,p->light);
    }
}

//
// R_ClearPlanes
// At begining of frame.
//
void R_ClearPlanes (void)
{
    int		i;
    
    // opening / clipping determination
    for (i=0 ; i<viewwidth ; i++)
    {
	floorclip[i] = viewheight;
	ceilingclip[i] = -1;
    }

    memset(plane_head, 0, sizeof(plane_head));
    lastvisplane = visplanes;
    lastopening = openings;
    
}




// Mark every column of a new plane empty. The rows start on a cache line
// and every view is a multiple of 16 columns wide.
_Static_assert(sizeof(visplane_t) == (sizeof(void*) == 4 ? 16 : 32), "a visplane fits into a cache line");
static inline void fd_open_plane (visplane_t* pl)
{
    pl->top = fd_rows_of (pl);
#if defined(__mips__) && __mips >= 3
    typedef unsigned long long __attribute__((may_alias)) wide;
    byte *p = pl->top, *end = p + fd_rows;
    do {
        FD_CLAIM(p);
        ((wide *)p)[0] = ~0ull;
        ((wide *)p)[1] = ~0ull;
        p += 16;
    } while (p < end);
#else
    memset (pl->top,0xff,viewwidth);
#endif
}

//
// R_FindPlane
//
visplane_t*
R_FindPlane
( fixed_t	height,
  int		picnum,
  int		lightlevel )
{
    visplane_t*	check;
	
    if (picnum == skyflatnum)
    {
	height = 0;			// all skys map together
	lightlevel = lightlevel < 0;    // but for those underfoot
    }
	
    unsigned int h = ((unsigned)picnum ^ ((unsigned)height >> 19) ^
                      ((unsigned)lightlevel >> 4)) & (PLANE_BUCKETS - 1);
    for (unsigned int n = plane_head[h]; n; n = plane_link[n-1])
    {
        check = &visplanes[n-1];
        if (height == check->height && picnum == check->picnum &&
            lightlevel == check->lightlevel)
            return check;
    }
    if (lastvisplane == visplanes_end)
        return &skippedplane;

    check = lastvisplane++;
    unsigned int idx = check - visplanes;
    plane_link[idx] = plane_head[h];
    plane_head[h] = idx + 1;

    check->height = height;
    check->picnum = picnum;
    check->lightlevel = lightlevel;
    check->minx = SCREENWIDTH;
    check->maxx = -1;
    
    fd_open_plane (check);
		
    return check;
}


//
// R_CheckPlane
//
visplane_t*
R_CheckPlane
( visplane_t*	pl,
  int		start,
  int		stop )
{
    int		intrl;
    int		intrh;
    int		unionl;
    int		unionh;
    int		x;
	
    if (pl == &skippedplane)
	return pl;

    if (start < pl->minx)
    {
	intrl = pl->minx;
	unionl = start;
    }
    else
    {
	unionl = pl->minx;
	intrl = start;
    }
	
    if (stop > pl->maxx)
    {
	intrh = pl->maxx;
	unionh = stop;
    }
    else
    {
	unionh = pl->maxx;
	intrh = stop;
    }

    for (x=intrl ; x<= intrh ; x++)
	if (pl->top[x] != 0xff)
	    break;

    if (x > intrh)
    {
	pl->minx = unionl;
	pl->maxx = unionh;

	// use the same one
	return pl;		
    }
	
    // Splits, just like new planes, must fit before any fields are written.
    if (lastvisplane == visplanes_end)
	return &skippedplane;

    // make a new visplane
    lastvisplane->height = pl->height;
    lastvisplane->picnum = pl->picnum;
    lastvisplane->lightlevel = pl->lightlevel;
    
    pl = lastvisplane++;
    pl->minx = start;
    pl->maxx = stop;

    fd_open_plane (pl);
		
    return pl;
}


// The sky comes first, behind everything else, down to where it ended in the
// previous picture of this view and a little further. Walls then stand in
// front of it with an edge of their own for every pixel.
enum { SKY_SPARE=19, SKY_SURE=10 };
byte fd_sky_last[MAXPLAYERS];
int fd_sky_rows;                // lines that hold the sky already
void R_BeginSky (int slot)
{
    fd_sky_rows = fd_sky_last[slot] < viewheight ? fd_sky_last[slot] : viewheight;
    if (fd_sky_rows)
	fd_wall_sky(0, viewwidth-1, 0, fd_sky_rows-1);
}
// Once the walls are known, add what the first pass did not reach. That is
// the whole sky when it comes into view.
void R_DrawSky (int slot)
{
    const int rows = fd_rows;
    int lowest = -1;
    for (const visplane_t *pl = visplanes ; pl < lastvisplane ; pl++)
    {
	if (pl->picnum != skyflatnum)
	    continue;
	for (int x=pl->minx ; x <= pl->maxx ; x++)
	{
	    const int top = pl->top[x], bottom = pl->top[x+rows];
	    if (top == 255 || top > bottom)
		continue;
	    if (bottom > lowest)
		lowest = bottom;
	    if (bottom < fd_sky_rows-SKY_SURE)
		continue;
	    const int first = x;
	    while (x < pl->maxx && pl->top[x+1] == top && pl->top[x+1+rows] == bottom)
		x++;
	    fd_wall_sky(first, x, top, bottom);
	}
    }
    fd_sky_last[slot] = lowest < 0 ? 0 : lowest+1+SKY_SPARE;
}

//
// R_DrawPlanes
// At the end of each frame.
// Queues every floor and ceiling. The RSP does the rest.
//
void R_DrawPlanes (void)
{
    extern int fd_scene_armed(int);
    const int slot = viewplayer-players;
    const int record = fd_scene_armed(slot);

    wet[slot].count = 0;
    fd_canvas_attach();
    fd_floor_begin();
    for (const visplane_t *pl = visplanes ; pl < lastvisplane ; pl++)
    {
	if (pl->minx > pl->maxx || pl->picnum == skyflatnum)
	    continue;

	int light = (pl->lightlevel >> LIGHTSEGSHIFT)+extralight;
	if (light >= LIGHTLEVELS)
	    light = LIGHTLEVELS-1;
	if (light < 0)
	    light = 0;
	// The darkest level of this light, as in R_InitLightTables. The RSP
	//  subtracts what is close to the eye.
	light = (LIGHTLEVELS-1-light)*2*NUMCOLORMAPS/LIGHTLEVELS;
	if (fixedcolormap)
	    light = 128 | (fixedcolormap-colormaps)>>8;

	const int flat = flattranslation[pl->picnum];
	fd_floor_plane(pl->top, pl->minx, pl->maxx, abs(pl->height-viewz), flat, light);
	if (record && fd_liquid[flat])
	    wet_record(slot, pl, flat, light);
    }
}
