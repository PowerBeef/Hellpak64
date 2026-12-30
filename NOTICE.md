# Hellpak 64 0.19.2 notices

Hellpak 64, called F64 Nightshift up to 0.19, is an unofficial Nintendo 64 homebrew project. It is not made, approved or endorsed by the Freedoom project. This package carries the modified sources for game initialization, controller input, local play, cartridge storage, sound and graphics, dated 30 December 2026. It builds on Linux Doom and the N64 platform port [efrenjgb/doom-n64](https://github.com/efrenjgb/doom-n64/tree/6ca49d30499a839c50a1d98d05dc188d344a7607). The starting doom-n64 source archive had SHA-256 `072d4626b6570e2f35000a2edb0f4c39533c901a6edd14c19ffe61d74010ecdc`.

The engine distribution uses the GNU General Public License version 2. Project changes use GPL-2.0-or-later where indicated. See [engine/LICENSE](engine/LICENSE), [engine/vendor/doom/LICENSE.TXT](engine/vendor/doom/LICENSE.TXT), [licenses/GPL2.txt](licenses/GPL2.txt) and the notices in individual files. The software comes without warranty.

## Data and credits

The original Freedoom and FreeDM 0.13.0 archives appear under `upload/`. Their credits and licenses also apply to the data derived from them. The music sequences come from these supplied WADs. The cartridge includes the data and font notices in its filesystem.

- [Freedoom data license](licenses/COPYING.txt)
- [Freedoom contributor credits](licenses/CREDITS.txt)
- [Music credits](licenses/CREDITS-MUSIC.txt)
- [Barlow Condensed font license](licenses/OFL.txt)
- [DM Mono font license](licenses/DM-OFL.txt)
- [RealityDevKit notice](licenses/RDK.txt). `engine/src/rsp_fdmix.S` is based on its sound mixing program by Giovanni Bajo.

The test tools can download and build [ares](https://github.com/ares-emulator/ares) and [Gopher64](https://github.com/gopher64/gopher64). Neither is included. Gopher64 uses the GNU General Public License version 3. The small observer in `gopher64/trace.rs` is offered under the same terms for use with it.

`tests/console-cost/playtendo` holds the RDP cost model, a timing test and its console measurements from [playtendo](https://github.com/dacolera/playtendo) under the [BSD 3-Clause license](tests/console-cost/playtendo/LICENSE). They are used by the tests only and are not part of the cartridge.

## Design references

[Pyrite64](https://github.com/HailToDodongo/pyrite64) informed the reduced-resolution light treatment. [Sculta](https://github.com/wrong-nebula/sculta/releases/tag/v0.5.1) generated the equipment model offline. The architectural studies also consulted [DOOM64-RE](https://github.com/Erick194/DOOM64-RE), [Perfect Dark](https://github.com/n64decomp/perfect_dark) and [The World Is Not Enough](https://github.com/RetroReversing/twine-n64-decomp). The cartridge requires no commercial N64 game images. This project does not imply endorsement by Nintendo, the Freedoom contributors or the tool authors.

The [reference notes](research/README.md) identify the Half-Life N64, Halo 64, DOOM-FX, Quake GBA and Hollowmere source snapshots reviewed for engineering ideas. Their assets and implementations are excluded. The optional probes in that directory operate on Hellpak 64 sources and the supplied game data.

The 0.9 engineering study used [D32XR](https://github.com/viciious/d32xr/tree/1616013d49e90e232e7336cfa42f4a10baad0732) as a design reference. No D32XR implementation or assets were imported.
