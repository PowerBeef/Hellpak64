// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FD_SIGHT_H
#define FD_SIGHT_H

/* SG01. The low four bits of a 16-byte aligned packet position are reserved.
 * Only REJECT may set bit zero. The packet CRC covers the actual cached bytes. */
enum { FD_SIGHT_TRI = 1 };
extern unsigned fd_sight_tri;

static inline int fd_sight_valid(unsigned sectors, unsigned length, unsigned flags)
{
    if (!sectors || sectors > 8191 || flags > FD_SIGHT_TRI)
        return 0;
    unsigned raw = (sectors * sectors + 7) >> 3;
    if (!flags)
        return length == raw;
    unsigned q = sectors >> 3;
    unsigned packed = (4 * q + (sectors & 7)) * (q + 1);
    return packed < raw && length == packed;
}

/* The caller passes valid sector indices from the current level. */
static inline unsigned fd_sight_reject(const unsigned char *matrix, unsigned sectors,
                                       unsigned a, unsigned b, unsigned folded)
{
    unsigned offset, bit;
    if (folded) {
        unsigned high = a > b ? a : b, low = a > b ? b : a;
        unsigned group = high >> 3;
        offset = (4 * group + (high & 7)) * (group + 1) + (low >> 3);
        bit = low & 7;
    } else {
        unsigned addr = a * sectors + b;
        offset = addr >> 3;
        bit = addr & 7;
    }
    return matrix[offset] & (1u << bit);
}
#endif
