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
//	Handles WAD file header, directory, lump I/O.
//
//-----------------------------------------------------------------------------


/* Freedoom 64: logical WAD directories point into a shared FDP1 bank.
 * All mutation is offline. Older WAD lookups must preserve last-match wins. */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "doomtype.h"
#include "i_system.h"
#include "z_zone.h"
#include "fdpack.h"

lumpinfo_t *lumpinfo;
int numlumps;
void **lumpcache;

enum { W_BUCKETS=2048 };
static int heads[W_BUCKETS];

static unsigned namehash(const char *s)
{
    unsigned v=5381;
    for (unsigned i=0;i<8 && s[i];i++)
        v=v*33u+(unsigned char)s[i];
    return v&(W_BUCKETS-1);
}

void W_Reload(void) {}  /* Immutable cartridge resources */

void W_InitMultipleFiles(char **filenames)
{
    (void)filenames;
    numlumps=fdpack_mount(fd_mode, &lumpinfo);
    if (numlumps<=0) I_Error("FDP1: mounted directory invalid");
    lumpcache=calloc(numlumps,sizeof(*lumpcache));
    if (!lumpcache) I_Error("FDP1: no cache memory");
    memset(heads,0xff,sizeof(heads));
    for (int i=0;i<numlumps;i++) {
        unsigned bucket=namehash(lumpinfo[i].name);
        /* No DOS file descriptors. Reuse handle for the next hash entry. */
        lumpinfo[i].handle=heads[bucket];
        heads[bucket]=i;
    }
}

// W_InitFile
// Just initialize from a single file.
//
void W_InitFile (char* filename)
{
    char*	names[2];

    names[0] = filename;
    names[1] = NULL;
    W_InitMultipleFiles (names);
}



//
// W_NumLumps
//
int W_NumLumps (void)
{
    return numlumps;
}



//
// W_CheckNumForName
int W_CheckNumForName(char *name)
{
    char key[8]={0};
    for (unsigned j=0;j<8 && name[j];j++)
        key[j]=(char)toupper((unsigned char)name[j]);
    for (int i=heads[namehash(key)];i>=0;i=lumpinfo[i].handle)
        if (!memcmp(lumpinfo[i].name,key,8)) return i;
    return -1;
}

// W_GetNumForName
// Calls W_CheckNumForName, but bombs out if not found.
//
int W_GetNumForName (char* name)
{
    int	i;

    i = W_CheckNumForName (name);
    
    if (i == -1)
      I_Error ("W_GetNumForName: %s not found!", name);
      
    return i;
}


//
// W_LumpLength
// Returns the buffer size needed to load the given lump.
//
int W_LumpLength (int lump)
{
    if ((unsigned)lump >= (unsigned)numlumps)
	I_Error ("W_LumpLength: %i >= numlumps",lump);

    return lumpinfo[lump].size;
}



//
// W_ReadLump
void W_ReadLump(int lump, void *dest)
{
    if ((unsigned)lump>=(unsigned)numlumps) I_Error("W_ReadLump: bad index %d",lump);
    if (fdpack_read(&lumpinfo[lump],dest)) I_Error("FDP1: corrupt lump %d",lump);
}

// W_CacheLumpNum
//
void*
W_CacheLumpNum
( int		lump,
  int		tag )
{
    byte*	ptr;

    if ((unsigned)lump >= (unsigned)numlumps)
	I_Error ("W_CacheLumpNum: %i >= numlumps",lump);
		
    if (!lumpcache[lump])
    {
	// read the lump in
	
	//printf ("cache miss on lump %i\n",lump);
	ptr = Z_Malloc (W_LumpLength (lump), tag, &lumpcache[lump]);
	W_ReadLump (lump, lumpcache[lump]);
    }
    else
    {
	//printf ("cache hit on lump %i\n",lump);
	Z_ChangeTag (lumpcache[lump],tag);
    }
	
    return lumpcache[lump];
}



//
// W_CacheLumpName
//
void*
W_CacheLumpName
( char*		name,
  int		tag )
{
    return W_CacheLumpNum (W_GetNumForName(name), tag);
}
