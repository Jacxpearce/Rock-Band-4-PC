// A MIDI drum kit in the Controls tab (a PlayStation 4 game's: Rock Band 4): any electronic kit, or a drum module or
// interface with a MIDI input on the PC. Its player, its input, the lightest hit that counts, and which note each pad
// sends: the usual kits' notes are known (the Rock Band 3 MIDI Pro Adapter's, as RB4.exe has them in
// src/input/midi_drums.cpp), and any pad is assigned by hitting it.

#include "midi_kit.h"

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#else
#include <alsa/asoundlib.h>  // its types; libasound.so.2 itself is opened when the rows first show
#include <dlfcn.h>
#include <poll.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "app.h"
#include "pages.h"

namespace launcher {

using namespace ui;

namespace midi_kit {

namespace {

using Clock = std::chrono::steady_clock;

struct State {
  std::mutex mutex;
  std::condition_variable wake;
  bool started = false;
  bool read = false;
  std::vector<std::string> inputs;
  Clock::time_point asked{};  // when the page last wanted the names
  bool listen = false;        // the rows are on screen
  std::string device;
  bool blocked = false;
};
// Never freed: its thread runs until the launcher ends.
State& S() {
  static State* state = new State;
  return *state;
}

bool g_shown = false;            // the rows drew this frame (the UI's thread)
std::atomic<uint64_t> g_hit{0};  // count << 16 | note << 8 | velocity

std::mutex g_together_mutex;
std::vector<Hit> g_together;
Clock::time_point g_together_since{};

void AddTogether(int note, int velocity) {
  std::scoped_lock lock{g_together_mutex};
  const auto now = Clock::now();
  if (now - g_together_since > std::chrono::milliseconds(30) || g_together.size() >= 8) {
    g_together.clear();
    g_together_since = now;
  }
  g_together.push_back({0, note, velocity});
}

#ifdef _WIN32
void CALLBACK OnMidi(HMIDIIN, UINT message, DWORD_PTR, DWORD_PTR data, DWORD_PTR) {
  if (message != MIM_DATA || (data & 0xF0) != 0x90) return;
  const uint64_t note = (data >> 8) & 0x7F;
  const uint64_t velocity = (data >> 16) & 0x7F;
  if (velocity == 0) return;  // a note off
  AddTogether(int(note), int(velocity));
  uint64_t was = g_hit.load();
  while (!g_hit.compare_exchange_weak(was, (((was >> 16) + 1) << 16) | (note << 8) | velocity)) {
  }
}

std::vector<std::string> ReadInputs() {
  std::vector<std::string> inputs;
  const UINT count = midiInGetNumDevs();
  for (UINT i = 0; i < count; ++i) {
    MIDIINCAPSW caps{};
    std::string name;
    if (midiInGetDevCapsW(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
      char text[MAXPNAMELEN * 4] = {};
      WideCharToMultiByte(CP_UTF8, 0, caps.szPname, -1, text, int(sizeof(text)) - 1, nullptr, nullptr);
      name = text;
    }
    inputs.push_back(name);  // its place kept without a name: its number is the device's
  }
  return inputs;
}

void Run() {
  State& s = S();
  std::vector<HMIDIIN> handles;
  std::vector<std::string> opened;  // the PC's inputs and the device when they were opened
  std::string opened_device;
  bool open = false;
  bool blocked = false;
  auto close = [&] {
    for (HMIDIIN handle : handles) {
      midiInStop(handle);
      midiInClose(handle);
    }
    handles.clear();
    open = false;
    blocked = false;
  };
  std::unique_lock lock{s.mutex};
  for (;;) {
    const bool listen = s.listen;
    const std::string device = s.device;
    const bool names = listen || Clock::now() - s.asked < std::chrono::seconds(2);
    std::vector<std::string> inputs = s.inputs;
    lock.unlock();
    if (names) inputs = ReadInputs();
    if (open && (!listen || inputs != opened || device != opened_device || blocked)) close();
    if (listen && !open) {
      open = true;
      opened = inputs;
      opened_device = device;
      for (size_t i = 0; i < inputs.size(); ++i) {
        if (!device.empty() && inputs[i].find(device) == std::string::npos) continue;
        HMIDIIN handle = nullptr;
        if (midiInOpen(&handle, UINT(i), DWORD_PTR(&OnMidi), 0, CALLBACK_FUNCTION) != MMSYSERR_NOERROR) {
          blocked = true;  // tried again the next time round
          continue;
        }
        midiInStart(handle);
        handles.push_back(handle);
      }
    }
    lock.lock();
    s.inputs = std::move(inputs);
    s.read = s.read || names;
    s.blocked = blocked;
    // Once a second, at once when the rows come or go.
    s.wake.wait_for(lock, std::chrono::seconds(1), [&] { return s.listen != listen || s.device != device; });
  }
}
#else
// Linux: ALSA's sequencer, as the game's RtMidi reads the kit there. Its inputs are named as RtMidi names them
// ("client:port"), without the numbers it adds, which change when a kit is plugged in again: the game opens those
// whose name contains the device chosen here. libasound.so.2 is opened at run time, so the launcher starts without it.
struct Alsa {
#define RB4_ALSA(name) decltype(&::name) name = nullptr;
#define RB4_ALSA_FUNCTIONS(X)                                                                                         \
  X(snd_seq_open) X(snd_seq_close) X(snd_seq_set_client_name) X(snd_seq_client_id) X(snd_seq_create_simple_port)     \
  X(snd_seq_connect_from) X(snd_seq_disconnect_from) X(snd_seq_nonblock) X(snd_seq_event_input)                    \
  X(snd_seq_poll_descriptors_count) X(snd_seq_poll_descriptors) X(snd_seq_client_info_malloc)                       \
  X(snd_seq_client_info_free) X(snd_seq_client_info_set_client) X(snd_seq_client_info_get_client)                  \
  X(snd_seq_client_info_get_name) X(snd_seq_query_next_client) X(snd_seq_port_info_malloc) X(snd_seq_port_info_free) \
  X(snd_seq_port_info_set_client) X(snd_seq_port_info_set_port) X(snd_seq_port_info_get_port)                       \
  X(snd_seq_port_info_get_name) X(snd_seq_port_info_get_type) X(snd_seq_port_info_get_capability)                  \
  X(snd_seq_query_next_port)
  RB4_ALSA_FUNCTIONS(RB4_ALSA)
#undef RB4_ALSA
  bool loaded = false;

  bool Load() {
    void* library = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
    if (!library) return false;
    bool all = true;
#define RB4_ALSA(name) all = all && (name = reinterpret_cast<decltype(name)>(dlsym(library, #name))) != nullptr;
    RB4_ALSA_FUNCTIONS(RB4_ALSA)
#undef RB4_ALSA
    return loaded = all;
  }
};
#undef RB4_ALSA_FUNCTIONS

struct Source {
  std::string name;
  int client = 0;
  int port = 0;
};

// The inputs RtMidi lists (MidiInAlsa's portInfo): readable, subscribable MIDI ports of the clients but the system's,
// here also without the launcher's own.
std::vector<Source> ReadSources(Alsa& alsa, snd_seq_t* seq) {
  std::vector<Source> sources;
  snd_seq_client_info_t* client = nullptr;
  snd_seq_port_info_t* port = nullptr;
  alsa.snd_seq_client_info_malloc(&client);
  alsa.snd_seq_port_info_malloc(&port);
  const int self = alsa.snd_seq_client_id(seq);
  alsa.snd_seq_client_info_set_client(client, -1);
  while (alsa.snd_seq_query_next_client(seq, client) >= 0) {
    const int number = alsa.snd_seq_client_info_get_client(client);
    if (number == 0 || number == self) continue;
    alsa.snd_seq_port_info_set_client(port, number);
    alsa.snd_seq_port_info_set_port(port, -1);
    while (alsa.snd_seq_query_next_port(seq, port) >= 0) {
      const unsigned type = alsa.snd_seq_port_info_get_type(port);
      if ((type & (SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_SYNTH | SND_SEQ_PORT_TYPE_APPLICATION)) == 0) {
        continue;
      }
      const unsigned caps = alsa.snd_seq_port_info_get_capability(port);
      constexpr unsigned kWanted = SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ;
      if ((caps & kWanted) != kWanted || (caps & SND_SEQ_PORT_CAP_NO_EXPORT) != 0) continue;
      sources.push_back({std::string(alsa.snd_seq_client_info_get_name(client)) + ":" +
                             alsa.snd_seq_port_info_get_name(port),
                         number, alsa.snd_seq_port_info_get_port(port)});
    }
  }
  alsa.snd_seq_port_info_free(port);
  alsa.snd_seq_client_info_free(client);
  return sources;
}

void OnNote(int note, int velocity) {
  if (velocity == 0) return;  // a note off
  AddTogether(note & 0x7F, velocity & 0x7F);
  uint64_t was = g_hit.load();
  while (!g_hit.compare_exchange_weak(was, (((was >> 16) + 1) << 16) | (uint64_t(note & 0x7F) << 8) |
                                                uint64_t(velocity & 0x7F))) {
  }
}

void Run() {
  State& s = S();
  Alsa alsa;
  snd_seq_t* seq = nullptr;
  int own_port = -1;
  if (alsa.Load() && alsa.snd_seq_open(&seq, "default", SND_SEQ_OPEN_INPUT, 0) == 0) {
    alsa.snd_seq_set_client_name(seq, "Rock Band 4 Launcher");
    alsa.snd_seq_nonblock(seq, 1);
    own_port = alsa.snd_seq_create_simple_port(seq, "MIDI drums test",
                                               SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
                                               SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
  }
  if (!seq || own_port < 0) {
    // No ALSA sequencer (no libasound.so.2, or no snd-seq module): no inputs, as a PC without a MIDI device.
    std::scoped_lock lock{s.mutex};
    s.read = true;
    return;
  }
  std::vector<Source> sources;
  std::vector<Source> connected;
  std::string opened_device;
  bool open = false;
  bool blocked = false;
  auto close = [&] {
    for (const Source& source : connected) alsa.snd_seq_disconnect_from(seq, own_port, source.client, source.port);
    connected.clear();
    open = false;
    blocked = false;
  };
  std::vector<pollfd> fds(size_t(std::max(1, alsa.snd_seq_poll_descriptors_count(seq, POLLIN))));
  fds.resize(size_t(alsa.snd_seq_poll_descriptors(seq, fds.data(), unsigned(fds.size()), POLLIN)));
  Clock::time_point last_read{};
  bool was_listening = false;
  std::string was_device;
  for (;;) {
    bool listen;
    std::string device;
    bool names;
    {
      std::scoped_lock lock{s.mutex};
      listen = s.listen;
      device = s.device;
      names = listen || Clock::now() - s.asked < std::chrono::seconds(2);
    }
    // The names once a second while asked for, as on Windows, and at once when the rows come or their device changes.
    const bool read_now = names && (Clock::now() - last_read >= std::chrono::seconds(1) || listen != was_listening ||
                                    device != was_device);
    was_listening = listen;
    was_device = device;
    std::vector<std::string> inputs;
    if (read_now) {
      last_read = Clock::now();
      std::vector<Source> now = ReadSources(alsa, seq);
      const bool changed = now.size() != sources.size() ||
                           !std::equal(now.begin(), now.end(), sources.begin(), [](const Source& a, const Source& b) {
                             return a.name == b.name && a.client == b.client && a.port == b.port;
                           });
      sources = std::move(now);
      if (open && changed) close();
      for (const Source& source : sources) inputs.push_back(source.name);
    }
    if (open && (!listen || device != opened_device || blocked)) close();
    if (listen && !open && read_now) {
      open = true;
      opened_device = device;
      for (const Source& source : sources) {
        if (!device.empty() && source.name.find(device) == std::string::npos) continue;
        if (alsa.snd_seq_connect_from(seq, own_port, source.client, source.port) < 0) {
          blocked = true;  // tried again the next time round
          continue;
        }
        connected.push_back(source);
      }
    }
    if (read_now) {
      std::scoped_lock lock{s.mutex};
      s.inputs = std::move(inputs);
      s.read = true;
      s.blocked = blocked;
    }
    // The hits as they come, up to a tenth of a second at a time.
    if (!fds.empty() && poll(fds.data(), nfds_t(fds.size()), 100) > 0) {
      snd_seq_event_t* event = nullptr;
      while (alsa.snd_seq_event_input(seq, &event) >= 0 && event) {
        if (event->type == SND_SEQ_EVENT_NOTEON) OnNote(event->data.note.note, event->data.note.velocity);
        event = nullptr;
      }
    } else if (fds.empty()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
  }
}
#endif

void Start(State& s) {
  if (s.started) return;
  s.started = true;
  std::thread(Run).detach();
}

}  // namespace

std::vector<std::string> Inputs() {
  State& s = S();
  std::scoped_lock lock{s.mutex};
  s.asked = Clock::now();
  Start(s);
  return s.inputs;
}

bool Looking() {
  std::scoped_lock lock{S().mutex};
  return !S().read;
}

void Listen(const std::string& device) {
  g_shown = true;
  State& s = S();
  {
    std::scoped_lock lock{s.mutex};
    s.listen = true;
    s.device = device;
    Start(s);
  }
  s.wake.notify_one();
}

bool Open() {
  std::scoped_lock lock{S().mutex};
  return S().listen;
}

bool Blocked() {
  std::scoped_lock lock{S().mutex};
  return S().blocked;
}

Hit LastHit() {
  const uint64_t hit = g_hit.load();
  return {unsigned(hit >> 16), int(hit >> 8) & 0x7F, int(hit) & 0x7F};
}

std::vector<Hit> Together() {
  std::scoped_lock lock{g_together_mutex};
  return g_together;
}

void EndFrame(bool game_running) {
  if (!g_shown || game_running) {
    State& s = S();
    {
      std::scoped_lock lock{s.mutex};
      if (!s.listen) return;
      s.listen = false;
    }
    s.wake.notify_one();
  }
  g_shown = false;
}

}  // namespace midi_kit

#ifdef GAME_PS4_TITLE_ID

namespace {

struct Pad {
  const char* piece;  // its name in midi_drums_notes
  const char* label;
  const char* desc;
  ImU32 dot;
  std::vector<int> notes;  // the usual kits'
};

constexpr ImU32 Rgb(uint32_t hex) { return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, 255); }

// The last takes notes that should play nothing.
const std::vector<Pad>& Pads() {
  static const std::vector<Pad> kPads = {
      {"Kick", "Kick", "The bass drum's pedal. A second pedal on the same module works too.", Rgb(0xF5821F), {36, 35, 33}},
      {"Snare", "Red pad (snare)", "The snare, its head and its rim.", Rgb(0xE8343A), {38, 40, 37, 39, 31, 34}},
      {"HiTom", "Yellow pad (high tom)", "The first tom.", Rgb(0xF2C318), {48, 50}},
      {"LowTom", "Blue pad (low tom)", "The second tom.", Rgb(0x2F7CF6), {45, 47}},
      {"FloorTom", "Green pad (floor tom)", "The floor tom.", Rgb(0x2ECC40), {43, 41, 58}},
      {"Hihat", "Yellow cymbal (hi-hat)", "The hi-hat, open or closed.", Rgb(0xF2C318), {42, 46, 22, 26, 23, 54}},
      {"Ride", "Blue cymbal (ride)", "The ride, its edge and its bell.", Rgb(0x2F7CF6), {51, 53, 56, 59}},
      {"Crash", "Green cymbal (crash)", "The crash cymbals.", Rgb(0x2ECC40), {49, 57, 55, 52}},
      {"None", "Plays nothing",
       "Notes the game should ignore: a pad or a zone that plays when you do not want it to, such as the hi-hat's pedal.",
       0, {}},
  };
  return kPads;
}

// The notes given to a pad ("38=Snare,49=Crash"): note to pad (Pads' index). As the game reads other names of a piece
// too, those stay as they are only until a pad is assigned here.
std::map<int, int> NotesOf(const std::string& text) {
  std::map<int, int> notes;
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find(',', at), text.size());
    const std::string entry = text.substr(at, end - at);
    at = end + 1;
    const size_t equals = entry.find('=');
    if (equals == std::string::npos) continue;
    const int note = std::atoi(entry.c_str());
    const std::string piece = entry.substr(equals + 1);
    const auto& pads = Pads();
    for (size_t p = 0; p < pads.size(); ++p) {
      if (piece == pads[p].piece && note >= 0 && note < 128) notes[note] = int(p);
    }
  }
  return notes;
}

std::string NotesText(const std::map<int, int>& notes) {
  std::string text;
  for (const auto& [note, pad] : notes) {
    text += (text.empty() ? "" : ",") + std::to_string(note) + "=" + Pads()[size_t(pad)].piece;
  }
  return text;
}

int UsualPad(int note) {
  const auto& pads = Pads();
  for (size_t p = 0; p < pads.size(); ++p) {
    if (std::find(pads[p].notes.begin(), pads[p].notes.end(), note) != pads[p].notes.end()) return int(p);
  }
  return -1;
}

int NoPad() { return int(Pads().size()) - 1; }  // "Plays nothing"

// Whether a pad still has a note only because the usual kits send it.
bool HasUsualNotes(const std::map<int, int>& notes) {
  for (const Pad& pad : Pads()) {
    for (int note : pad.notes) {
      if (!notes.count(note)) return true;
    }
  }
  return false;
}

// Takes every note from a pad: a usual one plays nothing then, instead of coming back.
void TakeNotes(std::map<int, int>& notes, int pad) {
  for (int note : Pads()[size_t(pad)].notes) notes.try_emplace(note, pad);
  std::erase_if(notes, [pad](const auto& entry) { return entry.second == pad && UsualPad(entry.first) < 0; });
  for (auto& [note, its_pad] : notes) {
    if (its_pad == pad) its_pad = NoPad();
  }
}

int PadOf(const std::map<int, int>& notes, int note) {
  const auto given = notes.find(note);
  return given != notes.end() ? given->second : UsualPad(note);
}

// midi_drums_pad_velocity ("Ride=45,Hihat=30"): pad (Pads' index) to its lightest hit.
std::map<int, int> VelocitiesOf(const std::string& text) {
  std::map<int, int> velocities;
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find(',', at), text.size());
    const std::string entry = text.substr(at, end - at);
    at = end + 1;
    const size_t equals = entry.find('=');
    if (equals == std::string::npos) continue;
    const int velocity = std::atoi(entry.c_str() + equals + 1);
    const auto& pads = Pads();
    for (size_t p = 0; p + 1 < pads.size(); ++p) {
      if (entry.substr(0, equals) == pads[p].piece && velocity > 0 && velocity < 128) velocities[int(p)] = velocity;
    }
  }
  return velocities;
}

