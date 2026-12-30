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
//	Refresh of things, i.e. objects represented by sprites.
//
//-----------------------------------------------------------------------------


static const char
rcsid[] = "$Id: r_things.c,v 1.5 1997/02/03 16:47:56 b1 Exp $";


#include <stdio.h>
#include <stdlib.h>


#include "doomdef.h"
#include "m_swap.h"

#include "i_system.h"
#include "z_zone.h"
#include "w_wad.h"

#include "r_local.h"

#include "doomstat.h"
#include "fdsprite.h"
#include "fdtone.h"

#include "fdmotion.h"
#ifdef FD_RENDER_FAST
#include "fdpixels.h"
#include "fdhalo.h"
#include "fdground.h"
#endif

#define MINZ				(FRACUNIT*4)
#define BASEYCENTER			100

//void R_DrawColumn (void);
//void R_DrawFuzzColumn (void);



typedef struct
{
    int		x1;
    int		x2;
	
    int		column;
    int		topclip;
    int		bottomclip;

} maskdraw_t;



//
// Sprite rotation 0 is facing the viewer,
//  rotation 1 is one angle turn CLOCKWISE around the axis.
// This is not the same as the angle,
//  which increases counter clockwise (protractor).
// There was a lot of stuff grabbed wrong, so I changed it...
//
fixed_t		pspritescale;
fixed_t		pspriteiscale;

static const fd_tone *spritetone;
static fixed_t	spritefloor;

// constant arrays
//  used for psprite clipping and initializing clipping
short		negonearray[SCREENWIDTH];
short		screenheightarray[SCREENWIDTH];


//
// INITIALIZATION FUNCTIONS
//

// variables used to look up
//  and range check thing_t sprites patches
spritedef_t*	sprites;
int		numsprites;

spriteframe_t	sprtemp[29];
int		maxframe;
char*		spritename;




//
// R_InstallSpriteLump
// Local function for R_InitSprites.
//
void
R_InstallSpriteLump
( int		lump,
  unsigned	frame,
  unsigned	rotation,
  boolean	flipped )
{
    int		r;
	
    if (frame >= 29 || rotation > 8)
	I_Error("R_InstallSpriteLump: "
		"Bad frame characters in lump %i", lump);
	
    if ((int)frame > maxframe)
	maxframe = frame;
		
    if (rotation == 0)
    {
	// the lump should be used for all rotations
	if (sprtemp[frame].rotate == false)
	    I_Error ("R_InitSprites: Sprite %s frame %c has "
		     "multip rot=0 lump", spritename, 'A'+frame);

	if (sprtemp[frame].rotate == true)
	    I_Error ("R_InitSprites: Sprite %s frame %c has rotations "
		     "and a rot=0 lump", spritename, 'A'+frame);
			
	sprtemp[frame].rotate = false;
	for (r=0 ; r<8 ; r++)
	{
	    sprtemp[frame].lump[r] = lump - firstspritelump;
	    sprtemp[frame].flip[r] = (byte)flipped;
	}
	return;
    }
	
    // the lump is only used for one rotation
    if (sprtemp[frame].rotate == false)
	I_Error ("R_InitSprites: Sprite %s frame %c has rotations "
		 "and a rot=0 lump", spritename, 'A'+frame);
		
    sprtemp[frame].rotate = true;

    // make 0 based
    rotation--;		
    if (sprtemp[frame].lump[rotation] != -1)
	I_Error ("R_InitSprites: Sprite %s : %c : %c "
		 "has two lumps mapped to it",
		 spritename, 'A'+frame, '1'+rotation);
		
    sprtemp[frame].lump[rotation] = lump - firstspritelump;
    sprtemp[frame].flip[rotation] = (byte)flipped;
}




