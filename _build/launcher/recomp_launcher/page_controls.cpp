// The Controls tab (launcher next, option C of the 2026-12-13 mockups), one page: a table of the controllers SDL sees,
// each with its player (P1-P4, player<N>_controller), its player's instrument and auto strum (auto strum a guitar's
// only), its buttons (the layout opening under its row, with Reset) and its whammy bar and tilt; then the keyboard
// (player 1, its switch beside its name, its keys under Edit keys) and the microphone (page_microphone.cpp, greyed out
// until a player sings). Every change is saved at once.
//
// A controller's mapping is its own: the SDK's gamepad_device_remap (recomp change 59,
// thirdparty/rexglue-sdk/src/input/sdl/sdl_input_driver.cpp), a section per controller named by its serial number or
// GUID (PadKey), applied after gamepad_remap's sections for its type (change 36: one layout per type of controller,
// as launchers before 3.4 kept them, still read). The names, the standard layout and the order sections apply in are
// the SDK's, repeated here. The keyboard's rows are page_keyboard.cpp's.
//
// A controller on Guitar Hero III's layout in a song (game::kHasGh3PadLayout, launcher 3.23) has its own buttons there,
// apart from the menus': the SDK's gamepad_song_binds (recomp change 113), the frets, the open note, Star Power and the
// whammy bar, each on up to two inputs ("In a song"); its gamepad_device_remap is then the menus' ("Navigation").

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "app.h"
#include "controllers.h"
#include "launcher_log.h"
#include "pages.h"
#include "ui/board.h"

