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

// GXNova's fonts (the redesign's): Unbounded (the titles), Manrope (the text), JetBrains Mono (versions and labels).
#define IDR_FONT_UI_REGULAR 221
#define IDR_FONT_UI_MEDIUM 222
#define IDR_FONT_UI_SEMIBOLD 223
#define IDR_FONT_UI_BOLD 224
#define IDR_FONT_UI_EXTRABOLD 225
#define IDR_FONT_MONO 226
#define IDR_FONT_MONO_MEDIUM 227
#define IDR_FONT_MONO_BOLD 228
#define IDR_FONT_TITLE 229

#define IDR_ART_BACKGROUND 213
// GXNova's background (art/background.jpg), a picture wider than 16:9; a game without it shows the art alone.
#define IDR_ART_PICTURE 214

// A game's own icon for the launcher's logo, a PNG (res/launcher.rc, when the game provides one): shown instead of
// the picture found in the game's files (achievements.cpp, FindGameIcon). Rock Band Blitz's RBBRecomp patch.
#define IDR_GAME_ICON 230
// Rock Band 4 PC's logos, in the order of game.h's kLogoValues: the Home page's (App::HomePage), and by these numbers
// RB4.exe's (its visuals.cpp), for the game's title screen and main menu.
#define IDR_LOGO_COLOR 231
#define IDR_LOGO_COLOR_OUTLINED 232
#define IDR_LOGO_BLACK_OUTLINED 233
#define IDR_LOGO_BLACK_WHITE_TEXT 234
#define IDR_LOGO_BLACK 235
// Rock Band 4: the other controllers' button pictures (App::UpdateGlyphPictures), 300 to 327.
#define IDR_GLYPHS 300