//
// R_InitSpriteDefs
// Pass a null terminated list of sprite names
//  (4 chars exactly) to be used.
// Builds the sprite rotation matrixes to account
//  for horizontally flipped sprites.
// Will report an error if the lumps are inconsistant. 
// Only called at startup.
//
// Sprite lump names are 4 characters for the actor,
//  a letter for the frame, and a number for the rotation.
// A sprite that is flippable will have an additional
//  letter/number appended.
// The rotation character can be 0 to signify no rotations.
//
void R_InitSpriteDefs (char** namelist) 
{ 
    char**	check;
    int		i;
    int		l;
    int		intname;
    int		frame;
    int		rotation;
    int		start;
    int		end;
    int		patched;
		
    // count the number of sprite names
    check = namelist;
    while (*check != NULL)
	check++;

    numsprites = check-namelist;
	
    if (!numsprites)
	return;
		
    sprites = Z_Malloc(numsprites *sizeof(*sprites), PU_STATIC, NULL);
	
    start = firstspritelump-1;
    end = lastspritelump+1;
	
    // scan all the lump names for each of the names,
    //  noting the highest frame letter.
    // Just compare 4 characters as ints
    for (i=0 ; i<numsprites ; i++)
    {
	spritename = namelist[i];
	memset (sprtemp,-1, sizeof(sprtemp));
		
	maxframe = -1;
	intname = *(int *)namelist[i];
	
	// scan the lumps,
	//  filling in the frames for whatever is found
	for (l=start+1 ; l<end ; l++)
	{
	    if (*(int *)lumpinfo[l].name == intname)
	    {
		frame = lumpinfo[l].name[4] - 'A';
		rotation = lumpinfo[l].name[5] - '0';

		if (modifiedgame)
		    patched = W_GetNumForName (lumpinfo[l].name);
		else
		    patched = l;

		R_InstallSpriteLump (patched, frame, rotation, false);

		if (lumpinfo[l].name[6])
		{
		    frame = lumpinfo[l].name[6] - 'A';
		    rotation = lumpinfo[l].name[7] - '0';
		    R_InstallSpriteLump (l, frame, rotation, true);
		}
	    }
	}
	
	// check the frames that were found for completeness
	if (maxframe == -1)
	{
	    sprites[i].numframes = 0;
	    continue;
	}
		
	maxframe++;
	
	for (frame = 0 ; frame < maxframe ; frame++)
	{
	    switch ((int)sprtemp[frame].rotate)
	    {
	      case -1:
		// no rotations were found for that frame at all
		I_Error ("R_InitSprites: No patches found "
			 "for %s frame %c", namelist[i], frame+'A');
		break;
		
	      case 0:
		// only the first rotation is needed
		break;
			
	      case 1:
		// must have all 8 frames
		for (rotation=0 ; rotation<8 ; rotation++)
		    if (sprtemp[frame].lump[rotation] == -1)
			I_Error ("R_InitSprites: Sprite %s frame %c "
				 "is missing rotations",
				 namelist[i], frame+'A');
		break;
	    }
	}
	
	// allocate space for the frames present and copy sprtemp to it
	sprites[i].numframes = maxframe;
	sprites[i].spriteframes = 
	    Z_Malloc (maxframe * sizeof(spriteframe_t), PU_STATIC, NULL);
	memcpy (sprites[i].spriteframes, sprtemp, maxframe*sizeof(spriteframe_t));
    }

}




//
// GAME FUNCTIONS
//
int		newvissprite;



//
// R_InitSprites
// Called at program start.
//
void R_InitSprites (char** namelist)
{
    int		i;
	
    for (i=0 ; i<SCREENWIDTH ; i++)
    {
	negonearray[i] = -1;
    }
	
    R_InitSpriteDefs (namelist);
}



//
// R_ClearSprites
// Called at frame start.
//
void R_ClearSprites (void)
{
    vissprite_p = vissprites;
}


// Takes the place of the ones that do not fit.
static vissprite_t	overflowsprite;



short*		mfloorclip;
short*		mceilingclip;

//
// R_DrawVisSprite
//  mfloorclip and mceilingclip should also be set.
//
static void R_DrawVisSprite (vissprite_t* vis)
{
    fd_sprite_draw (vis, mceilingclip, mfloorclip);
}

//
// R_PlaceSprite
// Columns of the screen that a sprite covers. Tx is its left edge over the
//  middle of the view in map units or texels. Returns false if it has none.
//
static inline boolean R_PlaceSprite (vissprite_t* vis, fixed_t tx, fixed_t width, fixed_t xscale)
{
    const fixed_t	left = (centerxfrac + FixedMul (tx, xscale)) << detailshift;
    const fixed_t	right = (centerxfrac + FixedMul (tx+width, xscale)) << detailshift;
    const int		pixels = viewwidth << detailshift;
    int			x1 = (left + FRACUNIT-1) >> FRACBITS;
    int			x2 = ((right + FRACUNIT-1) >> FRACBITS) - 1;

    if (x1 >= pixels || x2 < 0 || x2 < x1)
	return false;
    vis->left = left;
    vis->x1 = x1 < 0 ? 0 : x1 >> detailshift;
    vis->x2 = x2 >= pixels ? viewwidth-1 : x2 >> detailshift;
    return true;
}



