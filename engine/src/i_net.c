// d_net.c expects a doomcom block, so describe a one-node "network". All two to
// four split-screen players run on this one console: fdfront.c builds their
// commands from the local pads and no packet is ever sent.

#include <stdlib.h>
#include <string.h>

#include "doomdef.h"
#include "doomstat.h"
#include "d_net.h"
#include "i_net.h"
#include "i_system.h"

void I_InitNetwork(void)
{
    static doomcom_t local; doomcom=&local;

    if (!doomcom)
        I_Error("I_InitNetwork: out of memory");

    memset(doomcom, 0, sizeof(*doomcom));

    doomcom->id = DOOMCOM_ID;
    doomcom->numplayers = doomcom->numnodes = 1;
    doomcom->deathmatch = false;
    doomcom->consoleplayer = 0;
    doomcom->ticdup = 1;
    doomcom->extratics = 0;

    netgame = false;
}

void I_NetCmd(void)
{
    I_Error("I_NetCmd: no network on this console");
}
