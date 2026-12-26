// A venue for a converted song (convert.cpp, on Linux): the camera cuts and the stage's lights, as a Rock Band 3 VENUE
// track in the Onyx project's MIDI file.
//
// On Windows Onyx has Magma (Harmonix's song compiler, a Windows program) make it. Without Magma Onyx leaves the stage
// dark, in black and white, seen by one camera for the whole song, unless the song's MIDI file has a venue of its own.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace launcher {

// The MIDI file with a VENUE track added, made from its sections, time signatures and tempos (the same for the same
// song every time). As it was when it has a VENUE track already. False with `error` set when it is no MIDI file this
// reads.
bool AddVenue(std::vector<uint8_t>& midi, std::string& error);
// The same for a file, written only when it changed.
bool AddVenueToFile(const std::filesystem::path& midi, std::string& error);

}  // namespace launcher
