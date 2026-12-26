<p align="center">
  <img src="_build/launcher/res/icon.png" alt="Rock Band 4 PC icon: a drum head printed with a speaker" width="160">
</p>

<h1 align="center">Rock Band 4 PC Unrivaled Edition</h1>

<p align="center"><b>A native PC port of Rock Band 4, built from your own PlayStation 4 copy.</b></p>

<p align="center">
  <a href="https://discord.gg/GzQ2yq6QhM"><img src="https://img.shields.io/badge/Discord-Join%20the%20server-5865F2?logo=discord&logoColor=white" alt="Discord: join the server" title="Join the Discord server"></a>
</p>

**Latest version: 1.2.6**

[Install](#install) · [Graphics](#graphics) · [Instruments](#instruments-and-controls) · [Start menu](#options-in-the-start-menu) · [Online](#online) · [Songs and characters](#songs-and-characters) · [Problems](#found-a-problem) · [Credits](#credits) · [Building](#for-developers)

> [!IMPORTANT]
> **The game is not included.** This project and its releases contain no game code, data, art or keys. You need your
> own copy of Rock Band 4 for PS4: the launcher installs it on your PC. Mods and custom content are yours to source
> too: the launcher builds everything from your own files. This project is not affiliated with Harmonix or Sony.

## Install

1. **Download** the latest `RB4PC-x.x.x.zip` from [Releases](https://github.com/Jacxpearce/Rock-Band-4-PC/releases)
   and extract it anywhere you can write to (not `Program Files`).
2. **Put your packages in one folder.** They have to be fake packages (fPKG) of your own copy; retail packages can't be
   installed. A dump of version 2.21 also works.
   - the **base game** (required)
   - **update 2.21** (required)
   - Rivals (optional)
3. **Open `Rock Band 4 Launcher.exe`** and choose any one of those packages, or a dump's `eboot.bin`. The launcher
   tells you if the base game or the update is missing. Installing takes 10 to 30 minutes.
4. **Press Play.**

**Updating:** Settings → **Updates** installs new releases in place and keeps your game, add-ons, saves and settings.
Turn on beta versions there to get the test builds too, from
[their own page](https://github.com/Jacxpearce/Rock-band-4-PCUE-Test-Builds/releases).

| You need | |
|---|---|
| **System** | Windows 10 or 11 |
| **Graphics card** | GTX 1660 Super / Radeon RX 5600 XT or better |
| **Processor** | x86-64 with at least 4 cores |
| **Memory** | 16 GB |
| **Free space** | About 24 GB, plus your songs |
| **For ray tracing** | NVIDIA RTX, AMD RX 6000, Intel Arc, or newer |

Tested on an RTX 4070 Ti, RTX 3080, RX 7900 XT and RX 5700 XT.

## Graphics

The game is drawn by this project's own renderer, not by PS4 graphics emulation.

- **Render resolution** from 360p to 8K.
- **Ultrawide and 16:10:** the game draws wider on 21:9 and 32:9, and taller on 16:10. No stretching and no bars.
- **Frame rate** from 60 to 240 FPS, or uncapped. Songs are timed by their audio, so a higher rate only looks smoother.
- **Ray tracing** (off by default): shadows from the stage lights, ambient occlusion, bounced light and reflections, each
  with its own switch. Turning ray tracing on needs a restart.
- **NVIDIA Reflex** for less delay on GeForce cards.
- **Quality settings:** detail level, shadows, ambient occlusion, fog and light beams, bloom, depth of field,
  antialiasing, texture filtering and sharpness, and HDR (experimental).
- **AMD FSR 1**, sharpening and brightness.

## Instruments and controls

Up to **four players**, each with their own controller and instrument. Set them up on the launcher's **Controls** tab.

| Play with | |
|---|---|
| **Controllers** | Buttons can be remapped. |
| **Guitars** | Solo frets, whammy and tilt, with calibration for whammy and tilt. PS3 and Wii Rock Band guitars and PS3 Guitar Hero guitars work plugged in: choose Guitar as the instrument. |
| **Drums** | Drum kits and MIDI kits, Pro Drums included. |
| **Vocals** | Choose the microphone and check its level. |
| **Keyboard** | Guitar, drums and vocals each keep their own keys. Up to four players can share one keyboard. |

**Guitar**

- **Auto strum:** pressing a fret plays the note by itself.
- **Casual guitar timing** (Settings → General): notes are judged as in Clone Hero, for guitar and bass, also online.
- **Guitar effects switch** (Settings → General): one effect, or none, for guitars that change the effect when tilted, such
  as the Guitar Hero X-plorer. Tilting for Overdrive still works.

**Drums**

- **MIDI kits:** turn yours on under Controls → MIDI drums. Most need no setup, and any pad can be assigned by hitting it.
- Pads can also be menu buttons, and cymbals can have buttons or keys of their own.
- Each pad can have its own lightest hit, and hits that one pad sets off on another can be ignored.
- **Expert+:** converted Clone Hero songs with notes for a second kick pedal get an Expert+ row under Expert.

**Sound**

- **Low latency audio** (Settings → General): the game takes your audio device for itself, so the sound comes sooner.
  Calibrate the audio again after changing it. **Output device** picks where it plays.

## Options in the Start menu

Press Start in the game and choose **RB4PC Settings**. These change while you play, without a restart.

- **Song speed** from 50% to 200%, and **track speed** in steps of 0.05.
- **Autoplay** for everyone, or only for guitar, bass, drums or vocals.
- **Gameplay:** Precision Mode, Drunk Mode, Start on Expert, the same track speed for everyone, Overdrive gain, and
  Overdrive in Practice. **More Options** has Two Guitars (the bass plays the guitar's notes; online, everyone turns it
  on) and Rockudrama without the songs of the disc and Rivals.
- **Sound:** mute on a miss, overstrum sound, whammy bend and the crowd in the menus.
- **HUD:** hide it, or move and hide its parts one by one.
- **Track:** hit effects, track shine, full combo marker, solo callouts, the blue streak pattern, note colors, and the
  highway: your track skin, black, or a PNG of your own from `highways\`.
- **Stage:** the venue, its frame rate and filters, a black background, Performance Mode, and the main menu's theme and logo.
- **Lyrics Color:** the color of the karaoke lyrics as they are sung.

Songs played below 100% speed, with autoplay, in Drunk Mode, or on bass with Two Guitars don't save a score.

## Online

Play with friends, thanks to [shreddingvegeta](https://github.com/shreddingvegeta).

1. Everyone opens Steam. You need to be Steam friends.
2. Everyone turns on **Online** in the launcher.
3. Press Play. Whoever is first has the server, and the others join by themselves.

- A friend who is online too shows up in a corner of the screen. When both of you already have a server, one of you is
  asked to join the other.
- One player per PC. Up to three players have been tested together.
- Online and offline play share one save and your trophies.
- It never contacts Sony or Harmonix.
- Playing over a VPN works too, with the files in `online\`.

> [!WARNING]
> Don't open the server to the internet: sign-ins aren't encrypted. Use Steam or a VPN only.

## Songs and characters

- **Add-ons:** install `.pkg` files on the **DLC** tab, and turn each one on or off or remove it. The game's limit of
  2,500 is gone.
- **Your Clone Hero library:** choose your folder once, and its songs (folders or `.sng`) are added to the game. New and
  changed songs are added when the launcher starts, and deleted ones are removed. A big library takes a while the first time.
- **Convert customs:** Clone Hero songs, and Rock Band 3 and Rock Band 2 packages (`rb3con`, `rb2con`), become Rock Band 4
  songs, with character moods, camera cuts and lip-sync.
- **Song sources:** the song list shows where each song comes from, such as Rock Band DLC by game, Rock Band Network,
  Guitar Hero by game, Fortnite Festival, Clone Hero, or a source you choose.
- **Lyrics on screen** (Settings → General): karaoke while you play, for songs with vocals.
- **Song title stays on screen** (Settings → General): the title and artist, for the whole song.
- **Custom characters:** add Guitar Hero World Tour: Definitive Edition character mods on the **Mods** tab, about ten at
  once. Pick the character's costume in the Rock Shop, then wear head 6 (female) or head 7 (male) and the Messy Short hair.
- **Rock Shop: everything unlocked** (Settings → General): every outfit piece, instrument and track skin free.

## Made for PC

- **Trophies** unlock in the game and show in the launcher.
- **Discord status** shows the song and artist you are playing.
- **Your name in the game** is the launcher's profile name.
- **On-screen buttons** show the fret colors, or the buttons of your controller.
- **Main menu:** Quit Game is at the bottom, and Get More Songs is gone, since there is no PlayStation Store on PC.
- **Saves and logs** are in `user\` and `logs\` next to the game.

## Tips

- Drop files on the launcher's window: `.pkg` add-ons and song folders on the DLC tab, character mods on the Mods tab.
- If converted songs don't show their source, use **Rebuild Song Cache** in the game.
- Rename any source with a line in `rb4_sources.txt` next to the game, for example `rb1_dlc = Rock Band DLC`.
- If a conversion fails, the DLC tab shows why. Its full output is in `userdata\Convert\`.

## Found a problem?

Ask on [Discord](https://discord.gg/GzQ2yq6QhM) or [open an issue](https://github.com/Jacxpearce/Rock-Band-4-PC/issues).
Say what you were doing, and attach the logs from that session, from `logs\` next to the game: `RB4Native.log` (the game)
and `launcher_*.log` (the launcher).

**Known issues**

- **Ray tracing:** shadows can look blocky or grainy.
- **PS3 and Wii guitars** are new. If yours isn't seen, send the launcher's log.
- **Online:** four players and vocals haven't been tested. Leaderboards, crews and the store aren't there.
- The first songs after an update can stutter while shaders compile again.
- Moving between some song previews in the song list can crash the game (seen from *Beetlebum* to *Lithium*).
- Custom characters' hair doesn't swing, and mods that use Guitar Hero's own skeleton (no `.ske.xen`) can't be added.

## Credits

**Contributors**

- [shreddingvegeta](https://github.com/shreddingvegeta): online play (RB4PC Online), ultrawide support and the quad
  permute fix.
- [Xyberlix](https://github.com/Xyberlix):
  - casual guitar timing, Expert+ drums, and drum notes that keep the combo with a real kit
    ([#12](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/12))
  - each MIDI pad's lightest hit and crosstalk ([#14](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/14))
  - no launcher freeze when a controller connects ([#15](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/15))
  - low latency audio and the output device ([#17](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/17))
  - the guitar effects switch ([#18](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/18))
  - no limit of 2,500 add-ons ([#19](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/19))
  - the camera's shake at its own speed at any frame rate ([#20](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/20))
  - steadier V-Sync on slower PCs ([#21](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/21))
  - Quit Game in the main menu ([#23](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/23))
- [carlallen](https://github.com/carlallen): hid Get More Songs
  ([#8](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/8)) and fixed the black screen with sound
  ([#9](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/9)).
- The players who sent builds and logs.

**Projects this is built with**

- [shadPS4](https://github.com/shadps4-emu/shadPS4) (GPL-2.0-or-later): PS4 libraries
- [shadPS4-rb4](https://github.com/mothership-q/shadPS4-rb4) fork (GPL-2.0-or-later): graphics fixes
- [Bloodborne PC port](https://github.com/Supermedo/bloodborne_pc) (GPL-2.0-or-later): several graphics fixes
- [GXNova Launcher](https://github.com/ElGuslml/GXNovaLauncher) by Gustavo Garcia (MIT)
- [My LibForge fork](https://github.com/Jacxpearce/LibForge) (LGPL 2.1): song conversion
- [Onyx](https://github.com/mtolly/onyx) by mtolly (GPL v3): Clone Hero songs into Rock Band 3 packages
- [Xelu's Free Controller Prompts](https://thoseawesomeguys.com/prompts/) (CC0): button glyphs
- Dear ImGui, SDL, toml++ and stb; the Oswald and Source Sans 3 fonts (SIL Open Font License)

Thanks also to the Guitar Hero World Tour: Definitive Edition modding community, and to Harmonix for Rock Band 4.

## For developers

You need Windows with **Visual Studio 2022 or later Build Tools** (C++, plus the **C++ Clang Compiler for Windows**
component), CMake, Ninja and Git. Then run `_build\build_all.bat`. The first build takes 20 to 60 minutes. It:

1. clones [mothership-q/shadPS4-rb4](https://github.com/mothership-q/shadPS4-rb4) (branch `rb4dx`, commit `39e61201`)
   into `_build\src` and applies `_build\patches\` in order;
2. builds `RB4.exe` and the launcher;
3. downloads Onyx's command line (release `20261016`, once, into `_build\cache\`);
4. writes the release to `Releases\RB4PC-<version>` and `Releases\RB4PC-<version>.zip`.

Every build is the next version: it updates `_build\launcher\res\version.h` and the "Latest version" line at the top of
this file. To publish, attach the zip to a GitHub release tagged with that version (for example `v0.3.7`), and launchers
offer it as an update. The DLC tab's ForgeTool is copied in when it has been built in `D:\LibForge-RE\LibForge` (its
`build_forgetool.bat`). Build logs: `_build\build_all.log`, `_build\build.log` and `_build\launcher\launcher_build.log`.

| Folder | What's in it |
|---|---|
| `_build\patches\` | This project's changes to shadPS4: fixes, the installer, the native runtime and the renderer |
| `_build\launcher\` | The launcher (RecompLauncher with Rock Band 4's profile), and the icon in `res\` |
| `_build\online\` | The online server and its scripts |
| `NativeRuntime\` | The standalone native runtime, and notes on the game's imports |
| `NativeRenderer\` | The renderer's shader includes, notes and tools |

## A note about AI

This project was written with the help of Claude by Anthropic.

## License

`RB4.exe` is built from shadPS4 and, like this project's patches to it, is under the GPL-2.0-or-later. The launcher is
under the MIT License. Third-party components keep their own licenses (`licenses\` in a release); Onyx, in `onyx\`, is
under the GPL v3, its source linked in `onyx\SOURCE.txt`.

Rock Band is a trademark of Harmonix Music Systems. Guitar Hero is a trademark of Activision. This project is not
affiliated with or endorsed by Harmonix, Activision, Sony Interactive Entertainment or the shadPS4 project.
