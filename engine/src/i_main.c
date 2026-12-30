// Hellpak 64. Local launcher, session ownership and hardware lifecycle.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <stdlib.h>
#include <stdint.h>
#include "doomdef.h"
#include "doomstat.h"
#include "m_argv.h"
#include "d_main.h"
#include "i_video.h"
#include "i_system.h"
#include "n64_config.h"
#include "v_video.h"
#include "fdsave.h"
#include "fdpack.h"
#include "fddisplay.h"
#include <rdk.h>
extern unsigned char fd_small_start[],fd_small_end[],fd_data_start[],fd_data_end[],fd_zero_start[],fd_zero_end[];
extern void fd_launch(void),fd_audio_reset(void);
int fd_mode,fd_map=1,fd_episode=1,fd_skill=2,fd_pads=1,fd_continue=0,fd_fraglimit=10,fd_autosave=1;
// For the paired benchmark only. The cartridge always starts Enhanced.
#ifdef FD_DIAGNOSTIC_NO_FX
int fd_bloom=0;
#else
int fd_bloom=1;
#endif
int main(void)
{
    debug_init_isviewer();
    if (!is_memory_expanded() || dfs_init(DFS_DEFAULT_LOCATION)!=DFS_ESUCCESS) {
        console_init(); printf("\n  HELLPAK 64\n\n  %s\n",is_memory_expanded()?"Cartridge read failed.":"8 MiB Expansion Pak required.");console_render(); for(;;) {}
    }
    // Restore only game-owned variables. All DMA, audio and video state
    // remains outside the linker-delimited range across campaign changes.
    size_t bytes=(uintptr_t)fd_data_end-(uintptr_t)fd_data_start;
    void *snapshot=malloc(bytes);
    if (!snapshot || bytes==0 || bytes>512*1024) I_Error("Invalid engine snapshot");
    memcpy(snapshot,fd_data_start,bytes);
    fd_save_init();I_InitGraphics();I_SetSafeArea(fd_settings.safe);
    setenv("HOME","rom:",1);
    while(1){
        static char *args[]={"f64",NULL};
        fd_launch();
        myargc=1;myargv=args;
        D_DoomMain();
        rspq_wait();
        fd_audio_reset();
        // I_AllocLow owns the reusable slab of the screens.
        fdpack_unmount();
        memset(fd_small_start,0,(uintptr_t)fd_small_end-(uintptr_t)fd_small_start);
        memset(fd_zero_start,0,(uintptr_t)fd_zero_end-(uintptr_t)fd_zero_start);
        memcpy(fd_data_start,snapshot,bytes);
    }
}
