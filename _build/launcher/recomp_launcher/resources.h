// Resource ids of the launcher's embedded files (res/launcher.rc): its fonts and its art.

#pragma once

// Source Sans 3 (the text) and Oswald (the titles), recomp_launcher/fonts.
#define IDR_FONT_REGULAR 201
#define IDR_FONT_MEDIUM 202
#define IDR_FONT_SEMIBOLD 203
#define IDR_FONT_BOLD 204
#define IDR_FONT_DISPLAY_MEDIUM 205
#define IDR_FONT_DISPLAY_SEMIBOLD 206
#define IDR_FONT_DISPLAY_BOLD 207

#define IDR_ART_BACKGROUND 213

// A game's own icon for the launcher's logo, a PNG (res/launcher.rc, when the game provides one): shown instead of
// the picture found in the game's files (achievements.cpp, FindGameIcon). Rock Band Blitz's RBBRecomp patch.
#define IDR_GAME_ICON 214
