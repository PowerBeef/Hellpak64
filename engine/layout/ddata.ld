/* Written by tools/layout/layout.py. Positions within the data cache, chosen by
   simulating it on recorded pictures. See research/Release-011.md. */
. = ALIGN(. - 0x1f00, 0x2000) + 0x1f00; *r_main.o(.data.finecosine) *r_main.o(.data.validcount)
*v_video.o(.data.gammatable) *p_switch.o(.data.alphSwitchList) *g_game.o(.data.pars)
. = ALIGN(. - 0x860, 0x2000) + 0x860; *r_bsp.o(.data.checkcoord)
*d_items.o(.data.weaponinfo)
. = ALIGN(. - 0xa50, 0x2000) + 0xa50; *info.o(.data.states)
*sounds.o(.data.S_music) *m_misc.o(.data.defaults)
. = ALIGN(. - 0x1bc0, 0x2000) + 0x1bc0; *m_random.o(.data.rndtable)
. = ALIGN(. - 0x1d10, 0x2000) + 0x1d10; *p_enemy.o(.data.yspeed) *p_enemy.o(.data.xspeed)
*wi_stuff.o(.data.epsd2animinfo) *m_menu.o(.data.SoundMenu)
. = ALIGN(. - 0x1f30, 0x2000) + 0x1f30; *tables.o(.data.finesine)
*p_spec.o(.data.animdefs) *am_map.o(.data.cheat_player_arrow) *hu_stuff.o(.data.mapnames)
. = ALIGN(. - 0x3f0, 0x2000) + 0x3f0; *info.o(.data.mobjinfo)
