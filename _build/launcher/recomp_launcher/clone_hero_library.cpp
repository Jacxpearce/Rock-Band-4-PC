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

// What a song is now: a .sng's size and time; a folder's files' count, sizes and newest time (its chart, ini, audio),
// and what ForgeTool makes of it (kMade): a song made by an older ForgeTool is made again once.
constexpr const char* kMade = "enc1";  // audio encoded (stem moggs no longer play), with band animation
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
  std::snprintf(text, sizeof(text), "%llu:%llu:%lld:%s", (unsigned long long)count, (unsigned long long)bytes,
                (long long)newest, kMade);
  return text;
}

// The index (clone_hero\index.txt): "stamp<TAB>add-on folder<TAB>source code<TAB>song path" a line; the folder empty
// for a song that failed. (Lines of 0.4.9 had no source code: Clone Hero's.)
struct Entry {
  std::string stamp, folder, origin = "clone_hero";
};
using Index = std::map<std::string, Entry>;  // by the song's path (UTF-8)

fs::path IndexPath(const fs::path& exe_dir) { return CloneHeroData(exe_dir) / "index.txt"; }

Index LoadIndex(const fs::path& exe_dir) {
  Index index;
  std::ifstream in(IndexPath(exe_dir), std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::vector<std::string> fields;
    for (size_t at = 0;;) {
      const size_t tab = line.find('\t', at);
      fields.push_back(line.substr(at, tab == std::string::npos ? std::string::npos : tab - at));
      if (tab == std::string::npos) break;
      at = tab + 1;
    }
    if (fields.size() == 3) index[fields[2]] = {fields[0], fields[1]};
    if (fields.size() == 4) index[fields[3]] = {fields[0], fields[1], fields[2]};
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
    for (const auto& [song, entry] : index) {
      out << entry.stamp << '\t' << entry.folder << '\t' << entry.origin << '\t' << song << '\n';
    }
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

std::map<std::string, std::string> CloneHeroSources(const fs::path& exe_dir) {
  std::map<std::string, std::string> sources;
  std::ifstream in(CloneHeroData(exe_dir) / "sources.txt", std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t tab = line.find('\t');
    if (tab != std::string::npos && tab + 1 < line.size()) sources[line.substr(0, tab)] = line.substr(tab + 1);
  }
  return sources;
}

void SaveCloneHeroSources(const fs::path& exe_dir, const std::map<std::string, std::string>& sources) {
  std::error_code ec;
  fs::create_directories(CloneHeroData(exe_dir), ec);
  std::ofstream out(CloneHeroData(exe_dir) / "sources.txt", std::ios::binary | std::ios::trunc);
  for (const auto& [folder, name] : sources) {
    const auto [code, shown] = CloneHeroSourceOf(name);
    if (code == "clone_hero") continue;  // empty or Clone Hero itself: nothing to keep
    out << folder << '\t' << name << '\n';
    SaveSourceName(exe_dir, code, shown);  // the name the game's song list shows
  }
}

std::vector<std::string> CloneHeroTopFolders(const fs::path& exe_dir) {
  std::vector<std::string> folders;
  std::error_code ec;
  for (fs::directory_iterator it(CloneHeroFolder(exe_dir), ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code inner;
    if (it->is_directory(inner)) folders.push_back(Utf8(it->path().filename()));
  }
  std::sort(folders.begin(), folders.end());
  return folders;
}

std::pair<std::string, std::string> CloneHeroSourceOf(std::string name) {
  while (!name.empty() && name.back() == ' ') name.pop_back();
  while (!name.empty() && name.front() == ' ') name.erase(name.begin());
  std::string code = SourceCode(name);
  KnownSource(name, &code, &name);
  if (code.empty()) return {"clone_hero", "Clone Hero"};
  return {code, name};
}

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
  const std::map<std::string, std::string> sources = CloneHeroSources(exe_dir);
  std::set<std::string> seen;
  for (ConvertSource& source : FindConvertSources(folder)) {
    if (source.con) continue;  // Rock Band 3 packages: the Convert column's
    const std::string key = Utf8(source.path);
    seen.insert(key);
    // Its source: its top-level folder's, else Clone Hero.
    const fs::path relative = source.path.lexically_relative(folder);
    const auto top = relative.empty() || relative.begin() == relative.end() ? sources.end()
                                                                              : sources.find(Utf8(*relative.begin()));
    source.origin = CloneHeroSourceOf(top == sources.end() ? std::string() : top->second).first;
    const auto it = index.find(key);
    if (it != index.end() && it->second.stamp == Stamp(source)) {
      // Only its source changed: the made add-on takes it (nothing made again); a song that failed keeps failing.
      if (it->second.origin != source.origin &&
          (it->second.folder.empty() || ChangeSongOrigin(exe_dir, it->second.folder, source.origin))) {
        it->second.origin = source.origin;
      }
      if (it->second.origin == source.origin) {
        ++scan.known;
        continue;
      }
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
      index[key] = {Stamp(song.source), song.output, song.source.origin};
    } else if (song.state == Conversion::SongState::kFailed) {
      index[key] = {Stamp(song.source), "", song.source.origin};
    }
  }
  SaveIndex(exe_dir, index);
}

}  // namespace launcher
