/* Written by tools/layout/layout.py. Positions within the data cache, chosen by
   simulating it on recorded pictures. See research/Release-011.md. */
. = ALIGN(. - 0x1520, 0x2000) + 0x1520; *fdfront.o(.rodata.smfont)
*p_spec.o(.rodata.P_CrossSpecialLine) *p_spec.o(.rodata.P_SpawnSpecials)
. = ALIGN(. - 0x1d10, 0x2000) + 0x1d10; *fdwall.o(.rodata.modes.*)
. = ALIGN(. - 0x1de0, 0x2000) + 0x1de0; *fdfront.o(.rodata.cst4)
*fdtone.o(.rodata.curves)
. = ALIGN(. - 0xa0, 0x2000) + 0xa0; *fdhalo.o(.rodata.sources)
*fdfront.o(.rodata.fd_names_ui)
. = ALIGN(. - 0x6d0, 0x2000) + 0x6d0; *fdwall.o(.rodata.tiles.*)
*libdragon.a:inspector.o(.rodata.mips_disasm)
. = ALIGN(. - 0x8b0, 0x2000) + 0x8b0; *r_things.o(.rodata.thin)
. = ALIGN(. - 0xc60, 0x2000) + 0xc60; *fdfront.o(.rodata.smadv)