// Fire and smoke. The first frames are shots that still fly, and how much of 255
//  belongs to them. From a frame on they burst and thin out. A rocket is as solid
//  as a barrel, and only their explosions are not.
typedef struct { byte whole, burst, thin; unsigned short kind; } thin_t;
static const thin_t thin[NUMSPRITES]={
#define SHOT(burst) {190, burst, 116, FD_SPRITE_FIRE}
#define FIRE(from) {0, from, 116, FD_SPRITE_FIRE}
    [SPR_BAL1]=SHOT(2), [SPR_BAL2]=SHOT(2), [SPR_BAL7]=SHOT(2), [SPR_MANF]=SHOT(2), [SPR_FBXP]=FIRE(0),
    [SPR_PLSS]=SHOT(2), [SPR_PLSE]=FIRE(0), [SPR_APLS]=SHOT(2), [SPR_APBX]=FIRE(0),
    [SPR_BFS1]=SHOT(2), [SPR_BFE1]=FIRE(0), [SPR_BFE2]=FIRE(0), [SPR_MISL]=FIRE(1), [SPR_BEXP]=FIRE(3),
    [SPR_FIRE]=FIRE(0), [SPR_TFOG]=FIRE(0), [SPR_IFOG]=FIRE(0), [SPR_SKUL]=FIRE(6),
    [SPR_PUFF]={0, 1, 140, FD_SPRITE_SMOKE},
#undef SHOT
#undef FIRE
};

//
// R_ProjectSprite
// Generates a vissprite for a thing
//  if it might be visible.
//
void R_ProjectSprite (mobj_t* thing)
{
    fixed_t		tr_x;
    fixed_t		tr_y;
    
    fixed_t		gxt;
    fixed_t		gyt;
    
    fixed_t		tx;
    fixed_t		tz;

    fixed_t		xscale;

    spritedef_t*	sprdef;
    spriteframe_t*	sprframe;
    int			lump;
    
    unsigned		rot;
    boolean		flip;
    

    vissprite_t*	vis;
    
    angle_t		ang;
    
    fixed_t		x = thing->x;
    fixed_t		y = thing->y;
    fixed_t		z = thing->z;
    if (fd_moving(thing))
    {
	x = fd_between(thing->oldx,x);
	y = fd_between(thing->oldy,y);
	z = fd_between(thing->oldz,z);
    }
    // transform the origin point
    tr_x = x - viewx;
    tr_y = y - viewy;
	
    gxt = FixedMul(tr_x,viewcos); 
    gyt = -FixedMul(tr_y,viewsin);
    
    tz = gxt-gyt; 

    // thing is behind view plane?
    if (tz < MINZ)
	return;
    

	
    gxt = -FixedMul(tr_x,viewsin); 
    gyt = FixedMul(tr_y,viewcos); 
    tx = -(gyt+gxt); 

    // too far off the side?
    if (abs(tx)>(tz<<2))
	return;
    
    xscale = FixedDiv(projection, tz);

    // decide which patch to use for sprite relative to player
#ifdef RANGECHECK
    if ((unsigned)thing->sprite >= numsprites)
	I_Error ("R_ProjectSprite: invalid sprite number %i ",
		 thing->sprite);
#endif
    sprdef = &sprites[thing->sprite];
#ifdef RANGECHECK
    if ( (thing->frame&FF_FRAMEMASK) >= sprdef->numframes )
	I_Error ("R_ProjectSprite: invalid sprite frame %i : %i ",
		 thing->sprite, thing->frame);
#endif
    sprframe = &sprdef->spriteframes[ thing->frame & FF_FRAMEMASK];

    if (sprframe->rotate)
    {
	// choose a different rotation based on player view
	ang = R_PointToAngle (x, y);
	rot = (ang-thing->angle+(unsigned)(ANG45/2)*9)>>29;
	lump = sprframe->lump[rot];
	flip = (boolean)sprframe->flip[rot];
    }
    else
    {
	// use single rotation for all views
	lump = sprframe->lump[0];
	flip = (boolean)sprframe->flip[0];
    }
    
    // calculate edges of the shape. The record is taken when it is on screen.
    vis = vissprite_p == vissprites_end ? &overflowsprite : vissprite_p;
    if (!R_PlaceSprite (vis, tx - spriteoffset[lump], spritewidth[lump], xscale))
	return;
    if (vis != &overflowsprite)
	vissprite_p++;

    vis->halo = (thing->frame & FF_FULLBRIGHT) ? thing->sprite + 1 + ((thing->frame & FF_FRAMEMASK) << 16) : 0;
    vis->scale = xscale<<detailshift;
    vis->gx = x;
    vis->gy = y;
    vis->gz = z;
    vis->floor = spritefloor;
    vis->texturemid = z + spritetopoffset[lump] - viewz;
    vis->xiscale = flip ? -1 : 1;
    vis->patch = lump;
    
    // get light level
    int tone = 255 | FD_SPRITE_GLOWS;
    if (thing->flags & MF_SHADOW)
	tone |= FD_SPRITE_SHADOW;               // shadow draw
    else if (fixedcolormap)
	tone = 255;
    else if (!(thing->frame & FF_FULLBRIGHT))
	tone = fd_tone_at (spritetone, vis->scale*(1/65536.f));     // diminished light
    // Not a living monster, a player, a barrel or an item
    const thin_t* t = thing->flags & (MF_SHOOTABLE|MF_SPECIAL) ? NULL : thin + thing->sprite;
    if (t && t->kind)
    {
	const int part = (thing->frame & FF_FRAMEMASK) < t->burst ? t->whole : t->thin;
	if (part)
	    tone |= t->kind | part << FD_SPRITE_PART;
    }
    vis->light = tone | (thing->flags&MF_TRANSLATION);
    // Whatever stands on the floor throws a shadow. Items are smaller than the space
    //  that they need.
    vis->shadow = 0;
    if (thing->flags & (MF_SOLID|MF_SPECIAL) && !(thing->flags & (MF_SPAWNCEILING|MF_SHADOW|MF_CORPSE)))
	vis->shadow = thing->flags & MF_SPECIAL ? (spritewidth[lump]>>12)*21 >> 5 : (thing->radius>>12)*5 >> 2;
}




