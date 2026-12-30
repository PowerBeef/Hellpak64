/* Written by tools/layout/layout.py. Positions within the data cache, chosen by
   simulating it on recorded pictures. See research/Release-011.md. */
. = ALIGN(. - 0x9a0, 0x2000) + 0x9a0;
