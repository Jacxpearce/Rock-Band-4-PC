// Rock Band 4's own texts for the launcher (game.h). The first run's screens and the controls pages are the
// launcher's own.

#include "game.h"
#include "settings.h"

namespace launcher::game {

const GameTexts& GameTextsFor(uint32_t) {
  static const GameTexts kEnglish{
      .welcome_title = nullptr,
      .welcome_text = nullptr,
      .toggles = {"Discord status", "Show the song you play on your Discord profile.",
                  "AMD FSR 1", "Sharper enlarging when the render resolution is below your screen's.",
                  "Rock Shop: everything unlocked", "Every outfit piece and instrument free in the Rock Shop.",
                  "Star sound", "The ding each time the band earns a star in a song.",
                  "Bot", "The game plays every note by itself."},
      .toggle_help = {"While Discord is open on this PC, your profile shows Playing Rock Band 4, with the main menu "
                      "or the song you play (its title, artist and time). Off: Discord shows nothing from the game.",
                      "When the render resolution (Display) is lower than the window or screen, AMD FidelityFX Super "
                      "Resolution 1 enlarges the picture with sharper edges than plain scaling, so a lower render "
                      "resolution runs faster and still looks clean. At or above your screen's resolution it does "
                      "nothing: the picture is then scaled down, which smooths its edges (supersampling).",
                      "The game's own Rock Shop cheat: any piece, locked by the campaign or not, can be taken free "
                      "(the shop marks it CHEAT! (UNLOCKED)). Off: the shop as the game has it.",
                      "On, a sound plays each time the band's score earns another star during a song. Off: the "
                      "stars still fill on screen, silently, as in Practice.",
                      "The game's own autoplay: guitar, bass, drums and keys hit every note on time by themselves "
                      "(vocals are not played). For testing songs and charts; it applies the next time the game "
                      "starts."},
      .choices = {"Player 1's instrument", "What the game sees player 1's controller as.",
                  "Player 2's instrument", "What the game sees player 2's controller as.",
                  "Player 3's instrument", "What the game sees player 3's controller as.",
                  "Player 4's instrument", "What the game sees player 4's controller as.",
                  "Render resolution", "The size the game draws at. 1920x1080 is the PS4's.",
                  "Button glyphs", "The buttons the launcher shows. The game keeps its own.",
                  "Player 1's auto strum", "Playing guitar, the frets play notes without strumming.",
                  "Player 2's auto strum", "Playing guitar, the frets play notes without strumming.",
                  "Player 3's auto strum", "Playing guitar, the frets play notes without strumming.",
                  "Player 4's auto strum", "Playing guitar, the frets play notes without strumming.",
                  "Sharpening", "AMD CAS-style sharpening (RCAS) of the whole picture.",
                  "Brightness", "Lighter or darker than the game's own picture.",
                  "Texture filtering", "How smoothly textures blend into the distance.",
                  "Bot's part", "The part the bot plays.",
                  "Keyboard's player", "The player the keyboard plays as.",
                  "Native shaders", "Materials drawn with their own shaders, not translated."},
      .choice_help = {
          "Vocals: a controller as the game's own, for a player who sings (with the microphone chosen on the "
          "Controls tab) or only uses the menus. Guitar: a guitar the PC sees as a controller (an Xbox 360 guitar, "
          "or a CRKD in PC mode), its frets on the face buttons, whammy and tilt read as the game expects. Drums: a "
          "drum kit read the same way.",
          nullptr, nullptr, nullptr,
          "The game draws its picture at this size, and the window shows it scaled to fit. Higher looks sharper and "
          "needs a faster graphics card and more video memory; lower is faster. 1920x1080 is what the PS4 draws. On "
          "a screen wider than 16:9 (Image format, below) the game draws that much wider at this height, up to 3840 "
          "pixels wide; on a 16:10 screen it draws taller (1920x1200 for 1920x1080).",
          "Automatic shows the buttons of the controller you are using (keys while you use the keyboard). Xbox 360 "
          "is the launcher's own drawn buttons. The others always show that controller's buttons.",
          "On: in a song, each fret you press strums by itself, so you play with the frets alone (the strum still "
          "works). In the menus the frets work as always. For a player whose instrument is Guitar, on the keyboard "
          "or a controller.",
          nullptr, nullptr, nullptr,
          "Sharpens the final picture with AMD's Robust Contrast Adaptive Sharpening, at any render resolution, with "
          "AMD FSR 1 or without it. Low is subtle; High is strong and can show halos on the highway's edges.",
          "The picture's gamma: each step a little lighter or darker than the game's own (the middle). For a dark "
          "screen or room, or a washed-out one. The menus and the highway change alike.",
          "Game's own: as the PS4 draws. Trilinear: the textures of the stage, the crowd and the highway blend between "
          "their detail levels instead of stepping, so no visible lines where they get blurrier. Anisotropic filtering "
          "(below) keeps them sharp at an angle, such as the highway toward the horizon.",
          "Every part: the game plays guitar, bass and drums by itself. Guitar, Bass or Drums: only that part; the "
          "others play as usual (vocals are never played by the bot). It applies the next time the game starts.",
          "The player the keyboard plays as in the game. Player 1 by default; Player 2 or more lets a second "
          "player use the keyboard while player 1 has a controller.",
          "RB4.exe compiles the game's own material sources (from your copy of the game) into shaders, and draws "
          "those materials with them instead of translating the PS4's. Highway: the note highway's materials, which "
          "are tested. Everything: the characters, crowd, venue and menus too. Off: "
          "everything translated, as before. It applies the next time the game starts."},
      .choice_values = {{{"Vocals", "Guitar", "Drums"},
                         {"Vocals", "Guitar", "Drums"},
                         {"Vocals", "Guitar", "Drums"},
                         {"Vocals", "Guitar", "Drums"},
                         {},  // the render resolution's: named by page_settings.cpp
                         {"Automatic", "Xbox 360", "Xbox Series", "PlayStation 5", "Steam Deck", "Nintendo Switch"},
                         {"Off", "On"},
                         {"Off", "On"},
                         {"Off", "On"},
                         {"Off", "On"},
                         {"Off", "Low", "Medium", "High"},
                         {"Darker", "Slightly darker", "Default", "Slightly brighter", "Brighter"},
                         {"Game's own", "Trilinear"},
                         {"Every part", "Guitar", "Bass", "Drums"},
                         {"Player 1", "Player 2", "Player 3", "Player 4"},
                         {"Highway", "Everything", "Off"}}},
      .extracting_title = "Installing the game",
      .extracting_text =
          "RB4.exe installs the game, its update and its add-ons from your packages. This takes 10 to 30 "
          "minutes. Do not close the launcher.",
  };
  return kEnglish;
}

// Each Xbox-style control's use in Rock Band 4: a PlayStation 4 button in the menus, and a fret when the player
// plays a guitar (src/input/instruments.cpp).
const std::vector<GameControlGroup>& GameControlsFor(uint32_t) {
  static const std::vector<GameControlGroup> kControls = {
      {"Frets and menus",
       {
           {int(Bind::kA), "", 0x2ECC40, 0xFFFFFF, "Green fret · Cross (select)"},
           {int(Bind::kB), "", 0xE8343A, 0xFFFFFF, "Red fret · Circle (back)"},
           {int(Bind::kY), "", 0xF2C318, 0x000000, "Yellow fret · Triangle"},
           {int(Bind::kX), "", 0x2F7CF6, 0xFFFFFF, "Blue fret · Square"},
           {int(Bind::kLeftShoulder), "", 0xF5821F, 0xFFFFFF, "Orange fret · L1"},
           {int(Bind::kRightShoulder), "R1", 0x3A3F4B, 0xFFFFFF, "R1"},
       }},
      {"Strum, whammy and Overdrive",
       {
           {int(Bind::kDpadUp), "\xE2\x86\x91", 0x3A3F4B, 0xFFFFFF, "Strum up · Up", "D-pad up"},
           {int(Bind::kDpadDown), "\xE2\x86\x93", 0x3A3F4B, 0xFFFFFF, "Strum down · Down", "D-pad down"},
           {int(Bind::kDpadLeft), "\xE2\x86\x90", 0x3A3F4B, 0xFFFFFF, "Overdrive (tilt) · Left", "D-pad left"},
           {int(Bind::kLeftTrigger), "L2", 0x3A3F4B, 0xFFFFFF, "L2 · Whammy (a guitar seen as a controller)"},
           {int(Bind::kRightTrigger), "R2", 0x3A3F4B, 0xFFFFFF, "R2 · Whammy (a controller playing guitar)"},
           {int(Bind::kLStickPress), "L3", 0x3A3F4B, 0xFFFFFF, "Solo frets (with the frets) · L3"},
       }},
      {"System",
       {
           {int(Bind::kStart), "", 0x3A3F4B, 0xFFFFFF, "Options (pause)"},
           {int(Bind::kBack), "", 0x3A3F4B, 0xFFFFFF, "Touchpad"},
       }},
  };
  return kControls;
}

// A player playing drums, as RB4.exe reads a controller then (src/input/instruments.cpp: Circle red, Triangle yellow,
// Square blue, Cross green, L1 the kick, R1 held a cymbal) and the keyboard (lib_pad.cpp's ApplyKeyboardDrums, the
// same buttons' keys).
const std::vector<GameControlGroup>& GameDrumPadsFor(uint32_t) {
  static const std::vector<GameControlGroup> kPads = {
      {"Drums",
       {
           {int(Bind::kB), "", 0xE8343A, 0xFFFFFF, "Red pad"},
           {int(Bind::kY), "", 0xF2C318, 0x000000, "Yellow pad"},
           {int(Bind::kX), "", 0x2F7CF6, 0xFFFFFF, "Blue pad"},
           {int(Bind::kA), "", 0x2ECC40, 0xFFFFFF, "Green pad"},
           {int(Bind::kLeftShoulder), "", 0xF5821F, 0xFFFFFF, "Kick (Orange)"},
           {-1, "", 0xF2C318, 0x000000, "Yellow cymbal", "R1 + Triangle"},
           {-1, "", 0x2F7CF6, 0xFFFFFF, "Blue cymbal", "R1 + Square"},
           {-1, "", 0x2ECC40, 0xFFFFFF, "Green cymbal", "R1 + Cross"},
       }},
  };
  return kPads;
}

}  // namespace launcher::game
