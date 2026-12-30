#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run random walls through the map walk, the clipping and the command builder,
draw the commands with a software RDP and check each pixel. See checkwall.c."""
from pathlib import Path
import os,subprocess,sys,tempfile
root=Path(__file__).resolve().parents[1]
doom=root/'vendor/doom/linuxdoom-1.10'
RDK=r'''
#ifndef FAKE_RDK_H
#define FAKE_RDK_H
#include <stdint.h>
#include <stdbool.h>
enum { FMT_RGBA16=2, FMT_I4=16, FMT_I8=17, FMT_CI8=9, TLUT_RGBA16=2 };
typedef struct surface_s { void *buffer; } surface_t;
typedef uint32_t pi_addr_t;
#define rdpq_attach(...) ((void)0)
#define rdpq_set_mode_standard() ((void)0)
#define rdpq_mode_tlut(...) ((void)0)
#define rdpq_mode_persp(...) ((void)0)
void rdpq_detach_cb(void (*f)(void*),void *arg);
void rdpq_detach_wait(void);
void rdpq_exec(uint32_t *p,int bytes);
void rspq_wait(void);
#define DEFINE_RSP_UCODE(x) extern int x
#define rspq_overlay_register(x) 0
void rspq_records(int command,const unsigned *a);
#define rspq_write(o,c,...) rspq_records(c,(unsigned[]){__VA_ARGS__})
void rspq_flush(void);
uint32_t physical(const void *p);
#define PhysicalAddr(p) physical(p)
void data_cache_writeback_invalidate_all(void);
void data_cache_hit_invalidate(void *p,unsigned long n);
uint64_t dma_read_async(void *to,uint32_t page,unsigned long n);
void dma_wait_finished(uint64_t ticket);
bool dma_finished(uint64_t ticket);
uint32_t ticks_now(void);
#define TICKS_READ() ticks_now()
#define TICKS_SINCE(t) (ticks_now()-(t))
#define TICKS_PER_SECOND 46875000
void fd_writeback(const void *at,unsigned n);
enum { SOM_COVERAGE_DEST_ZAP=2<<8, SOM_COVERAGE_DEST_CLAMP=0, SOM_ALPHACOMPARE_THRESHOLD=1 };
#define RDPQ_COMBINER_TEX 0x111111ull
#define RDPQ_COMBINER1(a,b) __builtin_choose_expr(1,(COMBINE a)*64ull+(COMBINE b),0)
#define RDPQ_COMBINER2(...) 0x222222ull
#define COMBINE(a,b,c,d) (IN_##a+3*IN_##b+5*IN_##c+7*IN_##d&63)
enum { IN_0, IN_1, IN_TEX0, IN_TEX1, IN_SHADE, IN_PRIM, IN_ENV, IN_COMBINED };
#define SOM_TLUT_RGBA16 ((uint64_t)2<<46)
#define SOM_CYCLE_2 ((uint64_t)1<<52)
#define SOM_CYCLE_COPY ((uint64_t)2<<52)
#define SOM_TF0_RGB ((uint64_t)1<<43)
#define SOM_TF1_RGB ((uint64_t)2<<41)
#define SOM_RGBDITHER_NONE ((uint64_t)3<<38)
#define SOM_RGBDITHER_SQUARE ((uint64_t)0<<38)
#define SOM_ALPHADITHER_NONE ((uint64_t)3<<36)
#define SOM_TEXTURE_PERSP ((uint64_t)1<<51)
#define SOM_CYCLE_FILL ((uint64_t)3<<52)
#define SOM_BLENDING ((uint64_t)1<<14)
#define SOM_COVERAGE_DEST_SAVE ((uint64_t)3<<8)
#define SOM_SAMPLE_BILINEAR ((uint64_t)2<<44)
#define SOM_ALPHADITHER_SAME ((uint64_t)0<<36)
#define RDPQ_BLENDER(...) ((uint64_t)0x00500000)
#endif
'''
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    (d/'rdk.h').write_text(RDK);(d/'debug.h').write_text('')
    # Only the one function of r_main.c that sets up the view
    main=(doom/'r_main.c').read_text();a=main.index('void fd_view_setup (void)')
    (d/'view.c').write_text('#include <math.h>\n#include "doomdef.h"\n#include "r_local.h"\n#include "fdview.h"\n#define FIELDOFVIEW 2048\nfixed_t viewsin,viewcos;\n'+main[a:main.index('\n}',a)+3])
    files=[d/'view.c',root/'tools/checkwall.c',*(root/'src'/f for f in('fdpool.c','fdtone.c')),*(doom/f for f in('r_bsp.c','r_segs.c','r_plane.c','tables.c')),str(d/'fixed.o')]
    cc=os.getenv('CC_HOST','cc')
    # The plain functions that the inline ones of FD_RENDER_FAST stand in for
    subprocess.run([cc,'-w','-O1','-g','-DLINUX','-I'+str(doom),'-c',str(doom/'m_fixed.c'),'-o',str(d/'fixed.o')],check=True)
    subprocess.run([cc,'-std=gnu11','-g','-O1','-w','-fcommon','-fwrapv','-DFD_RENDER_FAST','-DNORMALUNIX','-DLINUX',
        '-fsanitize=address,undefined','-fno-sanitize-recover','-fno-sanitize=shift','-ffunction-sections','-fdata-sections','-Wl,--gc-sections',
        '-I'+tmp,'-I'+str(doom),'-I'+str(root/'src'),'-include','string.h','-include','strings.h',*map(str,files),'-o',str(d/'wall'),'-lm'],check=True)
    sys.exit(subprocess.run([str(d/'wall')],env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0')).returncode)
