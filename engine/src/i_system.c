#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

#include "doomdef.h"
#include "d_ticcmd.h"
#include "d_event.h"
#include "i_sound.h"
#include "i_video.h"
#include "i_system.h"
#include "m_misc.h"

#include "n64_config.h"
#include "fdversion.h"

// NOTE: the Doom headers must come before <rdk.h>. libdragon pulls in
// <stdbool.h>, which defines false/true as macros, and doomtype.h declares
// "typedef enum {false, true} boolean" -- get the order wrong and that enum
// parses as {0, 1}. Do not "tidy" these includes.
#include <rdk.h>

static ticcmd_t emptycmd;

// Size of the zone heap in megabytes. m_misc.c exposes this as the "mb_used"
// default, so it has to exist; I_ZoneBase keeps it honest by writing back what
// it actually managed to reserve.
int mb_used = 6;

void I_Init(void)
{
    I_InitSound();
}

// Hand Doom its zone heap. There is no virtual memory here, so whatever we
// take is gone for good -- size it off the console we actually booted on and
// walk the request down if malloc cannot satisfy it.
static byte *last;
byte *I_ZoneBase(int *size)
{
    static int bytes;
    if(last){*size=bytes;return last;}
    int request = (get_memory_size() > (4 * 1024 * 1024))
                      ? DOOM_HEAP_8MB
                      : DOOM_HEAP_4MB;

    byte *base = NULL;

    while (request >= (1024 * 1024))
    {
        base = (byte *)malloc(request);
        if (base)
            break;

        request -= 256 * 1024;
    }

    if (!base)
        I_Error("I_ZoneBase: could not reserve a zone heap");

    mb_used = request / (1024 * 1024);
    debugf("[doom] zone heap: %d KiB at %p\n", request / 1024, base);

    last=base;bytes=request;
    *size = request;
    return base;
}

// Doom's clock runs at TICRATE (35Hz) and everything downstream assumes it is
// monotonic from boot.
int I_GetTime(void)
{
    unsigned long long ms = get_ticks_ms();
    return (int)((ms * TICRATE) / 1000ull);
}

void I_StartFrame(void)
{
}

void I_Tactile(int on, int off, int total)
{
    // TODO: drive the Rumble Pak from this once pak detection is in.
    (void)on;
    (void)off;
    (void)total;
}

ticcmd_t *I_BaseTiccmd(void)
{
    return &emptycmd;
}

// The DOS build used this for sub-640K DMA buffers. Plain memory here.
#include <malloc.h>
byte *I_AllocLow(int length)
{
    // V_Init is the sole caller. Keep this aligned slab across sessions.
    // Freeing it between two WAD mounts can leave the heap with enough
    // total memory and no suitable contiguous block for the new canvas.
    static byte *mem;
    static int capacity;
    if(!mem){ mem=(byte *)memalign(64,length);capacity=length; }
    if(length!=capacity)I_Error("Canvas size changed");

    if (!mem)
        I_Error("I_AllocLow: failed on %d bytes", length);

    memset(mem, 0, length);
    return mem;
}

void I_Quit(void)
{
    D_QuitNetGame();
    I_ShutdownSound();
    I_ShutdownGraphics();
    M_SaveDefaults();

    // There is nothing to exit *to* on a console.
    debugf("[doom] I_Quit\n");
    for (;;) {}
}

void I_Error(char *error, ...)
{
    char message[512];
    va_list args;

    va_start(args, error);
    vsnprintf(message, sizeof(message), error, args);
    va_end(args);

    debugf("[doom] FATAL: %s\n", message);

    // Take the display back from the game and put the message on screen --
    // a silent hang is impossible to debug on real hardware.
    extern void fd_wall_abandon(void);
    fd_wall_abandon();
    // The game is over, and the text screen needs room for its own buffers.
    free(last);
    I_ShutdownGraphics();
    console_init();
    console_set_render_mode(RENDER_MANUAL);
    // Not printf: the game's own messages have left stdout in an error state.
    char page[768];
    int length=snprintf(page,sizeof page,"\n\n  HELLPAK 64 " FD_VERSION
        "\n\n  The game stopped:\n\n  %s\n\n  Note this message, then turn the console"
        "\n  off and on. Saved games are safe.\n",message);
    if(length>=(int)sizeof page)length=sizeof page-1;
    write(STDOUT_FILENO,page,length);
    console_render();

    for (;;) {}
}
