// RB4Recomp - the names this project's executables and files share (the game, RB4Native.exe, and its launcher,
// launcher/game.h).

#pragma once

#define GAME_TITLE "Rock Band 4"
#ifdef _WIN32
#define GAME_EXE "RB4Native.exe"
#define GAME_EXE_SUFFIX ".exe"
#else
#define GAME_EXE "RB4Native"
#define GAME_EXE_SUFFIX ""
#endif
#define GAME_LAUNCHER "Rock Band 4 Launcher"
// The file the launcher checks for in assets\ to know the game is installed: the game's data header (RB4Native.exe
// has the game's code built in, so assets\ has no eboot.bin).
#define GAME_XEX "main_ps4.hdr"
// rb4_options.toml: what the launcher saves; RB4Native.exe reads its display options at start (src/rb4/
// launcher_mode.cpp in the emulator). No base config of the game's own (the emulator keeps user\config.json).
#define GAME_CONFIG "rb4_options.toml"
#define GAME_OPTIONS "rb4_options.toml"
#define GAME_FRAME_WIDTH 1920
#define GAME_FRAME_HEIGHT 1080
#define GAME_FRAME_RATE_CVAR ""
#define GAME_ULTRAWIDE_CVAR ""
#define GAME_HAS_NATIVE_X_RENDERER 0
// A PlayStation 4 game: the launcher's first run takes its packages (.pkg) or a dump (eboot.bin) and has
// RB4Native.exe install them (recomp_launcher/install.cpp).
#define GAME_PS4_TITLE_ID "CUSA02084"