//
// R_AddSprites
// During BSP traversal, this adds sprites by sector.
//
void R_AddSprites (sector_t* sec)
{
    // BSP is traversed by subsector.
    // A sector might have been split into several
    //  subsectors during BSP building.
    // Thus we check whether its already added.
    if (sec->validcount == validcount)
	return;		

    // Well, now it will be done.
    sec->validcount = validcount;
    if (sec->thinglist) R_ProjectThings (sec);
}

// All things of a sector
void R_ProjectThings (sector_t* sec)
{
    mobj_t*		thing;
    int			lightnum;

    lightnum = (sec->lightlevel >> LIGHTSEGSHIFT)+extralight;

    spritefloor = sec->floorheight;
    spritetone = fd_tones + (lightnum < 0 ? 0 : lightnum >= LIGHTLEVELS ? LIGHTLEVELS-1 : lightnum);

    // Handle all things in sector.
    for (thing = sec->thinglist ; thing ; thing = thing->snext)
	R_ProjectSprite (thing);
}


//
// R_DrawPSprite
//
void R_DrawPSprite (pspdef_t* psp)
{
    spritedef_t*	sprdef;
    spriteframe_t*	sprframe;
    int			lump;
    vissprite_t*	vis;
    vissprite_t		avis;
    
    // decide which patch to use
#ifdef RANGECHECK
    if ( (unsigned)psp->state->sprite >= numsprites)
	I_Error ("R_ProjectSprite: invalid sprite number %i ",
		 psp->state->sprite);
#endif
    sprdef = &sprites[psp->state->sprite];
#ifdef RANGECHECK
    if ( (psp->state->frame & FF_FRAMEMASK)  >= sprdef->numframes)
	I_Error ("R_ProjectSprite: invalid sprite frame %i : %i ",
		 psp->state->sprite, psp->state->frame);
#endif
    sprframe = &sprdef->spriteframes[ psp->state->frame & FF_FRAMEMASK ];

    lump = sprframe->lump[0];
    
    // calculate edges of the shape
    fixed_t		sx, sy;
    fd_motion_weapon(viewplayer,psp,&sx,&sy);
    vis = &avis;
    if (!R_PlaceSprite (vis, sx-160*FRACUNIT-spriteoffset[lump], spritewidth[lump], pspritescale))
	return;
    vis->halo = 0;
    vis->texturemid = (BASEYCENTER<<FRACBITS)+FRACUNIT/2-(sy-spritetopoffset[lump]);
    vis->scale = pspritescale<<detailshift;
    vis->xiscale = sprframe->flip[0] ? -1 : 1;
    vis->patch = lump;

    int tone = 255 | FD_SPRITE_GLOWS;
    if (viewplayer->powers[pw_invisibility] > 4*32
	|| viewplayer->powers[pw_invisibility] & 8)
	tone |= FD_SPRITE_SHADOW;               // shadow draw
    else if (fixedcolormap)
	tone = 255;
    else if (!(psp->state->frame & FF_FULLBRIGHT))
	tone = fd_tone_at (spritetone, 100);    // local light, as close as it gets
    vis->light = tone;
	
    R_DrawVisSprite (vis);
}



