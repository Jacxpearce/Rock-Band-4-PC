# Rock Band 4 PC

Rock Band 4 for the PlayStation 4 (USA, CUSA02084, update 2.21), running on Windows from your own copy of the game.

> **The game is not included.** You need your own copy of Rock Band 4 for PS4, as fake packages (fPKG) of the game,
> update 2.21 and any add-ons, or as a dump. This repository and its releases contain no game code, data, art or keys:
> the launcher installs your copy on your PC the first time it runs.

**Latest version: 0.1.4**

## 🎸 How it runs

The PS4's CPU is an ordinary x86-64 processor, so Rock Band 4's own code runs directly on your CPU, unchanged. There
is no CPU emulation. What a PC lacks is the PS4's operating system and graphics hardware, which the game calls into
for everything else. **RB4Native.exe** provides those:

| | Provided by |
|---|---|
| Loading and linking the game's code | this project's own runtime |
| Threads, timers, files and memory for the game's code | this project's own runtime |
| Save data, trophies, audio output, controllers and keyboard | this project's own runtime |
| Installing the game from your packages | this project's installer |
| Graphics (PS4 GPU commands and shaders → Vulkan), video, the user service, networking stubs | shadPS4's renderer and libraries |

RB4Native.exe is the only game executable. The project replaces shadPS4's parts one library at a time; graphics is the
largest part still provided by shadPS4.

> Since 0.1.4 the old shadPS4-based **RB4Recomp.exe** is gone. A release still contains a tiny `RB4Recomp.exe`, but it
> is only a stand-in that starts RB4Native.exe, so that launchers up to 0.1.3 can update.

## 🚀 Getting started

1. Download the latest release zip and extract it anywhere.
2. Make fake packages (fPKG) of your own copy: the game, update 2.21 and any add-ons, all in one folder.
3. Open `Rock Band 4 Launcher.exe` and choose any one of those packages. The launcher checks that it's the right game,
   then installs the game, its update and its add-ons from that folder. This takes 10 to 30 minutes and about 24 GB.
   A dump works too: choose its `eboot.bin`.
4. Press **Play**.

Retail packages can't be installed; make fake packages of your copy first.

From 0.1.3 on, the launcher's **Updates** section finds new releases on this repository's GitHub page and installs
them in place, leaving the installed game, your add-ons, saves, settings and logs alone.

## 💻 Requirements

- Windows 10 or 11 (64-bit)
- A graphics card with Vulkan 1.3
- A CPU with AVX2 (x86-64-v3)
- About 24 GB of free space for the installed game
- 16 GB of RAM or more recommended (render resolutions above 1080p need more memory)

## ✨ Features

### Installing and songs

- **Install from your own copy:** fake packages or a dump of the game, its update and its add-ons in one go. Add-on
  packages can also be installed later, on their own.
- **Your songs folder read in place:** point the launcher at your add-on folder (this is where converts are saved),
  nothing is copied. Each add-on can be turned on or off.
- **Song conversion:** turn Clone Hero songs and Rock Band 3 packages (`rb3con`) into Rock Band 4 add-ons from the
  launcher's Convert tab, with ForgeTool, from a fork of [LibForge](https://github.com/maxton/LibForge) (LGPL 2.1).

### Graphics

- **Render resolution:** from 1280x720 to 3840x2160 (Settings > Display). 4K works: the game's graphics memory grows
  with the resolution so songs load at high resolutions.
- **Ultrawide:** on a 21:9 or 32:9 screen the game draws wider instead of showing bars at the sides. The **Image
  format** setting picks your screen's shape (the default), 16:9, 21:9 or 32:9. The width stays at most 3840 pixels.
- **The window follows the render resolution** in Window mode, and takes the chosen image format's shape.
- **Higher frame rates:** 60, 75, 90, 120, 144, 160, 165 or 240 FPS. Song timing follows the audio, so higher rates
  only draw more often.
- **Shaders kept between runs:** compiled shaders are saved, so a stutter for a new shader happens only the first time
  it is ever seen, not on every start.
