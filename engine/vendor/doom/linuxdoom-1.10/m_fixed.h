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
// DESCRIPTION:
//	Fixed point arithemtics, implementation.
//
//-----------------------------------------------------------------------------


#ifndef __M_FIXED__
#define __M_FIXED__


#ifdef __GNUG__
#pragma interface
#endif


//
// Fixed point, 32bit as 16.16.
//
#define FRACBITS		16
#define FRACUNIT		(1<<FRACBITS)

typedef int fixed_t;

#ifdef FD_RENDER_FAST
static inline fixed_t FixedMul(fixed_t a, fixed_t b)
{
#if defined(__mips__) && __mips >= 3
    /* O64 operands arrive sign-extended. Keep the full product in LO,
       then extract bits 47:16 and restore a sign-extended word. GCC's
       generic MULT sequence reads both HI and LO and joins them first. */
    fixed_t out;
    __asm__("dmult %1,%2\n\tmflo %0\n\tdsll %0,%0,16\n\tdsra32 %0,%0,0"
            : "=r"(out) : "r"(a), "r"(b) : "hi", "lo");
    return out;
#else
    return ((long long)a * b) >> FRACBITS;
#endif
}
#else
fixed_t FixedMul(fixed_t a, fixed_t b);
#endif
fixed_t FixedDiv	(fixed_t a, fixed_t b);
fixed_t FixedDiv2	(fixed_t a, fixed_t b);



#endif
//-----------------------------------------------------------------------------
//
// $Log:$
//
//-----------------------------------------------------------------------------