std::string VelocitiesText(const std::map<int, int>& velocities) {
  std::string text;
  for (const auto& [pad, velocity] : velocities) {
    text += (text.empty() ? "" : ",") + std::string(Pads()[size_t(pad)].piece) + "=" + std::to_string(velocity);
  }
  return text;
}

// The menus' buttons a pad can press (src/input/midi_drums.cpp's MenuButtons), in the rows' order.
struct MenuControl {
  const char* name;  // in midi_drums_menu_notes
  const char* label;
  const char* desc;
};
constexpr MenuControl kMenuControls[] = {
    {"Cross", "Select (Cross)", "Chooses what is highlighted."},
    {"Circle", "Back (Circle)", "Goes back."},
    {"Up", "Up", "Moves up."},
    {"Down", "Down", "Moves down."},
    {"Left", "Left", "Moves left."},
    {"Right", "Right", "Moves right."},
    {"Square", "Square", "The menus' Square."},
    {"Triangle", "Triangle", "The menus' Triangle."},
    {"L1", "L1", "The menus' L1."},
    {"R1", "R1", "The menus' R1."},
    {"Options", "Options (pause)",
     "The Start button. The hi-hat pedal (note 44 on most kits) by default, which pauses during a song too. Clear it "
     "if you tap the pedal while you play. A pad that plays notes only pauses in the menus."},
};
constexpr int kMenuListen = 100;  // midi_listen_ of the first of them

