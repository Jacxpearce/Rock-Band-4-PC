// A venue for a converted song (venue.h).

#include "venue.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>

namespace launcher {
namespace {

struct Reader {
  const uint8_t* at;
  const uint8_t* end;
  bool ok = true;

  uint8_t Byte() {
    if (at >= end) {
      ok = false;
      return 0;
    }
    return *at++;
  }
  uint32_t Number(int bytes) {  // big-endian
    uint32_t value = 0;
    while (bytes-- > 0) value = value << 8 | Byte();
    return value;
  }
  uint32_t Length() {  // MIDI's variable-length number: 4 bytes at most
    uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
      const uint8_t byte = Byte();
      value = value << 7 | (byte & 0x7F);
      if (!(byte & 0x80)) return value;
    }
    ok = false;
    return 0;
  }
  void Skip(size_t bytes) {
    if (bytes > size_t(end - at)) {
      ok = false;
      at = end;
    } else {
      at += bytes;
    }
  }
};

// What a venue is made from. Times are ticks.
struct Song {
  uint32_t beat = 480;                                // a quarter note
  std::map<uint32_t, uint32_t> tempos;                // microseconds per quarter note
  std::map<uint32_t, std::pair<int, int>> measures;   // time signatures
  std::map<uint32_t, std::string> sections;           // lower case
  uint32_t end = 0;                                   // the last note's
  bool has_venue = false;
};

// "[section Chorus 1]", "[prc_chorus_1]" -> "chorus 1", "chorus_1"; empty for any other text.
std::string SectionName(std::string text) {
  for (char& c : text) c = char(std::tolower(static_cast<unsigned char>(c)));
  for (const char* start : {"[section ", "[prc_", "section "}) {
    if (text.rfind(start, 0) != 0) continue;
    text = text.substr(std::strlen(start));
    if (!text.empty() && text.back() == ']') text.pop_back();
    return text.empty() ? " " : text;
  }
  return {};
}

bool ReadTrack(Reader in, Song& song) {
  uint32_t time = 0;
  uint8_t status = 0;
  std::string name;
  bool events = false;
  while (in.ok && in.at < in.end) {
    time += in.Length();
    if (!in.ok) break;
    if (in.at < in.end && (*in.at & 0x80)) status = in.Byte();
    if (status == 0xFF) {
      const uint8_t type = in.Byte();
      const uint32_t length = in.Length();
      const uint8_t* data = in.at;
      in.Skip(length);
      if (!in.ok) break;
      status = 0;  // no running status after it
      const std::string text(reinterpret_cast<const char*>(data), length);
      if (type == 0x2F) return true;
      if (type == 0x03 && name.empty()) {
        name = text;
        events = name == "EVENTS";
        if (name == "VENUE") song.has_venue = true;
      } else if (type == 0x51 && length == 3) {
        const uint32_t tempo = uint32_t(data[0]) << 16 | uint32_t(data[1]) << 8 | data[2];
        if (tempo) song.tempos[time] = tempo;
      } else if (type == 0x58 && length >= 2 && data[0] > 0 && data[1] <= 6) {
        song.measures[time] = {data[0], 1 << data[1]};
      } else if (events && type >= 0x01 && type <= 0x07) {
        const std::string section = SectionName(text);
        if (!section.empty()) song.sections[time] = section;
      }
    } else if (status == 0xF0 || status == 0xF7) {
      in.Skip(in.Length());
      status = 0;
    } else if (status >= 0x80 && status < 0xF0) {
      const uint8_t kind = status & 0xF0;
      in.Skip(kind == 0xC0 || kind == 0xD0 ? 1 : 2);
      if (kind == 0x80 || kind == 0x90) song.end = std::max(song.end, time);
    } else {
      return false;
    }
  }
  return in.ok;
}

template <typename T>
T At(const std::map<uint32_t, T>& changes, uint32_t time, T otherwise) {
  auto it = changes.upper_bound(time);
  return it == changes.begin() ? otherwise : std::prev(it)->second;
}

bool Has(const std::string& text, const char* word) { return text.find(word) != std::string::npos; }

// The venue's texts by time. Shots and lights are Rock Band 3's; none with a keyboard player, whom Rock Band 4 has not.
std::multimap<uint32_t, std::string> MakeVenue(const Song& song) {
  // From one shot to the next the picture changes its player and its distance.
  static const char* const kShots[] = {
      "coop_front_near",      "coop_g_near",    "coop_all_far",         "coop_v_near",  "coop_d_near",
      "coop_b_near",          "coop_all_near",  "coop_g_closeup_hand",  "coop_gv_near", "coop_d_behind",
      "coop_v_closeup",       "coop_all_far",   "coop_bg_near",         "coop_d_closeup_head",
      "coop_b_closeup_hand",  "coop_all_behind", "coop_g_closeup_head", "coop_bv_near", "coop_front_behind"};
  constexpr size_t kCount = std::size(kShots);
  constexpr double kShortest = 3.0;       // seconds a shot stays at the least
  constexpr uint32_t kLightMeasures = 16;  // a song without sections: its lights change this often

  std::multimap<uint32_t, std::string> venue;
  venue.emplace(0, "[lighting (intro)]");
  venue.emplace(0, "[ProFilm_a.pp]");
  venue.emplace(0, "[coop_all_far]");
  size_t shot = song.end / std::max(1u, song.beat);  // songs do not all start with the same shots
  std::string lights = "intro";
  auto section = song.sections.begin();
  double since_cut = 0.0;
  uint32_t measure = 0;
  for (uint32_t time = 0; time < song.end; ++measure) {
    const auto [count, unit] = At(song.measures, time, std::pair<int, int>(4, 4));
    const uint32_t length = std::max(1u, uint32_t(uint64_t(song.beat) * 4 * uint32_t(count) / uint32_t(unit)));
    // A section starts in this measure (or on its first beat): new lights, and the whole stage.
    std::string name;
    for (; section != song.sections.end() && section->first < time + length; ++section) name = section->second;
    std::string next;
    if (!name.empty()) {
      next = Has(name, "chorus") ? "chorus" : Has(name, "solo") ? "frenzy" : Has(name, "intro") ? "intro" : "verse";
    } else if (song.sections.empty() && measure > 0 && measure % kLightMeasures == 0) {
      next = lights == "verse" ? "chorus" : "verse";
    }
    const bool new_lights = !next.empty() && time > 0;
    if (new_lights) {
      lights = next;
      venue.emplace(time, "[lighting (" + lights + ")]");
    }
    if (time > 0 && since_cut >= kShortest) {
      const char* picked = new_lights ? "coop_all_far" : kShots[shot++ % kCount];
      if (!new_lights && std::strcmp(picked, "coop_all_far") == 0) picked = kShots[shot++ % kCount];
      venue.emplace(time, std::string("[") + picked + "]");
      since_cut = 0.0;
      // The verse's and the chorus's lights are steps the venue moves through.
      if (!new_lights && (lights == "verse" || lights == "chorus")) venue.emplace(time, "[next]");
    }
    since_cut += double(length) / song.beat * At(song.tempos, time, 500000u) / 1e6;
    time += length;
  }
  return venue;
}

void PutLength(std::vector<uint8_t>& out, uint32_t value) {
  uint8_t bytes[5];
  int count = 0;
  do {
    bytes[count++] = value & 0x7F;
    value >>= 7;
  } while (value);
  while (count-- > 0) out.push_back(uint8_t(bytes[count] | (count ? 0x80 : 0)));
}

void PutText(std::vector<uint8_t>& out, uint32_t delta, uint8_t type, const std::string& text) {
  PutLength(out, delta);
  out.push_back(0xFF);
  out.push_back(type);
  PutLength(out, uint32_t(text.size()));
  out.insert(out.end(), text.begin(), text.end());
}

}  // namespace

