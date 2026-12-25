// The PC's MIDI inputs, for the Controls tab's MIDI drums (page_midi.cpp): their names, and the hits a kit sends while
// its rows are on screen. The game reads the kit itself (src/input/midi_drums.cpp); Windows gives an input to one program
// at a time on some drivers, so the launcher lets it go when the rows are left or the game runs.

#pragma once

#include <string>
#include <vector>

namespace launcher::midi_kit {

struct Hit {
  unsigned count = 0;  // hits so far; the same number: nothing new
  int note = 0;
  int velocity = 0;
};

// Windows' MIDI calls are made on a thread: the first one can take ten seconds.
std::vector<std::string> Inputs();  // read again once a second while asked for
bool Looking();                     // the first reading is not done
// The rows are on screen this frame: the inputs whose name contains `device` ("" for all) are listened to.
void Listen(const std::string& device);
bool Open();      // listening
bool Blocked();   // an input that another program holds
Hit LastHit();
std::vector<Hit> Together();  // the last hit and those within 30 ms before it: what one stroke set off, in order
void EndFrame(bool game_running);  // stops listening once the rows are gone or the game runs

}  // namespace launcher::midi_kit
