# How a release is made

GitHub builds the game from the source code. Nobody has to upload a file.

## Every change

The [Build](https://github.com/PowerBeef/Hellpak64/actions/workflows/build.yml) workflow builds the game, runs `verify.sh`, and keeps the files on the page of the run for two weeks.

## A new version

1. Raise the version in [`engine/src/fdversion.h`](../engine/src/fdversion.h).
2. Describe it in [`CHANGELOG.md`](../CHANGELOG.md), in a section with the same number.
3. Test the game in ares and Gopher64, and put its SHA-256 in [`tested.sha256`](tested.sha256).
4. Once this is on the main branch, open [Release](https://github.com/PowerBeef/Hellpak64/actions/workflows/release.yml) and press **Run workflow**.

The workflow builds the game again. It publishes it only if

- the version is new,
- the game is byte for byte the tested one,
- its changes are described, and
- all checks pass.

The text of the release comes from [`notes.md`](notes.md) and the section in the changelog. Tick the box for a draft to look at everything before anyone else can.

| File | |
| --- | --- |
| [`pack.sh`](pack.sh) | Collects the files and the text in `release/out` |
| [`notes.md`](notes.md) | The text of every release, with gaps for the version and its changes |
| [`tested.sha256`](tested.sha256) | The game that passed the tests in both emulators |
