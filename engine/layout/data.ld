/* Written by tools/layout/layout.py. Positions within the data cache, chosen by
   simulating it on recorded pictures. See research/Release-011.md. */
. = ALIGN(. - 0x1c40, 0x2000) + 0x1c40; *fdmotion.o(.data.fd_alpha)
*libdragon.a:inspector.o(.data.__mips_gpr) *libdragonsys.a:system.o(.data.handle_map) *libdragon.a:inspector.o(.data.__mips_fpreg)
. = ALIGN(. - 0x1e40, 0x2000) + 0x1e40; *fdfx.o(.data.depths)
*libdragon.a:inspector.o(.data.inspector_pages) *libdragon.a:dragonfs.o(.data.dragon_fs)
. = ALIGN(. - 0x1f70, 0x2000) + 0x1f70; *i_main.o(.data.fd_bloom) *i_main.o(.data.fd_pads)
. = ALIGN(. - 0x1fc0, 0x2000) + 0x1fc0; *fdpool.o(.data.fd_rows) *fdpool.o(.data.fd_banks)
. = ALIGN(. - 0x280, 0x2000) + 0x280; *i_video.o(.data.fd_fresh_panes)
