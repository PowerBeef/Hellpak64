<p align="center">
  <img src="docs/banner.png" alt="Hellpak 64. A free homebrew shooter for the Nintendo 64. 100 maps, 1 to 4 players, built with Freedoom" width="100%">
</p>

<p align="center">
  <a href="https://github.com/PowerBeef/Hellpak64/releases/latest"><img src="https://img.shields.io/badge/DOWNLOAD-Hellpak_64-F7B23A?style=for-the-badge&labelColor=5C0604" alt="Download"></a>
  <img src="https://img.shields.io/badge/PLAYERS-1_to_4-2A2A33?style=for-the-badge&labelColor=5C0604" alt="1 to 4 players">
  <img src="https://img.shields.io/badge/NEEDS-Expansion_Pak-2A2A33?style=for-the-badge&labelColor=5C0604" alt="Needs an Expansion Pak">
  <a href="LICENSE"><img src="https://img.shields.io/badge/LICENSE-GPL--2.0-2A2A33?style=for-the-badge&labelColor=5C0604" alt="License: GPL 2.0"></a>
</p>

<p align="center">
  <b>Demons, rockets and split-screen chaos on a console from 1996.</b><br>
  Two full campaigns and 32 deathmatch arenas on one cartridge, with glowing light,<br>
  soft shadows and explosions you can see through.
</p>

<p align="center">
  <img src="docs/gameplay.gif" alt="Rockets over a lava field, plasma in a flooded hall, a candle-lit altar, a four-player match and a cyborg guardian" width="624">
</p>

<p align="center">
  <a href="#-play-it-now">Play it</a> ·
  <a href="#-whats-on-the-cartridge">What's inside</a> ·
  <a href="#-controls">Controls</a> ·
  <a href="#-four-players-one-screen">Four players</a> ·
  <a href="#-how-it-works">How it works</a> ·
  <a href="#-questions">Questions</a> ·
  <a href="#-build-it">Build it</a>
</p>

---

## 🔥 Play it now

