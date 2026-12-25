<p align="center">
  <img src="_build/launcher/res/icon.png" alt="Rock Band 4 PC icon: a drum head printed with a speaker" width="160">
</p>

<h1 align="center">Rock Band 4 PC</h1>

<p align="center"><b>A native PC Port of Rock Band 4, built from your own PlayStation 4 copy.</b></p>

<p align="center">
  <a href="https://discord.gg/GzQ2yq6QhM"><img src="https://img.shields.io/badge/Discord-Join%20the%20server-5865F2?logo=discord&logoColor=white" alt="Discord: join the server" title="Join the Discord server"></a>
</p>

**Latest version: 1.1.8**

> [!IMPORTANT]
> **The game is not included.** This project and its releases contain no game code, data, art or keys. You need your
> own copy of Rock Band 4 for PS4: the launcher installs it on your PC. Mods and custom content are yours to source
> too: the launcher builds everything from your own files. This repo is not affiliated with Harmonix or Sony.

**Start playing in 4 steps**

1. **Download** the latest `RB4PC-x.x.x.zip` from [Releases](https://github.com/Jacxpearce/Rock-Band-4-PC/releases)
   and extract it anywhere you can write to (not `Program Files`).
2. **Get your packages ready.** Put fake packages (fPKG) of your copy in **one folder**:
   - the **base game** (required)
   - **update 2.21** (required)
   - Rivals (optional)

   Retail packages can't be installed, only fake packages. A dump of version 2.21 also works.
3. **Open `Rock Band 4 Launcher.exe`** and choose any one of those packages, or a dump's `eboot.bin`. The launcher
   checks the folder first and tells you if the base game or update 2.21 is missing. Installing takes 10 to 30
   minutes and is about 24 GB in size.
4. **Press Play.**

The launcher updates itself: when a new release is out, Settings → **Updates** installs it in place and keeps your
game, add-ons, saves and settings. Turn on beta versions there to get pre-releases too.

**What you need:**

- Windows 10 or 11
- A GTX 1660 Super / Radeon RX 5600 XT or better
- An x86-64 CPU with at least 4 cores
- About 24 GB of free space
- 16 GB of RAM

**Extra Info**
| Tested GPUs |  |
|---|---|
| RTX 4070ti |  |
| RTX 3080 |  |
| 7900 XT |  |
| 5700 XT |  |

**It looks better**

- **Render resolution** from 360p to 8k.
- **Ultrawide and 16:10:** on 21:9 or 32:9 the game draws wider, on 16:10 taller. No stretching, no bars, and the
  main menu's 16:9 dark fade is gone.
- **Frame rate** from 60 to 240 FPS. Song timing follows the audio, so higher rates only look smoother.
- **New Graphics settings!** Detail Level, Shadows, Ambient Occlusion, Fog and Light Beams, Bloom, Depth of Field, Anti-aliasing, Texture Sharpness, and HDR (Experimental)
- Ray Tracing is coming!

**It plays your way**

- **Up to four players**, each with their own instrument (Guitar, Drums or Vocals) and their own controller: pick
  which player each controller is.
- **Remap any controller**, and calibrate whammy and tilt.
- **Keyboard as a guitar** for player 1: frets, solo frets, strum, whammy, Overdrive and Pause, all remappable, and a
  switch to turn the keyboard off. Vocals, guitar and drums each keep their own keys.
- **Share the keyboard:** up to four players on one keyboard, each with their own keys (Controls → Keyboard).
- **Auto strum** for guitar and controller players: pressing a fret plays the note by itself.
- **Casual guitar timing** (Settings → General): notes judged like Clone Hero, with an infinite front end, no
  anti-ghosting and a window that doesn't shrink on fast notes. Guitar and bass, also online. By [Xyberlix](https://github.com/Xyberlix).
- **Guitar effects switch** (Settings → General): one effect, or none, for guitars without the switch that change the
  effect when tilted, such as the Guitar Hero X-plorer. Tilting for Overdrive still works. By [Xyberlix](https://github.com/Xyberlix).
- **Expert+ drums:** converted Clone Hero songs with notes for a second kick pedal get an Expert+ row under Expert in the
  drummer's difficulty list. By [Xyberlix](https://github.com/Xyberlix).
- **MIDI drum kits:** electronic kits play Drums and Pro Drums. Turn yours on under Controls > MIDI drums; most kits
  need no setup, and any pad can be assigned by hitting it. Pads can also be menu buttons, apart from what they play.
  Fast notes keep the combo, each pad can have its own lightest hit, and hits that one pad sets off on another can be
  ignored, by [Xyberlix](https://github.com/Xyberlix).
- **Microphone:** choose which mic vocals use, with a level meter.
- **Low latency audio** (Settings → General): the sound past Windows' mixer (WASAPI exclusive mode) and with shorter
  buffers in the game. Calibrate the audio again after changing it. **Output device** picks where it plays. By [Xyberlix](https://github.com/Xyberlix).

**Play online with friends, thanks to [shreddingvegeta](https://github.com/shreddingvegeta)**

- **One switch:** turn on **Online** in the launcher, then press Play. Your friends do the same: whoever is first has the
  server and the others join by themselves. It never contacts Sony or Harmonix.
- **Through Steam:** Steam has to be open, and you need to be Steam friends. Playing over a VPN works too, with the files in
  `online\`.
- **Pick songs and play them together**, with everyone's scores. Up to three players have been tested so far.
- **One save:** online and offline play share your normal save and trophies.
- Don't open the server to the internet: sign-ins aren't encrypted, so use Steam or a VPN only.

**Custom Characters and songs**

- **Your add-ons, on or off:** official DLC, add-on packs and converted songs are listed on the DLC tab, each one
  turned on or off or removed. Install `.pkg` add-ons straight from the tab.
- **Your Clone Hero library, in the game:** choose your Clone Hero folder once and its songs (folders or `.sng`) are
  added to the game for you. New or changed songs are added the next time the launcher starts, and songs you delete
  are removed. The first time takes a while for big libraries, since each song's audio is converted.
- **Convert customs:** Clone Hero songs, and Rock Band 3 and Rock Band 2 packages (`rb3con`, `rb2con`), become Rock
  Band 4 songs, installed straight into the game. Clone Hero songs go through
  [Onyx](https://github.com/mtolly/onyx) (included) and then ForgeTool; packages go straight to ForgeTool.
- **A band that plays along:** converted songs get their characters' idle and playing moods, their camera cuts and
  the singer's lip-sync, from the package or, for Clone Hero songs, made by Onyx.
- **Song sources in the song list:** each song is listed under where it comes from, and the source filter is in
  alphabetical order:
  - official DLC as **Rock Band 1 & 2 DLC**, **Rock Band 3 DLC** and **Rock Band 4 DLC**
  - ported community songs under their game: Guitar Hero I–III, World Tour, 5, Warriors of Rock, Metallica, Van
    Halen, Aerosmith, Smash Hits, Rocks the 80s, Band Hero, Rock Band VR and their DLC
  - **Rock Band Network**, **Lost Rock Band Releases** and **Fortnite Festival**
  - the songs of a custom pack under the pack's name
  - converted songs under the source you choose, Clone Hero songs under **Clone Hero** or a source you set for each
    of your library's folders
- **Custom characters:** add Guitar Hero World Tour: Definitive Edition character mods on the **Mods** tab. Each
  character is worn as one of Rock Band 4's costumes, about ten at once, male or female. Pick its costume in the Rock
  Shop, then wear head 6 (female) or head 7 (male) and the Messy Short hair so the character's own face and hair show.
- **Rock Shop: everything unlocked** (Settings → Game): every outfit piece and instrument free.

**Qol Features on PC**

- **Graphics settings:** (Settings → Graphics) shadows, ambient occlusion, fog and light beams, bloom, depth of field, anti-aliasing,
  texture sharpness and HDR. RB4.exe's own renderer draws the game: no PS4 graphics emulation.
- **Trophies:** unlock in game, and show on the launcher's Trophies tab.
- **Discord status:** your profile shows *Playing Rock Band 4* with the song and artist.
- **Your name in the game:** the launcher's profile name is player 1's.
- **Quit from the main menu:** hold B (Circle) for 3 seconds for a "Quit the game?" prompt.
- **No store button:** **Get More Songs** is gone from the main menu, since the PlayStation Store doesn't exist on PC.
- **Fixed: a black screen with sound** on some starts, when the game's renderer found no free memory near the game.
- **Saves and logs where you can find them:** `user\` and `logs\` next to the game.

##The launcher

| Tab | What it does |
|---|---|
| **Play** | Starts the game, with your profile. |
| **DLC** | Install `.pkg` add-ons; your Clone Hero library, with a source for each of its folders; convert Clone Hero songs and Rock Band 2 and 3 packages (with their source); turn your songs on or off. |
| **Mods** | Your custom characters: add a mod's folder, turn each one on or off, choose male or female, see which Rock Shop costume it wears. |
| **Online** | One switch to play online with your Steam friends. |
| **Trophies** | Your trophies, unlocked and locked. |
| **Controls** | One table: each controller's player, instrument, auto strum, buttons and whammy/tilt calibration; the keyboard and the microphone below it. |
| **Settings** | One page of cards: Display, Graphics, Game and Updates. |

##Tips

- Drop files on the launcher's window: `.pkg` add-ons and song folders on the DLC tab, character mods on the Mods tab.
- If converted songs don't show their source, use **Rebuild Song Cache** in the game.
- Rename any source with a line in `rb4_sources.txt` next to the game, for example `rb1_dlc = Rock Band DLC`.
- A conversion that fails shows why on the DLC tab; its full output is in `userdata\Convert\`.
- Custom characters and the main menu fixes (**Get More Songs** hidden, no dark fade on ultrawide) live in `mods\` next to the game, built from your own files by the launcher.

##Found a problem?

[Open an issue](https://github.com/Jacxpearce/Rock-Band-4-PC/issues) with what you were doing, and attach the logs
from that session. They're all in `logs\` next to the game: `RB4Native.log` (the game) and `launcher_*.log`
(the launcher).

**Known issues**

- Online play is new: four players and vocals haven't been tested, and leaderboards, crews and the store aren't there.
- The first songs after an update can stutter while shaders compile again.
- Drum kits, MIDI kits among them, haven't been tested with real hardware yet; guitars work.
- Custom characters' hair doesn't swing.
- Character mods that use Guitar Hero's own skeleton (no `.ske.xen` in the mod) can't be added.
- Moving between some song previews in the song list can crash the game (seen from *Beetlebum* to *Lithium*): the
  game sometimes keeps the previous song's channel list for the next preview.
- Installs from 0.1.4 to 0.1.8 kept saves and trophies in `%APPDATA%\RB4Recomp`. The launcher moves them into
  `user\` the first time it opens (when there's no `user\` yet); a copy across drives leaves the old folder as
  `RB4Recomp.old`.

##Thanks
- [shadPS4](https://github.com/shadps4-emu/shadPS4) (GPL-2.0-or-later): PS4 libraries
- [shadPS4-rb4](https://github.com/mothership-q/shadPS4-rb4) fork (GPL-2.0-or-later): graphics fixes
- [Bloodborne PC port](https://github.com/Supermedo/bloodborne_pc) (GPL-2.0-or-later): several graphics fixes
- [carlallen](https://github.com/carlallen): hid **Get More Songs** ([#8](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/8)) and
  fixed the black screen ([#9](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/9))
- [shreddingvegeta](https://github.com/shreddingvegeta) online play (RB4PC Online), ultrawide support and the quad permute fix
- [Xyberlix](https://github.com/Xyberlix): casual guitar timing, Expert+ drums and drum notes that keep the combo with a real kit
  ([#12](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/12)), each MIDI pad's lightest hit and
  crosstalk ([#14](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/14)), no launcher freeze when a controller
  connects ([#15](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/15)), low latency audio and the output device
  ([#17](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/17)), and the guitar effects switch
  ([#18](https://github.com/Jacxpearce/Rock-Band-4-PC/pull/18))
- The players who sent builds and logs
- [GXNova Launcher](https://github.com/ElGuslml/GXNovaLauncher)) by Gustavo Garcia (MIT)
- [My LibForge Fork](https://github.com/Jacxpearce/LibForge) (LGPL 2.1): for song conversion
- [Onyx](https://github.com/mtolly/onyx) by mtolly (GPL v3): Clone Hero songs into Rock Band 3 packages
- [Xelu's Free Controller Prompts](https://thoseawesomeguys.com/prompts/) (CC0): button glyphs in the launcher
- Dear ImGui, SDL, toml++ and stb; the Oswald and Source Sans 3 fonts (SIL Open Font License)
- The Guitar Hero World Tour: Definitive Edition modding community, whose character mods the Mods tab reads
- Harmonix, for Rock Band 4

##For developers

**Building.** You need Windows with **Visual Studio 2022 or later Build Tools** (C++, plus the **C++ Clang Compiler
for Windows** component), CMake, Ninja and Git. Then run `_build\build_all.bat`. It:

1. clones [mothership-q/shadPS4-rb4](https://github.com/mothership-q/shadPS4-rb4) (branch `rb4dx`, commit `39e61201`)
   into `_build\src` and applies `_build\patches\` in order;
2. builds `RB4.exe` and the launcher;
3. downloads Onyx's command line (release `20261016`, once, into `_build\cache\`);
4. writes the release to `Releases\RB4PC-<version>` and `Releases\RB4PC-<version>.zip`.

Every build is the next version: the build updates `_build\launcher\res\version.h` and the "Latest version" line at
the top of this file. To publish, attach the zip to a GitHub release tagged with that version (for example `v0.3.7`);
launchers then offer it as an update. The first build takes 20 to 60 minutes. The DLC tab's ForgeTool is copied in
when it has been built in `D:\LibForge-RE\LibForge` (its `build_forgetool.bat`), Onyx into `onyx\`. Build logs:
`_build\build_all.log`, `_build\build.log` and `_build\launcher\launcher_build.log`.

| Folder | What's in it |
|---|---|
| `_build\patches\` | This project's changes to shadPS4: fixes, the installer and the native runtime |
| `_build\launcher\` | The launcher (RecompLauncher with Rock Band 4's profile), and the icon in `res\` |
| `NativeRuntime\` | The standalone native runtime, and notes on the game's imports |
| `NativeRenderer\` | Notes and tools toward a renderer of this project's own |

##A note about AI

This project was written with the help of Claude by Anthropic.

[open an issue](https://github.com/Jacxpearce/Rock-Band-4-PC/issues).

##License

`RB4.exe` is built from shadPS4 and, like this project's patches to it, is under the GPL-2.0-or-later. The
launcher is under the MIT License. Third-party components keep their own licenses (`licenses\` in a release); Onyx,
in `onyx\`, is under the GPL v3, its source linked in `onyx\SOURCE.txt`.

Rock Band is a trademark of Harmonix Music Systems. Guitar Hero is a trademark of Activision. This project is not
affiliated with or endorsed by Harmonix, Activision, Sony Interactive Entertainment or the shadPS4 project.