namespace launcher {

using namespace ui;

namespace {

// --- gamepad_remap, as the SDK reads it ---

constexpr int kInputLeftTrigger = 32;
constexpr int kInputRightTrigger = 33;
constexpr uint64_t Bit(int input) { return uint64_t(1) << input; }

// A stick pushed most of the way (the emulator's src/rb4/controller_remap.cpp): 36-43, the left stick's up, down,
// left and right, then the right stick's. For the strum (D-pad up and down), which a controller can have on a stick.
constexpr int kInputStickFirst = 36;
constexpr int kInputStickLast = 43;

// The D-pad's four directions too (GHWoRRecomp issue #19, the SDK's gamepad_remap): a Wii guitar through a raphnet
// adapter strums on buttons its mapping may not put on the D-pad.
constexpr int kControls = 17;
enum Control : int { kA, kB, kX, kY, kLB, kRB, kLT, kRT, kLS, kRS, kStart, kBack, kGuide, kDUp, kDDown, kDLeft, kDRight };
constexpr const char* kControlNames[kControls] = {"a",  "b",  "x",     "y",    "lb",    "rb",   "lt",     "rt",    "ls",
                                                  "rs", "start", "back", "guide", "dpup", "dpdown", "dpleft", "dpright"};

struct InputName {
  const char* name;
  int input;
};
constexpr InputName kInputNames[] = {
    // The sticks first: a strum on a stick keeps the D-pad too, and its chip shows the stick.
    {"lsup", kInputStickFirst},
    {"lsdown", kInputStickFirst + 1},
    {"lsleft", kInputStickFirst + 2},
    {"lsright", kInputStickFirst + 3},
    {"rsup", kInputStickFirst + 4},
    {"rsdown", kInputStickFirst + 5},
    {"rsleft", kInputStickFirst + 6},
    {"rsright", kInputStickFirst + 7},
    {"south", SDL_GAMEPAD_BUTTON_SOUTH},
    {"east", SDL_GAMEPAD_BUTTON_EAST},
    {"west", SDL_GAMEPAD_BUTTON_WEST},
    {"north", SDL_GAMEPAD_BUTTON_NORTH},
    {"back", SDL_GAMEPAD_BUTTON_BACK},
    {"guide", SDL_GAMEPAD_BUTTON_GUIDE},
    {"start", SDL_GAMEPAD_BUTTON_START},
    {"ls", SDL_GAMEPAD_BUTTON_LEFT_STICK},
    {"rs", SDL_GAMEPAD_BUTTON_RIGHT_STICK},
    {"lb", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
    {"rb", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
    {"dpup", SDL_GAMEPAD_BUTTON_DPAD_UP},
    {"dpdown", SDL_GAMEPAD_BUTTON_DPAD_DOWN},
    {"dpleft", SDL_GAMEPAD_BUTTON_DPAD_LEFT},
    {"dpright", SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
    {"misc1", SDL_GAMEPAD_BUTTON_MISC1},
    {"paddle1", SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1},
    {"paddle2", SDL_GAMEPAD_BUTTON_LEFT_PADDLE1},
    {"paddle3", SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2},
    {"paddle4", SDL_GAMEPAD_BUTTON_LEFT_PADDLE2},
    {"touchpad", SDL_GAMEPAD_BUTTON_TOUCHPAD},
    {"misc2", SDL_GAMEPAD_BUTTON_MISC2},
    {"misc3", SDL_GAMEPAD_BUTTON_MISC3},
    {"misc4", SDL_GAMEPAD_BUTTON_MISC4},
    {"misc5", SDL_GAMEPAD_BUTTON_MISC5},
    {"misc6", SDL_GAMEPAD_BUTTON_MISC6},
    {"lt", kInputLeftTrigger},
    {"rt", kInputRightTrigger},
};

using Sources = std::array<uint64_t, kControls>;

// The standard layout (the SDK's kDefaultSources).
constexpr Sources kDefaultSources = {
    Bit(SDL_GAMEPAD_BUTTON_SOUTH) | Bit(SDL_GAMEPAD_BUTTON_LEFT_PADDLE2),
    Bit(SDL_GAMEPAD_BUTTON_EAST) | Bit(SDL_GAMEPAD_BUTTON_LEFT_PADDLE1),
    Bit(SDL_GAMEPAD_BUTTON_WEST) | Bit(SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2),
    Bit(SDL_GAMEPAD_BUTTON_NORTH) | Bit(SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1),
    Bit(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER),
    Bit(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER),
    Bit(kInputLeftTrigger),
    Bit(kInputRightTrigger),
    Bit(SDL_GAMEPAD_BUTTON_LEFT_STICK),
    Bit(SDL_GAMEPAD_BUTTON_RIGHT_STICK),
    Bit(SDL_GAMEPAD_BUTTON_START),
    Bit(SDL_GAMEPAD_BUTTON_BACK),
    Bit(SDL_GAMEPAD_BUTTON_GUIDE) | Bit(SDL_GAMEPAD_BUTTON_MISC1) | Bit(SDL_GAMEPAD_BUTTON_TOUCHPAD),
    Bit(SDL_GAMEPAD_BUTTON_DPAD_UP),
    Bit(SDL_GAMEPAD_BUTTON_DPAD_DOWN),
    Bit(SDL_GAMEPAD_BUTTON_DPAD_LEFT),
    Bit(SDL_GAMEPAD_BUTTON_DPAD_RIGHT),
};

std::string_view Trim(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
  return s;
}

template <typename F>
void ForEachPiece(std::string_view s, char separator, F f) {
  while (true) {
    size_t end = s.find(separator);
    f(Trim(s.substr(0, end)));
    if (end == std::string_view::npos) return;
    s.remove_prefix(end + 1);
  }
}

bool EqualsCI(std::string_view a, std::string_view b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
         });
}

// A section's type ("*", "ps5"...), or empty for a piece that is not a section.
std::string_view SectionType(std::string_view section) {
  size_t colon = section.find(':');
  return colon == std::string_view::npos ? std::string_view() : Trim(section.substr(0, colon));
}

// Moves the controls a section lists ("control=input|input,...") onto their inputs.
void ApplyEntries(std::string_view entries, Sources& sources) {
  ForEachPiece(entries, ',', [&](std::string_view entry) {
    size_t equals = entry.find('=');
    if (equals == std::string_view::npos) return;
    std::string_view control = Trim(entry.substr(0, equals));
    auto c = std::find_if(std::begin(kControlNames), std::end(kControlNames),
                          [&](const char* name) { return EqualsCI(control, name); });
    if (c == std::end(kControlNames)) return;
    uint64_t mask = 0;
    ForEachPiece(entry.substr(equals + 1), '|', [&](std::string_view input) {
      auto i = std::find_if(std::begin(kInputNames), std::end(kInputNames),
                            [&](const InputName& n) { return EqualsCI(input, n.name); });
      if (i != std::end(kInputNames)) mask |= Bit(i->input);
    });
    sources[size_t(c - std::begin(kControlNames))] = mask;
  });
}

// The sources of each control for `type`: the standard layout, then gamepad_remap's '*' sections, then (with
// `with_type`) the sections of `type`.
Sources SourcesFor(std::string_view text, std::string_view type, bool with_type) {
  Sources sources = kDefaultSources;
  for (int pass = 0; pass < (with_type ? 2 : 1); ++pass) {
    ForEachPiece(text, ';', [&](std::string_view section) {
      std::string_view section_type = SectionType(section);
      if (section_type.empty() || !(pass == 0 ? section_type == "*" : EqualsCI(section_type, type))) {
        return;
      }
      ApplyEntries(section.substr(section.find(':') + 1), sources);
    });
  }
  return sources;
}

// The entries that give `sources` from `base`: "control=input|input,...".
std::string EntriesFrom(const Sources& sources, const Sources& base) {
  std::string entries;
  for (int c = 0; c < kControls; ++c) {
    if (sources[size_t(c)] == base[size_t(c)]) continue;
    std::string inputs;
    for (const InputName& n : kInputNames) {
      if (sources[size_t(c)] & Bit(n.input)) inputs += (inputs.empty() ? "" : "|") + std::string(n.name);
    }
    entries += (entries.empty() ? "" : ",") + std::string(kControlNames[c]) + "=" + inputs;
  }
  return entries;
}

// gamepad_device_remap's section of the controller `key`: its name is cut at the section's last ':' (the entries
// have none; a serial number may).
bool IsSectionOf(std::string_view section, std::string_view key) {
  size_t colon = section.rfind(':');
  return colon != std::string_view::npos && EqualsCI(Trim(section.substr(0, colon)), key);
}

// A controller's layout: its type's (gamepad_remap), then its own section of gamepad_device_remap (`device_text`).
Sources DeviceSources(std::string_view text, std::string_view device_text, std::string_view type,
                      std::string_view key) {
  Sources sources = SourcesFor(text, type, true);
  ForEachPiece(device_text, ';', [&](std::string_view section) {
    if (IsSectionOf(section, key)) ApplyEntries(section.substr(section.rfind(':') + 1), sources);
  });
  return sources;
}

// gamepad_device_remap with the controller `key`'s section replaced by one holding what `sources` changes from `base`
// (its type's layout); none when nothing does.
std::string WithDeviceLayout(std::string_view device_text, std::string_view key, const Sources& sources,
                             const Sources& base) {
  std::string entries = EntriesFrom(sources, base);
  std::string out;
  ForEachPiece(device_text, ';', [&](std::string_view section) {
    if (section.empty() || IsSectionOf(section, key)) return;
    out += (out.empty() ? "" : ";") + std::string(section);
  });
  if (!entries.empty()) {
    out += (out.empty() ? "" : ";") + std::string(key) + ":" + entries;
  }
  return out;
}

// A trigger is the input pressed only from released (under 10 %) to nearly all the way (over 90 %).
constexpr Sint16 kTriggerFree = 3277;
constexpr Sint16 kTriggerPressed = 29491;

// --- The whammy bar (game::kHasWhammy): the SDK's gamepad_whammy_calibration (recomp change 60) ---

// What a bar or a tilt can be on, as the SDK names them: SDL_GamepadAxis's order, then the accelerometer's axes, then
// an Xbox One guitar's tilt, its GameInput report's byte (launcher 3.23, the SDK's change 110).
constexpr const char* kAxisNames[] = {"lx", "ly", "rx", "ry", "lt", "rt", "ax", "ay", "az", "gip"};
constexpr int kAccelSource = SDL_GAMEPAD_AXIS_COUNT;
constexpr int kGipTiltSource = kAccelSource + 3;
// The SDK's gamepad_tilt_calibration: 32767 from a fifth short of the position held, as the game takes only the
// axis's very end.
constexpr double kTiltReachedAt = 0.8;

// As the row shows it: LX ... RT.
std::string AxisLabel(int axis) {
  std::string label = kAxisNames[axis];
  for (char& c : label) c = char(std::toupper(static_cast<unsigned char>(c)));
  return label;
}

// An axis's span of values: a stick's -32768 to 32767, a trigger's 0 to 32767, an accelerometer's about 2 g, in
// thousandths of m/s2.
double AxisSpan(int axis) {
  return axis == kGipTiltSource ? 255.0
         : axis >= kAccelSource ? 20000.0
         : axis < SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? 65535.0
                                                : 32767.0;
}

struct WhammyEntry {
  int axis = -1;  // -1: not calibrated
  int rest = 0;
  int full = 0;
  bool off = false;  // "key=off": unbound, the controller has none
};

// gamepad_whammy_calibration's entry for the controller `key` ("key=axis:rest:full"; the key is cut at the entry's
// last '=').
WhammyEntry WhammyEntryOf(std::string_view text, std::string_view key) {
  WhammyEntry found;
  ForEachPiece(text, ',', [&](std::string_view entry) {
    size_t equals = entry.rfind('=');
    if (equals == std::string_view::npos || !EqualsCI(Trim(entry.substr(0, equals)), key)) return;
    std::string value(Trim(entry.substr(equals + 1)));
    if (value == "off") {
      found = WhammyEntry{};
      found.off = true;
      return;
    }
    char axis[3] = {};
    WhammyEntry e;
    if (std::sscanf(value.c_str(), "%2[a-z]:%d:%d", axis, &e.rest, &e.full) != 3 || e.rest == e.full) return;
    for (int i = 0; i < int(std::size(kAxisNames)); ++i) {
      if (std::string_view(axis) == kAxisNames[i]) e.axis = i;
    }
    if (e.axis >= 0) found = e;
  });
  return found;
}

// gamepad_whammy_calibration with the controller `key`'s entry replaced by `value` ("axis:rest:full"), or without it
// when `value` is empty.
std::string WithWhammyEntry(std::string_view text, std::string_view key, const std::string& value) {
  std::string out;
  ForEachPiece(text, ',', [&](std::string_view entry) {
    size_t equals = entry.rfind('=');
    if (entry.empty() || (equals != std::string_view::npos && EqualsCI(Trim(entry.substr(0, equals)), key))) return;
    out += (out.empty() ? "" : ",") + std::string(entry);
  });
  if (!value.empty()) {
    out += (out.empty() ? "" : ",") + std::string(key) + "=" + value;
  }
  return out;
}

// The input a control shows: the first of its sources in the names' order (A shows South, not the Elite's
// paddle that also presses it), or -1.
int PrimaryInput(uint64_t sources) {
  for (const InputName& n : kInputNames) {
    if (sources & Bit(n.input)) return n.input;
  }
  return -1;
}

// --- gamepad_song_binds (recomp change 113), as the SDK reads it ---

// The controls of Guitar Hero III's layout in a song, as the SDK names them, and the sticks pushed as two more inputs.
// GXNova: and strummed as a guitar (strum up and down, the tilt), and a drum kit's kick (the SDK's
// gamepad_strum_song_binds and gamepad_drum_song_binds use the same names). Guitar Hero III's layout has the first eight.
constexpr int kSongActions = 15;
constexpr int kGh3SongActions = 8;
constexpr const char* kSongActionNames[kSongActions] = {"green", "red",  "yellow", "blue",     "orange",     "open",
                                                        "star",  "whammy", "strum_up", "strum_down", "tilt", "kick",
                                                        "yellow_cymbal", "blue_cymbal", "green_cymbal"};
constexpr int kSongStrumUp = 8;
constexpr int kSongStrumDown = 9;
constexpr int kSongTilt = 10;
constexpr int kSongKick = 11;
constexpr int kSongYellowCymbal = 12;  // then blue and green: Rock Band 4's, on no button by default
// Which buttons for songs: Guitar Hero III's layout, strummed as a guitar, a drum kit's.
enum SongSet { kSetGh3, kSetStrum, kSetDrums };
constexpr int kInputLeftStick = 34;
constexpr int kInputRightStick = 35;
constexpr int kSongOpen = 5;
constexpr int kSongStar = 6;
constexpr int kSongWhammy = 7;
// Each control's two chips (an input's token each, "" for none); Guitar Hero III's own, the SDK's defaults.
using SongTokens = std::array<std::array<std::string, 2>, kSongActions>;
SongTokens DefaultSongTokens(SongSet set = kSetGh3) {
  if (set == kSetStrum) {
    return {{{"south", ""}, {"east", ""}, {"north", ""}, {"west", ""}, {"lb", ""}, {"", ""},
             {"back", ""}, {"rstick", ""}, {"dpup", ""}, {"dpdown", ""}, {"", ""}, {"", ""}}};
  }
  if (set == kSetDrums) {
    return {{{"south", ""}, {"east", ""}, {"north", ""}, {"west", ""}, {"rb", ""}, {"", ""},
             {"back", ""}, {"", ""}, {"", ""}, {"", ""}, {"", ""}, {"lb", ""}}};
  }
  return {{{"lt", ""},
           {"lb", ""},
           {"rb", ""},
           {"rt", ""},
           {"south", ""},
           {"east", ""},
           {"back", "dpad"},
           {"lstick", "rstick"},
           {"", ""},
           {"", ""},
           {"", ""},
           {"", ""}}};
}
// The rows' swatches: the frets' colors (the game's), the open note's purple; none for Star Power and the bar.
constexpr uint32_t kSongColors[kSongActions] = {0x3FAE5F, 0xD9443A, 0xE8C547, 0x3E82D6, 0xEB8A35, 0x9B6BD6,
                                                0,        0,        0,        0,        0,        0};

// The inputs a token is: a button or a trigger (gamepad_remap's names), the D-pad's four directions, a stick.
uint64_t TokenBits(std::string_view token) {
  if (token.empty()) return 0;
  if (token == "dpad") {
    return Bit(SDL_GAMEPAD_BUTTON_DPAD_UP) | Bit(SDL_GAMEPAD_BUTTON_DPAD_DOWN) | Bit(SDL_GAMEPAD_BUTTON_DPAD_LEFT) |
           Bit(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
  }
  if (token == "lstick") return Bit(kInputLeftStick);
  if (token == "rstick") return Bit(kInputRightStick);
  for (const InputName& n : kInputNames) {
    if (EqualsCI(token, n.name)) return Bit(n.input);
  }
  return 0;
}

// gamepad_song_binds' section of the controller `key` over Guitar Hero III's own: each control's first two inputs.
SongTokens SongTokensOf(std::string_view text, std::string_view key, SongSet set = kSetGh3) {
  SongTokens tokens = DefaultSongTokens(set);
  ForEachPiece(text, ';', [&](std::string_view section) {
    if (!IsSectionOf(section, key)) return;
    ForEachPiece(section.substr(section.rfind(':') + 1), ',', [&](std::string_view entry) {
      size_t equals = entry.find('=');
      if (equals == std::string_view::npos) return;
      std::string_view action = Trim(entry.substr(0, equals));
      for (int a = 0; a < kSongActions; ++a) {
        if (!EqualsCI(action, kSongActionNames[a])) continue;
        std::array<std::string, 2> chips;
        size_t n = 0;
        ForEachPiece(entry.substr(equals + 1), '|', [&](std::string_view input) {
          if (!input.empty() && n < 2 && TokenBits(input)) chips[n++] = std::string(input);
        });
        tokens[size_t(a)] = chips;
      }
    });
  });
  return tokens;
}

// gamepad_song_binds with the controller `key`'s section replaced by one holding what `tokens` changes from Guitar
// Hero III's own; none when nothing does.
std::string WithSongTokens(std::string_view text, std::string_view key, const SongTokens& tokens,
                           SongSet set = kSetGh3) {
  const SongTokens defaults = DefaultSongTokens(set);
  std::string entries;
  for (int a = 0; a < kSongActions; ++a) {
    const auto& chips = tokens[size_t(a)];
    if (chips == defaults[size_t(a)]) continue;
    std::string inputs;
    for (const std::string& chip : chips) {
      if (!chip.empty()) inputs += (inputs.empty() ? "" : "|") + chip;
    }
    entries += (entries.empty() ? "" : ",") + std::string(kSongActionNames[a]) + "=" + inputs;
  }
  std::string out;
  ForEachPiece(text, ';', [&](std::string_view section) {
    if (section.empty() || IsSectionOf(section, key)) return;
    out += (out.empty() ? "" : ";") + std::string(section);
  });
  if (!entries.empty()) {
    out += (out.empty() ? "" : ";") + std::string(key) + ":" + entries;
  }
  return out;
}

// --- gamepad_device_guitar_layout: each controller's play style ---

// A controller's play style: its own entry ("key=gh3" or "key=guitar", the key cut at the entry's last '='), else
// every controller's (`all`, the options file's gamepad_guitar_layout).
bool Gh3StyleOf(std::string_view text, std::string_view key, bool all) {
  bool gh3 = all;
  ForEachPiece(text, ',', [&](std::string_view entry) {
    size_t equals = entry.rfind('=');
    if (equals == std::string_view::npos || !EqualsCI(Trim(entry.substr(0, equals)), key)) return;
    std::string_view value = Trim(entry.substr(equals + 1));
    if (EqualsCI(value, "gh3")) gh3 = true;
    if (EqualsCI(value, "guitar") || EqualsCI(value, "strum")) gh3 = false;
  });
  return gh3;
}

// --- The controllers ---

struct Pad {
  SDL_JoystickID id = 0;
  std::string name;
  SDL_GamepadType type = SDL_GAMEPAD_TYPE_UNKNOWN;
  SDL_JoystickType kind = SDL_JOYSTICK_TYPE_GAMEPAD;  // a guitar or a drum kit (XInput's subtype, through SDL)
};

std::vector<Pad> ConnectedPads() {
  std::vector<Pad> pads;
  int count = 0;
  SDL_JoystickID* ids = Gamepads(&count);
  for (int i = 0; i < count; ++i) {
    Pad pad;
    pad.id = ids[i];
    const char* name = SDL_GetGamepadNameForID(ids[i]);
    pad.name = name && *name ? name : "";
    pad.type = SDL_GetGamepadTypeForID(ids[i]);
    pad.kind = SDL_GetJoystickTypeForID(ids[i]);
    pads.push_back(std::move(pad));
  }
  SDL_free(ids);
  return pads;
}

enum class Family { kXbox, kPlayStation, kNintendo };

Family FamilyOf(SDL_GamepadType type) {
  switch (type) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
      return Family::kPlayStation;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
      return Family::kNintendo;
    default:
      return Family::kXbox;
  }
}

const char* TypeName(SDL_GamepadType type, const Texts& t) {
  switch (type) {
    case SDL_GAMEPAD_TYPE_XBOX360:
      return "Xbox 360";
    case SDL_GAMEPAD_TYPE_XBOXONE:
      return "Xbox One / Series";
    case SDL_GAMEPAD_TYPE_PS3:
      return "PlayStation 3";
    case SDL_GAMEPAD_TYPE_PS4:
      return "PlayStation 4";
    case SDL_GAMEPAD_TYPE_PS5:
      return "PlayStation 5";
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
      return "Nintendo Switch Pro";
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
      return "Joy-Con";
    default:
      return t.controller;
  }
}

// How a physical input is labeled on a controller of `type`: text, or an icon (PlayStation symbols, the
// D-pad's arrows).
struct Label {
  std::string text;
  Icon icon = Icon::kNone;
  ImU32 color = col::kText;
};

Label LabelOf(int input, SDL_GamepadType type) {
  Family family = FamilyOf(type);
  bool ps4 = type == SDL_GAMEPAD_TYPE_PS4;
  bool ps5 = type == SDL_GAMEPAD_TYPE_PS5;
  bool one = type == SDL_GAMEPAD_TYPE_XBOXONE;
  // The face buttons by position: South, East, West, North.
  if (input >= 0 && input <= SDL_GAMEPAD_BUTTON_NORTH) {
    if (family == Family::kPlayStation) {
      constexpr Icon kIcons[] = {Icon::kPsCross, Icon::kPsCircle, Icon::kPsSquare, Icon::kPsTriangle};
      constexpr ImU32 kColors[] = {Hex(0x7CB2E8), Hex(0xF07B6B), Hex(0xE6A4D7), Hex(0x5BC489)};
      return {"", kIcons[input], kColors[input]};
    }
    if (family == Family::kNintendo) {
      constexpr const char* kNames[] = {"B", "A", "Y", "X"};
      return {kNames[input]};
    }
    constexpr const char* kNames[] = {"A", "B", "X", "Y"};
    constexpr ImU32 kColors[] = {col::kGlyphA, col::kGlyphB, col::kGlyphX, col::kGlyphY};
    return {kNames[input], Icon::kNone, kColors[input]};
  }
  auto pick = [family](const char* xbox, const char* playstation, const char* nintendo) {
    return Label{family == Family::kPlayStation ? playstation : family == Family::kNintendo ? nintendo : xbox};
  };
  switch (input) {
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
      return pick("LB", "L1", "L");
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
      return pick("RB", "R1", "R");
    case kInputLeftTrigger:
      return pick("LT", "L2", "ZL");
    case kInputRightTrigger:
      return pick("RT", "R2", "ZR");
    case SDL_GAMEPAD_BUTTON_LEFT_STICK:
      return pick("LS", "L3", "LS");
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
      return pick("RS", "R3", "RS");
    case SDL_GAMEPAD_BUTTON_START:
      return pick(one ? "Menu" : "Start", ps4 || ps5 ? "Options" : "Start", "+");
    case SDL_GAMEPAD_BUTTON_BACK:
      return pick(one ? "View" : "Back", ps5 ? "Create" : ps4 ? "Share" : "Select", "−");
    case SDL_GAMEPAD_BUTTON_GUIDE:
      return pick("Xbox", "PS", "Home");
    case SDL_GAMEPAD_BUTTON_MISC1:
      return pick("Share", "Mic", "Capture");
    case SDL_GAMEPAD_BUTTON_TOUCHPAD:
      return {"Touchpad"};
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1:
      return {"P1"};
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1:
      return {"P3"};
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2:
      return {"P2"};
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2:
      return {"P4"};
    case SDL_GAMEPAD_BUTTON_DPAD_UP:
      return {"", Icon::kArrowUp};
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
      return {"", Icon::kArrowDown};
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
      return {"", Icon::kArrowLeft};
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
      return {"", Icon::kArrowRight};
    default:
      if (input >= kInputStickFirst && input <= kInputStickLast) {
        static const char* const kArrows[] = {"\xE2\x86\x91", "\xE2\x86\x93", "\xE2\x86\x90", "\xE2\x86\x92"};
        const int n = input - kInputStickFirst;
        const char* stick = n < 4 ? (family == Family::kPlayStation ? "L stick " : "LS ")
                                  : (family == Family::kPlayStation ? "R stick " : "RS ");
        return {std::string(stick) + kArrows[n % 4]};
      }
      if (input >= SDL_GAMEPAD_BUTTON_MISC2 && input <= SDL_GAMEPAD_BUTTON_MISC6) {
        return {"M" + std::to_string(input - SDL_GAMEPAD_BUTTON_MISC2 + 2)};
      }
      return {"—", Icon::kNone, col::kTextDim};  // no button: the control is off
  }
}

// A chip of the song's rows: an input as LabelOf names it, the D-pad's four directions as the D-pad, a stick by name.
Label SongLabelOf(std::string_view token, SDL_GamepadType type, const Texts& t) {
  if (token == "dpad") return {t.pad_buttons[12]};
  if (token == "lstick") return {t.song_left_stick};
  if (token == "rstick") return {t.song_right_stick};
  for (const InputName& n : kInputNames) {
    if (EqualsCI(token, n.name)) return LabelOf(n.input, type);
  }
  return {"—", Icon::kNone, col::kTextDim};
}

// The rows without the game's functions: the original buttons, the D-pad (not remappable) before Guide.
constexpr int kRows = 14;
constexpr int kRowControl[kRows] = {kA, kB, kX, kY, kLB, kRB, kLT, kRT, kLS, kRS, kStart, kBack, -1, kGuide};

// The control of gamepad_remap a keyboard Bind is (settings.h), or -1 for one it cannot move (the D-pad, a stick's
// direction): the rows of the game's functions (game.h, GameControlsFor).
int ControlOf(int bind) {
  switch (Bind(bind)) {
    case Bind::kA:
      return kA;
    case Bind::kB:
      return kB;
    case Bind::kX:
      return kX;
    case Bind::kY:
      return kY;
    case Bind::kLeftShoulder:
      return kLB;
    case Bind::kRightShoulder:
      return kRB;
    case Bind::kLeftTrigger:
      return kLT;
    case Bind::kRightTrigger:
      return kRT;
    case Bind::kLStickPress:
      return kLS;
    case Bind::kRStickPress:
      return kRS;
    case Bind::kStart:
      return kStart;
    case Bind::kBack:
      return kBack;
    case Bind::kDpadUp:
      return kDUp;
    case Bind::kDpadDown:
      return kDDown;
    case Bind::kDpadLeft:
      return kDLeft;
    case Bind::kDpadRight:
      return kDRight;
    default:
      return -1;
  }
}

// gamepad_remap's name for a type of controller (SDL's: "ps5", "xboxone"...).
std::string TypeKey(SDL_GamepadType type) {
  const char* name = SDL_GetGamepadStringForType(type);
  return name ? name : "standard";
}

// A device's tile in the list, and its help's kicker: a guitar's green, a drum kit's red, the others' grey.
struct DeviceLook {
  Icon icon;
  ImU32 ink;
  ImU32 tile;
};

DeviceLook LookOf(SDL_JoystickType kind, bool keyboard) {
  if (keyboard) {
    return {Icon::kKeyboard, col::kTextSoft, col::kField};
  }
  if (kind == SDL_JOYSTICK_TYPE_GUITAR) {
    return {Icon::kGuitar, col::kSuccess, col::kSuccessTint};
  }
  if (kind == SDL_JOYSTICK_TYPE_DRUM_KIT) {
    return {Icon::kDrum, col::kError, col::kErrorTint};
  }
  return {Icon::kGamepad, col::kTextSoft, col::kField};
}

}  // namespace

void MappingRow(const ImRect& row, ImU32 swatch, std::string_view label, float label_right, bool listening,
                bool focused) {
  // The mockup's ".mrow": a hairline under it; the focused one the focus's fill and outline instead.
  if (focused) {
    FocusRow(row, 12.0f);
  } else {
    if (listening) FillRect(row, Fade(col::kAccent, 0.08f), 12.0f);
    FillRect(ImRect(ImVec2(row.Min.x, row.Max.y - Snap(Px(1.0f))), row.Max), col::kHairline);
  }
  // A 12 dp swatch 16 dp in (a fret's color), the name 16 dp after its place.
  if (swatch) {
    ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(row.Min.x + Px(16.0f) + Px(6.0f), row.GetCenter().y), Px(6.0f),
                                                swatch, 24);
  }
  const Type type{focused ? Font::kSemiBold : Font::kMedium, 17};
  float x = row.Min.x + Px(16.0f) + Px(12.0f) + Px(16.0f);
  DrawLabel(type, ImVec2(x, row.Min.y), focused ? col::kText : col::kTextSoft, Ellipsize(type, label, label_right - x),
            row.GetHeight());
}

bool RowFocused(ImGuiID id) {
  ImGuiContext& g = *GImGui;
  return id != 0 && g.NavId == id && g.NavCursorVisible;
}

ImRect MappingChipRect(const ImRect& row, float width, float right_inset) {
  float right = row.Max.x - Px(right_inset);
  return ImRect(ImVec2(right - Px(width), row.GetCenter().y - Px(16.0f)), ImVec2(right, row.GetCenter().y + Px(16.0f)));
}

ItemState MappingChip(const char* id, const ImRect& rect, const ChipLook& look) {
  // The mockup's ".kc": the field's grey with its border, 8 dp corners; nothing on it dashed and dim; waiting for a
  // button or a key on the accent, pulsing.
  ItemState state = Item(id, rect, look.enabled);
  Type type{Font::kSemiBold, 15};
  ImU32 text = col::kText;
  if (look.listening) {
    // The mockup's pulse: the chip's opacity between 1 and 0.45 once a second.
    float pulse = 0.725f + 0.275f * std::cos(float(ImGui::GetTime()) * 6.2831853f);
    FillRect(rect, Fade(col::kAccent, pulse), 8.0f);
    text = Fade(col::kOnAccent, pulse);
  } else if (look.empty) {
    DashedRect(rect, state.hovered ? col::kTextDim : col::kOutline, 8.0f);
    type.font = Font::kMedium;
    text = col::kTextDim;
  } else {
    FillRect(rect, state.hovered && look.enabled ? Brighten(col::kField) : col::kField, 8.0f);
    StrokeRect(rect, state.focused ? col::kTextDim : col::kFieldBorder, 8.0f);
    if (!look.enabled) text = col::kTextMuted;
  }
  // The text and the icon after it, centered.
  float icon = look.icon != Icon::kNone ? Px(16.0f) : 0.0f;
  float gap = icon > 0.0f && !look.text.empty() ? Px(6.0f) : 0.0f;
  std::string shown = Ellipsize(type, look.text, rect.GetWidth() - Px(28.0f) - icon - gap);
  float text_width = MeasureText(type, shown).x;
  float x = rect.GetCenter().x - (text_width + gap + icon) * 0.5f;
  DrawLabel(type, ImVec2(x, rect.Min.y), text, shown, rect.GetHeight());
  if (icon > 0.0f) {
    DrawIcon(look.icon, ImVec2(x + text_width + gap, rect.GetCenter().y - Px(8.0f)), 16.0f,
             look.listening || !look.enabled ? text : look.icon_color, 2.0f);
  }
  return state;
}

bool SwitchRow(const char* id, const ImRect& row, std::string_view label, bool* value, bool enabled) {
  ItemState state = Item(id, row, enabled);
  ImVec2 pos(row.Max.x - Px(16.0f) - Px(52.0f), row.GetCenter().y - Px(15.0f));
  MappingRow(row, 0, label, pos.x - Px(16.0f), false, state.focused);
  if (state.hovered && !state.focused) FillRect(row, Fade(col::kFocus, 0.03f), 12.0f);
  if (state.pressed) *value = !*value;
  DrawToggle(pos, *value, enabled, false, state.hovered);
  return state.pressed;
}

bool ClearPressed(const ItemState& state) {
  return (state.focused && (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace) ||
                            ButtonPressed(PadButton::kX))) ||
         (state.hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right));
}
bool App::OnPadCapture(const SDL_Event& event) {
  // The whammy bar's calibration: Esc, B or a click cancels it; no other key, button or click is taken meanwhile.
  if (WhammyCalibrating()) {
    switch (event.type) {
      case SDL_EVENT_KEY_DOWN:
        if (event.key.scancode == SDL_SCANCODE_ESCAPE) whammy_cal_.step = WhammyCalibration::kOff;
        return true;
      case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) {
          whammy_cal_.step = WhammyCalibration::kOff;
          pad_release_wait_ = true;  // B, still held, must not go back a page
        }
        return true;
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
        whammy_cal_.step = WhammyCalibration::kOff;
        return true;
      case SDL_EVENT_GAMEPAD_BUTTON_UP:
      case SDL_EVENT_KEY_UP:
      case SDL_EVENT_TEXT_INPUT:
      case SDL_EVENT_MOUSE_BUTTON_UP:
        return true;
      default:
        return false;
    }
  }
  if (pad_listen_ < 0 && song_listen_ < 0) {
    return false;
  }
  switch (event.type) {
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      // Only the controller being edited.
      if (event.gbutton.which == pad_listen_id_) {
        if (song_listen_ >= 0) {
          auto n = std::find_if(std::begin(kInputNames), std::end(kInputNames),
                                [&](const InputName& i) { return i.input == event.gbutton.button; });
          if (n != std::end(kInputNames)) AssignSong(n->name);
        } else {
          AssignPad(event.gbutton.button);
        }
      }
      return true;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
      // A trigger counts when it was released as the wait began and is then pressed nearly all the way: an Xbox 360
      // Guitar Hero guitar's accelerometer is on its triggers, at half when still and at either end as the guitar
      // turns, and a trigger that rests pressed only ever leaves the end.
      int trigger = event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER    ? 0
                    : event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER ? 1
                                                                         : -1;
      if (trigger >= 0 && event.gaxis.which == pad_listen_id_ && pad_trigger_free_[size_t(trigger)] &&
          event.gaxis.value > kTriggerPressed) {
        if (song_listen_ >= 0) {
          AssignSong(trigger == 0 ? "lt" : "rt");
        } else {
          AssignPad(trigger == 0 ? kInputLeftTrigger : kInputRightTrigger);
        }
      }
      // A stick, for a control in a song or the strum (D-pad up or down): at rest as the wait began, then pushed most of
      // the way. The strum's keeps the D-pad (AssignPad).
      if (song_listen_ < 0 && (pad_listen_ == kDUp || pad_listen_ == kDDown) && event.gaxis.which == pad_listen_id_) {
        const int which = event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY ? 0
                          : event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTX || event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTY
                              ? 1
                              : -1;
        if (which >= 0 && song_stick_free_[size_t(which)] && std::abs(int(event.gaxis.value)) > kTriggerPressed) {
          const bool vertical = event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY || event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTY;
          const bool negative = event.gaxis.value < 0;  // up or left (SDL's Y points down)
          AssignPad(kInputStickFirst + which * 4 + (vertical ? (negative ? 0 : 1) : (negative ? 2 : 3)));
          return true;
        }
      }
      int stick = event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY     ? 0
                  : event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTX || event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTY ? 1
                                                                                                                : -1;
      if (song_listen_ >= 0 && song_listen_ < kSongYellowCymbal && stick >= 0 && event.gaxis.which == pad_listen_id_ &&
          song_stick_free_[size_t(stick)] && std::abs(int(event.gaxis.value)) > kTriggerPressed) {
        AssignSong(stick == 0 ? "lstick" : "rstick");
      }
      return true;
    }
    case SDL_EVENT_KEY_DOWN:
      if (event.key.scancode == SDL_SCANCODE_ESCAPE) {
        StopListening();
      }
      return true;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      StopListening();  // a click anywhere cancels
      return true;
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_MOUSE_BUTTON_UP:
      return true;
    default:
      return false;
  }
}

