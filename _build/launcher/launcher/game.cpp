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
                  "Rock Shop: everything unlocked", "Every outfit piece, instrument and track skin free in the Rock Shop.",
                  "Star sound", "The ding each time the band earns a star in a song.",
                  "Song title stays on screen", "The song's title and artist, for the whole song.",
                  "Lyrics", "The song's words at the top of the screen while you play, as karaoke.",
                  "Rock Band 4 font", "The lyrics in the game's own font.",
                  "Box behind the lyrics", "A black box behind the words, so they are easier to read.",
                  "Skip the intro", "The game opens on its title screen, without the logo's movie."},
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
                      "On, the title and artist shown when a song starts stay until it ends. Off: they fade out after "
                      "a few seconds, as on the console. It applies the next time the game starts.",
                      "On, the line being sung is at the top of the screen, its words lighting up in time, and the next "
                      "line under it. For songs with vocals. When someone in the band sings, the game shows its own "
                      "instead. It applies the next time the game starts.",
                      "On, the lyrics are in the font the game shows its own in, read from your game's files. Off: the "
                      "launcher's font. It applies the next time the game starts.",
                      "On, the words are on a dark box. Off: only the words, with a thin dark edge. It applies the next "
                      "time the game starts.",
                      "On, the game goes from the rating to its title screen as soon as it has loaded what it "
                      "needs, without the Harmonix logo's movie. Off: as on the console."},
      .choices = {"Player 1's instrument", "What the game sees player 1's controller as.",
                  "Player 2's instrument", "What the game sees player 2's controller as.",
                  "Player 3's instrument", "What the game sees player 3's controller as.",
                  "Player 4's instrument", "What the game sees player 4's controller as.",
                  "Render resolution", "The size the game draws at. 1920x1080 is the PS4's.",
                  "Button glyphs", "The buttons the launcher shows.",
                  "Player 1's auto strum", "Playing guitar, the frets play notes without strumming.",
                  "Player 2's auto strum", "Playing guitar, the frets play notes without strumming.",
                  "Player 3's auto strum", "Playing guitar, the frets play notes without strumming.",
                  "Player 4's auto strum", "Playing guitar, the frets play notes without strumming.",
                  "Sharpening", "AMD CAS-style sharpening (RCAS) of the whole picture.",
                  "Brightness", "Lighter or darker than the game's own picture.",
                  "Texture filtering", "How smoothly textures blend into the distance.",
                  "Keyboard's player", "The player the keyboard plays as.",
                  "Detail level", "The game's own quality level: lighting, shadows and effects.",
                  "Shadows", "The spotlights' shadows. High is the PS4's.",
                  "Ambient occlusion", "Soft shading where surfaces meet.",
                  "Fog and light beams", "The smoke in the air that the stage lights shine through.",
                  "Bloom", "The glow around bright lights.",
                  "Depth of field", "The blur behind or before what the camera looks at.",
                  "Antialiasing", "Smooths jagged edges. CMAA is the game's own.",
                  "Texture sharpness", "Clearer textures in the distance.",
                  "Ray tracing", "Stage lights cast real shadows. For RTX and RX 6000 cards or newer.",
                  "Ray traced shadows", "Stage lights are blocked by what stands in their way.",
                  "Ray traced ambient occlusion", "Soft shading where things meet, found with rays.",
                  "Ray traced global illumination", "Light that bounces off the stage and the band.",
                  "Ray traced reflections", "Smooth surfaces show what is around them.",
                  "NVIDIA Reflex", "Less delay on GeForce cards. Boost keeps the card's speed up.",
                  "HDR", "Brighter lights on an HDR screen. Turn on HDR in Windows too.",
                  "HDR white", "How bright white is, in nits: menus, text and the highway.",
                  "HDR peak", "The brightest your screen gets, in nits.",
                  "On-screen buttons", "The buttons the game and the launcher show.",
                  "Launcher logo", "The logo on the Home page.",
                  "Guitar timing", "How strict the game is with guitar and bass notes.",
                  "Guitar effects switch", "The sound effect picked by a Rock Band guitar's five-way switch."},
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
          "The player the keyboard plays as in the game. Player 1 by default; Player 2 or more lets a second "
          "player use the keyboard while player 1 has a controller.",
          "Game's own: the level the game chooses. Low, Medium and High are the game's own levels for its lights, "
          "shadows and effects. Lower is faster.",
          "The size of the spotlights' shadow pictures. Low, Medium: softer, coarser shadows, faster. High: the PS4's. "
          "Ultra: finer than the PS4's; needs up to 1 GB more video memory. Off: no spotlight shadows.",
          "Off is faster, and flatter where people stand on the stage or things touch.",
          "Off is faster and clears the air: no smoke and no visible beams from the stage lights.",
          "Off: lights stay bright without the glow around them.",
          "Off: everything is sharp, near and far.",
          "CMAA smooths edges and keeps the rest sharp. The PS4's version ran it only up to 1920x1080; here it runs at "
          "every render resolution. FXAA is a little faster and softer. Off is the fastest, with jagged edges.",
          "Reads textures at a finer detail level than the game does. Sharpest can shimmer when the camera moves. "
          "Anisotropic filtering (below) goes well with it.",
          "Experimental. The stage lights' shadows, and the darker corners where things meet, are found with rays through "
          "the stage, the crowd and the band. It needs a graphics card with ray tracing (NVIDIA RTX, AMD RX 6000, Intel "
          "Arc, or newer) and makes the game slower; on another card it stays off. It applies the next time the game starts.",
          "Off: only the spotlights' own shadow pictures (Shadows, above) are left. Off is faster.",
          "Off: the game's own ambient occlusion is used (Ambient occlusion, above).",
          "Off is faster, with darker corners.",
          "Off: the game's own reflections, a picture of the place that does not show the band.",
          "Automatic: On + Boost while ray tracing is on, else off. On: NVIDIA's driver times the game's pictures so that they wait less before the screen shows them. On + Boost also "
          "keeps the graphics card from slowing down between pictures, which helps against stutter and uses more power. "
          "For GeForce cards; on another it does nothing. It can change while the game runs (Settings, RB4PC Settings).",
          "Shows lights brighter than white on an HDR screen. HDR must be on in Windows (Settings > System > Display); "
          "without it the game stays in SDR. AMD FSR 1 and Sharpening do not apply in HDR.",
          "How bright white is in the menus, the text and the highway. 200 suits most rooms; higher for a bright one.",
          "Set it to your screen's highest HDR brightness (its specifications say it, such as HDR600 or HDR1000). "
          "Too high, and the brightest lights lose their detail.",
          "Colors: the game shows green, red, yellow, blue and orange without letters, the launcher your controller's "
          "buttons. Automatic: both show the buttons of the controller you used last. The others always show that "
          "controller's buttons. In the game it applies the next time it starts.",
          "The logo on the launcher's Home page. The one on the game's main menu is chosen in the game: the Start menu's "
          "RB4PC Settings, Visuals, Menu Logo.",
          "Rock Band 4: the game's own. Casual: close to Clone Hero, and easier. Fast notes keep a window of 140 ms (the "
          "game shrinks it to the gap between two notes), a HOPO's fret can be pressed any time after the note before it "
          "(infinite front end), a wrong fret does not spoil the next HOPO, and a strum waits a little longer for its "
          "frets. For guitar and bass, also online, but not with Precision Mode or Drunk Mode on. It applies the next time the game starts.",
          "The guitar's own: the switch on a Rock Band guitar picks the effect. The others keep one effect, or none, and the "
          "game no longer listens to the switch: for guitars that have none and change the effect when tilted, such as "
          "the Guitar Hero X-plorer. Tilting for Overdrive still works. It applies the next time the game starts."},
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
                         {"Player 1", "Player 2", "Player 3", "Player 4"},
                         {"Game's own", "Low", "Medium", "High"},
                         {"Off", "Low", "Medium", "High", "Ultra"},
                         {"On", "Off"},
                         {"On", "Off"},
                         {"On", "Off"},
                         {"On", "Off"},
                         {"Off", "FXAA", "CMAA"},
                         {"Game's own", "Sharper", "Sharpest"},
                         {"Off", "On"},
                         {"On", "Off"},
                         {"On", "Off"},
                         {"On", "Off"},
                         {"On", "Off"},
                         {"Automatic", "Off", "On", "On + Boost"},
                         {"Off", "On"},
                         {},
                         {},
                         {"Colors", "Automatic", "Xbox", "PlayStation", "Steam Deck", "Nintendo Switch"},
                         {"Color", "Color outlined", "Black outlined", "Black, white text", "Black"},
                         {"Rock Band 4", "Casual"},
                         {"The guitar's own", "No effect", "Wah-wah", "Echo", "Vibe", "Chorus"}}},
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
