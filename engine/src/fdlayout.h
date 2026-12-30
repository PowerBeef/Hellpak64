// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_LAYOUT_H
#define FD_LAYOUT_H
// Everything on the 320 x 240 output is placed in whole lines. The art of the
// game is made for 200 rows, so a row of it is 1.2 lines high.
#define FD_TALL 1.2f
enum { FD_LINES=240 };
// One player: the view, then the status bar.
enum { FD_VIEW_LINES=202, FD_VIEW_MIDDLE=101, FD_STATUS_LINES=38 };
// Several players: each pane has 120 lines, a view and a strip for the score.
// Upper panes put their strip below the view and lower panes put it above, so
// all of the text meets at the middle of the screen. The horizon is not in the
// middle of these views, since Doom hides a part of them under its status bar.
enum { FD_PANE_LINES=120, FD_PANE_VIEW=106, FD_PANE_MIDDLE=46, FD_STRIP_LINES=14 };
static inline int fd_lower_pane(int pads,int player){return pads==2?player==1:player>=2;}
static inline int fd_strip_top(int lower){return lower?FD_PANE_LINES:FD_PANE_VIEW;}
static inline int fd_view_top(int lower){return lower?FD_PANE_LINES+FD_STRIP_LINES:0;}
// Which panes a picture draws anew: 1 for the upper ones, 2 for the lower ones, or both.
// The others come from the picture before it. See take_turns in fdfront.c.
extern int fd_fresh_panes,fd_pads;
static inline int fd_fresh(int player){return fd_pads==1 || fd_fresh_panes>>fd_lower_pane(fd_pads,player)&1;}
// First text column inside a strip. Panes on the left edge start past the margin.
static inline int fd_strip_left(int player,int width){return width==320||!(player&1)?18:6;}
#endif