1. **Get the game.** Download the `.z64` file from the [latest release](https://github.com/PowerBeef/Hellpak64/releases/latest).
2. **Get an emulator.** [ares](https://ares-emu.net/) or [Gopher64](https://github.com/gopher64/gopher64), both free. Others are not accurate enough, see [Questions](#-questions).
3. **Open the file, press Start, and go.** Progress is saved on the cartridge.

**On a real Nintendo 64:** the game is made for the console, with a flash cartridge and an Expansion Pak. So far it has only been tested in accurate emulators. If you try it on hardware, please [tell me how it went](https://github.com/PowerBeef/Hellpak64/issues).

## 💀 What's on the cartridge

<table>
  <tr>
    <td width="50%"><img src="docs/lava.png" alt="Aiming a rocket launcher at armored guardians on a lava field"><br><b>100 maps.</b> The 36 maps of Phase 1, the 32 of Phase 2 and 32 arenas for deathmatch.</td>
    <td width="50%"><img src="docs/candles.png" alt="An explosion throws orange light on the floor and walls of a candle-lit room"><br><b>Light that reacts.</b> Shots and explosions color the walls and the floor around them.</td>
  </tr>
  <tr>
    <td><img src="docs/courtyard.png" alt="A courtyard full of monsters under a cloudy sky"><br><b>Big open fights.</b> Courtyards, bases and temples, full of monsters.</td>
    <td><img src="docs/guardian.png" alt="A cyborg guardian leans over the player, lit by candelabras"><br><b>Hot fire, soft shadows.</b> Flames and plasma glow, and you can see through them.</td>
  </tr>
  <tr>
    <td><img src="docs/crypt.png" alt="Plasma bolts light up a dark crypt"><br><b>Dark places that stay colorful.</b> Smooth light from pixel to pixel, without visible steps.</td>
    <td><img src="docs/hall.png" alt="Soldiers and beasts attack through a striped industrial hall"><br><b>Quick.</b> Close to 60 pictures per second alone, and about 50 with four players.*</td>
  </tr>
</table>

And also: over 100 pieces of music, checkpoints for every campaign, an automap, brightness and safe-area settings for old TVs, and auto run.

<sub>* On average, in fights that a bot played in ares, set to the timing that was measured on real consoles. The heaviest arenas are slower. See [how fast it runs](docs/PERFORMANCE.md).</sub>

## 🎮 Controls

| Control | In play |
| :---: | --- |
| **Stick** | Move and turn |
| **Z** | Fire |
| **A** | Open doors, use switches, respawn |
| **C ◀ ▶** | Strafe |
| **C ▲ ▼** | Change weapon |
| **R** | Run or walk |
| **B** | Hold to strafe with the stick |
| **L** | Automap |
| **Start** | Pause, options, save a checkpoint |

## 👥 Four players, one screen

<p align="center">
  <img src="docs/four-players.png" alt="Four views on one screen in the middle of a firefight" width="624">
</p>

- **Quick match:** highlight **FreeDM** and press **Start**. For three players, press **C ▲**.
- **Your rules:** press **A** instead, and choose the arena, 2 to 4 players and the frag limit.
- **Three players get a bonus.** The free quarter of the screen shows the score, the time and who is in the lead.

Plug the first controller into port 1 and the others in order.

## 🧠 How it works

A Nintendo 64 has three workers. The game keeps all of them busy at the same time:

```mermaid
flowchart LR
    A["🎮 Controllers"] --> B
    B["<b>Main processor</b><br/>monsters, doors,<br/>what you can see"] --> C["<b>RSP</b><br/>shapes of walls and floors,<br/>light, mixing sound"]
    C --> D["<b>RDP</b><br/>paints the picture:<br/>light, glow, fire"]
    D --> E["📺 TV"]
```

- **The game moves 35 times per second, the picture up to 60.** The steps in between are worked out for every picture, so everything moves smoothly.
- **The graphics chips do most of the drawing.** Programs written for the RSP build every wall and floor and work out the light.
- **Everything is checked.** Thousands of pictures on all 100 maps have to look exactly the same in two emulators, and the same input always has to lead to the same game.

Want the details? Every version has an [engineering record](CHANGELOG.md#before), with what worked, what didn't, and the numbers.

## ❓ Questions

<details>
<summary><b>Is this Doom?</b></summary>
<br>

No. The maps, monsters, art and music come from [Freedoom](https://freedoom.github.io/), a free game made by volunteers. The engine grew out of the Doom source code that id Software released in the 1990s. You need no other game to play.
</details>

<details>
<summary><b>Why doesn't it work in my emulator?</b></summary>
<br>

The game runs its own programs on the N64's graphics chips. Many emulators only imitate what well-known games do with them, including most of those for phones and handhelds. ares and Gopher64 recreate the chips themselves.
</details>

<details>
<summary><b>Do I need the Expansion Pak?</b></summary>
<br>

Yes. The game uses 8 MB of memory. ares and Gopher64 have it switched on by default.
</details>

<details>
<summary><b>I played "F64 Nightshift". Can I keep my save?</b></summary>
<br>

Yes, that was the old name of this game. Emulators usually name the save after the game file, so give a copy of your save the new name.
</details>

<details>
<summary><b>I found a bug. What now?</b></summary>
<br>

Please [open an issue](https://github.com/PowerBeef/Hellpak64/issues). Say which emulator or console you use, which map you were on and what you did. If the game stops, it shows a message on the screen. A photo of that helps a lot.
</details>

## 🔧 Build it

You need Linux. The script fetches the tools, builds the game and prints its SHA-256, which has to match the one in the release.

```sh
bash build.sh              # from the prepared data
bash build.sh --from-wads  # from the original Freedoom files
bash verify.sh             # runs the tests and checks their results
```

[BUILD.md](BUILD.md) lists what to install, and [tests/README.md](tests/README.md) explains the tests. GitHub [builds and checks](https://github.com/PowerBeef/Hellpak64/actions/workflows/build.yml) every change, too, and [makes the releases](release/README.md).

| Folder | What's in it |
| --- | --- |
| [`engine/`](engine) | The game itself |
| [`tests/`](tests) | Tests and their results |
| [`research/`](research) | Notes and records of every version |
| [`ares/`](ares), [`gopher64/`](gopher64) | Tools to test in both emulators |
| [`release/`](release) | How a release is made |

## 📜 Credits and license

Hellpak 64 stands on the work of many people:

- **[Freedoom](https://freedoom.github.io/)** and its [contributors](licenses/CREDITS.txt) made the maps, monsters, art, sounds and [music](licenses/CREDITS-MUSIC.txt), under the [BSD license](licenses/COPYING.txt).
- **id Software** released the Doom engine as free software.
- **[doom-n64](https://github.com/efrenjgb/doom-n64)** is the N64 port of that engine from which this one grew.
- **[Reality Development Kit](https://github.com/n64brew/realitydevkit)**, formerly libdragon, makes modern N64 development possible.

The engine is free software under the [GNU General Public License 2](LICENSE). [NOTICE.md](NOTICE.md) lists every source. If you pass the game on, pass on these notices and the source code, too.

<sub>This is an unofficial homebrew project. It is not made, approved or endorsed by the Freedoom project, id Software or Nintendo. The pictures show the real game in ares. An automatic player was placed in lively spots for them.</sub>