void App::StartPadListen(SDL_JoystickID id, int control) {
  StopListening();
  pad_listen_ = control;
  pad_listen_id_ = id;
  listen_started_ = std::chrono::steady_clock::now();
  SDL_Gamepad* gamepad = SDL_GetGamepadFromID(id);
  pad_trigger_free_ = {gamepad && SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) < kTriggerFree,
                       gamepad && SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) < kTriggerFree};
  // The sticks at rest, for the strum's (D-pad up and down) on a stick.
  auto axis = [gamepad](SDL_GamepadAxis which) { return gamepad ? std::abs(int(SDL_GetGamepadAxis(gamepad, which))) : 0; };
  song_stick_free_ = {axis(SDL_GAMEPAD_AXIS_LEFTX) < kTriggerFree * 2 && axis(SDL_GAMEPAD_AXIS_LEFTY) < kTriggerFree * 2,
                      axis(SDL_GAMEPAD_AXIS_RIGHTX) < kTriggerFree * 2 && axis(SDL_GAMEPAD_AXIS_RIGHTY) < kTriggerFree * 2};
}

void App::StartSongListen(SDL_JoystickID id, int action, int slot, int set) {
  StopListening();
  song_listen_set_ = set;
  song_listen_ = action;
  song_listen_slot_ = slot;
  pad_listen_id_ = id;
  listen_started_ = std::chrono::steady_clock::now();
  SDL_Gamepad* gamepad = SDL_GetGamepadFromID(id);
  auto axis = [gamepad](SDL_GamepadAxis which) { return gamepad ? int(SDL_GetGamepadAxis(gamepad, which)) : 0; };
  pad_trigger_free_ = {axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) < kTriggerFree, axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) < kTriggerFree};
  song_stick_free_ = {std::abs(axis(SDL_GAMEPAD_AXIS_LEFTX)) < kTriggerFree * 2 &&
                          std::abs(axis(SDL_GAMEPAD_AXIS_LEFTY)) < kTriggerFree * 2,
                      std::abs(axis(SDL_GAMEPAD_AXIS_RIGHTX)) < kTriggerFree * 2 &&
                          std::abs(axis(SDL_GAMEPAD_AXIS_RIGHTY)) < kTriggerFree * 2};
}

// The input pressed for the control being assigned. A button another control had moves over to it: the two
// swap, so every control stays on some button.
void App::AssignPad(int input) {
  std::string type = TypeKey(SDL_GetGamepadTypeForID(pad_listen_id_));
  const std::string key = PadKey(pad_listen_id_);
  const std::string& remap = settings_.o.gamepad_remap;
  Sources sources = DeviceSources(remap, settings_.o.device_remap, type, key);
  int control = pad_listen_;
  int old = PrimaryInput(sources[size_t(control)]);
  if (sources[size_t(control)] != Bit(input)) {
    for (int c = 0; c < kControls; ++c) {
      if (c != control && (sources[size_t(c)] & Bit(input))) {
        sources[size_t(c)] = (sources[size_t(c)] & ~Bit(input)) | (old >= 0 && old != input ? Bit(old) : 0);
      }
    }
    sources[size_t(control)] = Bit(input);
    // The strum on a stick keeps its D-pad direction.
    if ((control == kDUp || control == kDDown) && input >= kInputStickFirst && input <= kInputStickLast) {
      sources[size_t(control)] |= kDefaultSources[size_t(control)];
    }
    // A control back on its usual button gets all its usual inputs again (A's Elite paddle with South).
    Sources base = SourcesFor(remap, type, false);
    for (int c = 0; c < kControls; ++c) {
      if (PrimaryInput(sources[size_t(c)]) == PrimaryInput(base[size_t(c)])) {
        sources[size_t(c)] = base[size_t(c)];
      }
    }
    settings_.o.device_remap = WithDeviceLayout(settings_.o.device_remap, key, sources, SourcesFor(remap, type, true));
    Changed();
  }
  StopListening();
  pad_release_wait_ = true;
}

// The input given to the control of the song being assigned. It leaves any other chip it was on, so that one input
// never plays two controls (the D-pad's chip goes when one of its directions is taken).
std::string& App::SongBindsText(int set) {
  return set == kSetStrum ? settings_.o.strum_song_binds : set == kSetDrums ? settings_.o.drum_song_binds
                                                                            : settings_.o.song_binds;
}

void App::AssignSong(const std::string& token) {
  const std::string key = PadKey(pad_listen_id_);
  const SongSet set = SongSet(song_listen_set_);
  std::string& text = SongBindsText(set);
  SongTokens tokens = SongTokensOf(text, key, set);
  const int action = song_listen_;
  const int slot = song_listen_slot_;
  if (tokens[size_t(action)][size_t(slot)] != token) {
    const uint64_t bits = TokenBits(token);
    for (int a = 0; a < kSongActions; ++a) {
      for (int c = 0; c < 2; ++c) {
        if ((a != action || c != slot) && (TokenBits(tokens[size_t(a)][size_t(c)]) & bits)) {
          tokens[size_t(a)][size_t(c)].clear();
        }
      }
    }
    tokens[size_t(action)][size_t(slot)] = token;
    text = WithSongTokens(text, key, tokens, set);
    Changed();
  }
  StopListening();
  pad_release_wait_ = true;
}

// Texts of the game's own about Guitar Hero III's layout (launcher 3.44), which only some games' GameTexts declare: a game
// whose controller code is not Guitar Hero III's says so in its own words (Rock Band's joypad guitar, its Overdrive's
// name). Null where its game.h has none: the launcher's own (texts.cpp).
template <typename T>
const char* OwnGh3LayoutTip(const T& own) {
  if constexpr (requires { own.gh3_layout_tip; }) return own.gh3_layout_tip;
  return nullptr;
}
template <typename T>
const char* OwnGh3KeyboardTip(const T& own) {
  if constexpr (requires { own.gh3_keyboard_tip; }) return own.gh3_keyboard_tip;
  return nullptr;
}
template <typename T>
const char* OwnSongStar(const T& own) {
  if constexpr (requires { own.song_star; }) return own.song_star;
  return nullptr;
}

float App::SongRows(ImVec2 origin, float width, SDL_JoystickID id, SDL_GamepadType type) {
  const std::string key = PadKey(id);
  SongTokens tokens = SongTokensOf(settings_.o.song_binds, key);
  float y = origin.y;
  constexpr float kSlot = 128.0f;
  const char* own_star = OwnSongStar(game::GameTextsFor(language_));
  for (int a = 0; a < kGh3SongActions; ++a) {
    if (a == kSongOpen && !game::kHasOpenNote) continue;  // a game without open notes
    ImRect r(ImVec2(origin.x, y), ImVec2(origin.x + width, y + Px(kMappingRow)));
    ImRect slots[2];
    slots[1] = MappingChipRect(r, kSlot);
    slots[0] = MappingChipRect(r, kSlot, 16.0f + kSlot + 8.0f);
    // The row shows the focus when either of its chips has it.
    bool focused = false;
    for (int slot = 0; slot < 2; ++slot) {
      ImGui::PushID(1000 + a * 2 + slot);
      focused = focused || RowFocused(ImGui::GetID("##song"));
      ImGui::PopID();
    }
    const char* name = a == kSongStar && own_star ? own_star : t_.song_actions[a];
    MappingRow(r, kSongColors[a] ? Hex(kSongColors[a]) : 0, name, slots[0].Min.x - Px(16.0f),
               song_listen_ == a, focused);
    std::array<ImGuiID, 2> chips{};
    for (int slot = 0; slot < 2; ++slot) {
      const std::string& token = tokens[size_t(a)][size_t(slot)];
      const bool listening = song_listen_ == a && song_listen_slot_ == slot;
      ChipLook look;
      if (listening) {
        look.text = t_.press_button;
        look.listening = true;
      } else if (token.empty()) {
        look.text = t_.unbound;
        look.empty = true;
      } else {
        Label label = SongLabelOf(token, type, t_);
        look.text = label.text;
        look.icon = label.icon;
        look.icon_color = label.color;
      }
      ImGui::PushID(1000 + a * 2 + slot);
      ItemState state = MappingChip("##song", slots[slot], look);
      ImGui::PopID();
      chips[size_t(slot)] = ImGui::GetItemID();
      if (!mapping_first_) mapping_first_ = chips[size_t(slot)];
      if (state.pressed) {
        const bool again = listening;
        StopListening();
        if (!again) StartSongListen(id, a, slot);
      } else if (!listening && !token.empty() && !pad_release_wait_ && ClearPressed(state)) {
        // Cleared: nothing on this chip.
        tokens[size_t(a)][size_t(slot)].clear();
        settings_.o.song_binds = WithSongTokens(settings_.o.song_binds, key, tokens);
        Changed();
      }
    }
    mapping_rows_.push_back(chips);
    y += Px(kMappingRow);
  }
  return y - origin.y;
}

