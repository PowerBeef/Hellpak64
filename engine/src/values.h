#ifndef __N64_VALUES_H__
#define __N64_VALUES_H__

// newlib has no <values.h>, but m_bbox.h includes it unconditionally. Rather
// than patch vendor/, we put this on the include path.
//
// Each macro is guarded: when LINUX is undefined, doomtype.h defines the same
// set itself, and whichever header the compiler reaches first should win.

#include <limits.h>

#ifndef MAXCHAR
#define MAXCHAR   ((char)0x7f)
#endif
#ifndef MAXSHORT
#define MAXSHORT  ((short)0x7fff)
#endif
#ifndef MAXINT
#define MAXINT    ((int)0x7fffffff)
#endif
#ifndef MAXLONG
#define MAXLONG   ((long)0x7fffffff)
#endif

#ifndef MINCHAR
#define MINCHAR   ((char)0x80)
#endif
#ifndef MINSHORT
#define MINSHORT  ((short)0x8000)
#endif
#ifndef MININT
#define MININT    ((int)0x80000000)
#endif
#ifndef MINLONG
#define MINLONG   ((long)0x80000000)
#endif

#endif
