// Rock Band 4's launcher profile: everything RecompLauncher (recomp_launcher\, the same code for every game) knows
// about this game. game.cpp has the game's own texts, palette.h its colors, art\background.svg its art. Made from
// Rock Band Blitz's profile (the same author's RBBNXR); the field meanings are in recomp_launcher\game_types.h.
// The game runs in RB4.exe: the game's own code natively, with this project's build of the shadPS4
// renderer and libraries (GPL-2.0-or-later), from the player's own PlayStation 4 packages; the launcher's PS4 support is GAME_PS4_TITLE_ID (src\project.h).

#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "game_types.h"
#include "gxnova_mode.h"
#include "project.h"
#include "version.h"

namespace launcher::game {

// Where each of GXNova's modules runs (launcher 4.0, gxnova_mode.h): standalone, or under RecompLauncher.
inline constexpr gxnova::ModuleTable kModules = {{
    gxnova::kDefaultModules[gxnova::Module::kUpdates],
    gxnova::kDefaultModules[gxnova::Module::kDiscInstall],
    gxnova::kDefaultModules[gxnova::Module::kShaderPrep],
    gxnova::kDefaultModules[gxnova::Module::kSaveBackups],
    gxnova::kDefaultModules[gxnova::Module::kGameInputInstall],
    gxnova::kDefaultModules[gxnova::Module::kDataMove],
}};
// What a preset row sets (launcher 4.0, game_types.h's PresetValue): Rock Band 4 has no preset rows.
inline constexpr std::array<PresetValue, 0> kPresetValues{};

// --- Names ---

inline constexpr const char* kName = GAME_TITLE;
inline constexpr const char* kRecompExecutable = GAME_EXE;
inline constexpr const char* kLauncherExecutable = GAME_LAUNCHER GAME_EXE_SUFFIX;
// RB4.exe is the only game executable (kRecompExecutable too): it installs the game, its installer leaving the game's
// code in game_code\, and runs that code natively. Windows only.
inline constexpr const char* kNativeExecutable = GAME_EXE;
// Files of earlier releases a release no longer has, removed at the launcher's start (CleanUpAfterUpdate):
// RB4Recomp.exe, the stand-in for launchers up to 0.1.3. (RB4Native.exe stays: since 0.7.3 a stand-in starting RB4.exe,
// for the launchers of releases up to 0.7.2 to update.)
inline constexpr const char* kRetiredFiles[] = {"RB4Recomp.exe", "RB4Recomp.exe.old-update"};
inline constexpr const char* kNativeCodeCheck = "game_code/eboot.bin";
inline constexpr const char* kLauncherName = GAME_LAUNCHER;
inline constexpr const char* kConfigFile = GAME_CONFIG;
inline constexpr const char* kOptionsFile = GAME_OPTIONS;
// User data when the folder next to RB4.exe cannot be written: Documents\rb4.
inline constexpr const char* kDocumentsFolder = "rb4";
inline constexpr const char* kVersion = RECOMP_VERSION_STR;

// --- The look ---

inline constexpr const char* kArtKicker = "";
inline constexpr const char* kArtTitle = "Rock Band 4";
// The header's mark (24-unit box, stroked): a two-lane track running into the distance, a lightning bolt over it.
// The header's mark (24-unit box, stroked): a guitar neck with five frets and a pick.
inline constexpr const char* kBrandIcon =
    "<path d='M8 21L16 3'/><path d='M9.5 17.5l3 1.3M11 14l3 1.3M12.5 10.5l3 1.3M14 7l3 1.3'/>"
    "<path d='M4 8c0-2 2-3 3.5-3S10 6 9 8.5 6 12 5.2 11 4 9.5 4 8z'/>";
inline constexpr const char* kBrandTitle = "";
inline constexpr const char* kBrandSubtitle = "Rock Band 4";
// The art's point kept in view in a window of another shape: the track's vanishing point, right of center.
inline constexpr float kArtFocusX = 0.72f;
inline constexpr float kArtFocusY = 0.4f;
inline constexpr bool kBrandRound = false;
inline constexpr bool kUppercaseTitles = false;

// --- The game files ---

// The player's PlayStation 4 packages (the game 1.00, its update 2.21 and the Rivals Expansion Pack, fake packages
// of their own copy) or a dump, installed by RB4.exe into assets\ (eboot.bin last) and addcont\ beside it.
// The Xbox fields stay for the common code: no title ID or executable CRC (the executable checks the game itself).
inline constexpr const char* kDiscExecutable = GAME_XEX;
// The profiles' store keys a game by a 32-bit title ID (profile_store.h): Rock Band 4's own, made from its PS4 title ID
// CUSA02084 ("C5A" for CUSA, then 02084), never an Xbox one (those start with a publisher's two letters, 0x41-0x5A).
inline constexpr uint32_t kTitleId = 0xC5A02084;
inline constexpr uint32_t kExecutableCrc32 = 0;
inline constexpr const char* kRegion = "USA, 2.21";
inline constexpr uint64_t kInstalledBytes = 24000000000;
inline constexpr int kFrameWidth = GAME_FRAME_WIDTH;
inline constexpr int kFrameHeight = GAME_FRAME_HEIGHT;

// --- Updates: the project's GitHub releases (updater.h): each release's zip (the build folder build_all.bat makes, its
// top folder left out), tagged "v0.1.3" and so on as res/version.h ---

inline constexpr const char* kReleasesApi = "https://api.github.com/repos/Jacxpearce/Rock-Band-4-PC/releases";
inline constexpr const char* kReleasesPage = "https://github.com/Jacxpearce/Rock-Band-4-PC/releases";
// The betas' (Settings, Updates, "Get beta versions"): every release there is one.
inline constexpr const char* kBetaReleasesApi =
    "https://api.github.com/repos/Jacxpearce/Rock-band-4-PCUE-Test-Builds/releases";
inline constexpr const char* kBetaReleasesPage = "https://github.com/Jacxpearce/Rock-band-4-PCUE-Test-Builds/releases";

// --- Graphics ---

// The emulator's renderer: no NativeXRenderer, so no renderer cards, upscalers or pipeline compiling here.
inline constexpr bool kHasNativeXRenderer = false;
inline constexpr bool kNativeXRendererDefault = false;
inline constexpr bool kHasDlaa = false;
inline constexpr bool kShadowQuality = false;

// The frame rate row (Display, Smoothness): rb4_frame_rate, the PS4's vertical blank rate that the game presents on
// (src/rb4/launcher_mode.cpp in the emulator). 60 as on the console; above it, rates the monitor reaches. The game
// times songs by their audio, so a higher rate only draws more often. 1000 (kUncappedFrameRate there): uncapped.
inline constexpr const char* kFrameRateCvar = "rb4_frame_rate";
inline constexpr bool kFrameRateIsBool = false;
inline constexpr std::array<FrameRate, 9> kFrameRates{
    {{60, 60}, {75, 75}, {90, 90}, {120, 120}, {144, 144}, {160, 160}, {165, 165}, {240, 240}, {1000, 0}}};
inline constexpr int kFrameRateDefault = 60;

// No MSAA switch and no ultrawide switch of the game's own.
inline constexpr const char* kNoMsaaCvar = "";
inline constexpr const char* kMsaaLabel = "";
inline constexpr const char* kUltrawideCvar = "";
// The image format (Settings > Display, Image format; Options::native_aspect): rb4_aspect_ratio, "auto" for the
// screen's or "W:H". The emulator makes the game's render resolution as wide as it at the chosen height (at most 3840
// wide), so a 21:9 or 32:9 screen is filled (src/rb4/launcher_mode.cpp, ChooseRenderSize); in Window mode the window
// takes its shape (Settings::FollowedWindow). "" for a game without it.
inline constexpr const char* kAspectRatioCvar = "rb4_aspect_ratio";

// The game asks for its language itself.
inline constexpr std::array<Language, 0> kLanguages{};

// The game's own switches. Settings > Game: the Discord status (rb4_discord_presence, read by RB4.exe: "Playing
// Rock Band 4" with the menu or the song on the player's Discord profile). Settings > Graphics > Image (kUpscaling,
// drawn there for this game): AMD FSR 1 (rb4_fsr) for a picture smaller than the window.
// Settings > Game also: the Rock Shop with everything unlocked (rb4_rock_shop_unlocked: the game's own Rock Shop cheat,
// any piece taken free).
inline constexpr std::array<Toggle, 9> kToggles{{
    {.cvar = "rb4_discord_presence", .default_value = true, .group = ToggleGroup::kGame},
    {.cvar = "rb4_fsr", .default_value = false, .group = ToggleGroup::kUpscaling},
    {.cvar = "rb4_rock_shop_unlocked", .default_value = false, .group = ToggleGroup::kGame},
    // RB4.exe's (runtime.cpp): the ding of a star earned in a song.
    {.cvar = "rb4_star_sound", .default_value = true, .group = ToggleGroup::kGame},
    // The launcher's own (character_mods.cpp, KeepSongTitle): a changed game file in mods\.
    {.cvar = "rb4_song_title", .default_value = false, .group = ToggleGroup::kGame},
    // RB4.exe's (lyrics.cpp): the song's words over the song.
    {.cvar = "rb4_lyrics", .default_value = false, .group = ToggleGroup::kGame},
    {.cvar = "rb4_lyrics_game_font", .default_value = false, .group = ToggleGroup::kGame, .needs = "rb4_lyrics"},
    {.cvar = "rb4_lyrics_box", .default_value = true, .group = ToggleGroup::kGame, .needs = "rb4_lyrics"},
    {.cvar = "rb4_skip_intro", .default_value = false, .group = ToggleGroup::kDeveloper},
}};
inline constexpr bool kHasModPacks = false;
// The Convert tab: Clone Hero songs made into Rock Band 4 add-on folders by the LibForge fork's ForgeTool
// (forgetool\ next to the launcher; convert.h).
inline constexpr bool kHasConvert = true;
// Each player's instrument (rb4_player<N>_instrument, read by the emulator's launcher options): the player's
// controller reported to the game as a controller, a guitar or a drum kit (the Controls tab's Players section).
inline constexpr std::array<const char*, 3> kInstrumentValues{"controller", "guitar", "drums"};
// The launcher's button glyphs (Controls > Players > Glyphs; App::UpdateGlyphPictures, glyphs\ next to the launcher,
// Xelu's free controller prompts, CC0): the controller's own with Automatic, always now: rb4_game_glyphs is the row for both.
inline constexpr std::array<const char*, 6> kGlyphValues{"auto", "original", "xbox_series", "ps5", "steam_deck",
                                                          "switch"};
// The buttons shown, in the game's prompts and the launcher's (Settings > General > Launcher; character_mods.cpp, ButtonPictures, and RB4.exe's
// lib_pad.cpp, ShowButtonsOf): the frets' colours alone, the controller's own (auto), or always one kind's.
// With the colours the launcher shows the controller's own (App::UpdateGlyphPictures).
inline constexpr std::array<const char*, 6> kGameGlyphValues{"colors", "auto", "xbox", "ps5", "steam_deck", "switch"};
// The game's render resolution (Settings > Display > Screen, under Resolution): it draws and outputs at this size, the window shows it scaled
// (the emulator passes the game's own -resolution switch; 1920x1080 is the PS4's). The usual 16:9 sizes, then the
// usual 21:9 ones; the row shows those of the image's shape (page_settings.cpp, kRenderResolutionNames).
inline constexpr std::array<const char*, 14> kRenderResolutionValues{
    "640x360",   "854x480",   "960x540",   "1280x720",  "1600x900",  "1920x1080", "2560x1440",
    "3840x2160", "5120x2880", "7680x4320", "2560x1080", "3440x1440", "3840x1600", "5120x2160"};
// In display mode Window, the window's size is the render resolution's (Settings::FollowedWindow); "" for none.
inline constexpr const char* kWindowFollowsChoice = "rb4_render_resolution";
// Each player's auto strum (rb4_player<N>_auto_strum, read by RB4.exe's pad library): playing guitar, a fret
// pressed in a song strums by itself.
inline constexpr std::array<const char*, 2> kAutoStrumValues{"off", "on"};
// Settings > Graphics > Image (RB4.exe's LauncherPicture): AMD RCAS sharpening at any size, the brightness (the
// output's gamma, a step 0.08), and trilinear filtering for the scene's textures. Anisotropic filtering is the
// launcher's own row (anisotropic_override), which the game reads too.
inline constexpr std::array<const char*, 4> kSharpeningValues{"off", "low", "medium", "high"};
// At most 6 values a row (GameTexts::choice_values).
inline constexpr std::array<const char*, 5> kBrightnessValues{"-2", "-1", "0", "1", "2"};
inline constexpr std::array<const char*, 2> kTextureFilteringValues{"game", "trilinear"};
// The keyboard's player (Controls > Keyboard > Player; RB4.exe's pad library gives it the keyboard).
inline constexpr std::array<const char*, 4> kKeyboardPlayerValues{"1", "2", "3", "4"};
// Settings > Graphics > Quality (RB4.exe's LauncherPicture).
inline constexpr std::array<const char*, 4> kQualityLevelValues{"game", "low", "medium", "high"};
inline constexpr std::array<const char*, 5> kShadowValues{"off", "low", "medium", "high", "ultra"};
inline constexpr std::array<const char*, 2> kOnOffValues{"on", "off"};
inline constexpr std::array<const char*, 3> kAntialiasingValues{"off", "fxaa", "cmaa"};
inline constexpr std::array<const char*, 3> kTextureSharpnessValues{"game", "sharper", "sharpest"};
inline constexpr std::array<const char*, 2> kHdrValues{"off", "on"};
// NVIDIA Reflex (RB4.exe's vk_swapchain.cpp).
inline constexpr std::array<const char*, 4> kReflexValues{"auto", "off", "on", "boost"};
inline constexpr std::array<const char*, 5> kHdrWhiteValues{"100", "150", "200", "250", "300"};
inline constexpr std::array<const char*, 6> kHdrPeakValues{"400", "600", "800", "1000", "1500", "2000"};
// Settings > General > Launcher logo: the Home page's (recomp_launcher/resources.h's IDR_LOGO_COLOR and those after it).
inline constexpr std::array<const char*, 5> kLogoValues{"color", "color_outlined", "black_outlined",
                                                       "black_white_text", "black"};
// Settings > General > Guitar timing (RB4.exe's guitar_timing.cpp): how guitar and bass notes are judged, the game's
// way or Clone Hero's.
inline constexpr std::array<const char*, 2> kGuitarTimingValues{"game", "casual"};
// Settings > General > Guitar effects switch (RB4.exe's launcher_mode.cpp): the switch of a Rock Band guitar, or one
// position for every guitar.
inline constexpr std::array<const char*, 6> kGuitarEffectsValues{"switch", "none", "wah", "echo", "vibe", "chorus"};
inline constexpr std::array<Choice, 35> kChoices{{
    {.cvar = "rb4_player1_instrument", .values = kInstrumentValues, .default_value = "controller", .group = ToggleGroup::kControlsGlyphs, .quoted = true},
    {.cvar = "rb4_player2_instrument", .values = kInstrumentValues, .default_value = "controller", .group = ToggleGroup::kControlsGlyphs, .quoted = true},
    {.cvar = "rb4_player3_instrument", .values = kInstrumentValues, .default_value = "controller", .group = ToggleGroup::kControlsGlyphs, .quoted = true},
    {.cvar = "rb4_player4_instrument", .values = kInstrumentValues, .default_value = "controller", .group = ToggleGroup::kControlsGlyphs, .quoted = true},
    {.cvar = "rb4_render_resolution", .values = kRenderResolutionValues, .default_value = "1920x1080", .group = ToggleGroup::kScreen, .quoted = true},
    {.cvar = "rb4_launcher_glyphs", .values = kGlyphValues, .default_value = "auto", .group = ToggleGroup::kControlsLauncherGlyphs, .quoted = true},
    {.cvar = "rb4_player1_auto_strum", .values = kAutoStrumValues, .default_value = "off", .group = ToggleGroup::kControlsGlyphs, .quoted = true},
    {.cvar = "rb4_player2_auto_strum", .values = kAutoStrumValues, .default_value = "off", .group = ToggleGroup::kControlsGlyphs, .quoted = true},
    {.cvar = "rb4_player3_auto_strum", .values = kAutoStrumValues, .default_value = "off", .group = ToggleGroup::kControlsGlyphs, .quoted = true},
    {.cvar = "rb4_player4_auto_strum", .values = kAutoStrumValues, .default_value = "off", .group = ToggleGroup::kControlsGlyphs, .quoted = true},
    {.cvar = "rb4_sharpening", .values = kSharpeningValues, .default_value = "off", .group = ToggleGroup::kUpscaling, .quoted = true},
    {.cvar = "rb4_brightness", .values = kBrightnessValues, .default_value = "0", .group = ToggleGroup::kUpscaling},
    {.cvar = "rb4_texture_filtering", .values = kTextureFilteringValues, .default_value = "game", .group = ToggleGroup::kUpscaling, .quoted = true},
    {.cvar = "rb4_keyboard_player", .values = kKeyboardPlayerValues, .default_value = "1", .group = ToggleGroup::kControlsGlyphs, .quoted = true},
    {.cvar = "rb4_quality_level", .values = kQualityLevelValues, .default_value = "game", .group = ToggleGroup::kQuality, .quoted = true},
    {.cvar = "rb4_shadows", .values = kShadowValues, .default_value = "high", .group = ToggleGroup::kQuality, .quoted = true},
    {.cvar = "rb4_ambient_occlusion", .values = kOnOffValues, .default_value = "on", .group = ToggleGroup::kQuality, .quoted = true},
    {.cvar = "rb4_volumetric_fog", .values = kOnOffValues, .default_value = "on", .group = ToggleGroup::kQuality, .quoted = true},
    {.cvar = "rb4_bloom", .values = kOnOffValues, .default_value = "on", .group = ToggleGroup::kQuality, .quoted = true},
    {.cvar = "rb4_depth_of_field", .values = kOnOffValues, .default_value = "on", .group = ToggleGroup::kQuality, .quoted = true},
    {.cvar = "rb4_antialiasing", .values = kAntialiasingValues, .default_value = "cmaa", .group = ToggleGroup::kQuality, .quoted = true},
    {.cvar = "rb4_texture_sharpness", .values = kTextureSharpnessValues, .default_value = "game", .group = ToggleGroup::kQuality, .quoted = true},
    // RB4.exe's (rb4/renderer/raytrace.h).
    {.cvar = "rb4_ray_tracing", .values = kHdrValues, .default_value = "off", .group = ToggleGroup::kQuality, .quoted = true},
    {.cvar = "rb4_rt_shadows", .values = kOnOffValues, .default_value = "on", .group = ToggleGroup::kQuality, .quoted = true, .shown_row = "rb4_ray_tracing", .shown_values = "on"},
    {.cvar = "rb4_rt_occlusion", .values = kOnOffValues, .default_value = "on", .group = ToggleGroup::kQuality, .quoted = true, .shown_row = "rb4_ray_tracing", .shown_values = "on"},
    {.cvar = "rb4_rt_bounce", .values = kOnOffValues, .default_value = "on", .group = ToggleGroup::kQuality, .quoted = true, .shown_row = "rb4_ray_tracing", .shown_values = "on"},
    {.cvar = "rb4_rt_reflections", .values = kOnOffValues, .default_value = "on", .group = ToggleGroup::kQuality, .quoted = true, .shown_row = "rb4_ray_tracing", .shown_values = "on"},
    {.cvar = "rb4_reflex", .values = kReflexValues, .default_value = "auto", .group = ToggleGroup::kQuality, .quoted = true},
    {.cvar = "rb4_hdr", .values = kHdrValues, .default_value = "off", .group = ToggleGroup::kQuality, .quoted = true},
    {.cvar = "rb4_hdr_white", .values = kHdrWhiteValues, .default_value = "200", .group = ToggleGroup::kQuality, .shown_row = "rb4_hdr", .shown_values = "on"},
    {.cvar = "rb4_hdr_peak", .values = kHdrPeakValues, .default_value = "1000", .group = ToggleGroup::kQuality, .shown_row = "rb4_hdr", .shown_values = "on"},
    {.cvar = "rb4_game_glyphs", .values = kGameGlyphValues, .default_value = "colors", .group = ToggleGroup::kLauncher, .quoted = true},
    {.cvar = "rb4_launcher_logo", .values = kLogoValues, .default_value = "color", .group = ToggleGroup::kLauncher, .quoted = true},
    {.cvar = "rb4_guitar_timing", .values = kGuitarTimingValues, .default_value = "game", .group = ToggleGroup::kGame, .quoted = true},
    {.cvar = "rb4_guitar_effects", .values = kGuitarEffectsValues, .default_value = "switch", .group = ToggleGroup::kGame, .quoted = true},
}};
inline constexpr bool kHighwayPreview = false;
inline constexpr HighwayGallery kHighwayGallery{};
inline constexpr HighwayAssets kHighwayAssets{};

// --- Downloadable content ---

// The DLC page (kFolder): the player's songs folder, add-on folders (custom songs among them) read where they are
// (rb4_addons.txt beside the game), and the add-ons installed with the game (addcont\CUSA02084, such as the Rivals
// Expansion Pack), each on or off. No shader pipeline list (the emulator keeps its own cache).
inline constexpr bool kHasDlcPage = true;
inline constexpr DlcMode kDlcMode = DlcMode::kFolder;
inline constexpr DlcRule kDlcRule{};
inline constexpr bool kHasPipelineList = false;

// --- Controls: each controller's layout (gamepad_remap, gamepad_device_remap), applied by the emulator to every
// controller before the game or a guitar reads it (src/rb4/controller_remap.cpp); the players' instruments under
// Players ---

// Rock Band 4's keys by default: the arrows strum and navigate (the d-pad, not the SDK's camera stick, which the game
// does not use), so the right stick has none.
inline constexpr std::array<KeyDefault, 8> kKeyboardDefaults{{
    {"keybind_dpad_up", "Up"},
    {"keybind_dpad_down", "Down"},
    {"keybind_dpad_left", "Left"},
    {"keybind_dpad_right", "Right"},
    {"keybind_rstick_up", ""},
    {"keybind_rstick_down", ""},
    {"keybind_rstick_left", ""},
    {"keybind_rstick_right", ""},
}};
inline constexpr const char* kKeyboardTapTarget = "";
// The whammy bar and tilt calibrated on the Controls tab (gamepad_whammy_calibration, gamepad_tilt_calibration),
// read by the emulator for a controller that plays a guitar (src/rb4/controller_remap.cpp).
inline constexpr bool kHasWhammy = true;
// Rock Band 4 has no walking or camera: the keyboard page lists only its functions, not the other Xbox controls.
inline constexpr bool kKeyboardOtherControls = false;
// Singing: the Controls tab's microphone (page_microphone.cpp): the PC's recording device the game's first singer
// hears, its channel and gain (usb_microphone_1, _channel, _gain; usb_microphone_2 for the second singer, set only in
// the options file). The game reads them (src/rb4/launcher_mode.cpp) for its microphones.
inline constexpr bool kHasMicrophones = true;
// Who sings is each player's instrument (Vocals, the Players rows), not a controller's part as in the other games:
// no part rows.
inline constexpr bool kMicrophoneParts = false;
inline constexpr int kMicrophoneGainDefault = 0;
inline constexpr bool kHasOnline = false;

// The game's functions on the controls pages; empty: the Xbox 360 controls (game.cpp).
const std::vector<GameControlGroup>& GameControlsFor(uint32_t language);
// A player playing drums (rb4_player<N>_instrument "drums"), on the Controls and Keyboard pages: the pads in the
// kit's order on their buttons, the cymbals (no button of their own: bind -1, on_pad says how) a pad with R1 held.
const std::vector<GameControlGroup>& GameDrumPadsFor(uint32_t language);

// --- Texts of the game's own (game.cpp) ---

struct GameTexts {
  const char* welcome_title;
  const char* welcome_text;
  std::array<const char*, kToggles.size() * 2> toggles;
  std::array<const char*, kToggles.size()> toggle_help{};
  std::array<const char*, kChoices.size() * 2> choices{};
  std::array<const char*, kChoices.size()> choice_help{};
  std::array<std::array<const char*, 6>, kChoices.size()> choice_values{};
  const char* done_title = nullptr;
  const char* done_text = nullptr;
  const char* dlc_where = nullptr;
  const char* extracting_title = nullptr;
  const char* extracting_text = nullptr;
  const char* keyboard_tap_title = nullptr;
  const char* keyboard_tap_hint = nullptr;
  const char* part_instrument = nullptr;
  const char* part_vocals = nullptr;
};
const GameTexts& GameTextsFor(uint32_t language);

}  // namespace launcher::game
