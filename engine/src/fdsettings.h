// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_SETTINGS_H
#define FD_SETTINGS_H
#include <stdint.h>
// Player options. Kept with the checkpoints and applied on every mount.
// These live outside the engine snapshot that main() restores.
typedef struct { uint8_t sfx, music, gamma, autorun, safe; } fd_settings_t;
enum { FD_VOLUME_MAX=15, FD_GAMMA_MAX=4, FD_SAFE_MAX=2 };
extern fd_settings_t fd_settings;
static inline int fd_settings_valid(const fd_settings_t *s) {
    return s->sfx<=FD_VOLUME_MAX && s->music<=FD_VOLUME_MAX &&
           s->gamma<=FD_GAMMA_MAX && s->autorun<=1 && s->safe<=FD_SAFE_MAX;
}
#endif
