/* Written by tools/layout/layout.py. Positions within the data cache, chosen by
   simulating it on recorded pictures. See research/Release-011.md. */
. = ALIGN(. - 0xea0, 0x2000) + 0xea0; *fdfront.o(.rodata.smfont)
*fdmodel.o(.rodata.verts) *hu_stuff.o(.rodata.french_shiftxform)
. = ALIGN(. - 0x1b10, 0x2000) + 0x1b10; *fdwall.o(.rodata.tiles.*)
*fdfront.o(.rodata.fd_names_ui)
. = ALIGN(. - 0x1d70, 0x2000) + 0x1d70; *fdwall.o(.rodata.modes.*)
. = ALIGN(. - 0x1e20, 0x2000) + 0x1e20; *fdfront.o(.rodata.cst4)
