/* Written by tools/layout/layout.py. Positions within the data cache, chosen by
   simulating it on recorded pictures. See research/Release-011.md. */
. = ALIGN(. - 0x1b80, 0x2000) + 0x1b80; *fdmotion.o(.data.fd_alpha)
*libdragon.a:inspector.o(.data.__mips_gpr) *libdragonsys.a:system.o(.data.handle_map) *libdragon.a:inspector.o(.data.__mips_fpreg) *libdragon.a:inspector.o(.data.inspector_pages) *libdragon.a:dragonfs.o(.data.dragon_fs)
. = ALIGN(. - 0x1f20, 0x2000) + 0x1f20; *i_main.o(.data.fd_bloom) *i_main.o(.data.fd_pads)
. = ALIGN(. - 0x90, 0x2000) + 0x90; *fdpool.o(.data.fd_rows) *fdpool.o(.data.fd_banks)
