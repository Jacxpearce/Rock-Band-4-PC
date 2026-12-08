# Rock Band 4 PC

Rock Band 4 for the PlayStation 4 (USA, CUSA02084, update 2.21), running on Windows from your own copy of the game.

> **The game is not included.** You need your own copy of Rock Band 4 for PS4, as a fake package (fPKG), or a dump straight from your ps4
with update 2.21 and any add-ons. This repository and its releases contain no game code, data, art or keys.
> The launcher extracts and installs your copy on your PC and translates all of the code once during setup.

## 🎸 How it runs

The PS4's CPU is an x86-64 processor, so Rock Band 4's own code runs directly on your CPU, unchanged. There
is no CPU emulation. What a PC lacks is the PS4's operating system and graphics hardware, which the game calls into
for everything else. This project provides those, in two executables:

| | **RB4Native.exe** (default) | **RB4Recomp.exe (fallback)** |
|---|---|---|
| Loads and links the game's code | this project's own runtime | shadPS4's loader, at first run, into `RB4Game.dll` |
| Threads, timers, files, memory for the game's code | this project's own runtime | shadPS4 |
| Save data, trophies, audio output, controllers | this project's own runtime | shadPS4 |
| Graphics (PS4 GPU commands and shaders → Vulkan), video, networking stubs | shadPS4's renderer and libraries | shadPS4 |

**RB4Native.exe** is the direction of the project: the game on a runtime written for it, with shadPS4's parts
replaced one library at a time. Graphics is the largest part still provided by shadPS4.