// midi_drums_menu_notes ("36=Cross,49=Up"): note to control (kMenuControls' index).
std::map<int, int> MenuNotesOf(const std::string& text) {
  std::map<int, int> notes;
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find(',', at), text.size());
    const std::string entry = text.substr(at, end - at);
    at = end + 1;
    const size_t equals = entry.find('=');
    if (equals == std::string::npos) continue;
    const int note = std::atoi(entry.c_str());
    for (size_t c = 0; c < std::size(kMenuControls); ++c) {
      if (entry.substr(equals + 1) == kMenuControls[c].name && note >= 0 && note < 128) notes[note] = int(c);
    }
  }
  return notes;
}

std::string MenuNotesText(const std::map<int, int>& notes) {
  std::string text;
  for (const auto& [note, control] : notes) {
    text += (text.empty() ? "" : ",") + std::to_string(note) + "=" + kMenuControls[control].name;
  }
  return text;
}

int InstrumentChoice(int player) {
  const std::string cvar = "rb4_player" + std::to_string(player) + "_instrument";
  for (size_t i = 0; i < game::kChoices.size(); ++i) {
    if (cvar == game::kChoices[i].cvar) return int(i);
  }
  return -1;
}

constexpr const char* kAnyInput = "Any MIDI device";

}  // namespace