bool AddVenue(std::vector<uint8_t>& midi, std::string& error) {
  error = "its MIDI file could not be read";
  Reader in{midi.data(), midi.data() + midi.size()};
  if (midi.size() < 14 || std::memcmp(midi.data(), "MThd", 4) != 0) return false;
  in.Skip(4);
  const uint32_t header = in.Number(4);
  const uint32_t format = in.Number(2);
  const uint32_t tracks = in.Number(2);
  const uint32_t division = in.Number(2);
  if (header < 6 || format != 1 || tracks == 0xFFFF || division == 0 || (division & 0x8000)) return false;
  in.Skip(header - 6);
  Song song;
  song.beat = division;
  for (uint32_t i = 0; i < tracks; ++i) {
    const uint8_t* chunk = in.at;
    in.Skip(4);
    const uint32_t length = in.Number(4);
    const uint8_t* data = in.at;
    in.Skip(length);
    if (!in.ok) return false;
    if (std::memcmp(chunk, "MTrk", 4) != 0) {
      --i;  // another kind of chunk: not one of the tracks counted
      continue;
    }
    if (!ReadTrack(Reader{data, data + length}, song)) return false;
  }
  if (song.end / song.beat > 100000) return false;  // no song: over ten hours of 160 beats a minute
  error.clear();
  if (song.has_venue || song.end == 0) return true;

  std::vector<uint8_t> track;
  PutText(track, 0, 0x03, "VENUE");
  uint32_t last = 0;
  for (const auto& [time, text] : MakeVenue(song)) {
    PutText(track, time - last, 0x01, text);
    last = time;
  }
  PutText(track, 0, 0x2F, {});  // the track's end

  const size_t end = size_t(in.at - midi.data());
  std::vector<uint8_t> chunk = {'M', 'T', 'r', 'k'};
  for (int shift = 24; shift >= 0; shift -= 8) chunk.push_back(uint8_t(track.size() >> shift));
  chunk.insert(chunk.end(), track.begin(), track.end());
  midi.insert(midi.begin() + ptrdiff_t(end), chunk.begin(), chunk.end());
  midi[10] = uint8_t((tracks + 1) >> 8);
  midi[11] = uint8_t(tracks + 1);
  return true;
}

bool AddVenueToFile(const std::filesystem::path& path, std::string& error) {
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> midi((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  in.close();
  const size_t before = midi.size();
  if (!AddVenue(midi, error)) return false;
  if (midi.size() == before) return true;
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(midi.data()), std::streamsize(midi.size()));
  out.close();
  if (!out) error = "its MIDI file could not be written";
  return bool(out);
}

}  // namespace launcher
