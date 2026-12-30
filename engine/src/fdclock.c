// SPDX-License-Identifier: GPL-2.0-or-later
// Phase timers for benchmark builds (make BENCH=1). Absent from the release.
#ifdef FD_TIMING
volatile unsigned fd_rdp_time_camera,fd_rdp_time_bsp,fd_rdp_time_planes,
    fd_rdp_time_submit,fd_rdp_time_depth,fd_rdp_time_walljoin,
    fd_rdp_time_masked,fd_rdp_time_display,fd_rdp_time_presentjoin,
    fd_rdp_time_overlay,fd_rdp_time_tick,fd_rdp_time_sort;
#else
typedef int fd_clock_unused;
#endif
