// The Clone Hero library of a PlayStation 4 game: see clone_hero_library.h.

#include "clone_hero_library.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>

#include "dlc.h"
#include "launcher_log.h"

namespace launcher {
namespace {

namespace fs = std::filesystem;

std::string Utf8(const fs::path& path) {
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
}

fs::path PathOfUtf8(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())); }

// What a song is now: a .sng's size and time; a folder's files' count, sizes and newest time (its chart, ini, audio).
std::string Stamp(const ConvertSource& source) {
  std::error_code ec;
  uint64_t count = 0, bytes = 0;
  int64_t newest = 0;
  auto add = [&](const fs::path& file) {
    std::error_code file_ec;
    const auto size = fs::file_size(file, file_ec);
    const auto time = fs::last_write_time(file, file_ec);
    if (file_ec) return;
    ++count;
    bytes += size;
    newest = std::max<int64_t>(newest, time.time_since_epoch().count());
  };
  if (source.sng) {
    add(source.path);
  } else {
    for (fs::directory_iterator it(source.path, ec), end; !ec && it != end; it.increment(ec)) {
      if (it->is_regular_file(ec)) add(it->path());
    }
  }
  char text[96];
  std::snprintf(text, sizeof(text), "%llu:%llu:%lld", (unsigned long long)count, (unsigned long long)bytes,
                (long long)newest);
  return text;
}

// The index (clone_hero\index.txt): "stamp<TAB>add-on folder<TAB>song path" a line; the folder empty for a song that
// failed.
struct Entry {
  std::string stamp, folder;
};
using Index = std::map<std::string, Entry>;  // by the song's path (UTF-8)

fs::path IndexPath(const fs::path& exe_dir) { return CloneHeroData(exe_dir) / "index.txt"; }

Index LoadIndex(const fs::path& exe_dir) {
  Index index;
  std::ifstream in(IndexPath(exe_dir), std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t a = line.find('\t');
    const size_t b = a == std::string::npos ? a : line.find('\t', a + 1);
    if (b == std::string::npos) continue;
    index[line.substr(b + 1)] = {line.substr(0, a), line.substr(a + 1, b - a - 1)};
  }
  return index;
}

void SaveIndex(const fs::path& exe_dir, const Index& index) {
  std::error_code ec;
  fs::create_directories(CloneHeroData(exe_dir), ec);
  const fs::path path = IndexPath(exe_dir);
  fs::path part = path;
  part += ".part";
  {
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    for (const auto& [song, entry] : index) out << entry.stamp << '\t' << entry.folder << '\t' << song << '\n';
  }
  fs::rename(part, path, ec);
}

// A song's add-on, wherever the game's add-ons folders have it (addcont\<title ID>\<source>\<folder>), and its stems
// (not when the song was just made again).
void RemoveSong(const fs::path& exe_dir, const std::string& song, const std::string& folder, bool stems = true) {
  std::error_code ec;
  if (!folder.empty()) {
    const fs::path name = PathOfUtf8(folder);
    for (const fs::path& top : {DlcFolder(exe_dir), DisabledDlcFolder(exe_dir)}) {
      fs::remove_all(top / name, ec);
      for (fs::directory_iterator it(top, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code inner;
        if (!it->is_directory(inner) || fs::exists(it->path() / "sce_sys" / "param.sfo", inner)) continue;
        if (fs::is_directory(it->path() / name, inner)) {
          fs::remove_all(it->path() / name, inner);
          if (fs::is_empty(it->path(), inner)) fs::remove(it->path(), inner);
        }
      }
    }
  }
  if (stems) fs::remove_all(CloneHeroData(exe_dir) / "stems" / CloneHeroKey(PathOfUtf8(song)), ec);
  Log("clone hero: %s removed (add-on %s)", song.c_str(), folder.empty() ? "none" : folder.c_str());
}

}  // namespace

fs::path CloneHeroFolder(const fs::path& exe_dir) {
  std::ifstream in(exe_dir / "rb4_clone_hero.txt", std::ios::binary);
  std::string line;
  std::getline(in, line);
  while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
  return line.empty() ? fs::path() : PathOfUtf8(line);
}

void SaveCloneHeroFolder(const fs::path& exe_dir, const fs::path& folder) {
  std::ofstream(exe_dir / "rb4_clone_hero.txt", std::ios::binary | std::ios::trunc) << Utf8(folder) << '\n';
}

fs::path CloneHeroData(const fs::path& exe_dir) { return exe_dir / "clone_hero"; }

std::string CloneHeroKey(const fs::path& song) {
  uint64_t hash = 1469598103934665603ull;  // FNV-1a
  for (const char c : Utf8(song)) hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
  char text[17];
  std::snprintf(text, sizeof(text), "%016llx", (unsigned long long)hash);
  return text;
}

CloneHeroScan ScanCloneHero(const fs::path& exe_dir) {
  CloneHeroScan scan;
  const fs::path folder = CloneHeroFolder(exe_dir);
  std::error_code ec;
  if (folder.empty()) return scan;
  if (!fs::is_directory(folder, ec)) {
    scan.available = false;
    Log("clone hero: %s is not there: nothing made or removed", Utf8(folder).c_str());
    return scan;
  }
  Index index = LoadIndex(exe_dir);
  std::set<std::string> seen;
  for (ConvertSource& source : FindConvertSources(folder)) {
    if (source.con) continue;  // Rock Band 3 packages: the Convert column's
    const std::string key = Utf8(source.path);
    seen.insert(key);
    const auto it = index.find(key);
    if (it != index.end() && it->second.stamp == Stamp(source)) {
      ++scan.known;
      continue;
    }
    scan.to_make.push_back(std::move(source));
  }
  for (auto it = index.begin(); it != index.end();) {
    if (seen.count(it->first)) {
      ++it;
      continue;
    }
    RemoveSong(exe_dir, it->first, it->second.folder);
    ++scan.removed;
    it = index.erase(it);
  }
  SaveIndex(exe_dir, index);
  Log("clone hero: %s: %d to make, %d made before, %d removed", Utf8(folder).c_str(), int(scan.to_make.size()),
      scan.known, scan.removed);
  return scan;
}

void SaveCloneHeroIndex(const fs::path& exe_dir, const Conversion::Progress& made) {
  Index index = LoadIndex(exe_dir);
  for (const Conversion::Song& song : made.songs) {
    const std::string key = Utf8(song.source.path);
    if (song.state == Conversion::SongState::kDone) {
      // A song made again under another add-on name: its earlier add-on goes.
      const auto it = index.find(key);
      if (it != index.end() && !it->second.folder.empty() && it->second.folder != song.output) {
        RemoveSong(exe_dir, key, it->second.folder, false);
      }
      index[key] = {Stamp(song.source), song.output};
    } else if (song.state == Conversion::SongState::kFailed) {
      index[key] = {Stamp(song.source), ""};
    }
  }
  SaveIndex(exe_dir, index);
}

}  // namespace launcher