float App::PadRows(ImVec2 origin, float width, SDL_JoystickID id, SDL_GamepadType type, SDL_JoystickType kind,
                   bool with_part) {
  std::string type_key = TypeKey(type);
  const std::string key = PadKey(id);
  const std::string& remap = settings_.o.gamepad_remap;
  Sources sources = DeviceSources(remap, settings_.o.device_remap, type_key, key);
  // The game's functions (game.h): the instrument's, or the drums' on a drum kit and a controller playing drums
  // (game::kHasDrums, five or four lanes); a drum kit without them shows the Xbox 360 controller's buttons.
  const bool real_kit = kind == SDL_JOYSTICK_TYPE_DRUM_KIT;
  const bool drums = real_kit || PlaysDrums(key);
  const bool four = FourLanes(settings_.o.device_subtypes, key);
  // A controller playing guitar (not singing: PartRow below returns first then), on Guitar Hero III's layout while
  // its switch is on (game::kHasGh3PadLayout).
  const bool pad_guitar = kind != SDL_JOYSTICK_TYPE_GUITAR && !drums;
  const bool gh3 = game::kHasGh3PadLayout && pad_guitar && Gh3StyleOf(settings_.o.guitar_layouts, key, settings_.o.gh3_pad);
  // A real guitar's own list where the game's controllers play on another layout (game::kGuitarControlsApart).
  auto instrument = [&]() -> const std::vector<game::GameControlGroup>& {
    if constexpr (game::kGuitarControlsApart) {
      if (kind == SDL_JOYSTICK_TYPE_GUITAR) return game::GameGuitarControlsFor(language_);
    }
    return game::GameControlsFor(language_);
  };
  const std::vector<game::GameControlGroup>& functions =
      drums && game::kHasDrums ? game::GameDrumControlsFor(language_, four) : instrument();
  // On Guitar Hero III's layout the song's controls are rows of their own (SongRows), and these the menus' Xbox 360
  // controls.
  bool with_functions = !functions.empty() && (!real_kit || game::kHasDrums) && !gh3;
  struct Row {
    int control;                         // -1: one the controllers cannot move
    const game::GameControl* function;   // null: the Xbox 360 control of kRowControl[xbox_row]
    int xbox_row;
  };
  std::vector<Row> rows;
  if (with_functions) {
    for (const game::GameControlGroup& group : functions) {
      for (const game::GameControl& control : group.controls) rows.push_back({ControlOf(control.bind), &control, -1});
    }
  } else {
    for (int row = 0; row < kRows; ++row) rows.push_back({kRowControl[row], nullptr, row});
  }
  constexpr ImU32 kGlyphColors[] = {col::kGlyphA, col::kGlyphB, col::kGlyphX, col::kGlyphY};
  float y = origin.y;
  // What it plays (page_microphone.cpp): a gamepad can sing; a guitar and a drum kit play their own.
  if (with_part && kind != SDL_JOYSTICK_TYPE_GUITAR && kind != SDL_JOYSTICK_TYPE_DRUM_KIT) {
    y += PartRow(ImVec2(origin.x, y), width, key);
    // A controller that sings has no frets to assign.
    if (Sings(key)) {
      return y - origin.y;
    }
  }
  // A drum kit's lanes, a real one's too (launcher 3.19.1).
  if (game::kHasDrums && drums) {
    y += KitRow(ImVec2(origin.x, y), width, key, real_kit);
  }
  // Its play style (game::kHasGh3PadLayout): a controller as in Guitar Hero III, or an Xbox 360 guitar (a guitar
  // through an adapter that Windows sees as a controller). Each controller its own (the SDK's
  // gamepad_device_guitar_layout); an entry only where it is not every controller's (gamepad_guitar_layout).
  if (game::kHasGh3PadLayout && pad_guitar) {
    if (SelectorRow("play_style", ImVec2(origin.x, y), width, t_.play_style,
                    {t_.play_style_controller, t_.play_style_guitar}, gh3 ? 0 : 1) >= 0) {
      const bool now_gh3 = !gh3;
      settings_.o.guitar_layouts = WithWhammyEntry(settings_.o.guitar_layouts, key,
                                                   now_gh3 == settings_.o.gh3_pad ? "" : now_gh3 ? "gh3" : "strum");
      Changed();
    }
    y += Px(kMappingRow);
  }
  // Its frets strum as they are pressed (game.h's kKeyboardTapTarget, the SDK's gamepad_tap_target): one switch for
  // every controller playing guitar, as the keyboard's on its page; on Guitar Hero III's layout there is no strum.
  const game::GameTexts& own = game::GameTextsFor(language_);
  if (*game::kKeyboardTapTarget && own.keyboard_tap_title && pad_guitar && !gh3) {
    ImRect r(ImVec2(origin.x, y), ImVec2(origin.x + width, y + Px(kMappingRow)));
    if (SwitchRow("##gamepad_tap", r, own.keyboard_tap_title, &settings_.o.gamepad_tap)) {
      Changed();
    }
    if (!mapping_first_) mapping_first_ = ImGui::GetItemID();
    mapping_rows_.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    y += Px(kMappingRow);
  }
  // The whammy bar and the tilt: a guitar's, or those of a controller playing guitar (a drum kit has neither). On
  // Guitar Hero III's layout the bar is a song's control (SongRows) and there is no tilt (a calibration would make the
  // SDK take the controller for a guitar).
  if (game::kHasWhammy && !drums && !gh3) {
    y += AxisRow(ImVec2(origin.x, y), width, id, kind, false);
    y += AxisRow(ImVec2(origin.x, y), width, id, kind, true);
  }
  // Guitar Hero III's layout: a song's buttons, then the menus' (a group's title as the keyboard's page has them).
  constexpr Type kGroup{Font::kSemiBold, 14};
  auto group = [&](const char* title) {
    y += Px(16.0f);
    DrawLabel(kGroup, ImVec2(origin.x + Px(16.0f), y), col::kTextMuted, title);
    y += LineHeight(kGroup) + Px(6.0f);
  };
  if (gh3) {
    group(t_.song_section);
    y += SongRows(ImVec2(origin.x, y), width, id, type);
    group(t_.nav_section);
  }
  for (int i = 0; i < int(rows.size()); ++i) {
    const Row& row = rows[size_t(i)];
    ImRect r(ImVec2(origin.x, y), ImVec2(origin.x + width, y + Px(kMappingRow)));
    ImRect chip = MappingChipRect(r);
    bool listening = row.control >= 0 && pad_listen_ == row.control;
    // A fret's color, or A, B, X and Y's; none for the rest.
    ImU32 swatch = row.function ? (*row.function->chip ? 0 : Hex(row.function->chip_color))
                                : row.xbox_row < 4 ? kGlyphColors[row.xbox_row] : 0;
    ImGui::PushID(i);
    bool focused = RowFocused(ImGui::GetID("##chip"));
    ImGui::PopID();
    MappingRow(r, swatch, row.function ? row.function->name : t_.pad_buttons[row.xbox_row], chip.Min.x - Px(16.0f),
               listening, focused);
    ChipLook look;
    int input = row.control >= 0 ? PrimaryInput(sources[size_t(row.control)]) : -1;
    if (listening) {
      look.text = t_.press_button;
      look.listening = true;
    } else if (row.control < 0) {
      // The D-pad and the sticks stay: their name on the controller.
      look.text = row.function ? (row.function->on_pad ? row.function->on_pad : row.function->name)
                               : t_.pad_buttons[12];
      look.enabled = false;
    } else if (input < 0) {
      look.text = t_.unbound;
      look.empty = true;
    } else {
      Label label = LabelOf(input, type);
      look.text = label.text;
      look.icon = label.icon;
      look.icon_color = label.color;
    }
    ImGui::PushID(i);
    ItemState state = MappingChip("##chip", chip, look);
    ImGui::PopID();
    if (look.enabled) {
      if (!mapping_first_) mapping_first_ = ImGui::GetItemID();
      mapping_rows_.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    }
    if (state.pressed) {
      StopListening();
      if (!listening) StartPadListen(id, row.control);
    } else if (row.control >= 0 && !listening && input >= 0 && !pad_release_wait_ && ClearPressed(state)) {
      // Cleared: no button presses it.
      sources[size_t(row.control)] = 0;
      settings_.o.device_remap =
          WithDeviceLayout(settings_.o.device_remap, key, sources, SourcesFor(remap, type_key, true));
      Changed();
    }
    y += Px(kMappingRow);
  }
  return y - origin.y;
}

App::AxisState App::UpdateAxis(SDL_JoystickID id, SDL_JoystickType kind, bool tilt) {
  using Clock = std::chrono::steady_clock;
  using namespace std::chrono_literals;
  const Clock::time_point now = Clock::now();
  const std::string key = PadKey(id);
  std::string& assignments = tilt ? settings_.o.tilt_calibration : settings_.o.whammy_calibration;
  const char* what = tilt ? "tilt" : "whammy bar";
  SDL_Gamepad* gamepad = SDL_GetGamepadFromID(id);
  std::array<int, WhammyCalibration::kSources> axes{};
  static_assert(std::size(kAxisNames) == WhammyCalibration::kSources, "a name for each source");
  for (int a = 0; a < kAccelSource; ++a) {
    axes[size_t(a)] = gamepad ? SDL_GetGamepadAxis(gamepad, SDL_GamepadAxis(a)) : 0;
  }
  // A tilt may be on the accelerometer: a PS3 guitar's protocol has it nowhere else.
  if (tilt && gamepad && SDL_GamepadHasSensor(gamepad, SDL_SENSOR_ACCEL)) {
    SDL_SetGamepadSensorEnabled(gamepad, SDL_SENSOR_ACCEL, true);
    float accel[3] = {};
    if (SDL_GetGamepadSensorData(gamepad, SDL_SENSOR_ACCEL, accel, 3)) {
      for (int a = 0; a < 3; ++a) axes[size_t(kAccelSource + a)] = int(std::lround(accel[a] * 1000.0f));
    }
  }
  // An Xbox One guitar's tilt is its GameInput report's byte (SDL gives it only as the right shoulder, and its pickup
  // selector as the right stick's Y).
  const bool xbox_one_guitar = tilt && IsXboxOneGuitar(id);
  if (xbox_one_guitar) {
    axes[size_t(kGipTiltSource)] = std::max(0, XboxOneGuitarTilt(id));
  }
  // A PS4 or PS5 Rock Band guitar's tilt is the accelerometer's X (its pickup selector is the right stick's Y).
  const bool ps_guitar = tilt && IsPlayStationRockBandGuitar(id);

  // The assignment: pushed all the way or tilted and held, then let go. Where each source has stayed, and since when.
  WhammyCalibration& cal = whammy_cal_;
  const bool mine = cal.id == id && cal.tilt == tilt && cal.step != WhammyCalibration::kOff;
  if (mine && WhammyCalibrating()) {
    if (!gamepad) {
      cal.step = WhammyCalibration::kFailed;
      cal.since = now;
      Log("the %s's assignment: the controller is not open", what);
    }
    // A bar goes through its axis; a tilt covers part of one.
    const double reach = tilt ? 0.15 : 0.4;
    for (size_t a = 0; a < axes.size() && gamepad; ++a) {
      // An accelerometer's noise grows with its scale (a PS3 guitar's reads in steps of over 20 m/s2 through SDL).
      const int still = a == size_t(kGipTiltSource) ? 4
                        : a < size_t(kAccelSource)  ? 1024
                                                    : std::max(600, std::abs(axes[a] - cal.start[a]) / 10);
      if (std::abs(axes[a] - cal.still[a]) > still) {
        cal.still[a] = axes[a];
        cal.still_since[a] = now;
      }
    }
    if (cal.step == WhammyCalibration::kHold) {
      // All the way: a source far enough from where it began, still for 0.8 s. The axis the game reads first, then the
      // others, then the accelerometer: a guitar's other axes may move with it.
      const size_t usual = xbox_one_guitar ? size_t(kGipTiltSource)
                           : ps_guitar     ? size_t(kAccelSource)
                           : tilt          ? SDL_GAMEPAD_AXIS_RIGHTY
                                           : SDL_GAMEPAD_AXIS_RIGHTX;
      double best = 0.0;
      for (size_t a = 0; a < axes.size(); ++a) {
        double moved = std::abs(cal.still[a] - cal.start[a]) / AxisSpan(int(a));
        double rank = std::min(moved, 1.0) + (a == usual ? 2.0 : a < size_t(kAccelSource) ? 1.0 : 0.0);
        if (moved >= reach && now - cal.still_since[a] >= 800ms && rank > best) {
          best = rank;
          cal.axis = int(a);
        }
      }
      if (cal.axis >= 0) {
        cal.full = cal.still[size_t(cal.axis)];
        cal.step = WhammyCalibration::kRelease;
        cal.since = now;
      }
    } else if (cal.step == WhammyCalibration::kRelease) {
      // Let go: the source far enough from all the way, still for 0.6 s, is at rest.
      size_t a = size_t(cal.axis);
      if (std::abs(cal.still[a] - cal.full) / AxisSpan(cal.axis) >= reach && now - cal.still_since[a] >= 600ms) {
        const std::string value =
            std::string(kAxisNames[a]) + ":" + std::to_string(cal.still[a]) + ":" + std::to_string(cal.full);
        assignments = WithWhammyEntry(assignments, key, value);
        Log("the %s's assignment for %s: %s", what, key.c_str(), value.c_str());
        Changed();
        cal.step = WhammyCalibration::kDone;
        cal.since = now;
      }
    }
    if (WhammyCalibrating() && now - cal.since >= 10s) {
      std::string moved;
      for (size_t a = 0; a < axes.size(); ++a) {
        moved += " " + std::to_string(cal.start[a]) + ">" + std::to_string(axes[a]);
      }
      Log("the %s's assignment for %s found no movement:%s", what, key.c_str(), moved.c_str());
      cal.step = WhammyCalibration::kFailed;
      cal.since = now;
    }
  } else if (mine && now - cal.since >= 2500ms) {
    cal.step = WhammyCalibration::kOff;
  }

  // How far the game reads it: assigned, or as the SDK does by itself. A guitar's right stick's X from -32768 (0 until
  // it first moves: at rest), a controller's folded at its middle unless it rests at -32768 for a second (a guitar that
  // reports itself as a gamepad); a tilt is the right stick's Y upward.
  WhammyEntry entry = WhammyEntryOf(assignments, key);
  const bool assigned = entry.axis >= 0;
  const bool off = entry.off;  // its axis -1: no fallback below
  if (!assigned && !off && !tilt && IsPs3Guitar(id)) {
    entry = {SDL_GAMEPAD_AXIS_RIGHTX, kPs3GuitarWhammyRest, kPs3GuitarWhammyFull};
  }
  if (!assigned && !off && xbox_one_guitar) {
    entry = {kGipTiltSource, kXboxOneGuitarTiltRest, kXboxOneGuitarTiltFull};
  }
  if (!assigned && !off && ps_guitar) {
    entry = {kAccelSource, kPsGuitarTiltRest, kPsGuitarTiltFull};
  }
  double position = 0.0;
  if (off) {
    // Unbound: stays at rest.
  } else if (entry.axis >= 0) {
    position = double(axes[size_t(entry.axis)] - entry.rest) / double(entry.full - entry.rest);
    position = std::clamp(tilt ? position / kTiltReachedAt : position, 0.0, 1.0);
  } else if (tilt && IsPs3RockBandGuitar(id)) {
    position = SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? 1.0 : 0.0;
  } else if (tilt) {
    position = std::clamp(-axes[SDL_GAMEPAD_AXIS_RIGHTY] / 32767.0, 0.0, 1.0);
  } else {
    int x = axes[SDL_GAMEPAD_AXIS_RIGHTX];
    RightXRest& rest = right_x_rest_[id];
    rest.moved = rest.moved || x != 0;
    if (rest.kind == 0) {
      if (rest.since == Clock::time_point{} || std::abs(x - rest.still) > 1024) {
        rest.still = x;
        rest.since = now;
      } else if (now - rest.since >= 1s) {
        rest.kind = rest.still <= -32768 + 3277 ? 2 : std::abs(rest.still) <= 3277 ? 1 : 0;
      }
    }
    if (kind == SDL_JOYSTICK_TYPE_GUITAR || rest.kind == 2) {
      position = rest.moved ? (x + 32768) / 65535.0 : 0.0;
    } else {
      position = std::max(0, std::abs(x) - 3277) / double(32767 - 3277);
    }
  }
  AxisState state;
  state.position = float(position);
  state.assigned = assigned;
  state.off = off;
  state.axis = entry.axis;
  if (entry.axis >= 0) state.axis_label = AxisLabel(entry.axis);
  state.calibrating = mine && WhammyCalibrating();
  state.holding = state.calibrating && cal.step == WhammyCalibration::kHold;
  state.failed = mine && cal.step == WhammyCalibration::kFailed;
  state.done = mine && cal.step == WhammyCalibration::kDone;
  if (state.calibrating) {
    state.seconds_left = std::max(0.0f, 10.0f - std::chrono::duration<float>(now - cal.since).count());
  }
  state.axes = axes;
  return state;
}

void App::StartCalibration(SDL_JoystickID id, bool tilt, const AxisState& state) {
  const auto now = std::chrono::steady_clock::now();
  StopListening();
  WhammyCalibration& cal = whammy_cal_;
  cal = WhammyCalibration{};
  cal.step = WhammyCalibration::kHold;
  cal.id = id;
  cal.tilt = tilt;
  cal.since = now;
  cal.start = state.axes;
  cal.still = state.axes;
  cal.still_since.fill(now);
}

void App::ClearCalibration(SDL_JoystickID id, bool tilt) {
  std::string& assignments = tilt ? settings_.o.tilt_calibration : settings_.o.whammy_calibration;
  assignments = WithWhammyEntry(assignments, PadKey(id), "");
  Changed();
}

