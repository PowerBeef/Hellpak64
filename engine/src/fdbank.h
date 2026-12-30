// SPDX-License-Identifier: GPL-2.0-or-later
// The instruments. A song uses 3 to 15 of the 66 tones and up to 24 of the 47
// drums, and those stay in memory for as long as it is playing.
#ifndef FDBANK_H
#define FDBANK_H
#include <mid64.h>
#include <sf64.h>

sf64_bank_t *fdbank_open(const char *path);
// Load the samples that a song plays and free those that it does not. The
// mixer must be done with the previous song.
void fdbank_load(mid64player_t *song);
void fdbank_free(void);
#endif
