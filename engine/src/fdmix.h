// SPDX-License-Identifier: GPL-2.0-or-later
// The game's sound mixer. It implements the part of <mixer.h> that the game and
// the RDK's MIDI player and synthesizer use; these calls are its own.
#ifndef FDMIX_H
#define FDMIX_H
#include <stdbool.h>
#include <stdint.h>

// Samples are read where they are, at the moment the RSP mixes them. Nothing
// that a voice played may be freed, changed or written over until the block it
// was last part of is done.
unsigned fdmix_used(int voice);     // that block
unsigned fdmix_last(void);          // the newest block of all
bool     fdmix_done(unsigned block);
unsigned fdmix_position(int voice); // the sample that it has reached, without loops
void     fdmix_wait(unsigned block);

// For a soft event: call it again this many samples from now, not only when
// something else happens. Without it an envelope could end up to a block late.
void     fdmix_again(int64_t samples);
#endif