float App::AxisRow(ImVec2 origin, float width, SDL_JoystickID id, SDL_JoystickType kind, bool tilt) {
  const AxisState axis = UpdateAxis(id, kind, tilt);
  const WhammyCalibration& cal = whammy_cal_;
  const bool mine = cal.id == id && cal.tilt == tilt && cal.step != WhammyCalibration::kOff;
  const bool assigned = axis.assigned;
  const double position = axis.position;
  // The row: what it is (or the step), its position (the mockup's ".mt", live: the accent), the assignment's chip.
  ImRect r(origin, ImVec2(origin.x + width, origin.y + Px(kMappingRow)));
  ImRect chip = MappingChipRect(r);
  ImRect meter(ImVec2(chip.Min.x - Px(18.0f) - Px(120.0f), r.GetCenter().y - Px(3.0f)),
               ImVec2(chip.Min.x - Px(18.0f), r.GetCenter().y + Px(3.0f)));
  const bool active = mine && WhammyCalibrating();
  const char* step_hold = tilt ? t_.tilt_step_hold : t_.whammy_step_hold;
  const char* step_release = tilt ? t_.tilt_step_release : t_.whammy_step_release;
  std::string label = active ? (cal.step == WhammyCalibration::kHold ? step_hold : step_release)
                      : mine && cal.step == WhammyCalibration::kFailed
                          ? t_.whammy_failed
                          : std::string(tilt ? t_.tilt_name : t_.whammy_bar) + " \xC2\xB7 " +
                                (assigned ? std::string(t_.whammy_calibrated) + " (" + axis.axis_label + ")"
                                          : std::string(t_.whammy_automatic));
  ImGui::PushID(tilt ? "tilt" : "whammy");
  MappingRow(r, 0, label, meter.Min.x - Px(16.0f), active, RowFocused(ImGui::GetID("##chip")));
  Progress(meter, float(position), col::kChip, col::kAccent);
  ChipLook look;
  look.text = active ? "..." : assigned ? t_.whammy_calibrate_again : t_.whammy_calibrate;
  look.listening = active;
  ItemState state = MappingChip("##chip", chip, look);
  ImGui::PopID();
  if (!mapping_first_) mapping_first_ = ImGui::GetItemID();
  mapping_rows_.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
  // Asked from the table's Whammy or Tilt button (ControlsPage): as pressed here.
  const bool asked = pending_calibration_id_ == id && pending_calibration_tilt_ == tilt;
  if (asked) pending_calibration_id_ = 0;
  if ((state.pressed || asked) && !active) {
    StartCalibration(id, tilt, axis);
  } else if (!active && assigned && ClearPressed(state)) {
    // Cleared: the SDK's own judgment again.
    ClearCalibration(id, tilt);
  }
  return Px(kMappingRow);
}

namespace {

// The Controls tab's table (option C of the 2026-12-13 mockups), dp: the columns right of the controller's name.
constexpr float kTablePad = 18.0f;
constexpr float kColumnGap = 16.0f;
constexpr float kPlayerChip = 42.0f;
constexpr float kPlayerGap = 4.0f;
constexpr float kPlayerColumn = 4 * kPlayerChip + 3 * kPlayerGap;
constexpr float kInstrumentColumn = 246.0f;
constexpr float kStrumColumn = 84.0f;
constexpr float kEditColumn = 96.0f;
constexpr float kAxisColumn = 196.0f;
constexpr float kTableHeader = 40.0f;
constexpr float kTableRow = 64.0f;

// Player n's (1-4) row of `what` (rb4_player<n>_instrument, rb4_player<n>_auto_strum), or -1.
int PlayerChoice(int player, const char* what) {
  for (size_t i = 0; i < game::kChoices.size(); ++i) {
    const std::string_view cvar = game::kChoices[i].cvar;
    const std::string wanted = "_player" + std::to_string(player) + "_" + what;
    if (cvar.size() > wanted.size() && cvar.ends_with(wanted)) return int(i);
  }
  return -1;
}

int ValueIndex(int choice, std::string_view value) {
  if (choice < 0) return -1;
  const auto& values = game::kChoices[size_t(choice)].values;
  for (size_t j = 0; j < values.size(); ++j) {
    if (value == values[j]) return int(j);
  }
  return -1;
}

// Each controller's player (1-4, 0 none), by its key: the one given to it here (player<N>_controller), else the first
// player no controller was given and none connected before it has, as RB4.exe's pad library hands them out.
std::vector<int> PlayersOf(const std::vector<std::string>& keys, const std::array<std::string, 4>& given) {
  std::vector<int> player_of(keys.size(), 0);
  std::array<bool, 4> taken{};
  for (size_t i = 0; i < keys.size(); ++i) {
    for (int n = 0; n < 4; ++n) {
      if (!taken[size_t(n)] && !keys[i].empty() && given[size_t(n)] == keys[i]) {
        player_of[i] = n + 1;
        taken[size_t(n)] = true;
        break;
      }
    }
  }
  // The only controller there is, given to no one: player 1's, whose own is not connected.
  if (keys.size() == 1 && !player_of[0]) player_of[0] = 1;
  for (size_t i = 0; i < keys.size(); ++i) {
    if (player_of[i]) continue;
    for (int n = 0; n < 4; ++n) {
      if (!taken[size_t(n)] && given[size_t(n)].empty()) {
        player_of[i] = n + 1;
        taken[size_t(n)] = true;
        break;
      }
    }
  }
  return player_of;
}

}  // namespace

void App::ControlsPage(const ImRect& rect) {
  Options& o = settings_.o;
  ImGuiContext& g = *GImGui;
  // A controller's button not pressed in time: the assignment ends unchanged (GXNova's design: 6 s).
  if ((pad_listen_ >= 0 || song_listen_ >= 0) && std::chrono::steady_clock::now() - listen_started_ > kListenTimeout) {
    StopListening();
  }
  std::vector<Pad> pads = ConnectedPads();
  const game::GameTexts& own = game::GameTextsFor(language_);
  auto name_of = [&](const Pad& p) { return p.name.empty() ? std::string(TypeName(p.type, t_)) : p.name; };
  auto kind_of = [&](SDL_JoystickType kind) {
    return kind == SDL_JOYSTICK_TYPE_GUITAR     ? t_.help_guitar_kicker
           : kind == SDL_JOYSTICK_TYPE_DRUM_KIT ? t_.help_drums_kicker
                                                : t_.help_pad_kicker;
  };
  mapping_first_ = 0;
  mapping_rows_.clear();

  // Each controller's player: the one given to it here (player<N>_controller, its PadKey), else the first player no
  // controller was given and none connected before it has, as RB4Native.exe's pad library hands them out.
  std::vector<std::string> pad_keys;
  for (const Pad& p : pads) pad_keys.push_back(PadKey(p.id));
  const std::vector<int> player_of = PlayersOf(pad_keys, o.player_controllers);
  auto instrument_of = [&](int player) {
    const int c = PlayerChoice(player, "instrument");
    return c < 0 ? -1 : o.choices[size_t(c)];
  };
  const int guitar_value = ValueIndex(PlayerChoice(1, "instrument"), "guitar");
  const int vocals_value = ValueIndex(PlayerChoice(1, "instrument"), "controller");
  auto value_label = [&](int choice, int value) -> std::string {
    if (choice < 0 || value < 0) return std::string();
    const auto& labels = own.choice_values[size_t(choice)];
    if (size_t(value) < labels.size() && labels[size_t(value)]) return labels[size_t(value)];
    return game::kChoices[size_t(choice)].values[size_t(value)];
  };

  // The microphone is for a player who sings (Vocals): a controller's, or the keyboard's (player 1).
  bool someone_sings = false;
  for (size_t i = 0; i < pads.size(); ++i) {
    someone_sings |= player_of[i] > 0 && instrument_of(player_of[i]) == vocals_value;
  }
  someone_sings |= o.mnk && instrument_of(1) == vocals_value;

  const float page_left = rect.Min.x;
  const float page_top = rect.Min.y;

  // --- The title, and the launcher's button glyphs at its right ---
  {
    constexpr Type kTitle{Font::kDisplaySemiBold, 44, 0.015f};
    DrawLabel(kTitle, ImVec2(page_left + Px(56.0f), page_top + Px(12.0f)), col::kText, Title(t_.nav_controls),
              Px(44.0f * 1.1f));
    // The launcher's button glyphs: always automatic (the connected controller's), no longer a choice.
    for (size_t i = 0; i < game::kChoices.size(); ++i) {
      if (!std::string_view(game::kChoices[i].cvar).ends_with("_launcher_glyphs")) continue;
      const auto& values = game::kChoices[i].values;
      const int automatic = int(std::find(values.begin(), values.end(), std::string_view("auto")) - values.begin());
      if (automatic < int(values.size()) && o.choices[i] != automatic) {
        o.choices[i] = automatic;
        Changed();
      }
    }
  }

  // --- The table, the keyboard and the microphone, scrolling together ---
  ImRect list(ImVec2(page_left + Px(40.0f), page_top + Px(88.0f)), ImVec2(rect.Max.x - Px(24.0f), rect.Max.y - Px(20.0f)));
  BeginScroll("##controls", list);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->ChannelsSplit(2);  // 0: the cards, drawn once their heights are known; 1: what is on them
  dl->ChannelsSetCurrent(1);
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float width = rect.Max.x - Px(40.0f) - (page_left + Px(40.0f));
  const float left = origin.x + Px(kTablePad);
  const float right = origin.x + width - Px(kTablePad);
  const float axis_x = right - Px(kAxisColumn);
  const float edit_x = axis_x - Px(kColumnGap) - Px(kEditColumn);
  const float strum_x = edit_x - Px(kColumnGap) - Px(kStrumColumn);
  const float instrument_x = strum_x - Px(kColumnGap) - Px(kInstrumentColumn);
  const float player_x = instrument_x - Px(kColumnGap) - Px(kPlayerColumn);
  const float name_right = player_x - Px(kColumnGap);
  ImGuiID first_item = 0;
  auto remember_first = [&]() {
    if (!first_item) first_item = ImGui::GetItemID();
  };

  float y = origin.y;
  {
    constexpr Type kHead{Font::kSemiBold, 13};
    const float head_y = y;
    auto head = [&](float x, const char* text) {
      DrawLabel(kHead, ImVec2(x, head_y), col::kLabel, Upper(text), Px(kTableHeader));
    };
    head(left, t_.controls_col_controller);
    head(player_x, t_.controls_col_player);
    head(instrument_x, t_.controls_col_instrument);
    head(strum_x, t_.controls_col_auto_strum);
    head(edit_x, t_.controls_col_buttons);
    head(axis_x, t_.controls_col_whammy_tilt);
    y += Px(kTableHeader);
    FillRect(ImRect(ImVec2(origin.x, y), ImVec2(origin.x + width, y + Snap(Px(1.0f)))), col::kHairline);
  }

  constexpr Type kName{Font::kSemiBold, 16};
  constexpr Type kStatus{Font::kRegular, 14};
  constexpr Type kSmall{Font::kSemiBold, 14};
  const ButtonSpec small{ButtonKind::kGhost, kSmall, 34, 12, 8};
  if (pads.empty()) {
    ImRect place(ImVec2(left, y + Px(10.0f)), ImVec2(right, y + Px(kTableRow) - Px(10.0f)));
    DashedRect(place, col::kOutline, 10.0f);
    DrawLabel(kStatus, ImVec2(place.Min.x + Px(16.0f), place.Min.y), col::kTextDim, t_.no_controller_title,
              place.GetHeight());
    y += Px(kTableRow);
  }
  for (size_t i = 0; i < pads.size(); ++i) {
    const Pad& p = pads[i];
    const int player = player_of[i];
    const bool open = controls_open_pad_ == p.id;
    const float row_top = y;
    const float cy = y + Px(kTableRow) * 0.5f;
    ImGui::PushID(int(p.id));

    // The controller: its icon, its name, its kind.
    DeviceLook look = LookOf(p.kind, false);
    DrawIcon(look.icon, ImVec2(left, cy - Px(11.0f)), 22.0f, col::kTextMuted, 1.75f);
    const float text_x = left + Px(34.0f);
    std::string status = kind_of(p.kind);
    const char* type_name = TypeName(p.type, t_);
    if (type_name != t_.controller) status += std::string(" \xC2\xB7 ") + type_name;
    if (!player) status += std::string(" \xC2\xB7 ") + t_.controls_no_player;
    const float block = LineHeight(kName) + Px(1.0f) + LineHeight(kStatus);
    DrawLabel(kName, ImVec2(text_x, cy - block * 0.5f), col::kText, Ellipsize(kName, name_of(p), name_right - text_x));
    DrawLabel(kStatus, ImVec2(text_x, cy - block * 0.5f + LineHeight(kName) + Px(1.0f)), col::kTextMuted,
              Ellipsize(kStatus, status, name_right - text_x));

    // Its player, 1 to 4: given to this controller here; a controller given that player before loses it.
    for (int n = 1; n <= 4; ++n) {
      ImRect chip(ImVec2(player_x + float(n - 1) * Px(kPlayerChip + kPlayerGap), cy - Px(17.0f)),
                  ImVec2(player_x + float(n - 1) * Px(kPlayerChip + kPlayerGap) + Px(kPlayerChip), cy + Px(17.0f)));
      ImGui::PushID(n);
      ItemState state = Item("##player", chip);
      ImGui::PopID();
      remember_first();
      const bool on = n == player;
      if (on) {
        FillRect(chip, state.hovered ? Brighten(col::kAccent) : col::kAccent, 8.0f);
      } else {
        FillRect(chip, state.hovered ? Brighten(col::kField) : col::kField, 8.0f);
        StrokeRect(chip, col::kFieldBorder, 8.0f);
      }
      const std::string label = "P" + std::to_string(n);
      const float w = MeasureText(kSmall, label).x;
      DrawLabel(kSmall, ImVec2(chip.GetCenter().x - w * 0.5f, chip.Min.y), on ? col::kOnAccent : col::kTextSoft, label,
                chip.GetHeight());
      if (state.focused) FocusRing(chip, 8.0f);
      if (state.pressed) {
        const std::string& key = PadKey(p.id);
        for (std::string& given : o.player_controllers) {
          if (given == key) given.clear();
        }
        o.player_controllers[size_t(n - 1)] = key;
        Changed();
      }
    }

    // Its player's instrument (rb4_player<N>_instrument): Vocals, Guitar or Drums.
    const int instrument_choice = player ? PlayerChoice(player, "instrument") : -1;
    const int instrument = instrument_choice >= 0 ? o.choices[size_t(instrument_choice)] : -1;
    if (instrument_choice >= 0) {
      ImRect track(ImVec2(instrument_x, cy - Px(18.0f)), ImVec2(instrument_x + Px(kInstrumentColumn), cy + Px(18.0f)));
      FillRect(track, col::kField, 9.0f);
      const int count = int(game::kChoices[size_t(instrument_choice)].values.size());
      const float seg = (track.GetWidth() - Px(6.0f)) / float(count);
      for (int j = 0; j < count; ++j) {
        ImRect r(ImVec2(track.Min.x + Px(3.0f) + seg * float(j), track.Min.y + Px(3.0f)),
                 ImVec2(track.Min.x + Px(3.0f) + seg * float(j + 1), track.Max.y - Px(3.0f)));
        ImGui::PushID(100 + j);
        ItemState state = Item("##instrument", r);
        ImGui::PopID();
        const bool on = j == instrument;
        if (on) {
          FillRect(r, col::kAccent, 7.0f);
        } else if (state.hovered) {
          FillRect(r, Fade(col::kFocus, 0.06f), 7.0f);
        }
        const std::string label = value_label(instrument_choice, j);
        const std::string shown = Ellipsize(kSmall, label, r.GetWidth() - Px(8.0f));
        const float w = MeasureText(kSmall, shown).x;
        DrawLabel(kSmall, ImVec2(r.GetCenter().x - w * 0.5f, r.Min.y), on ? col::kOnAccent : col::kTextSoft, shown,
                  r.GetHeight());
        if (state.focused) FocusRing(r, 7.0f);
        if (state.pressed && !on) {
          o.choices[size_t(instrument_choice)] = j;
          Changed();
        }
      }
    }
    const bool guitar = instrument >= 0 && instrument == guitar_value;

    // Auto strum (rb4_player<N>_auto_strum): a guitar's only, greyed out and off otherwise.
    const int strum_choice = player ? PlayerChoice(player, "auto_strum") : -1;
    if (strum_choice >= 0) {
      const int on_value = std::max(0, ValueIndex(strum_choice, "on"));
      bool value = guitar && o.choices[size_t(strum_choice)] == on_value;
      if (Toggle("##strum", ImVec2(strum_x, cy - Px(15.0f)), &value, guitar)) {
        o.choices[size_t(strum_choice)] = value ? on_value : std::max(0, ValueIndex(strum_choice, "off"));
        Changed();
      }
    }

    // Its buttons: the layout opens under the row (one controller's at a time).
    if (Button("##edit", ImVec2(edit_x, cy - Px(17.0f)), small, open ? t_.close : t_.edit, true, Px(kEditColumn))) {
      StopListening();
      controls_open_pad_ = open ? 0 : p.id;
    }

    // Its whammy bar and tilt: assigned in the open layout (AxisRow), which they open.
    const float axis_w = (Px(kAxisColumn) - Px(8.0f)) * 0.5f;
    for (int t = 0; t < 2; ++t) {
      const bool tilt = t == 1;
      const bool busy = WhammyCalibrating() && whammy_cal_.id == p.id && whammy_cal_.tilt == tilt;
      ImGui::PushID(200 + t);
      if (Button("##axis", ImVec2(axis_x + float(t) * (axis_w + Px(8.0f)), cy - Px(17.0f)),
                 busy ? ButtonSpec{ButtonKind::kPrimary, kSmall, 34, 12, 8} : small,
                 tilt ? t_.controls_tilt : t_.controls_whammy, guitar && game::kHasWhammy, axis_w)) {
        StopListening();
        controls_open_pad_ = p.id;
        pending_calibration_id_ = p.id;
        pending_calibration_tilt_ = tilt;
      }
      ImGui::PopID();
    }
    y += Px(kTableRow);

    // The open layout: the controller's rows (page_controls.cpp's PadRows: its buttons, whammy bar and tilt), and Reset.
    if (controls_open_pad_ == p.id) {
      if (p.type != pad_type_) {
        if (pad_listen_ >= 0 || song_listen_ >= 0) StopListening();
        pad_type_ = p.type;
      }
      const float panel_top = y;
      y += Px(4.0f);
      y += PadRows(ImVec2(left, y), right - left, p.id, p.type, p.kind, false);
      y += Px(12.0f);
      if (Button("##reset", ImVec2(left, y), small, t_.hint_reset)) {
        StopListening();
        o.whammy_calibration = WithWhammyEntry(o.whammy_calibration, PadKey(p.id), "");
        o.tilt_calibration = WithWhammyEntry(o.tilt_calibration, PadKey(p.id), "");
        const std::string type_key = TypeKey(p.type);
        o.device_remap = WithDeviceLayout(o.device_remap, PadKey(p.id), SourcesFor(o.gamepad_remap, type_key, false),
                                          SourcesFor(o.gamepad_remap, type_key, true));
        Changed();
      }
      y += Px(34.0f) + Px(14.0f);
      dl->ChannelsSetCurrent(0);
      FillRect(ImRect(ImVec2(origin.x, row_top), ImVec2(origin.x + width, y)), col::kCardRaised);
      (void)panel_top;
      dl->ChannelsSetCurrent(1);
    }
    if (i + 1 < pads.size()) {
      FillRect(ImRect(ImVec2(origin.x, y - Snap(Px(1.0f))), ImVec2(origin.x + width, y)), col::kHairline);
    }
    ImGui::PopID();
  }
  y += Px(4.0f);
  dl->ChannelsSetCurrent(0);
  FillRect(ImRect(origin, ImVec2(origin.x + width, y)), col::kCard, 14.0f);
  dl->ChannelsSetCurrent(1);

  // --- The keyboard and the microphone, side by side ---
  y += Px(16.0f);
  const float card_w = (width - Px(14.0f)) * 0.5f;
  constexpr Type kCardTitle{Font::kDisplayMedium, 22};
  float bottom = y;
  {
    // The keyboard (player 1): on or off by its switch beside its name; its keys under it while Edit keys is open.
    const float cx = origin.x;
    const float top = y;
    const float title_y = top + Px(16.0f);
    DrawLabel(kCardTitle, ImVec2(cx + Px(kTablePad), title_y), col::kText, t_.device_keyboard);
    const float title_center = title_y + LineHeight(kCardTitle) * 0.5f;
    const float switch_x = cx + Px(kTablePad) + MeasureText(kCardTitle, t_.device_keyboard).x + Px(14.0f);
    if (Toggle("##keyboard", ImVec2(switch_x, title_center - Px(15.0f)), &o.mnk)) {
      StopListening();
      Changed();
    }
    remember_first();
    const char* label = controls_keys_open_ && o.mnk ? t_.close : t_.controls_edit_keys;
    const float button_w = ButtonWidth(small, label);
    if (Button("##keys", ImVec2(cx + card_w - Px(kTablePad) - button_w, title_center - Px(17.0f)), small, label, o.mnk)) {
      StopListening();
      controls_keys_open_ = !controls_keys_open_;
    }
    std::string note;
    if (o.mnk) {
      char text[160];
      std::snprintf(text, sizeof(text), t_.controls_keyboard_plays, value_label(PlayerChoice(1, "instrument"), instrument_of(1)).c_str());
      note = text;
    } else {
      note = t_.keyboard_status_off;
    }
    float ky = top + Px(60.0f);
    DrawLabel(kStatus, ImVec2(cx + Px(kTablePad), ky), col::kTextMuted, Ellipsize(kStatus, note, card_w - Px(2 * kTablePad)));
    ky += LineHeight(kStatus) + Px(14.0f);
    if (controls_keys_open_ && o.mnk) {
      key_rows_without_switch_ = true;
      ky += KeyRows(ImVec2(cx + Px(8.0f), ky), card_w - Px(16.0f));
      key_rows_without_switch_ = false;
      ky += Px(12.0f);
    }
    dl->ChannelsSetCurrent(0);
    FillRect(ImRect(ImVec2(cx, top), ImVec2(cx + card_w, ky)), col::kCard, 14.0f);
    dl->ChannelsSetCurrent(1);
    bottom = std::max(bottom, ky);
  }
  if (game::kHasMicrophones) {
    // The microphone: greyed out until a player sings (Vocals).
    const float cx = origin.x + card_w + Px(14.0f);
    const float top = y;
    const float title_y = top + Px(16.0f);
    DrawLabel(kCardTitle, ImVec2(cx + Px(kTablePad), title_y), someone_sings ? col::kText : col::kTextDim,
              t_.device_microphone);
    ImU32 dot = col::kSuccess;
    const std::string note = someone_sings ? MicStatus(&dot) : std::string(t_.controls_mic_needs_vocals);
    float my = top + Px(60.0f);
    DrawLabel(kStatus, ImVec2(cx + Px(kTablePad), my), someone_sings ? col::kTextMuted : col::kAccentLight,
              Ellipsize(kStatus, note, card_w - Px(2 * kTablePad)));
    my += LineHeight(kStatus) + Px(8.0f);
    if (someone_sings) {
      my += MicRows(ImVec2(cx + Px(8.0f), my), card_w - Px(16.0f));
    } else {
      // Its device, greyed: nothing to choose until someone sings.
      ImRect r(ImVec2(cx + Px(8.0f), my), ImVec2(cx + card_w - Px(8.0f), my + Px(kMappingRow)));
      const std::string& device = o.microphones[0];
      const std::string name = device.empty() ? std::string(t_.microphone_none)
                               : device == kSystemMicrophone ? std::string(t_.microphone_system) : device;
      MappingRow(r, 0, name, r.Max.x - Px(16.0f), false, false);
      FillRect(r, Fade(col::kCard, 0.55f));
      my += Px(kMappingRow);
    }
    my += Px(12.0f);
    dl->ChannelsSetCurrent(0);
    FillRect(ImRect(ImVec2(cx, top), ImVec2(cx + card_w, my)), col::kCard, 14.0f);
    dl->ChannelsSetCurrent(1);
    bottom = std::max(bottom, my);
  }
  dl->ChannelsMerge();
  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(width, bottom - origin.y + Px(8.0f)));
  EndScroll();

  // The controller enters the page on the first player's chip (or the keyboard's switch).
  page_focus_ = first_item;
  // A selector's open list (the glyphs, the microphone's rows), over the page.
  ChoiceList();

}