**RB4Recomp.exe** is a build of [shadPS4](https://github.com/shadps4-emu/shadPS4) with this project's fixes. It also
installs the game. The launcher's Play button starts RB4Native.exe when it and the game's code (`game_code\`) are there,
and RB4Recomp.exe otherwise.

## 🚀 Getting started

1. Download the latest release zip and extract it anywhere.
2. Fake packages of your own copy of the game, update 2.21 and any add-ons, extract and install together if they are in the same folder when chosen during setup.
3. Open `Rock Band 4 Launcher.exe` and choose the game pkg or eboot.bin. The launcher checks that it's the right game,
   then installs the game, its update and its add-ons from that folder. This takes 5 to 30 minutes depending on your drive's speed and is about 24 GB.
4. Press **Play**.

Retail packages can't be installed, they require keys that this repo does not include. If you must, make fake packages of your copy first.

## 💻 Requirements

- Windows 10 or 11 (64-bit)
- A graphics card with Vulkan 1.3
- A CPU with AVX2 (x86-64-v3)
- About 24 GB of free space for the installed game
- About 7-10 GB of free ram when the game starts, it reserves memory for the gpu translation.

## ✨ Features

- **Install from your own copy:** fake packages or a dump of the game, its update and its add-ons in one go. Add-on
  packages can also be installed later, on their own.
- **Your converted songs folder read in place:** point the launcher at custom location in the dlc tab
- **Song conversion:** turn Clone Hero songs and rb3con Rock Band 3 packages into Rock Band 4 add-ons from the
  launcher's Convert tab, with ForgeTool, from a fork of [LibForge](https://github.com/maxton/LibForge) (LGPL 2.1).
- **Instruments:** each player can play as a controller, a guitar or a drum kit. Guitars that show up as a
  controller work, including the CRKD guitars in their PC mode (Mode 1).
- **Controller layouts:** remap each controller's buttons in the launcher, and calibrate the whammy bar and tilt.
- **Native controller input** (RB4Native, new): controllers and keyboard input read natively by the game, up to four players.
- **Higher frame rates:** 60, 75, 90, 120, 144, 160, 165 or 240 FPS. Song timing follows the audio, so higher rates
  only draw more often.
- **Your profile name in the game:** the launcher's profile is player 1's name.
- **Trophies without the console's trophy key (WIP):** the icons come from your copy, the names from this project's own list.
  The launcher's Trophy tab shows them.
- **Saves where you can find them:** `user\home\1000\savedata\` next to the game.
- **"Quit the game?"** with B on the main menu
- **Graphics fixes:** a black box that covered part of the picture, occlusion queries, and several shader and Vulkan fixes, some of them
  from the [Bloodborne PC port](https://github.com/Supermedo/bloodborne_pc).
- **The game's window on the launcher's monitor**, windowed, borderless or exclusive full screen.
- **Button glyphs in the launcher** for Xbox, PlayStation, Steam Deck and Switch controllers, following the controller
  you use.

## 🧭 The launcher

| Tab | | What it does |
|---|---|---|
| **Play** | ▶️ | Starts the game with your profile |
| **DLC** | 📦 | Your songs folder, and the add-ons installed with the game, each on or off |
| **Convert** | 🔄 | Converts Clone Hero songs and Rock Band 3 packages into Rock Band 4 add-ons |
| **Achievements(Trophies)** | 🏆 | Your trophies and your progress |
| **Mods** | 🧩 | Developer switches (the game has no compatible mod packs yet) |
| **Controls** | 🎛️ | Controller layouts, whammy and tilt calibration, keyboard keys, each player's instrument, button glyphs |
| **Settings** | ⚙️ | Display, monitor, frame rate and more |

## 🐞 Reporting a problem

Open an issue and attach the logs from the session where it went wrong, with what you were doing when it happened:

- `logs\launcher_*.log` next to the launcher
- `RB4Native.log` next to the game (RB4Native.exe)
- `user\log\rb4recomp.log` (the renderer and shadPS4's libraries)

### Known limitations/Issues

- Online features are off: the game runs as if PlayStation Network were unavailable.
- The audio output adds about 20 ms of delay of its own; the game's calibration accounts for it.
- RB4Native.exe still uses shadPS4 for graphics, video, the PS4 user service and the network libraries.
- Official DLC Install into the addcont folder, instead of your user picked folder
- Only guitar and bass have been tested using a CRKD Multi-platform guitar

## 🔧 Building from source

Needs Windows with Visual Studio 2022 or later Build Tools (C++, with the **C++ Clang Compiler for Windows**
component), CMake, Ninja and Git. Then run:

```
_build\build_all.bat
```

It clones [mothership-q/shadPS4-rb4](https://github.com/mothership-q/shadPS4-rb4) (branch `rb4dx`, commit
`39e61201`) into `_build\src`, applies `_build\patches\` in order, builds RB4Recomp.exe and RB4Native.exe, builds the
launcher (`_build\launcher`, with its libraries in `_build\launcher\sdk`), and writes:

- `RB4Recomp\`: the package (put your installed game there, or let the launcher install it)
- `Releases\RB4Recomp-<version>-build<N>\` and a zip of it: the shareable release, with no game files

The first build takes 20 to 60 minutes. ForgeTool (the Convert tab) is copied in when it has been built in
`D:\LibForge-RE\LibForge`; without it, the build warns and the Convert tab has no converter.

| Folder | What it is |
|---|---|
| `_build\patches\` | This project's changes to shadPS4: fixes, the installer, and RB4Native's runtime (`src/rb4native`) |
| `_build\launcher\` | The launcher: RecompLauncher 3.39.0 with Rock Band 4's profile, its patches and glyphs |
| `NativeRuntime\` | The standalone native runtime (the game's code without shadPS4), and notes on the game's imports |
| `NativeRenderer\` | Notes and tools for a renderer of the project's own: captures, the frame's passes, the GPU calls |

## 🙏 Credits

- [shadPS4](https://github.com/shadps4-emu/shadPS4) and the [shadPS4-rb4](https://github.com/mothership-q/shadPS4-rb4)
  fork (GPL-2.0-or-later): the renderer and the PS4 libraries this project builds on
- The [Bloodborne PC port](https://github.com/Supermedo/bloodborne_pc) (GPL-2.0-or-later), for several fixes
- RecompLauncher by Gustavo Garcia (MIT), the launcher
- [LibForge](https://github.com/maxton/LibForge) (LGPL 2.1), for ForgeTool
- [Xelu's Free Controller Prompts](https://thoseawesomeguys.com/prompts/) (CC0), the launcher's button glyphs
- Dear ImGui, SDL, toml++ and stb, the launcher's libraries
- The Oswald and Source Sans 3 fonts (SIL Open Font License), in the launcher and the quit prompt
- Harmonix, for Rock Band 4

## 📜 License

RB4Recomp.exe and RB4Native.exe are built from shadPS4 and are under the GPL-2.0-or-later, as are this project's patches
to it. The launcher is under the MIT License. Third-party components keep their own licenses (`licenses\` in a
release).

Rock Band is a trademark of Harmonix Music Systems. This project is not affiliated with or endorsed by Harmonix, Sony
Interactive Entertainment or the shadPS4 project.
