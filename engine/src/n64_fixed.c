// Integer FixedDiv.
//
// The vendored FixedDiv2 computes ((double)a / (double)b) * FRACUNIT: on the
// VR4300 that is two cvt.d.w, a div.d, a mul.d, two double compares for the
// overflow check and a cvt.w.d on the way out. The integer form needs a shift
// and one ddiv. Note the divide itself is not the saving -- ddiv is ~69 cycles
// against ~58 for div.d -- the saving is everything around it.
//
// Intercepted with the linker's --wrap so vendor/ stays untouched. FixedDiv2
// has no callers outside m_fixed.c, so wrapping FixedDiv alone covers every
// division the renderer performs.
//
// The guard is kept exactly as the original: it clamps to MININT/MAXINT and is
// what guarantees the shifted numerator still fits, so it is load-bearing for
// correctness, not just for the old overflow check.

#include <stdlib.h>

// doomdef.h has its #include "doomtype.h" commented out, so MININT/MAXINT
// have to be pulled in directly.
#include "doomtype.h"
#include "doomdef.h"
#include "m_fixed.h"

fixed_t __wrap_FixedDiv(fixed_t a, fixed_t b)
{
    if ((abs(a) >> 14) >= abs(b))
        return (a ^ b) < 0 ? MININT : MAXINT;

    return (fixed_t)(((long long)a << FRACBITS) / b);
}