// --- GXNova's Controls (page_controls_board.cpp draws them) ---

namespace {

// A word with its first letter in capitals ("automática" -> "Automática"; ASCII only).
std::string Capital(std::string text) {
  if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') text[0] = char(text[0] - 'a' + 'A');
  return text;
}

// A game group's title without its instrument ("Guitar · Frets" -> "Frets").
std::string GroupWord(const char* title) {
  std::string_view s = title ? title : "";
  size_t dot = s.rfind("\xC2\xB7 ");
  return std::string(dot == std::string_view::npos ? s : s.substr(dot + 3));
}

std::string Format(const char* format, const std::string& value) {
  char text[512];
  std::snprintf(text, sizeof(text), format, value.c_str());
  return text;
}

ControlSlot SlotOf(const Label& label) {
  ControlSlot slot;
  slot.text = label.text;
  slot.icon = label.icon;
  slot.color = label.color == col::kText ? 0 : label.color;
  if (slot.text == "\xE2\x80\x94") slot.text.clear();  // no button
  return slot;
}

}  // namespace

#ifdef GAME_PS4_TITLE_ID
// The keyboard's player (1-4; game.h's rb4_keyboard_player, RB4.exe's pad library gives it the keyboard).
int App::KeyboardPlayer() const {
  for (size_t i = 0; i < game::kChoices.size(); ++i) {
    if (std::string_view(game::kChoices[i].cvar) == "rb4_keyboard_player") return settings_.o.choices[i] + 1;
  }
  return 1;
}

// Whether player `player` (1-4) plays drums in the game (game.h's rb4_player<N>_instrument).
bool App::PlaysDrumsInGame(int player) const {
  const int instrument = player ? PlayerChoice(player, "instrument") : -1;
  return instrument >= 0 && settings_.o.choices[size_t(instrument)] == ValueIndex(instrument, "drums");
}

// Whether player `player` (1-4) plays guitar in the game.
bool App::PlaysGuitarInGame(int player) const {
  const int instrument = player ? PlayerChoice(player, "instrument") : -1;
  return instrument >= 0 && settings_.o.choices[size_t(instrument)] == ValueIndex(instrument, "guitar");
}

// The keyboard's rows of a PlayStation 4 game: its player, then that player's (PlayerRows).
void App::KeyboardPlayerRows(std::vector<ControlRow>& rows) {
  int choice = -1;
  for (size_t i = 0; i < game::kChoices.size(); ++i) {
    if (std::string_view(game::kChoices[i].cvar) == "rb4_keyboard_player") choice = int(i);
  }
  const bool shared = settings_.o.keyboard_shared;
  if (choice >= 0) {
    // Several players on the one keyboard, each with keys of their own.
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "keyboard_shared";
    row.label = t_.controls_keyboard_shared;
    row.desc = t_.controls_keyboard_shared_desc;
    if (shared) row.affects = t_.controls_keyboard_shared_affects;
    row.values = {t_.off, t_.on};
    row.index = shared ? 1 : 0;
    row.default_index = 0;
    row.wrap = false;
    row.apply = [this, choice](int index) {
      Options& o = settings_.o;
      o.keyboard_shared = index == 1;
      auto& on = o.keyboard_players;
      int& player = o.choices[size_t(choice)];
      if (index == 1 && std::count(on.begin(), on.end(), true) < 2) {
        // The keyboard's player and the next one, to start with.
        on[size_t(player)] = on[size_t((player + 1) % 4)] = true;
      } else if (index == 0) {
        // One player again: the first of them.
        if (const auto first = std::find(on.begin(), on.end(), true); first != on.end()) player = int(first - on.begin());
      }
      Changed();
    };
    rows.push_back(std::move(row));
  }
  if (choice >= 0) {
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "keyboard_player";
    row.label = t_.controls_col_player;
    row.desc = shared ? t_.controls_keyboard_shown_desc : t_.controls_keyboard_player_desc;
    for (int n = 1; n <= 4; ++n) row.values.push_back(Format(t_.controls_player_n, std::to_string(n)));
    row.index = settings_.o.choices[size_t(choice)];
    row.default_index = 0;
    row.wrap = false;
    row.apply = [this, choice](int index) {
      settings_.o.choices[size_t(choice)] = index;
      Changed();
    };
    rows.push_back(std::move(row));
  }
  if (shared) {
    const size_t shown = size_t(KeyboardPlayer() - 1);
    const auto& on = settings_.o.keyboard_players;
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "keyboard_plays";
    row.label = Format(t_.controls_keyboard_on, std::to_string(shown + 1));
    row.desc = t_.controls_keyboard_on_desc;
    row.values = {t_.off, t_.on};
    row.index = on[shown] ? 1 : 0;
    row.default_index = 0;
    row.wrap = false;
    row.locked = on[shown] && std::count(on.begin(), on.end(), true) == 1;  // someone has to play
    row.apply = [this, shown](int index) {
      settings_.o.keyboard_players[shown] = index == 1;
      Changed();
    };
    rows.push_back(std::move(row));
  }
  PlayerRows(KeyboardPlayer(), rows);
}

// A PlayStation 4 game's rows of player `player` (1-4; game.h's rb4_player<N>_instrument and _auto_strum): what it plays
// in the game, and auto strum while that is a guitar.
void App::PlayerRows(int player, std::vector<ControlRow>& rows) {
  Options& o = settings_.o;
  const game::GameTexts& own = game::GameTextsFor(language_);
  const int instrument = PlayerChoice(player, "instrument");
  if (instrument >= 0) {
    const game::Choice& choice = game::kChoices[size_t(instrument)];
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "instrument";
    row.label = t_.controls_col_instrument;
    row.desc = Format(t_.controls_instrument_desc, std::to_string(player));
    for (size_t j = 0; j < choice.values.size(); ++j) {
      const auto& labels = own.choice_values[size_t(instrument)];
      row.values.push_back(j < labels.size() && labels[j] ? labels[j] : choice.values[j]);
    }
    row.index = o.choices[size_t(instrument)];
    row.default_index = ValueIndex(instrument, choice.default_value);
    row.apply = [this, instrument](int index) {
      settings_.o.choices[size_t(instrument)] = index;
      Changed();
    };
    rows.push_back(std::move(row));
  }
  const int strum = PlayerChoice(player, "auto_strum");
  if (strum >= 0) {
    const bool guitar = instrument >= 0 && o.choices[size_t(instrument)] == ValueIndex(instrument, "guitar");
    const int on_value = std::max(0, ValueIndex(strum, "on"));
    const int off_value = std::max(0, ValueIndex(strum, "off"));
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "auto_strum";
    row.label = t_.controls_col_auto_strum;
    row.desc = t_.controls_auto_strum_desc;
    row.values = {t_.off, t_.on};
    row.index = guitar && o.choices[size_t(strum)] == on_value ? 1 : 0;
    row.default_index = 0;
    row.wrap = false;
    row.locked = !guitar;
    if (!guitar) row.affects = t_.controls_auto_strum_guitar;
    row.apply = [this, strum, on_value, off_value](int index) {
      settings_.o.choices[size_t(strum)] = index ? on_value : off_value;
      Changed();
    };
    rows.push_back(std::move(row));
  }
}
#endif

