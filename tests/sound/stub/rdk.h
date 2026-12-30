// SPDX-License-Identifier: GPL-2.0-or-later
// Just enough of the RDK to run the sound code on a PC. See host.c.
#ifndef STUB_RDK_H
#define STUB_RDK_H
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#define assertf(ok,...) do{if(!(ok)){fprintf(stderr,__VA_ARGS__);fputc('\n',stderr);abort();}}while(0)
#define debugf(...) fprintf(stderr,__VA_ARGS__)
#define tracef(...) ((void)0)
#define PROFILE_SCOPE(x)
#define PROFILE_START(...)
#define PROFILE_STOP(...)
#ifndef MIN
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#endif

// Linked without address randomization and with one heap, so that every pointer
// fits in 32 bits.
static inline uint32_t PhysicalAddr(const void *p) { assert((uintptr_t)p>>32==0); return (uintptr_t)p; }
#define malloc_uncached malloc
#define free_uncached free
#define data_cache_hit_invalidate(p,n) ((void)(p),(void)(n))
#define data_cache_hit_writeback(p,n) ((void)(p),(void)(n))

typedef struct { int total, used; } heap_stats_t;
static inline void sys_get_heap_stats(heap_stats_t *h) { h->total=1<<28; h->used=0; }
typedef uint32_t pi_addr_t;
pi_addr_t dfs_rom_addr(const char *path);
void dma_read(void *to, pi_addr_t from, unsigned long n);
void *asset_loadf(FILE *f, int *size);
void *asset_load(const char *path, int *size);

int  audio_get_frequency(void);
int  audio_get_buffer_length(void);
int  audio_get_num_buffers(void);
int  audio_get_queued_buffers(void);
void audio_set_buffer_granularity(int n);
short *audio_write_begin(void);
void audio_write_end(void);
#define RESET_TIME_LENGTH 1
static inline uint32_t exception_reset_time(void) { return 0; }

typedef struct { int n; } rsp_ucode_t;
#define DEFINE_RSP_UCODE(name) static rsp_ucode_t name
#define rspq_init() ((void)0)
#define rspq_flush() ((void)0)
#define rspq_highpri_begin() ((void)0)
#define rspq_highpri_end() ((void)0)
#define rspq_overlay_register(u) ((void)(u),0u)
#define rspq_overlay_unregister(o) ((void)(o))
typedef struct { int command, n; uint32_t w[16]; } rspq_write_t;
void model(int command, const uint32_t *w);
#define rspq_write_begin(o,c,size) ((rspq_write_t){.command=(c)})
#define rspq_write_arg(q,x) ((q)->w[(q)->n++]=(x))
#define rspq_write_end(q) model((q)->command,(q)->w)
#define rspq_write(o,c,...) model(c,(uint32_t[]){__VA_ARGS__})
#endif
