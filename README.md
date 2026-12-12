# Rock Band 4 PC

Play Rock Band 4 on Windows from your own PlayStation 4 copy of the game (USA, CUSA02084, update 2.21).

**Latest version: 0.1.9**

> **The game is not included.** This project and its releases contain no game code, data, art or keys. You need your
> own copy of Rock Band 4 for PS4. The launcher installs it on your PC the first time it runs.

## 🚀 Getting started

1. **Download** the latest `RB4PC-x.x.x.zip` from [Releases](https://github.com/Jacxpearce/Rock-Band-4-PC/releases)
   and extract it anywhere you can write to (not `Program Files`).
2. **Get your packages ready.** Put fake packages (fPKG) of your copy in **one folder**:
   - the **base game** — required
   - **update 2.21** — required
   - your add-ons — optional

   Retail packages can't be installed. A dump of version 2.21 also works.
3. **Open `Rock Band 4 Launcher.exe`** and choose any one of those packages (or the dump's `eboot.bin`). The launcher
   checks the folder first and tells you if the base game or update 2.21 is missing. Installing takes 10 to 30
   minutes and about 24 GB.
4. **Press Play.**

The launcher updates itself: when a new release is out, the **Updates** page installs it in place and keeps your game,
add-ons, saves and settings.

## 💻 Requirements

- Windows 10 or 11, 64-bit
- A graphics card with Vulkan 1.3
- A 64-bit (x86-64) CPU from the last ten years
- About 24 GB of free space
- 16 GB of RAM recommended; render resolutions above 1080p need more

## ✨ Features

### 🎸 Songs

- **Your add-ons, on or off:** official DLC and converted songs are listed on the DLC tab, each one can be turned on
  or off. You can also point the launcher at a songs folder elsewhere; it's read where it is, nothing is copied.
- **Convert customs:** turn Clone Hero songs (folders or `.sng`) and Rock Band 3 customs (`rb3con`) into Rock Band 4
  songs on the Convert tab. They're installed straight into the game, about a second per song.

### 🖥️ Graphics

Settings → **Display**:
- **Render resolution** from 720p to 4K. The list shows the real size the game draws at for your screen's shape.
- **Ultrawide and 16:10:** on 21:9 or 32:9 the game draws wider; on 16:10 it draws taller. No stretching, no bars.
- **Frame rate** from 60 up to 240 FPS. Song timing follows the audio, so higher rates only look smoother.
- **V-Sync**, window, borderless or full screen, and which monitor.

Settings → **Graphics**:
- **AMD FSR 1** for sharper upscaling when the render resolution is below your screen's.
- **Sharpening** (off, low, medium, high) at any resolution.
- **Brightness**, **texture filtering** (trilinear) and **anisotropic filtering** (up to 16x).

Compiled shaders are saved between runs, so each new shader stutters only once, ever.

### 🎮 Controls

- **Each player's instrument:** Vocals, Guitar or Drums.
- **Controllers and plastic instruments:** up to four players. Remap any controller, calibrate whammy and tilt, and put
  strum on a stick if you like.
- **Keyboard as a guitar** for player 1: frets, solo frets, strum, whammy and Overdrive, all remappable.
- **Auto strum** for each player: in a song, pressing a fret plays the note by itself.
- **Microphone:** choose which recording device the singer uses, with a level meter (Controls → Microphone).

### 🏆 Everything else

- **Trophies:** unlock in game with a pop-up, and show on the launcher's Trophies tab.
- **Discord status:** your profile shows *Playing Rock Band 4* with the song and artist (can be turned off in
  Settings → Game).
- **Your name in the game:** the launcher's profile name is player 1's.
- **Quit from the main menu:** press B (Circle) for a "Quit the game?" prompt.
- **Saves and logs where you can find them:** `user\` and `logs\` next to the game.

## 🧭 The launcher

| Tab | What it does |
|---|---|
| **Play** | Starts the game; shows when an update is available |
| **DLC** | Your add-ons and songs folder, each song on or off; installs more add-on packages |
| **Convert** | Turns Clone Hero songs and Rock Band 3 customs into Rock Band 4 songs |
| **Trophies** | Your trophies and progress |
| **Controls** | Controllers, keyboard, microphone, each player's instrument and auto strum |
| **Settings** | Display, Graphics, Game and Updates |

## 🐞 Reporting a problem

[Open an issue](https://github.com/Jacxpearce/Rock-Band-4-PC/issues) with what you were doing, and attach the logs
from that session. They're all in `logs\` next to the game: `RB4Native.log` (the game) and `launcher_*.log`
(the launcher).

### Known issues

- Online play is off: the game runs as if PlayStation Network were unavailable.
- Converted Clone Hero songs have no preview audio on the song select screen yet.
- The first songs after an update can stutter while shaders compile again.
- Instruments have mostly been tested with a CRKD guitar; drums and other guitars may need remapping.
- Installs from 0.1.4 to 0.1.8 keep saves and trophies in `%APPDATA%\RB4Recomp` instead of `user\`. That's fine:
  the game and launcher both still find them there.

## ⚙️ How it works

The PS4 has an x86-64 CPU, like your PC, so Rock Band 4's own code runs **directly on your CPU**, unchanged. There's
no CPU emulation. `RB4Native.exe` loads the game's code and gives it what the PS4 would: threads, files, memory,
saves, trophies, audio and controllers. Graphics, video and a few system libraries still come from
[shadPS4](https://github.com/shadps4-emu/shadPS4), which translates the PS4's GPU commands to Vulkan, until this
project has a renderer of its own.

## 🔧 Building from source

You need Windows with **Visual Studio 2022 or later Build Tools** (C++, plus the **C++ Clang Compiler for Windows**
component), CMake, Ninja and Git. Then double-click `_build\build_all.bat`.

It shows each step as it goes and:

1. clones [mothership-q/shadPS4-rb4](https://github.com/mothership-q/shadPS4-rb4) (branch `rb4dx`, commit `39e61201`)
   into `_build\src` and applies `_build\patches\` in order;
2. builds `RB4Native.exe` and the launcher;
3. writes the package to `RB4Recomp\` and the release to `Releases\RB4PC-<version>.zip`.

Every build is the next version (0.1.9 → 0.2.0 → 0.2.1…): the build updates `_build\launcher\res\version.h` and the
"Latest version" line at the top of this file, and puts them back if it fails. To publish, attach the zip to a GitHub
release tagged with that version (for example `v0.2.0`); launchers then offer it as an update.

The first build takes 20 to 60 minutes. The Convert tab's ForgeTool is copied in when it has been built in
`D:\LibForge-RE\LibForge`. Build logs: `_build\build_all.log`, `_build\build.log` and
`_build\launcher\launcher_build.log`.

| Folder | What's in it |
|---|---|
| `_build\patches\` | This project's changes to shadPS4: fixes, the installer, and the native runtime |
| `_build\launcher\` | The launcher (RecompLauncher with Rock Band 4's profile) |
| `NativeRuntime\` | The standalone native runtime, and notes on the game's imports |
| `NativeRenderer\` | Notes and tools toward a renderer of this project's own |

## 🙏 Credits

- [shadPS4](https://github.com/shadps4-emu/shadPS4) and the [shadPS4-rb4](https://github.com/mothership-q/shadPS4-rb4)
  fork (GPL-2.0-or-later) — the renderer and PS4 libraries
- The [Bloodborne PC port](https://github.com/Supermedo/bloodborne_pc) (GPL-2.0-or-later) — several graphics fixes
- The players who sent builds and logs, including ultrawide support and the quad permute fix
- RecompLauncher by Gustavo Garcia (MIT) — the launcher
- [LibForge](https://github.com/maxton/LibForge) (LGPL 2.1) — ForgeTool, for song conversion
- [Xelu's Free Controller Prompts](https://thoseawesomeguys.com/prompts/) (CC0) — button glyphs
- Dear ImGui, SDL, toml++ and stb; the Oswald and Source Sans 3 fonts (SIL Open Font License)
- Harmonix, for Rock Band 4

## 📜 License

`RB4Native.exe` is built from shadPS4 and, like this project's patches to it, is under the GPL-2.0-or-later. The
launcher is under the MIT License. Third-party components keep their own licenses (`licenses\` in a release).

Rock Band is a trademark of Harmonix Music Systems. This project is not affiliated with or endorsed by Harmonix, Sony
Interactive Entertainment or the shadPS4 project.