std::vector<ControlDevice> App::ControlDevices() {
  std::vector<Pad> pads = ConnectedPads();
  // The chosen one: the controller picked while it stays connected, else the first guitar, drum kit or other
  // controller; the keyboard when it was picked or when no controller is connected; the microphone when picked.
  auto chosen = std::find_if(pads.begin(), pads.end(), [&](const Pad& p) { return p.id == selected_device_; });
  if (chosen == pads.end()) {
    auto rank = [](const Pad& p) {
      return p.kind == SDL_JOYSTICK_TYPE_GUITAR ? 0 : p.kind == SDL_JOYSTICK_TYPE_DRUM_KIT ? 1 : 2;
    };
    chosen = std::min_element(pads.begin(), pads.end(), [&](const Pad& a, const Pad& b) { return rank(a) < rank(b); });
  }
  const bool microphone = game::kHasMicrophones && microphone_selected_;
  const bool midi = midi_selected_;
  const Pad* pad = microphone || midi || keyboard_selected_ || pads.empty() ? nullptr : &*chosen;
  std::vector<ControlDevice> devices;
  for (const Pad& p : pads) {
    ControlDevice d;
    d.kind = ControlDevice::Kind::kPad;
    d.id = p.id;
    d.joystick = p.kind;
    d.type = p.type;
    d.name = p.name.empty() ? std::string(TypeName(p.type, t_)) : p.name;
    d.icon = LookOf(p.kind, false).icon;
    d.dot = col::kSuccess;
    const std::string key = PadKey(p.id);
#ifdef GAME_PS4_TITLE_ID
    // A PlayStation 4 game: its player and what that player plays ("Player 2 · Guitar"), else no free player.
    {
      std::vector<std::string> keys;
      for (const Pad& other : pads) keys.push_back(PadKey(other.id));
      const int player = PlayersOf(keys, settings_.o.player_controllers)[size_t(&p - pads.data())];
      const int instrument = player ? PlayerChoice(player, "instrument") : -1;
      if (!player) {
        d.status = t_.controls_no_player;
      } else {
        d.status = Format(t_.controls_player_n, std::to_string(player));
        if (instrument >= 0) {
          const auto& labels = game::GameTextsFor(language_).choice_values[size_t(instrument)];
          const size_t value = size_t(settings_.o.choices[size_t(instrument)]);
          const game::Choice& choice = game::kChoices[size_t(instrument)];
          d.status += std::string(" \xC2\xB7 ") +
                      (value < labels.size() && labels[value] ? labels[value] : choice.values[value]);
        }
      }
    }
    if (false)
#endif
    // What it plays: a controller playing guitar says its style, or that it sings or plays drums.
    if (p.kind == SDL_JOYSTICK_TYPE_GAMEPAD && game::kHasMicrophones && Sings(key)) {
      const game::GameTexts& own = game::GameTextsFor(language_);
      d.status = own.part_vocals ? own.part_vocals : t_.part_vocals;
    } else if (p.kind == SDL_JOYSTICK_TYPE_GAMEPAD && game::kHasDrums && PlaysDrums(key)) {
      d.status = t_.part_drums;
    } else if (p.kind == SDL_JOYSTICK_TYPE_GAMEPAD) {
      d.status = t_.plays_guitar;
    } else {
      d.status = t_.device_connected;
    }
    if (whammy_cal_.id == p.id && WhammyCalibrating()) {
      d.status = whammy_cal_.tilt ? t_.calibrating_tilt : t_.calibrating_whammy;
      d.dot = col::kAccent;
    }
    d.chosen = pad == &p;
    devices.push_back(std::move(d));
  }
  {
    ControlDevice d;
    d.kind = ControlDevice::Kind::kKeyboard;
    d.name = t_.device_keyboard;
    d.icon = Icon::kKeyboard;
    d.status = settings_.o.mnk ? t_.keyboard_status_on : t_.keyboard_status_off;
#ifdef GAME_PS4_TITLE_ID
    if (settings_.o.mnk && settings_.o.keyboard_shared) {
      std::string list;
      for (int p = 0; p < 4; ++p) {
        if (settings_.o.keyboard_players[size_t(p)]) list += (list.empty() ? "" : ", ") + std::to_string(p + 1);
      }
      d.status = Format(list.size() == 1 ? t_.controls_player_n : t_.controls_players_list, list);
    } else if (settings_.o.mnk) {
      d.status = Format(t_.controls_player_n, std::to_string(KeyboardPlayer()));
    }
#endif
    d.dot = settings_.o.mnk ? col::kSuccess : 0;
    d.chosen = !pad && !microphone && !midi;
    devices.push_back(std::move(d));
  }
  if (game::kHasMicrophones) {
    ControlDevice d;
    d.kind = ControlDevice::Kind::kMicrophone;
    d.name = t_.device_microphone;
    d.icon = Icon::kMicrophone;
    ImU32 dot = 0;
    d.status = MicStatus(&dot);
    d.dot = settings_.o.microphones[0].empty() ? 0 : dot;
    d.chosen = microphone;
    devices.push_back(std::move(d));
  }
#ifdef GAME_PS4_TITLE_ID
  {
    ControlDevice d;
    d.kind = ControlDevice::Kind::kMidi;
    d.name = "MIDI drums";
    d.icon = Icon::kDrum;
    d.status = MidiStatus(&d.dot);
    d.chosen = midi;
    devices.push_back(std::move(d));
  }
#endif
  // While Microsoft GameInput is missing: Xbox One guitars, which need it (chosen: its installer).
  const GameInputState gameinput = GameInputStatus();
  if ((gameinput == GameInputState::kMissing && GameInputInstallerFound()) || gameinput == GameInputState::kInstalling) {
    ControlDevice d;
    d.kind = ControlDevice::Kind::kGameInput;
    d.name = t_.gameinput_row;
    d.icon = Icon::kGuitar;
    d.status = gameinput == GameInputState::kInstalling ? t_.gameinput_installing
               : GameInputInstallFailed()               ? t_.gameinput_failed
                                                        : t_.gameinput_missing;
    d.dot = gameinput == GameInputState::kInstalling ? 0 : ink::kYellow;
    devices.push_back(std::move(d));
  }
  return devices;
}

void App::ChooseControlDevice(const ControlDevice& device) {
  if (device.kind == ControlDevice::Kind::kGameInput) {
    if (GameInputStatus() != GameInputState::kInstalling) {
      AskConfirm(t_.gameinput_title, t_.gameinput_text, t_.gameinput_action, [] { InstallGameInput(); });
    }
    return;
  }
  const bool mic = device.kind == ControlDevice::Kind::kMicrophone;
  const bool keyboard = device.kind == ControlDevice::Kind::kKeyboard;
  const bool midi = device.kind == ControlDevice::Kind::kMidi;
  if (mic != microphone_selected_ || keyboard != keyboard_selected_ || midi != midi_selected_ ||
      (!mic && !keyboard && !midi && device.id != selected_device_)) {
    StopListening();
    microphone_selected_ = mic;
    keyboard_selected_ = keyboard;
    midi_selected_ = midi;
    if (!mic && !keyboard && !midi) selected_device_ = device.id;
  }
}

void App::PadControlRows(const ControlDevice& device, std::vector<ControlRow>& rows) {
  const SDL_JoystickID id = device.id;
  const SDL_GamepadType type = device.type;
  const SDL_JoystickType kind = device.joystick;
  const std::string type_key = TypeKey(type);
  const std::string key = PadKey(id);
  const std::string& remap = settings_.o.gamepad_remap;
  Sources sources = DeviceSources(remap, settings_.o.device_remap, type_key, key);
  const Sources base = SourcesFor(remap, type_key, true);
  const bool real_guitar = kind == SDL_JOYSTICK_TYPE_GUITAR;
  const bool real_kit = kind == SDL_JOYSTICK_TYPE_DRUM_KIT;
  const bool drums = real_kit || PlaysDrums(key);
  const bool four = FourLanes(settings_.o.device_subtypes, key);
  const game::GameTexts& own = game::GameTextsFor(language_);
  std::string section;  // the next row's section and group, when it starts them
  std::string group;
  std::string group_note;
  auto start_section = [&](const std::string& title) { section = title; };
  auto start_group = [&](const std::string& title, const std::string& note = std::string()) {
    group = title;
    group_note = note;
  };
  auto push = [&](ControlRow&& row) {
    if (!section.empty()) {
      row.section = section;
      section.clear();
    }
    if (!group.empty()) {
      row.group = group;
      row.group_note = group_note;
      group.clear();
      group_note.clear();
    }
    rows.push_back(std::move(row));
  };

#ifdef GAME_PS4_TITLE_ID
  bool ps4_drums = false;  // its player plays drums
  // A PlayStation 4 game: the controller's player (RB4.exe gives each its own), what that player plays and its auto
  // strum (PlayerRows), in place of the part this controller plays.
  {
    std::vector<Pad> pads = ConnectedPads();
    std::vector<std::string> keys;
    for (const Pad& p : pads) keys.push_back(PadKey(p.id));
    const std::vector<int> players = PlayersOf(keys, settings_.o.player_controllers);
    int player = 0;
    for (size_t i = 0; i < pads.size(); ++i) {
      if (pads[i].id == id) player = players[i];
    }
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "player";
    row.label = t_.controls_col_player;
    row.desc = t_.controls_player_desc;
    const int offset = player ? 0 : 1;  // no player (all four taken): "—" first
    if (!player) row.values.push_back("\xE2\x80\x94");
    for (int n = 1; n <= 4; ++n) row.values.push_back(Format(t_.controls_player_n, std::to_string(n)));
    row.index = player ? player - 1 : 0;
    row.wrap = false;
    row.apply = [this, key, offset](int index) {
      if (index < offset) return;
      for (std::string& given : settings_.o.player_controllers) {
        if (given == key) given.clear();
      }
      settings_.o.player_controllers[size_t(index - offset)] = key;
      Changed();
    };
    start_group(t_.controls_in_game);
    push(std::move(row));
    if (player) PlayerRows(player, rows);
    ps4_drums = PlaysDrumsInGame(player);
  }
  if (false)
#endif
  // What it plays (a controller: the instrument, drums or the vocals).
  if (!real_guitar && !real_kit && (game::kHasMicrophones || game::kHasDrums)) {
    std::vector<Part> parts = {kPartInstrument};
    if (game::kHasDrums) parts.push_back(kPartDrums);
    if (game::kHasMicrophones) parts.push_back(kPartVocals);
    const Part part = PartOf(settings_.o.device_subtypes, key);
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "part";
    row.label = t_.part;
    row.desc = t_.instrument_desc;
    row.affects = t_.instrument_affects;
    for (Part p : parts) {
      row.values.push_back(p == kPartVocals  ? (own.part_vocals ? own.part_vocals : t_.part_vocals)
                           : p == kPartDrums ? t_.part_drums
                                             : (own.part_instrument ? own.part_instrument : t_.part_instrument));
    }
    row.index = int(std::find(parts.begin(), parts.end(), part) - parts.begin());
    row.default_index = 0;
    row.apply = [this, key, parts, four](int index) {
      settings_.o.device_subtypes = WithPart(settings_.o.device_subtypes, key, parts[size_t(index)], four);
      FitDrumKeys(settings_.o);
      Changed();
    };
    push(std::move(row));
  }
  // A drum kit's lanes.
  if (game::kHasDrums && game::kHasFourLaneDrums && drums) {
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "kit";
    row.label = t_.drum_kit;
    row.desc = t_.help_tip_drum_kit;
    row.values = {t_.drum_kit_five, t_.drum_kit_four};
    row.index = four ? 1 : 0;
    row.default_index = 0;
    row.apply = [this, key, real_kit](int index) {
      Options& o = settings_.o;
      const bool now_four = index == 1;
      o.device_subtypes = real_kit && now_four  ? WithPart(o.device_subtypes, key, kPartDrums, true)
                          : real_kit            ? WithPart(o.device_subtypes, key, kPartInstrument, false)
                                                : WithPart(o.device_subtypes, key, kPartDrums, now_four);
      Changed();
    };
    push(std::move(row));
  }

  // A sensor: a guitar's whammy bar or tilt, calibrated, as a row (a real guitar's) or as a bind's third slot (a
  // controller's: its buttons too).
  auto sensor_fields = [&](ControlRow& row, bool tilt) {
    const AxisState axis = UpdateAxis(id, kind, tilt);
    row.level = axis.position;
    row.assigned = axis.assigned;
    row.calibrating = axis.calibrating;
    row.failed = axis.failed;
    row.seconds_left = axis.seconds_left;
    const char* hold = tilt ? t_.tilt_step_hold : t_.whammy_step_hold;
    const char* release = tilt ? t_.tilt_step_release : t_.whammy_step_release;
    row.steps = {hold, release, t_.step_saved};
    row.step_now = axis.calibrating ? (axis.holding ? 0 : 1) : axis.done ? 2 : -1;
    row.status = axis.calibrating ? (axis.holding ? hold : release)
                 : axis.failed    ? t_.whammy_failed
                 : axis.off       ? t_.unbound
                 : axis.assigned  ? Capital(t_.whammy_calibrated) + " (" + axis.axis_label + ")"
                                  : Capital(t_.whammy_automatic);
    row.axis = axis.off        ? t_.unbound
               : axis.assigned ? Format(t_.axis_of, axis.axis_label)
               : tilt          ? t_.tilt_sensor
                               : Format(t_.axis_of, "RX");
    row.min_label = tilt ? t_.tilt_min : t_.whammy_min;
    row.max_label = tilt ? t_.tilt_max : t_.whammy_max;
    row.calibrate = [this, id, tilt, axis] {
      if (axis.calibrating) {
        StopListening();
      } else {
        StartCalibration(id, tilt, axis);
      }
    };
    if (axis.assigned || axis.off) row.uncalibrate = [this, id, tilt] { ClearCalibration(id, tilt); };
    // A tilt can be unbound: nothing tilts from this controller (RB4.exe's controller_remap.cpp reads "off").
    if (tilt && !axis.off && !axis.assigned && !axis.calibrating) {
      row.unbind = [this, id] {
        settings_.o.tilt_calibration = WithWhammyEntry(settings_.o.tilt_calibration, PadKey(id), "off");
        Changed();
      };
    }
  };
  // A button of the menus' layout (gamepad_device_remap): its slot, its default, its assignment and its clearing.
  auto pad_bind = [&](int control, const std::string& name, ImU32 dot, const std::string& desc) {
    ControlRow row;
    row.kind = ControlRow::Kind::kBind;
    row.id = "pad:" + std::to_string(control);
    row.label = name;
    row.dot = dot;
    row.desc = desc;
    row.affects = t_.swap_nav;
    const int input = PrimaryInput(sources[size_t(control)]);
    row.slots.push_back(input >= 0 ? SlotOf(LabelOf(input, type)) : ControlSlot{});
    const int def = PrimaryInput(base[size_t(control)]);
    row.default_text = def >= 0 ? LabelOf(def, type).text : std::string(t_.unbound);
    if (row.default_text.empty() && def >= 0) row.default_text = t_.pad_buttons[12];
    if (pad_listen_ == control && pad_listen_id_ == id) row.listening = 0;
    row.listen = [this, id, control](int) { StartPadListen(id, control); };
    row.clear = [this, id, control, type_key, key](int) {
      const std::string& remap_now = settings_.o.gamepad_remap;
      Sources now = DeviceSources(remap_now, settings_.o.device_remap, type_key, key);
      now[size_t(control)] = 0;
      settings_.o.device_remap = WithDeviceLayout(settings_.o.device_remap, key, now, SourcesFor(remap_now, type_key, true));
      Changed();
    };
    push(std::move(row));
  };
  auto fixed = [&](const std::string& id_text, const std::string& name, const std::string& value, const std::string& desc) {
    ControlRow row;
    row.kind = ControlRow::Kind::kFixed;
    row.id = id_text;
    row.label = name;
    row.value = value;
    row.desc = desc;
    push(std::move(row));
  };
  // The Xbox 360 controller's buttons (the menus'): each its own row, the D-pad's four directions last (GHWoRRecomp
  // issue #19: a guitar's strum through an adapter may be on other buttons).
  auto xbox_rows = [&]() {
    for (int r = 0; r < kRows; ++r) {
      if (kRowControl[r] < 0) continue;
      pad_bind(kRowControl[r], t_.pad_buttons[r], 0, Format(t_.bind_desc_nav, t_.pad_buttons[r]));
    }
    constexpr std::pair<int, Bind> kDirections[] = {
        {kDUp, Bind::kDpadUp}, {kDDown, Bind::kDpadDown}, {kDLeft, Bind::kDpadLeft}, {kDRight, Bind::kDpadRight}};
    for (const auto& [control, bind] : kDirections) {
      const char* name = t_.binds[int(bind)];
      pad_bind(control, name, 0, Format(t_.bind_desc_nav, name));
    }
  };

  // A real guitar or drum kit: its own controls, the game's functions on its buttons (the sensors first).
  if (real_guitar || real_kit) {
    if (game::kHasWhammy && real_guitar) {
      start_group(t_.group_sensors, t_.sensors_note);
      for (int t = 0; t < 2; ++t) {
        ControlRow row;
        row.kind = ControlRow::Kind::kSensor;
        row.id = t ? "tilt" : "whammy";
        row.label = t ? t_.tilt_name : t_.whammy_bar;
        row.desc = t ? t_.tilt_desc : t_.whammy_desc;
        sensor_fields(row, t == 1);
        push(std::move(row));
      }
    }
    auto instrument = [&]() -> const std::vector<game::GameControlGroup>& {
      if constexpr (game::kGuitarControlsApart) {
        if (real_guitar) return game::GameGuitarControlsFor(language_);
      }
      return game::GameControlsFor(language_);
    };
    const std::vector<game::GameControlGroup>& functions =
        drums && game::kHasDrums ? game::GameDrumControlsFor(language_, four) : instrument();
    if (functions.empty() || (real_kit && !game::kHasDrums)) {
      start_group(t_.group_buttons);
      xbox_rows();
      return;
    }
    std::vector<const game::GameControl*> fixed_rows;
    bool buttons_started = false;
    for (size_t gi = 0; gi < functions.size(); ++gi) {
      if (gi == 0) start_group(GroupWord(functions[gi].title));
      for (const game::GameControl& control : functions[gi].controls) {
        const int c = ControlOf(control.bind);
        if (c < 0) {
          fixed_rows.push_back(&control);
          continue;
        }
        if (gi > 0 && !buttons_started) {
          start_group(t_.group_buttons);
          buttons_started = true;
        }
        pad_bind(c, control.name, *control.chip ? 0 : Hex(control.chip_color), Format(t_.bind_desc_button, control.name));
      }
    }
    if (!fixed_rows.empty()) {
      start_group(t_.group_fixed, t_.fixed_note);
      for (const game::GameControl* control : fixed_rows) {
        fixed("fixed:" + std::to_string(control->bind), control->name, control->on_pad ? control->on_pad : control->name,
              t_.help_tip_fixed);
      }
    }
    return;
  }

  // A controller that sings: the menus' layout, as an Xbox 360 controller's (the microphone sings).
  if (game::kHasMicrophones && Sings(key)) {
    start_group(t_.group_buttons);
    xbox_rows();
    return;
  }

#ifdef GAME_PS4_TITLE_ID
  // Its player plays drums: RB4.exe reads the pads on the menus' buttons (src/input/instruments.cpp), so in a song
  // those buttons' rows in the kit's order (game.h's GameDrumPadsFor), the cymbals a pad with R1 held.
  if (ps4_drums) {
    start_section(t_.section_song);
    int cymbal = kSongYellowCymbal;  // yellow, blue, green, as the game's list has them
    const SongTokens cymbals = SongTokensOf(settings_.o.drum_song_binds, key, kSetDrums);
    for (const game::GameControlGroup& pads : game::GameDrumPadsFor(language_)) {
      start_group(pads.title);
      for (const game::GameControl& pad : pads.controls) {
        const int control = ControlOf(pad.bind);
        if (control < 0) {
          // A cymbal: a button of its own, if any (RB4.exe's controller_remap.cpp, Cymbals).
          const int a = cymbal++;
          ControlRow row;
          row.kind = ControlRow::Kind::kBind;
          row.id = "drum:" + std::string(pad.name);
          row.label = pad.name;
          row.dot = Hex(pad.chip_color);
          row.desc = Format(t_.bind_desc_button, pad.name) + " Without one: " + pad.on_pad +
                     ". In a song the button is only the cymbal.";
          for (const std::string& token : cymbals[size_t(a)]) {
            row.slots.push_back(token.empty() ? ControlSlot{} : SlotOf(SongLabelOf(token, type, t_)));
          }
          row.default_text = t_.unbound;
          if (song_listen_ == a && pad_listen_id_ == id && song_listen_set_ == int(kSetDrums)) row.listening = song_listen_slot_;
          row.listen = [this, id, a](int slot) { StartSongListen(id, a, slot, int(kSetDrums)); };
          row.clear = [this, key, a](int slot) {
            std::string& text = settings_.o.drum_song_binds;
            SongTokens now = SongTokensOf(text, key, kSetDrums);
            now[size_t(a)][size_t(slot)].clear();
            text = WithSongTokens(text, key, now, kSetDrums);
            Changed();
          };
          push(std::move(row));
          continue;
        }
        pad_bind(control, pad.name, Hex(pad.chip_color), Format(t_.bind_desc_button, pad.name));
        rows.back().id = "drum:" + std::to_string(control);  // its button's row in the menus has "pad:"
      }
    }
    start_section(t_.section_menus);
    start_group(t_.group_buttons, t_.nav_note);
    xbox_rows();
    return;
  }
#endif
  // A controller playing guitar or drums (GXNova, Gustavo 2026-12-11): in a song its own buttons (the SDK's
  // gamepad_song_binds on Guitar Hero III's layout, gamepad_strum_song_binds strummed, gamepad_drum_song_binds), in the
  // menus the menus' layout.
  const bool gh3 = !drums && Gh3StyleOf(settings_.o.guitar_layouts, key, settings_.o.gh3_pad);
  const SongSet set = drums ? kSetDrums : gh3 ? kSetGh3 : kSetStrum;
  if (!drums && game::kHasGh3PadLayout) {
    // Auto strum: on, a fret pressed plays (Guitar Hero III's controller code, in the game); off, strummed.
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "auto_strum";
    row.label = t_.auto_strum;
    row.desc = t_.auto_strum_help;
    row.affects = t_.auto_strum_affects;
    row.values = {t_.on, t_.off};
    row.index = gh3 ? 0 : 1;
    row.default_index = 0;  // the game's own (src/startup.cpp)
    row.apply = [this, key](int index) {
      const bool now_gh3 = index == 0;
      settings_.o.guitar_layouts =
          WithWhammyEntry(settings_.o.guitar_layouts, key, now_gh3 == settings_.o.gh3_pad ? "" : now_gh3 ? "gh3" : "strum");
      Changed();
    };
    push(std::move(row));
  }
  const SongTokens tokens = SongTokensOf(SongBindsText(set), key, set);
  const SongTokens defaults = DefaultSongTokens(set);
  // A song's action as a row: up to two inputs; the whammy bar and the tilt with a calibrated axis as a third slot.
  auto song_row = [&](int a, const std::string& name, ImU32 dot) {
    ControlRow row;
    row.kind = ControlRow::Kind::kBind;
    row.id = "song:" + std::to_string(a);
    row.label = name;
    row.dot = dot;
    row.desc = Format(t_.bind_desc_button, name);
    row.affects = t_.swap_song;
    for (int slot = 0; slot < 2; ++slot) {
      const std::string& token = tokens[size_t(a)][size_t(slot)];
      row.slots.push_back(token.empty() ? ControlSlot{} : SlotOf(SongLabelOf(token, type, t_)));
    }
    std::string def;
    for (const std::string& token : defaults[size_t(a)]) {
      if (token.empty()) continue;
      Label label = SongLabelOf(token, type, t_);
      def += (def.empty() ? "" : " / ") + (label.text.empty() ? std::string(t_.pad_buttons[12]) : label.text);
    }
    row.default_text = def.empty() ? std::string(t_.unbound) : def;
    if (song_listen_ == a && pad_listen_id_ == id && song_listen_set_ == int(set)) row.listening = song_listen_slot_;
    row.listen = [this, id, a, set](int slot) { StartSongListen(id, a, slot, int(set)); };
    row.clear = [this, key, a, set](int slot) {
      std::string& text = SongBindsText(set);
      SongTokens now = SongTokensOf(text, key, set);
      now[size_t(a)][size_t(slot)].clear();
      text = WithSongTokens(text, key, now, set);
      Changed();
    };
    if (game::kHasWhammy && !drums && (a == kSongWhammy || a == kSongTilt)) {
      row.axis_slot = true;
      sensor_fields(row, a == kSongTilt);
      row.desc = a == kSongTilt ? t_.tilt_song_desc : t_.whammy_song_desc;
    }
    push(std::move(row));
  };
  // The game's functions in its groups, each control's action by the control it is on (an Xbox 360 guitar's or drum
  // kit's); the open note after the orange fret on Guitar Hero III's layout, the tilt after the whammy bar.
  auto action_of = [&](int bind) {
    if (drums) {
      switch (Bind(bind)) {
        case Bind::kA: return 0;  // green
        case Bind::kB: return 1;  // red
        case Bind::kY: return 2;  // yellow
        case Bind::kX: return 3;  // blue
        case Bind::kRightShoulder: return 4;  // orange
        case Bind::kLeftShoulder: return kSongKick;
        case Bind::kBack: return kSongStar;
        default: return -1;
      }
    }
    switch (Bind(bind)) {
      case Bind::kA: return 0;
      case Bind::kB: return 1;
      case Bind::kY: return 2;
      case Bind::kX: return 3;
      case Bind::kLeftShoulder: return 4;
      case Bind::kBack: return kSongStar;
      case Bind::kDpadUp: return kSongStrumUp;
      case Bind::kDpadDown: return kSongStrumDown;
      case Bind::kRStickRight: return kSongWhammy;
      default: return -1;
    }
  };
  const std::vector<game::GameControlGroup>& functions =
      drums && game::kHasDrums ? game::GameDrumControlsFor(language_, four) : game::GameControlsFor(language_);
  start_section(t_.section_song);
  for (const game::GameControlGroup& function_group : functions) {
    bool started = false;
    for (const game::GameControl& control : function_group.controls) {
      const int a = action_of(control.bind);
      if (a < 0) continue;
      if (!drums && (a == kSongStrumUp || a == kSongStrumDown) && set == kSetGh3) continue;  // no strum: a fret plays
      if (!started) {
        start_group(function_group.title);
        started = true;
      }
      song_row(a, control.name, *control.chip ? 0 : Hex(control.chip_color));
      if (!drums && a == 4 && set == kSetGh3 && game::kHasOpenNote) song_row(kSongOpen, t_.song_actions[kSongOpen], Hex(kSongColors[kSongOpen]));
      if (!drums && a == kSongWhammy && game::kHasWhammy) song_row(kSongTilt, t_.tilt_name, 0);
    }
  }
  start_section(t_.section_menus);
  start_group(t_.group_buttons, t_.nav_note);
  xbox_rows();
}

