#ifndef FAKE_RDK_H
#define FAKE_RDK_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { FMT_RGBA16=2, FMT_RGBA32=3, FMT_I4=16, FMT_I8=17, FMT_CI8=9 };
enum { TLUT_RGBA16=2, TLUT_IA16=3 };
typedef struct surface_s { int flags; uint16_t width,height,stride; void *buffer; } surface_t;
#ifndef PI_ADDR
#define PI_ADDR
typedef uint32_t pi_addr_t;
#endif
static inline surface_t surface_make(void *b,int f,int w,int h,int s){return (surface_t){f,w,h,s,b};}
#define rdpq_attach(...) ((void)0)
#define rdpq_set_mode_standard() ((void)0)
#define rdpq_set_mode_copy(...) ((void)0)
#define rdpq_set_mode_fill(...) ((void)0)
#define rdpq_mode_tlut(...) ((void)0)
#define rdpq_mode_persp(...) ((void)0)
#define rdpq_mode_push() ((void)0)
#define rdpq_mode_pop() ((void)0)
#define rdpq_mode_filter(...) ((void)0)
#define rdpq_mode_combiner(...) ((void)0)
#define rdpq_mode_blender(...) ((void)0)
#define rdpq_mode_alphacompare(...) ((void)0)
#define rdpq_mode_dithering(...) ((void)0)
#define rdpq_tex_upload(...) ((void)0)
#define rdpq_tex_upload_sub(...) ((void)0)
#define rdpq_tex_upload_tlut(...) ((void)0)
#define rdpq_tex_blit(...) ((void)0)
#define rdpq_texture_rectangle_scaled(...) ((void)0)
#define rdpq_fill_rectangle(...) ((void)0)
#define rdpq_set_prim_color(...) ((void)0)
#define rdpq_triangle(...) ((void)0)
#define rdpq_fence() ((void)0)
#define rdpq_init() ((void)0)
#define rdpq_close() ((void)0)
typedef struct { uint8_t r,g,b,a; } color_t;
#define RGBA32(r,g,b,a) ((color_t){r,g,b,a})
#define FILTER_BILINEAR 0
#define TILE0 0
void rdpq_detach_cb(void (*f)(void*),void *arg);
void rdpq_detach_wait(void);
void rdpq_exec(uint32_t *p,int bytes);
void rspq_wait(void);
#define rspq_flush() ((void)0)
#define rspq_write(...) ((void)0)
typedef int rspq_syncpoint_t;
#define rspq_syncpoint_new() 0
#define rspq_overlay_register(...) 0
#define DEFINE_RSP_UCODE(x) static int x
#define PhysicalAddr(p) ((uint32_t)(uintptr_t)(p))
#define UncachedAddr(p) (p)
void data_cache_writeback_invalidate_all(void);
void data_cache_hit_invalidate(void *p,unsigned long n);
void data_cache_hit_writeback(const void *p,unsigned long n);
void data_cache_hit_writeback_invalidate(void *p,unsigned long n);
uint64_t dma_read_async(void *to,uint32_t page,unsigned long n);
void dma_read(void *to,uint32_t page,unsigned long n);
void dma_wait_finished(uint64_t ticket);
int dma_finished(uint64_t ticket);
uint32_t ticks_now(void);
#define TICKS_READ() ticks_now()
#define TICKS_SINCE(t) (ticks_now()-(t))
#define TICKS_PER_SECOND 46875000
#define get_ticks() ((uint64_t)ticks_now())
#define disable_interrupts() ((void)0)
#define enable_interrupts() ((void)0)
#define register_VI_handler(f) ((void)0)
#define wait_ms(x) ((void)0)
#define debugf(...) fprintf(stderr,__VA_ARGS__)
#define assertf(c,...) do{if(!(c)){fprintf(stderr,__VA_ARGS__);abort();}}while(0)
typedef union { uint16_t raw; struct { unsigned c_right:1,c_left:1,c_down:1,c_up:1,r:1,l:1,y:1,x:1,d_right:1,d_left:1,d_down:1,d_up:1,start:1,z:1,b:1,a:1; }; } joypad_buttons_t;
typedef struct { joypad_buttons_t btn; int8_t stick_x,stick_y,cstick_x,cstick_y; uint8_t analog_l,analog_r; } joypad_inputs_t;
enum { JOYPAD_STYLE_N64=1 };
typedef void (*joybus_callback_t)(uint64_t*,void*);
void joypad_poll(void);joypad_inputs_t joypad_get_inputs(int);joypad_buttons_t joypad_get_buttons_pressed(int);int joypad_is_connected(int);int joypad_get_style(int);
surface_t *display_get(void);void display_show(surface_t*);
enum { SOM_COVERAGE_DEST_CLAMP=0, SOM_COVERAGE_DEST_ZAP=2<<8, SOM_ALPHACOMPARE_THRESHOLD=1 };
#define SOM_TLUT_RGBA16 ((uint64_t)2<<46)
#define SOM_CYCLE_2 ((uint64_t)1<<52)
#define SOM_CYCLE_COPY ((uint64_t)2<<52)
#define RDPQ_COMBINER_TEX 0x111111ull
#define RDPQ_COMBINER1(...) 0x333333ull
#define RDPQ_COMBINER2(...) 0x222222ull
#define SOM_TF0_RGB ((uint64_t)1<<43)
#define SOM_TF1_RGB ((uint64_t)2<<41)
#define SOM_RGBDITHER_SQUARE ((uint64_t)0<<38)
#define SOM_RGBDITHER_NONE ((uint64_t)3<<38)
#define SOM_ALPHADITHER_NONE ((uint64_t)3<<36)
#define SOM_TEXTURE_PERSP ((uint64_t)1<<51)
#define SOM_CYCLE_FILL ((uint64_t)3<<52)
#define SOM_BLENDING ((uint64_t)1<<14)
#define SOM_COVERAGE_DEST_SAVE ((uint64_t)3<<8)
#define SOM_SAMPLE_BILINEAR ((uint64_t)2<<44)
#define SOM_ALPHADITHER_SAME ((uint64_t)0<<36)
#define RDPQ_BLENDER(...) ((uint64_t)0x00500000)
#endif
