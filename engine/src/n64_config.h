#ifndef __N64_CONFIG__
#define __N64_CONFIG__

// Zone heap sizes. Doom wants ~4MB for the full game; on a stock 4MB console
// we have to leave room for framebuffers, the audio heap and the stack, so we
// take what is left and lean on the Expansion Pak when it is present.
#define DOOM_HEAP_4MB   (2 * 1024 * 1024 + 512 * 1024)
// On-console music synthesis from the SF64 bank in filesystem/<game>/music/.
// Build that data with tools/build-music.sh before enabling this.
#ifndef N64_MUSIC
#define N64_MUSIC 1
#endif

// With music enabled the bank needs 1-2MB of its own: sf64_load decompresses
// the metadata and allocates preset/region/sample tables in RAM (the samples
// themselves stream from ROM).
#if N64_MUSIC
// About 400 KiB stay free next to the Doom zone on the largest maps. They cover
// session transitions, music and SDK allocator headroom.
#define DOOM_HEAP_8MB   (4344 * 1024)
#else
#define DOOM_HEAP_8MB   (6 * 1024 * 1024)
#endif

// Master gain on the sound mixer, i.e. mixing headroom.
//
// Doom's sfx_volume at maximum puts per-channel gain at 1.0, and a single sound
// then peaks at about half of full scale. Eight channels sum, so two loud
// overlapping sounds reach the ceiling and a third saturates -- which is
// audible distortion during a firefight even though nothing clips when one
// sound plays alone. Below unity leaves room for the sum.
#ifndef N64_SFX_GAIN
#define N64_SFX_GAIN 0.6f
#endif

// VI output filtering.
//
// The RDP stores the light with 5 bits per channel and a dither pattern. The
// video output averages neighbors of similar color, which removes the pattern
// and brings back most of the lost shades. Every pixel has full coverage, so
// the antialiasing part of the filter changes nothing else.
#ifndef N64_VI_FILTERS
#define N64_VI_FILTERS FILTERS_RESAMPLE_ANTIALIAS_DEDITHER
#endif

#endif
