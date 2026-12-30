#ifndef FD_CLOCK_H
#define FD_CLOCK_H
/* N64 Count elapsed ticks (46,875 per ms). Includes preemption.
   Inspect totals via the companion ares runner, without UART traffic.
   Subtract as unsigned numbers over runs shorter than 91 seconds. */
#ifdef FD_TIMING
static inline unsigned fd_clock(void){
    unsigned t; __asm__ volatile("mfc0 %0,$9" : "=r"(t) :: "memory");return t;
}
#define FD_BEGIN(k) unsigned clock_##k=fd_clock()
#define FD_END(k) do {extern volatile unsigned fd_rdp_time_##k; \
    fd_rdp_time_##k += fd_clock()-clock_##k;}while(0)
#define FD_PHASE(k,call) do{FD_BEGIN(k);call;FD_END(k);}while(0)
#else
#define FD_BEGIN(k) ((void)0)
#define FD_END(k) ((void)0)
#define FD_PHASE(k,call) do{call;}while(0)
#endif
#endif
