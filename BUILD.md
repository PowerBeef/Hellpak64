# Build Hellpak 64 0.19.3

This unofficial N64 homebrew build uses the three supplied Freedoom and FreeDM 0.13.0 WADs. All 36 Phase 1 levels, 32 Phase 2 levels and 32 FreeDM arenas fit in one cartridge image. The cartridge requests an Expansion Pak for 8 MiB of RAM, 128 KiB FlashRAM and four N64 controller ports.

## Build the cartridge

Use a fresh extraction under a Linux path without spaces. The pinned SDK bootstrap supports x86-64 and arm64 Linux. On Apple Silicon, an arm64 Linux VM or container can run the shell scripts. The verification host for this release used x86-64 Linux.

Install the host dependencies. The following packages are for Debian or Ubuntu.

```sh
sudo apt-get update
sudo apt-get install -y bash build-essential ca-certificates curl dpkg-dev patch python3 python3-pil python3-numpy unzip liblz4-1 libmpc3 libmpfr6 libgmp10 zlib1g-dev xz-utils
```

From the source root, build the game.

```sh
bash build.sh
```

The output is `Hellpak64-0.19.3.z64` in that directory. The script also prints its SHA-256. The default path uses the prepared cartridge bank, generated UI arrays, converted music and baked model. No game data is downloaded. The compiler emits warnings in the upstream C code.

To play, open the image in ares with the Expansion Pak enabled and an N64 controller assigned to port one. Start resumes the last checkpoint, or starts a new game if there is none. A opens setup. For FreeDM connect each selected local player to a separate controller port. Back up earlier saves before switching builds.

## Toolchain

With no N64_INST set, the first build downloads the RealityDevKit sources and MIPS toolchain, verifies both SHA-256 digests and installs them under `sdk/`. Subsequent builds use that installation offline. Set `JOBS=2` for a smaller parallel build. The pinned RealityDevKit source revision is [db6698d2dcf744353053bdfde152761b6e0e3275](https://github.com/n64brew/realitydevkit/tree/db6698d2dcf744353053bdfde152761b6e0e3275). The local build uses mips64-elf GCC 16.2.0.

The upstream package is replaced over time, and an unexpected digest stops setup. Keep a copy while it is still there:

```sh
bash sdk/mirror.sh /path/to/keep     # about 222 MB, both architectures
```

Setup looks in `sdk/mirror/` first, or in the folder or https address in `F64_TOOLCHAIN_MIRROR`. It checks every file against the pinned digests wherever it came from. You can also set N64_INST to an existing matching installation. Its directory should contain `bin/mips64-elf-gcc` and `include/n64.mk`. To retry a partially installed local SDK, run the following from the source root.

```sh
bash sdk/bootstrap-linux.sh "$PWD/sdk"
bash build.sh
```

The location of the SDK and of the project no longer affects the ROM. Two SDKs built separately in different folders gave the same images. Use the bundled bootstrap script for the SDK, because it sets the option this needs. An SDK set up for 0.11 or later works as well. The sound mixer that was patched up to 0.13 is no longer used.

## Other images

| Command | Image | Purpose |
| --- | --- | --- |
| `make -C engine` | `F64.z64` | The release, without timers |
| `make -C engine BENCH=1` | `F64-bench.z64` | The same game with phase timers for ares and Gopher64 |
| `make -C engine TEST=1` | `F64-test.z64` | The [console test](tests/console/README.md) |

## Regenerate from the supplied archives

The two original distributions under `upload/` contain the three IWADs. To rebuild and validate the game bank from those files, regenerate the UI data and convert the scores again, run the following in a fresh source extraction.

```sh
bash build.sh --from-wads
```

This command checks `inputs.sha256`, then extracts both distributions to temporary storage. The verifier compares names, sizes and resource bytes through the actual C decoder. The builder regenerates the render index, the [wall bank](engine/tools/FDW3.md), the [picture bank](engine/tools/FDS1.md) and the [sound bank](engine/tools/FDA1.md) as dependencies of the cartridge filesystem. A different LZ4 encoder, font rasterizer or toolchain may change output bytes. The conversion scripts use the SDK's audioconv64 and the supplied MIDI data.

The baked equipment model is independent. [The model notes](engine/art/README.md) explain how to regenerate it using Sculta. [The packet format](engine/tools/FDP1.md) and [the packer report](engine/tools/fdpack-report.json) describe the indexed game bank.

## Build inventory

- `engine/src/` contains platform integration, menus, local play, save handling, audio, storage and rendering.
- `engine/vendor/doom/` contains the modified Doom gameplay and rendering sources.
- `engine/filesystem/cart/` contains the game bank, render index, floor and wall textures, pictures of monsters and items, sound effects, title pictures, score data and notices used to build the ROM.
- `engine/layout/` holds the position of every busy function and variable in the CPU's caches. [The placement notes](engine/tools/layout/README.md) explain how it was chosen.
- `engine/tools/`, `engine/ui/` and `engine/art/` contain host tooling, fonts and model sources.
- `sdk/bootstrap-linux.sh` installs the pinned SDK when needed.
- `release/` and `.github/workflows/` build and publish the game on GitHub. [How a release is made](release/README.md) explains the steps.
- [Notices and attribution](NOTICE.md) identify the upstream projects and corresponding license files.