void App::ResetControlDevice(const ControlDevice& device) {
  StopListening();
  Options& o = settings_.o;
  if (device.kind == ControlDevice::Kind::kMicrophone) {
    o.microphones = {};
    o.microphone_channels = {};
    o.microphone_gains = {game::kMicrophoneGainDefault, game::kMicrophoneGainDefault};
  } else if (device.kind == ControlDevice::Kind::kPad) {
    const std::string key = PadKey(device.id);
    o.whammy_calibration = WithWhammyEntry(o.whammy_calibration, key, "");
    o.tilt_calibration = WithWhammyEntry(o.tilt_calibration, key, "");
    const std::string type_key = TypeKey(device.type);
    o.device_remap = WithDeviceLayout(o.device_remap, key, SourcesFor(o.gamepad_remap, type_key, false),
                                      SourcesFor(o.gamepad_remap, type_key, true));
#ifdef GAME_PS4_TITLE_ID
    o.drum_song_binds = WithSongTokens(o.drum_song_binds, key, DefaultSongTokens(kSetDrums), kSetDrums);
#endif
    if (game::kHasGh3PadLayout) {
      o.song_binds = WithSongTokens(o.song_binds, key, DefaultSongTokens());
      o.strum_song_binds = WithSongTokens(o.strum_song_binds, key, DefaultSongTokens(kSetStrum), kSetStrum);
      o.drum_song_binds = WithSongTokens(o.drum_song_binds, key, DefaultSongTokens(kSetDrums), kSetDrums);
      o.guitar_layouts = WithWhammyEntry(o.guitar_layouts, key, "");
    }
  } else if (device.kind == ControlDevice::Kind::kKeyboard) {
    ResetSongKeys(o);
    if (KeyboardDrums(o)) {
      ResetDrumKeys(o, KeyboardFourLanes(o));
    } else if (KeyboardSings(o)) {
      ApplyPadLayout(o, 0);
    } else {
      ResetKeyboard(o);
    }
  } else if (device.kind == ControlDevice::Kind::kMidi) {
    // The kit's player stays, as a controller's does.
    const Options defaults;
    o.midi_device = defaults.midi_device;
    o.midi_min_velocity = defaults.midi_min_velocity;
    o.midi_notes = defaults.midi_notes;
    o.midi_pad_velocity = defaults.midi_pad_velocity;
    o.midi_crosstalk = defaults.midi_crosstalk;
    o.midi_menu_notes = defaults.midi_menu_notes;
  } else {
    return;
  }
  Changed();
}

void App::OpenControlTips(const ControlDevice& device) {
  const bool microphone = device.kind == ControlDevice::Kind::kMicrophone;
  const bool has_pad = device.kind == ControlDevice::Kind::kPad;
  if (device.kind == ControlDevice::Kind::kGameInput) return;
#ifdef GAME_PS4_TITLE_ID
  if (device.kind == ControlDevice::Kind::kMidi) {
    OpenMidiTips();
    return;
  }
#endif
  SDL_JoystickType kind = has_pad ? device.joystick : SDL_JOYSTICK_TYPE_GAMEPAD;
  bool guitar = kind == SDL_JOYSTICK_TYPE_GUITAR;
  bool drums = kind == SDL_JOYSTICK_TYPE_DRUM_KIT || (has_pad && PlaysDrums(PadKey(device.id)));
  bool singer = game::kHasMicrophones && has_pad && !guitar && !drums && Sings(PadKey(device.id));
  const char* kicker = microphone ? t_.help_mic_kicker : !has_pad ? t_.help_keyboard_kicker
                       : guitar ? t_.help_guitar_kicker : drums ? t_.help_drums_kicker : t_.help_pad_kicker;
  const char* title = microphone ? t_.help_mic_title : !has_pad ? t_.help_keyboard_title
                      : singer ? t_.help_vocals_title : guitar ? t_.help_guitar_title
                      : drums ? t_.help_drums_title : t_.help_pad_title;
  const char* body = microphone ? t_.help_mic_text : !has_pad ? t_.help_keyboard_text
                     : singer ? t_.help_vocals_text : guitar ? t_.help_guitar_text
                     : drums ? t_.help_drums_text : t_.help_pad_text;
  std::vector<std::string> tips;
  if (microphone) {
    tips = {t_.help_mic_tip_level, t_.help_mic_tip_channel, t_.help_mic_tip_privacy};
  } else if (singer) {
    tips = {t_.help_tip_part};
  } else if (has_pad) {
    tips.push_back(t_.help_tip_assign);
    if ((game::kHasMicrophones || game::kHasDrums) && !guitar && kind != SDL_JOYSTICK_TYPE_DRUM_KIT) {
      tips.push_back(t_.help_tip_part);
    }
    if (game::kHasDrums && drums) tips.push_back(t_.help_tip_drum_kit);
    if (game::kHasGh3PadLayout && !guitar && !drums) tips.push_back(t_.auto_strum_help);
    const bool gh3 = game::kHasGh3PadLayout && !guitar && !drums &&
                     Gh3StyleOf(settings_.o.guitar_layouts, PadKey(device.id), settings_.o.gh3_pad);
    if (game::kHasWhammy && !drums && !gh3) {
      tips.push_back(t_.help_tip_whammy);
      tips.push_back(t_.help_tip_tilt);
    }
    tips.push_back(t_.help_tip_this_controller);
    tips.push_back(t_.help_tip_fixed);
  } else {
    if (game::kHasMicrophones || game::kHasDrums) tips.push_back(t_.help_tip_part);
    if (KeyboardDrums(settings_.o)) tips.push_back(t_.help_tip_drum_kit);
    if (KeyboardSings(settings_.o)) tips.push_back(t_.help_tip_pad_layout);
    tips.push_back(t_.mnk_hint);
    const bool keyboard_guitar = !KeyboardDrums(settings_.o) && !(game::kHasMicrophones && Sings(kKeyboardKey));
    const bool keyboard_gh3 = game::kHasGh3PadLayout && keyboard_guitar && settings_.o.gh3_keyboard;
    const game::GameTexts& own = game::GameTextsFor(language_);
    if (game::kHasGh3PadLayout && keyboard_guitar) {
      const char* own_tip = OwnGh3KeyboardTip(own);
      tips.push_back(own_tip ? own_tip : t_.help_tip_gh3_keyboard);
    }
    if (*game::kKeyboardTapTarget && own.keyboard_tap_hint && !keyboard_gh3) tips.push_back(own.keyboard_tap_hint);
    tips.push_back(t_.help_tip_escape);
    tips.push_back(t_.help_tip_clear);
  }
  std::string word = kicker;
  if (word.size() > 1) {
    std::string lower = word.substr(1);
    bool caps = std::none_of(lower.begin(), lower.end(), [](char c) { return c >= 'a' && c <= 'z'; });
    if (caps) {
      for (char& c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
      word = word.substr(0, 1) + lower;
    }
  }
  OpenInfo(word, title, body, std::move(tips));
}

}  // namespace launcher
