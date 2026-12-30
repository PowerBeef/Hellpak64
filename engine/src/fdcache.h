// SPDX-License-Identifier: GPL-2.0-or-later
// Data cache helpers for the renderer. Lines are 16 bytes.
#ifndef FD_CACHE_H
#define FD_CACHE_H
#include <stdint.h>
// Diagnostic totals, read by the benchmark runner. Only BENCH=1 keeps them:
// each one costs two loads and a store in the hottest loops.
#ifdef FD_COUNTERS
#define FD_COUNT(x) do{x;}while(0)
#else
#define FD_COUNT(x) do{}while(0)
#endif
#if defined(__mips__) && __mips >= 3
// Claim a line without reading it from memory. Its contents are undefined
// until written, so the caller must overwrite all 16 bytes.
#define FD_CLAIM(p) __asm__ volatile("cache 0x0d,0(%0)"::"r"(p):"memory")
// Copy whole lines to a 16-byte aligned address. The source can start anywhere.
static inline void fd_copy_lines(void *restrict to,const void *restrict from,int bytes){
    typedef struct { uint64_t v; } __attribute__((packed,may_alias)) loose;
    typedef uint64_t __attribute__((may_alias)) wide;
    wide *d=to;const loose *s=from;
    for(;bytes>0;bytes-=16,d+=2,s+=2){
        uint64_t a=s[0].v,b=s[1].v;
        FD_CLAIM(d);
        d[0]=a;d[1]=b;
    }
}
// Hit writeback of whole lines, eight at a time.
static inline void fd_writeback(const void *from,unsigned bytes){
    uintptr_t p=(uintptr_t)from&~(uintptr_t)15,end=(uintptr_t)from+bytes;
    for(;p+128<=end;p+=128)
        __asm__ volatile("cache 0x19,0(%0)\n\tcache 0x19,16(%0)\n\tcache 0x19,32(%0)\n\t"
            "cache 0x19,48(%0)\n\tcache 0x19,64(%0)\n\tcache 0x19,80(%0)\n\t"
            "cache 0x19,96(%0)\n\tcache 0x19,112(%0)"::"r"(p):"memory");
    for(;p<end;p+=16)__asm__ volatile("cache 0x19,0(%0)"::"r"(p):"memory");
}
#else
#define FD_CLAIM(p) ((void)(p))
#include <string.h>
#define fd_copy_lines memcpy
#endif
#endif
