// SPDX-License-Identifier: GPL-2.0-or-later
// -DFD_CHECK_GAPS draws every view four times more, over different
// backgrounds. A pixel that shows the background was drawn by nothing. The
// sky covers a part of the background from the start, so the first two
// pictures leave it to the end. The debug log gets one line per view with
// such pixels, and the totals.
#include <rdk.h>
static volatile uint16_t *view_line(int y){return (uint16_t*)fd_target->buffer+(fd_place_top+y)*SCREENWIDTH+fd_place_left;}
static unsigned gap_views,gap_pixels,gap_bad;
static void fd_check_gaps(int slot)
{
    static uint16_t first[FD_VIEW_LINES][SCREENWIDTH];
    extern byte fd_sky_last[];
    const byte sky=fd_sky_last[slot];
    unsigned found=0;int fx=0,fy=0;
    for(int pass=0;pass<4;pass++){
        rspq_wait();
        // Two colors that the palette does not have
        for(int y=0;y<viewheight;y++)for(int x=0;x<viewwidth<<detailshift;x++)view_line(y)[x]=pass&1?0x5554:0xaaaa;
        validcount++;
        fd_sky_last[slot]=pass<2?0:sky;
        R_ClearSprites();
        fd_draw_world(slot);
        fd_canvas_finish();
        fd_wall_join();
        fd_floor_done();
        for(int y=0;y<viewheight;y++){
            const volatile uint16_t *p=view_line(y);
            for(int x=0;x<viewwidth<<detailshift;x++)if(!(pass&1))first[y][x]=p[x];
            else if(p[x]!=first[y][x]){if(!found++){fx=x;fy=y;}}
        }
    }
    gap_views++;gap_pixels+=viewheight*(viewwidth<<detailshift)*2;gap_bad+=found;
    if(found)debugf("GAPS,%d pixels in view %d, first %d %d, at %d %d %d angle %u, total %u of %u in %u views\n",
        found,slot,fx,fy,viewx>>16,viewy>>16,viewz>>16,viewangle>>16,gap_bad,gap_pixels,gap_views);
    else if(!(gap_views%500))debugf("GAPS,none, total %u of %u in %u views\n",gap_bad,gap_pixels,gap_views);
    validcount++;
    fd_sky_last[slot]=sky;
    R_ClearSprites();
}