- **Graphics fixes:** a black box that covered part of the picture, occlusion queries, quad permutes that read garbage
  at triangle edges (from another player's build), and several shader and Vulkan fixes, some of them from the
  [Bloodborne PC port](https://github.com/Supermedo/bloodborne_pc).
- **The game's window on the launcher's monitor**, windowed, borderless or exclusive full screen.

### Controls

- **Plastic instruments:** each player plays as Controller, Guitar or Drums. Guitars that show up as a controller
  work, including the CRKD guitars in their PC mode (Mode 1).
- **Native controller input:** controllers, keyboard, light bar and rumble read and driven by the runtime itself, up to
  four players.
- **Controller layouts:** remap each controller's buttons in the launcher, and calibrate the whammy bar and tilt.
- **Strum on a stick:** Strum up and Strum down can be put on a stick direction in a controller's layout; the D-pad
  keeps strumming too.
- **Keyboard keys:** remap the keyboard on the Controls tab; player 1 always has the keyboard.
- **The keyboard as a guitar:** with player 1 on Guitar, the keyboard plays frets, solo frets, strum, whammy (L2/R2's
  key) and **Overdrive** (D-pad left's key, the guitar tilted up), whatever keys you choose. A connected guitar or
  controller works at the same time.
- **Auto strum:** an option for each player. In a song each fret you press strums by itself; the strum bar still works,
  and the menus are unaffected.
- **Button glyphs in the launcher** for Xbox, PlayStation, Steam Deck and Switch controllers, following the controller
  you use.

### Audio

- **Low-latency audio output** without crackle: the queue is kept to what the device needs.

### The game

- **"Quit the game?"** with B on the main menu, styled like the launcher.
- **Your profile name in the game:** the launcher's profile is player 1's name.
- **Trophies without the console's trophy key:** the icons come from your copy, the names from this project's own list.
  The launcher's Trophies tab shows them, and the game shows a pop-up when you earn one.
- **Saves where you can find them:** `user\home\1000\savedata\` next to the game.
- **All logs in one place:** `logs\` next to the game.

## 🧭 The launcher

| Tab | | What it does |
|---|---|---|
| **Play** | ▶️ | Starts the game with your profile; shows when an update is available |
| **DLC** | 📦 | Your songs folder, and the add-ons installed with the game, each on or off |
| **Convert** | 🔄 | Converts Clone Hero songs and Rock Band 3 packages into Rock Band 4 add-ons |
| **Achievements (Trophies)** | 🏆 | Your trophies and your progress |
| **Mods** | 🧩 | Developer switches (the game has no compatible mod packs yet) |
| **Controls** | 🎛️ | Controller layouts, strum on a stick, whammy and tilt calibration, keyboard keys, each player's instrument and auto strum, button glyphs |
| **Settings** | ⚙️ | Display, render resolution, image format (ultrawide), monitor, frame rate and more |

## 🐞 Reporting a problem

Open an issue and attach the logs from the session where it went wrong, with what you were doing when it happened.
They are all in `logs\` next to the game:

- `launcher_*.log`: the launcher
- `RB4Native.log`: the game's runtime
- `rb4recomp.log`: the renderer and shadPS4's libraries

### Known limitations/Issues

- Online features are off: the game runs as if PlayStation Network were unavailable.
- The audio output adds about 20 ms of delay of its own; the game's calibration accounts for it.
- RB4Native.exe still uses shadPS4 for graphics, video, the PS4 user service and the network libraries.
- Official DLC installs into the addcont folder, instead of your user picked folder.
- Only guitar and bass have been tested using a CRKD Multi-platform guitar.
- Converted Clone Hero songs have no preview audio on the song selection screen yet.
- The first songs after an update can stutter while shaders compile again.

## 🔧 Building from source

Needs Windows with Visual Studio 2022 or later Build Tools (C++, with the **C++ Clang Compiler for Windows**
component), CMake, Ninja and Git. Then double-click:

```
_build\build_all.bat
```

It runs `_build\build_all.ps1` in a window that shows each step, every patch as it is applied and every compile line,
with the time so far. It clones [mothership-q/shadPS4-rb4](https://github.com/mothership-q/shadPS4-rb4) (branch
`rb4dx`, commit `39e61201`) into `_build\src`, applies `_build\patches\` in order, builds RB4Native.exe, builds the
launcher (`_build\launcher`, with its libraries in `_build\launcher\sdk`), and writes:

- `RB4Recomp\`: the package (put your installed game there, or let the launcher install it)
- `Releases\RB4Recomp-<version>-build<N>\` and a zip of it: the shareable release, with no game files. Attach the zip
  to a GitHub release tagged with the version (for example `v0.1.4`) and launchers will offer it as an update.

The version comes from `_build\launcher\res\version.h`. The first build takes 20 to 60 minutes. ForgeTool (the Convert
tab) is copied in when it has been built in `D:\LibForge-RE\LibForge`; without it, the build warns and the Convert tab
has no converter. Logs: `_build\build.log`, `_build\launcher\launcher_build.log` and `_build\build_all.log`.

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
- The players who sent their own builds and logs, including the ultrawide support and the quad permute fix
- RecompLauncher by Gustavo Garcia (MIT), the launcher
- [LibForge](https://github.com/maxton/LibForge) (LGPL 2.1), for ForgeTool
- [Xelu's Free Controller Prompts](https://thoseawesomeguys.com/prompts/) (CC0), the launcher's button glyphs
- Dear ImGui, SDL, toml++ and stb, the launcher's libraries
- The Oswald and Source Sans 3 fonts (SIL Open Font License), in the launcher and the quit prompt
- Harmonix, for Rock Band 4

## 📜 License

RB4Native.exe is built from shadPS4 and is under the GPL-2.0-or-later, as are this project's patches to it. The
launcher and the RB4Recomp.exe stand-in are under the MIT License. Third-party components keep their own licenses
(`licenses\` in a release).

Rock Band is a trademark of Harmonix Music Systems. This project is not affiliated with or endorsed by Harmonix, Sony
Interactive Entertainment or the shadPS4 project.
#   R o c k - B a n d - 4 - P C - F i l e s  
 