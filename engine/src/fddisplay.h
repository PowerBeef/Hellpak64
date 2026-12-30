// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_DISPLAY_H
#define FD_DISPLAY_H
// Shrink the whole picture inside black borders: 0 off, 1 small (2.5%), 2 CRT (5%).
void I_SetSafeArea(int mode);
// Rebuild the hardware palette after a brightness change.
void I_RefreshPalette(void);
#endif