//
// R_DrawPlayerSprites
//
void R_DrawPlayerSprites (void)
{
    int		i;
    int		lightnum;
    pspdef_t*	psp;
    
    // get light level
    lightnum =
	(viewplayer->mo->subsector->sector->lightlevel >> LIGHTSEGSHIFT) 
	+extralight;

    spritetone = fd_tones + (lightnum < 0 ? 0 : lightnum >= LIGHTLEVELS ? LIGHTLEVELS-1 : lightnum);
    
    // clip to screen bounds
    mfloorclip = screenheightarray;
    mceilingclip = negonearray;
    
    // add all active psprites
    for (i=0, psp=viewplayer->psprites;
	 i<NUMPSPRITES;
	 i++,psp++)
    {
	if (psp->state)
	    R_DrawPSprite (psp);
    }
}




//
// R_SortVisSprites
//


// Stable, iterative mergesort. A tie keeps BSP encounter order. Each pass
// touches at most MAXVISSPRITES indices without pointer underflow, recursion
// or the old MAXINT sentinel collision. These tiny buffers are reused per view.
void R_SortVisSprites (void)
{
    static unsigned short indices[2][MAXVISSPRITES];
    unsigned short *src = indices[0], *dst = indices[1];
    int count = vissprite_p - vissprites;
    int i, width;
    vissprite_t *tail = sprite_order;

    for (i = 0; i < count; ++i)
	src[i] = i;
    for (width = 1; width < count; width *= 2)
    {
	unsigned short *tmp;
	for (i = 0; i < count; i += 2 * width)
	{
	    int mid = i + width < count ? i + width : count;
	    int end = mid + width < count ? mid + width : count;
	    int l = i, r = mid, out;
	    for (out = i; out < end; ++out)
		if (r == end || (l < mid && vissprites[src[l]].scale <= vissprites[src[r]].scale))
		    dst[out] = src[l++];
		else
		    dst[out] = src[r++];
	}
	tmp = src;
	src = dst;
	dst = tmp;
    }

    for (i = 0; i < count; ++i)
    {
	vissprite_t *item = &vissprites[src[i]];
	item->prev = tail;
	tail->next = item;
	tail = item;
    }
    tail->next = sprite_order;
    sprite_order->prev = tail;
}


// Which walls can hide a sprite? With a crowd in view each sprite asks only the walls
// around it. A zone begins every ZONE columns and is twice as wide, so whatever is no
// wider than ZONE lies in one of them. Each list goes from the last wall to the first.
enum { ZONES = 10, CROWD = 12, MANY_WALLS = 24 };
static unsigned short zone_walls[ZONES][MAXDRAWSEGS+1] __attribute__((section("fd_late_bss,\"aw\",@nobits#")));
static int zone_width;                  // 0 without a crowd or with few walls
static void __attribute__((noinline)) R_FindZones (void)
{
    int count[ZONES] = {0};

    zone_width = 0;
    if (vissprite_p - vissprites < CROWD || ds_p - drawsegs < MANY_WALLS)
	return;
    zone_width = viewwidth/ZONES;
    // Any number up to 32 columns, times a power of two
    const unsigned turn = 65536/zone_width+1;
    for (int i = ds_p - drawsegs; i > 0; i--)
    {
	const drawseg_t *const ds = &drawsegs[i-1];
	if (!ds->silhouette)
	    continue;
	const int first = ds->x1*turn >> 16, last = ds->x2*turn >> 16;
	for (int k = first ? first-1 : 0; k <= last; k++)
	    zone_walls[k][count[k]++] = i;
    }
    for (int k = 0; k < ZONES; k++)
	zone_walls[k][count[k]] = 0;
}