std::string App::MidiStatus(ImU32* dot) {
  const Options& o = settings_.o;
  *dot = 0;
  if (!o.midi_player) return t_.off;
  const std::vector<std::string> inputs = midi_kit::Inputs();
  const bool found = std::any_of(inputs.begin(), inputs.end(), [&](const std::string& name) {
    return name.find(o.midi_device) != std::string::npos;
  });
  *dot = found ? col::kSuccess : col::kGlyphY;
  return "Player " + std::to_string(o.midi_player) + (found ? "" : midi_kit::Looking() ? " \xC2\xB7 looking\xE2\x80\xA6" : " \xC2\xB7 not connected");
}

void App::MidiControlRows(std::vector<ControlRow>& rows) {
  Options& o = settings_.o;
  midi_kit::Listen(o.midi_device);
  const midi_kit::Hit hit = midi_kit::LastHit();
  std::map<int, int> notes = NotesOf(o.midi_notes);
  const std::map<int, int> velocities = VelocitiesOf(o.midi_pad_velocity);

  // The pad waiting for its note takes the first one hit.
  std::map<int, int> menu_notes = MenuNotesOf(o.midi_menu_notes);
  if (midi_listen_ >= kMenuListen && hit.count != midi_listen_seen_) {
    menu_notes[hit.note] = midi_listen_ - kMenuListen;
    o.midi_menu_notes = MenuNotesText(menu_notes);
    StopListening();
    Changed();
  } else if (midi_listen_ >= 0 && hit.count != midi_listen_seen_) {
    notes[hit.note] = midi_listen_;
    o.midi_notes = NotesText(notes);
    StopListening();
    Changed();
  }

  {
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "midi_player";
    row.group = "MIDI drum kit";
    row.label = "Played by";
    row.desc = "The player who plays drums with a MIDI kit: any electronic kit connected by USB or through a MIDI "
               "interface. That player's instrument becomes Drums. Pro Drums, cymbals and how hard you hit all work.";
    row.affects = "For the menus, give pads a button under In the menus, below, or use the keyboard or a controller given "
                  "to the same player.";
    row.values = {t_.off, "Player 1", "Player 2", "Player 3", "Player 4"};
    row.index = o.midi_player;
    row.default_index = 0;
    row.apply = [this](int index) {
      Options& options = settings_.o;
      options.midi_player = index;
      const int choice = index ? InstrumentChoice(index) : -1;
      if (choice >= 0) {
        const auto& values = game::kChoices[size_t(choice)].values;
        for (size_t v = 0; v < values.size(); ++v) {
          if (std::string_view(values[v]) == "drums") options.choices[size_t(choice)] = int(v);
        }
      }
      Changed();
    };
    rows.push_back(std::move(row));
  }
  {
    const std::vector<std::string> inputs = midi_kit::Inputs();
    std::vector<std::string> values = {""};
    for (const std::string& name : inputs) {
      if (!name.empty() && std::find(values.begin(), values.end(), name) == values.end()) values.push_back(name);
    }
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "midi_device";
    row.label = "MIDI input";
    row.desc = "Any MIDI device listens to everything connected, so it works with every kit. Choose one when "
               "another MIDI device, such as a keyboard, plays the drums by mistake. The kit can be turned on or plugged "
               "in while the game runs.";
    // In the text: a row with one value has no note.
    if (midi_kit::Looking()) {
      row.desc = "Asking Windows for its MIDI devices\xE2\x80\xA6 The first time can take ten seconds.";
    } else if (values.size() == 1) {
      row.desc = "Windows sees no MIDI device now. Turn the kit on and check its USB cable; some kits need their maker's "
                 "driver. It appears here by itself.";
    } else if (midi_kit::Blocked()) {
      row.desc = "Another program is using a MIDI device. Close it if your kit does not answer here.";
    }
    auto current = std::find(values.begin(), values.end(), o.midi_device);
    if (current == values.end()) {
      values.push_back(o.midi_device);
      current = std::prev(values.end());
    }
    row.index = int(current - values.begin());
    row.default_index = 0;
    for (const std::string& value : values) {
      const bool here = value.empty() || std::find(inputs.begin(), inputs.end(), value) != inputs.end();
      row.values.push_back(value.empty() ? std::string(kAnyInput) : here ? value : value + " (not connected)");
    }
    row.apply = [this, values](int index) {
      settings_.o.midi_device = values[size_t(index)];
      Changed();
    };
    rows.push_back(std::move(row));
  }
  {
    static constexpr int kLightest[] = {1, 5, 10, 15, 20, 30, 40, 50};
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "midi_lightest";
    row.label = "Lightest hit that counts";
    row.desc = "Hits softer than this are ignored (a MIDI kit sends 1 to 127). Raise it when hitting one pad sets off "
               "another; lower it when soft notes are missed. The last hit, below, shows how hard yours are. Each pad can "
               "have its own, further down.";
    row.wrap = false;
    int index = 0;
    for (size_t i = 0; i < std::size(kLightest); ++i) {
      row.values.push_back(i == 0 ? std::string("1 (every hit)") : std::to_string(kLightest[i]));
      if (kLightest[i] <= o.midi_min_velocity) index = int(i);
    }
    row.index = index;
    row.default_index = 2;
    row.apply = [this](int i) {
      settings_.o.midi_min_velocity = kLightest[i];
      Changed();
    };
    rows.push_back(std::move(row));
  }
  {
    static constexpr int kPercent[] = {0, 25, 35, 45, 60};
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "midi_crosstalk";
    row.label = "Ignore crosstalk";
    row.desc = "Hitting one pad can shake another into a hit of its own, which breaks a combo. This ignores a hit that is "
               "much softer than one on another pad at the same moment (30 ms). At 35 %, a hit of 100 hides others softer "
               "than 35. Set too high, it hides soft notes you play together with loud ones. The kick is never hidden.";
    row.wrap = false;
    row.values = {t_.off, "25 %", "35 %", "45 %", "60 %"};
    int index = 0;
    for (size_t i = 0; i < std::size(kPercent); ++i) {
      if (kPercent[i] <= o.midi_crosstalk) index = int(i);
    }
    row.index = index;
    row.default_index = 0;
    row.apply = [this](int i) {
      settings_.o.midi_crosstalk = kPercent[i];
      Changed();
    };
    rows.push_back(std::move(row));
  }
  // Live: what the kit just sent.
  {
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "midi_last";
    row.label = "Last hit";
    row.desc = "Hit any pad to test the kit: its note, how hard it was, and what it plays in the game.";
    row.locked = true;
    if (hit.count == 0) {
      row.values = {midi_kit::Looking() ? "Looking for the kit\xE2\x80\xA6" : "Hit a pad"};
    } else {
      const int pad = PadOf(notes, hit.note);
      const auto lightest = [&](int p) {
        const auto own_velocity = velocities.find(p);
        return own_velocity != velocities.end() ? own_velocity->second : o.midi_min_velocity;
      };
      // More than one pad from one stroke: crosstalk, unless they were hit together.
      if (const std::vector<midi_kit::Hit> together = midi_kit::Together(); together.size() > 1) {
        std::string all;
        for (const midi_kit::Hit& one : together) {
          const int its_pad = PadOf(notes, one.note);
          all += (all.empty() ? "" : ", ") + std::string(its_pad < 0 ? "no pad" : Pads()[size_t(its_pad)].label) + " " +
                 std::to_string(one.velocity);
        }
        row.desc = "At the same moment: " + all + ". If you hit only one of them, the others are crosstalk: use Ignore "
                   "crosstalk, or raise the lightest hit of the pad that should not have played.";
      }
      row.values = {"Note " + std::to_string(hit.note) + " \xC2\xB7 " + std::to_string(hit.velocity) + " \xC2\xB7 " +
                    (pad < 0 ? "no pad"
                     : hit.velocity < lightest(pad) ? "too soft"
                                                    : Pads()[size_t(pad)].label)};
      if (const auto menu = menu_notes.find(hit.note); menu != menu_notes.end()) {
        row.values[0] += std::string(" \xC2\xB7 menus: ") + kMenuControls[menu->second].label;
      }
    }
    rows.push_back(std::move(row));
  }

  {
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = "midi_usual_notes";
    row.section = t_.section_song;
    row.group = "Pads and cymbals";
    row.group_note = "already set for most kits";
    row.label = "Preset notes";
    row.desc = "The notes most kits send are given to the pads already. None empties every pad, those you assigned "
               "yourself too, for you to assign them all below. To empty a single pad, clear it.";
    row.values = {"Most kits", "None"};
    row.index = HasUsualNotes(notes) ? 0 : 1;
    row.default_index = 0;
    row.apply = [this](int index) {
      std::map<int, int> kept = NotesOf(settings_.o.midi_notes);
      if (index == 0) {
        std::erase_if(kept, [](const auto& entry) { return entry.second == NoPad() && UsualPad(entry.first) >= 0; });
      } else {
        kept.clear();
        for (const Pad& pad : Pads()) {
          for (int note : pad.notes) kept[note] = NoPad();
        }
      }
      settings_.o.midi_notes = NotesText(kept);
      StopListening();
      Changed();
    };
    rows.push_back(std::move(row));
  }

  const auto& pads = Pads();
  for (int p = 0; p < int(pads.size()); ++p) {
    // The notes it has: those given to it first, then the usual ones not given to another.
    std::vector<int> own;
    for (const auto& [note, pad] : notes) {
      if (pad == p) own.push_back(note);
    }
    for (int note : pads[size_t(p)].notes) {
      if (!notes.count(note)) own.push_back(note);
    }
    ControlRow row;
    row.kind = ControlRow::Kind::kBind;
    row.id = std::string("midi_") + pads[size_t(p)].piece;
    row.label = pads[size_t(p)].label;
    row.desc = std::string(pads[size_t(p)].desc) +
               (p == NoPad() ? " Clear gives the usual notes back to their pads."
                             : " Assign it and hit a pad on the kit to add that pad's note. Clear takes all its notes away.");
    row.dot = pads[size_t(p)].dot;
    row.slot_name = "Notes";
    ControlSlot slot;
    for (size_t i = 0; i < own.size() && i < 2; ++i) slot.text += (i ? ", " : "") + std::to_string(own[i]);
    if (own.size() > 2) slot.text += " +" + std::to_string(own.size() - 2);
    row.slots.push_back(slot);
    if (midi_listen_ == p) row.listening = 0;
    row.listen_text = "Hit the pad\xE2\x80\xA6";
    for (int note : pads[size_t(p)].notes) row.default_text += (row.default_text.empty() ? "" : ", ") + std::to_string(note);
    if (row.default_text.empty()) row.default_text = t_.unbound;
    row.listen = [this, p](int) {
      StopListening();
      midi_listen_ = p;
      midi_listen_seen_ = midi_kit::LastHit().count;
      listen_started_ = std::chrono::steady_clock::now();
    };
    row.clear = [this, p](int) {
      std::map<int, int> kept = NotesOf(settings_.o.midi_notes);
      if (p == NoPad()) {
        std::erase_if(kept, [p](const auto& entry) { return entry.second == p; });
      } else {
        TakeNotes(kept, p);
      }
      settings_.o.midi_notes = NotesText(kept);
      Changed();
    };
    rows.push_back(std::move(row));
  }

  // Each pad's own lightest hit; the last of the pads plays nothing.
  for (int p = 0; p + 1 < int(pads.size()); ++p) {
    static constexpr int kOwn[] = {0, 1, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 70, 80, 90, 100};
    ControlRow row;
    row.kind = ControlRow::Kind::kChoice;
    row.id = std::string("midi_velocity_") + pads[size_t(p)].piece;
    if (p == 0) {
      row.group = "Lightest hit of each pad";
      row.group_note = "for a pad that plays too easily, or not easily enough";
    }
    row.label = pads[size_t(p)].label;
    row.desc = "Softer hits on this pad are ignored. Hit it as softly as you play and watch Last hit, above, then choose a "
               "little less. The kit's own is Lightest hit that counts.";
    row.dot = pads[size_t(p)].dot;
    row.wrap = false;
    const auto own_velocity = velocities.find(p);
    int index = 0;
    for (size_t i = 0; i < std::size(kOwn); ++i) {
      row.values.push_back(i == 0 ? "As the kit (" + std::to_string(o.midi_min_velocity) + ")" : std::to_string(kOwn[i]));
      if (own_velocity != velocities.end() && kOwn[i] <= own_velocity->second) index = int(i);
    }
    row.index = index;
    row.default_index = 0;
    row.apply = [this, p](int i) {
      std::map<int, int> kept = VelocitiesOf(settings_.o.midi_pad_velocity);
      kept.erase(p);
      if (i > 0) kept[p] = kOwn[i];
      settings_.o.midi_pad_velocity = VelocitiesText(kept);
      Changed();
    };
    rows.push_back(std::move(row));
  }

  // The same pads in the menus: a button each, apart from what they play in a song.
  for (int c = 0; c < int(std::size(kMenuControls)); ++c) {
    ControlRow row;
    row.kind = ControlRow::Kind::kBind;
    row.id = std::string("midi_menu_") + kMenuControls[c].name;
    if (c == 0) {
      row.section = t_.section_menus;
      row.group = "Menu buttons";
      row.group_note = "a pad keeps what it plays in songs";
    }
    row.label = kMenuControls[c].label;
    row.desc = std::string(kMenuControls[c].desc) + " Assign it and hit a pad, cymbal or pedal.";
    row.slot_name = "Note";
    ControlSlot slot;
    for (const auto& [note, control] : menu_notes) {
      if (control == c) slot.text += (slot.text.empty() ? "" : ", ") + std::to_string(note);
    }
    const bool given = !slot.text.empty();
    row.slots.push_back(slot);
    if (midi_listen_ == kMenuListen + c) row.listening = 0;
    row.listen_text = "Hit the pad\xE2\x80\xA6";
    row.default_text = std::string_view(kMenuControls[c].name) == "Options" ? "44" : t_.unbound;
    row.listen = [this, c](int) {
      StopListening();
      midi_listen_ = kMenuListen + c;
      midi_listen_seen_ = midi_kit::LastHit().count;
      listen_started_ = std::chrono::steady_clock::now();
    };
    if (given) {
      row.clear = [this, c](int) {
        std::map<int, int> kept = MenuNotesOf(settings_.o.midi_menu_notes);
        std::erase_if(kept, [c](const auto& entry) { return entry.second == c; });
        settings_.o.midi_menu_notes = MenuNotesText(kept);
        Changed();
      };
    }
    rows.push_back(std::move(row));
  }
}

void App::OpenMidiTips() {
  OpenInfo("MIDI drums", "Playing with an electronic drum kit",
           "Any kit or drum module that Windows sees as a MIDI device plays Rock Band 4's Drums and Pro Drums.",
           {"Choose the player under Played by, then hit each pad and watch Last hit.",
            "If a pad plays the wrong thing, assign it: choose the row, press A and hit the pad.",
            "To use the kit in the menus, give pads a button under In the menus. They still play notes in songs.",
            "Two notes from one hit, or notes you did not play: use Ignore crosstalk, or raise that pad's lightest hit."});
}

#endif

}  // namespace launcher
