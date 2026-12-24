Rock Band 4 Recomp
==================

Rock Band 4 (PlayStation 4, USA, CUSA02084, update 2.21) on Windows, from your own copy of the game.

  Rock Band 4 Launcher.exe   start here: options, and on the first run the game's install
  gxnova.dll                 the launcher itself, which Rock Band 4 Launcher.exe opens
  RB4.exe                    Rock Band 4: the game's own code run natively, with the PS4 system and GPU layer
  game_code\                 the game's code from your copy (written by the first run)
  RB4Native.exe              a stand-in that starts RB4.exe (for launchers before 0.7.3 to update)
  assets\                    the installed game (written by the first run)
  addcont\                   its add-ons, such as the Rivals Expansion Pack (written by the first run)
  user\                      settings, saves and shader cache
  rb4_options.toml           the launcher's options
  logo.png                   the logo in the launcher and the game: replace it with your own PNG, or delete it for the game's
  logo_title.png             the same for the title screen only (without it, logo.png is there too)
  online\                    play with friends: the server and what the launcher's Online tab starts (README.md there)

First run
---------
1. Make fake packages (fPKG) of your own copy: the game, update 2.21, and any add-ons. Put them in one folder.
2. Start "Rock Band 4 Launcher.exe" and choose any one of the packages. The launcher checks it, and
   RB4.exe installs the game, its update and its add-ons from that folder (10 to 30 minutes, about 24 GB).
   A dump of the game (a folder with eboot.bin and sce_sys\) works too: choose its eboot.bin.
3. Press Play.

Retail packages cannot be installed: make fake packages of your copy first. The launcher and this folder contain
no game files, and no code of the game.

Keyboard (until a controller is connected): Enter = Options, N = Cross, B = Circle, arrow keys = directions.

Licenses and source
-------------------
RB4.exe is built on shadPS4 (GPL-2.0-or-later, LICENSE.txt and licenses\), from mothership-q/shadPS4-rb4 (branch
rb4dx, commit 39e61201) with the patches in _build\patches\ of https://github.com/Jacxpearce/Rock-Band-4-PC, where
all of its source is, at the tag of this version. Rock Band 4 Launcher.exe and gxnova.dll are
RecompLauncher 4.0.0 (commit 5af9d10; MIT, Gustavo Garcia; licenses\RecompLauncher-*), changed; its source
is there too, in _build\launcher\. Its button pictures are Xelu's free controller prompts (CC0), its fonts under the
SIL Open Font License (licenses\OFL-*). msvcp140*.dll and vcruntime140*.dll are Microsoft's C++ runtime.
Some fixes come from the Bloodborne PC port (Supermedo/bloodborne_pc, GPL-2.0-or-later), as
each patch says.
Rock Band is a trademark of Harmonix Music Systems; this project is not affiliated with Harmonix or Sony.