void R_DrawSprite (vissprite_t* spr)
{
    const unsigned short *near = zone_width && spr->x2-spr->x1 < zone_width ? zone_walls[spr->x1/zone_width] : NULL;
    drawseg_t*		ds;
    // Opaque rendering is over. Every retained wall has copied its
    // silhouettes to openings (or a constant array), so these two
    // scratch rows are free for the sprite's actual column interval.
    short *const clipbot = floorclip;
    short *const cliptop = ceilingclip;
    int			x;
    int			r1;
    int			r2;
    fixed_t		scale;
    fixed_t		lowscale;
    int			silhouette;
    const fixed_t	top = spr->texturemid + viewz;
		
    for (x = spr->x1 ; x<=spr->x2 ; x++)
	clipbot[x] = cliptop[x] = -2;
    
    // Scan drawsegs from end to start for obscuring segs.
    // The first drawseg that has a greater scale
    //  is the clip seg.
    for (ds = ds_p; near ? *near : ds != drawsegs; )
    {
	if (near)
	    ds = &drawsegs[*near++-1];
	else
	    --ds;
	// determine if the drawseg obscures the sprite
	if (ds->x1 > spr->x2
	    || ds->x2 < spr->x1
	    || !ds->silhouette)
	{
	    // does not cover sprite
	    continue;
	}
			
	r1 = ds->x1 < spr->x1 ? spr->x1 : ds->x1;
	r2 = ds->x2 > spr->x2 ? spr->x2 : ds->x2;

	if (ds->scale1 > ds->scale2)
	{
	    lowscale = ds->scale2;
	    scale = ds->scale1;
	}
	else
	{
	    lowscale = ds->scale1;
	    scale = ds->scale2;
	}
		
	if (scale < spr->scale
	    || ( lowscale < spr->scale
		 && !R_PointOnSegSide (spr->gx, spr->gy, ds->curline) ) )
	{
	    // masked mid texture?
	    if (ds->maskedtexturecol)	
		R_RenderMaskedSegRange (ds, r1, r2);
	    // seg is behind sprite
	    continue;			
	}

	
	// clip this piece of the sprite
	silhouette = ds->silhouette;
	
	if (spr->gz >= ds->bsilheight)
	    silhouette &= ~SIL_BOTTOM;

	if (top <= ds->tsilheight)
	    silhouette &= ~SIL_TOP;
			
	if (silhouette == 1)
	{
	    // bottom sil
	    for (x=r1 ; x<=r2 ; x++)
		if (clipbot[x] == -2)
		    clipbot[x] = ds->sprbottomclip[x - ds->x1];
	}
	else if (silhouette == 2)
	{
	    // top sil
	    for (x=r1 ; x<=r2 ; x++)
		if (cliptop[x] == -2)
		    cliptop[x] = ds->sprtopclip[x - ds->x1];
	}
	else if (silhouette == 3)
	{
	    // both
	    for (x=r1 ; x<=r2 ; x++)
	    {
		if (clipbot[x] == -2)
		    clipbot[x] = ds->sprbottomclip[x - ds->x1];
		if (cliptop[x] == -2)
		    cliptop[x] = ds->sprtopclip[x - ds->x1];
	    }
	}
		
    }
    
    // all clipping has been performed, so draw the sprite

    // check for unclipped columns
    int visible = 0;
    for (x = spr->x1 ; x<=spr->x2 ; x++)
    {
	if (clipbot[x] == -2)		
	    clipbot[x] = viewheight;

	if (cliptop[x] == -2)
            cliptop[x] = -1;
        visible |= clipbot[x] > cliptop[x] + 1;
    }

    // Skip patch reads entirely when walls hide the whole sprite.
    if (!visible) return;
    mfloorclip = clipbot;
    mceilingclip = cliptop;
    R_DrawVisSprite(spr);
#ifdef FD_RENDER_FAST
    if (spr->halo && !fixedcolormap)
	fd_halo_add(spr, cliptop, clipbot);
#endif
}




//
// R_DrawMasked
//
void R_DrawMasked (boolean floors_kept)
{
    vissprite_t*	spr;
    drawseg_t*		ds;
	
    if (vissprite_p > vissprites)
    {
	fd_ground_draw (floors_kept);
	R_FindZones ();
	// draw all vissprites back to front
	for (spr = sprite_order->next ;
	     spr != sprite_order ;
	     spr=spr->next)
	{
	    
	    R_DrawSprite (spr);
	}
    }
    
    // render any remaining masked mid textures
    for (ds = ds_p; ds != drawsegs; )
    {
	--ds;
	if (ds->maskedtexturecol)
	    R_RenderMaskedSegRange (ds, ds->x1, ds->x2);
    }
    
    // draw the psprites on top of everything
    //  but does not draw on side views
    if (!viewangleoffset)		
	R_DrawPlayerSprites ();
}



