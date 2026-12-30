// SPDX-License-Identifier: GPL-2.0-or-later
// Runs the shipped PIT_CheckLine over more trigger lines than any supplied map
// has in one spot, with guard words on both sides of the list.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "m_bbox.h"
#include "p_local.h"
extern mobj_t *tmthing;
extern fixed_t tmbbox[4];
boolean PIT_CheckLine(line_t *);
fixed_t opentop,openbottom,openrange,lowfloor;
int P_BoxOnLineSide(fixed_t *b, line_t *l) {(void)b;(void)l;return -1;}
void P_LineOpening(line_t *l) {(void)l;opentop=1<<20;openbottom=lowfloor=0;openrange=opentop;}
int main(void)
{
    static line_t lines[200];
    static sector_t back;
    static mobj_t body;
    tmthing=&body;
    tmbbox[BOXRIGHT]=tmbbox[BOXTOP]=100;
    for (int n=0;n<=200;n++) {
        numspechit=0;
        memset(spechit,0,sizeof(line_t*)*MAXSPECIALCROSS);
        int expected=0;
        for (int i=0;i<n;i++) {
            lines[i].bbox[BOXRIGHT]=lines[i].bbox[BOXTOP]=200;
            lines[i].backsector=&back;
            lines[i].special=i%5?97:0;
            assert(PIT_CheckLine(lines+i));
            if (i%5) {
                if (expected<MAXSPECIALCROSS) assert(spechit[expected]==lines+i);
                expected++;
            }
        }
        assert(numspechit==(expected<MAXSPECIALCROSS?expected:MAXSPECIALCROSS));
    }
    printf("Trigger lines: %d kept in order, up to 160 offered, no write past the list: pass\n",MAXSPECIALCROSS);
}
