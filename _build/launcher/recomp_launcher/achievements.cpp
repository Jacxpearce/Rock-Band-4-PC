// The game's achievements for the launcher (achievements.h).

#include "achievements.h"

#include "resources.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#include <wincodec.h>
#else
#include "posix.h"
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <map>
#include <string_view>

#include <toml.hpp>

#include "dlc.h"
#include "game.h"
#include "game_process.h"
#include "install.h"
#include "launcher_log.h"
#include "picture.h"
#include "profile_store.h"

namespace launcher {
namespace {

// XLanguage -> the key of its texts in the list.
const char* LanguageKey(uint32_t language) {
  constexpr const char* kKeys[] = {"en", "en", "ja", "de", "fr", "es", "it", "ko", "zh-Hant", "pt", "zh-Hans", "pl", "ru"};
  return language < std::size(kKeys) ? kKeys[language] : "en";
}


#ifdef _WIN32
// A PNG (or any image WIC reads) as RGBA pixels.
bool DecodeImage(IWICImagingFactory* factory, const std::filesystem::path& path, Achievement& out) {
  IWICBitmapDecoder* decoder = nullptr;
  if (FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                &decoder))) {
    return false;
  }
  bool ok = false;
  IWICBitmapFrameDecode* frame = nullptr;
  IWICBitmapSource* converted = nullptr;
  UINT width = 0, height = 0;
  if (SUCCEEDED(decoder->GetFrame(0, &frame)) &&
      SUCCEEDED(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, frame, &converted)) &&
      SUCCEEDED(converted->GetSize(&width, &height)) && width > 0 && height > 0 && width <= 1024 && height <= 1024) {
    out.icon.resize(size_t(width) * height * 4);
    ok = SUCCEEDED(converted->CopyPixels(nullptr, width * 4, UINT(out.icon.size()), out.icon.data()));
    out.icon_width = int(width);
    out.icon_height = int(height);
  }
  if (!ok) {
    out.icon.clear();
  }
  if (converted) converted->Release();
  if (frame) frame->Release();
  decoder->Release();
  return ok;
}
#else
// A PNG as RGBA pixels (picture.cpp's decoder).
bool DecodeImage(const std::filesystem::path& path, Achievement& out) {
  std::optional<Rgba> picture = LoadPicture(path);
  if (!picture || picture->width <= 0 || picture->height <= 0 || picture->width > 1024 || picture->height > 1024) {
    return false;
  }
  out.icon = std::move(picture->pixels);
  out.icon_width = picture->width;
  out.icon_height = picture->height;
  return true;
}
#endif

// A TOML file, or nullopt when it is missing or cannot be parsed (being written).
std::optional<toml::table> ReadToml(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return std::nullopt;
  }
  std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  try {
    return toml::parse(content);
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::filesystem::path FromUtf8(std::string_view path) {
  return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(path.data()), path.size()));
}

}  // namespace

#ifdef GAME_PS4_TITLE_ID
// A PlayStation 4 game's trophies, as the port keeps them (rb4/trophy_list.h in its source):
// - user\trophy\<NP communication ID>\Xml\TROPCONF.XML: the list (<trophy id ttype hidden><name><detail>), made
//   from the port's own table when there is no trophy key, and Icons\TROP<id>.PNG, from the player's game;
// - user\home\1000\trophy\<NP communication ID>.xml: Player 1's copy of it, with unlockstate="true" and
//   timestamp (Unix seconds) on each trophy unlocked.
namespace {

std::string Unescape(std::string_view text) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] != '&') {
      out += text[i];
      continue;
    }
    size_t end = text.find(';', i);
    if (end == std::string_view::npos) {
      out += text[i];
      continue;
    }
    std::string_view entity = text.substr(i + 1, end - i - 1);
    if (entity == "amp") out += '&';
    else if (entity == "lt") out += '<';
    else if (entity == "gt") out += '>';
    else if (entity == "quot") out += '"';
    else if (entity == "apos") out += '\'';
    else if (!entity.empty() && entity[0] == '#') {
      unsigned long code = entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X')
                               ? std::strtoul(std::string(entity.substr(2)).c_str(), nullptr, 16)
                               : std::strtoul(std::string(entity.substr(1)).c_str(), nullptr, 10);
      // UTF-8
      if (code < 0x80) out += char(code);
      else if (code < 0x800) { out += char(0xC0 | (code >> 6)); out += char(0x80 | (code & 0x3F)); }
      else if (code < 0x10000) { out += char(0xE0 | (code >> 12)); out += char(0x80 | ((code >> 6) & 0x3F)); out += char(0x80 | (code & 0x3F)); }
      else { out += char(0xF0 | (code >> 18)); out += char(0x80 | ((code >> 12) & 0x3F)); out += char(0x80 | ((code >> 6) & 0x3F)); out += char(0x80 | (code & 0x3F)); }
    } else {
      out += text.substr(i, end - i + 1);
    }
    i = end;
  }
  return out;
}

std::string Attribute(std::string_view tag, std::string_view name) {
  std::string key = " " + std::string(name) + "=\"";
  size_t at = tag.find(key);
  if (at == std::string_view::npos) return {};
  at += key.size();
  size_t end = tag.find('"', at);
  return end == std::string_view::npos ? std::string() : Unescape(tag.substr(at, end - at));
}

std::string Child(std::string_view body, std::string_view name) {
  std::string open = "<" + std::string(name) + ">";
  size_t at = body.find(open);
  if (at == std::string_view::npos) return {};
  at += open.size();
  size_t end = body.find("</" + std::string(name) + ">", at);
  return end == std::string_view::npos ? std::string() : Unescape(body.substr(at, end - at));
}

struct TrophyNode {
  std::string tag;   // <trophy ...>
  std::string body;  // between it and </trophy>
};

std::vector<TrophyNode> ReadTrophyNodes(const std::filesystem::path& path) {
  std::vector<TrophyNode> nodes;
  std::ifstream file(path, std::ios::binary);
  if (!file) return nodes;
  std::string xml((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  size_t at = 0;
  while ((at = xml.find("<trophy ", at)) != std::string::npos) {
    size_t tag_end = xml.find('>', at);
    if (tag_end == std::string::npos) break;
    TrophyNode node;
    node.tag = xml.substr(at, tag_end - at);
    if (xml[tag_end - 1] != '/') {
      size_t close = xml.find("</trophy>", tag_end);
      if (close == std::string::npos) break;
      node.body = xml.substr(tag_end + 1, close - tag_end - 1);
      at = close;
    } else {
      at = tag_end;
    }
    nodes.push_back(std::move(node));
  }
  return nodes;
}

// The game's user folder, as RB4Native.exe chooses it (src/common/path_util.cpp, Rb4UserDir): user\ next to it when
// that is there; else %APPDATA%\RB4Recomp when an earlier version (0.1.4 to 0.1.7, which made no user\) put the
// player's data there; else user\, which the game makes at its first run.
std::filesystem::path PortUserFolder(const std::filesystem::path& exe_dir) {
  const std::filesystem::path portable = exe_dir / L"user";
  std::error_code ec;
  if (std::filesystem::is_directory(portable, ec)) return portable;
#ifdef _WIN32
  PWSTR appdata = nullptr;
  std::filesystem::path roaming;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_DEFAULT, nullptr, &appdata))) {
    roaming = std::filesystem::path(appdata) / L"RB4Recomp";
  }
  CoTaskMemFree(appdata);
  if (!roaming.empty() && std::filesystem::is_directory(roaming / L"home", ec)) return roaming;
#endif
  return portable;
}

// The trophy folder with a list in it (one per NP communication ID; the game has one).
std::filesystem::path TrophyFolder(const std::filesystem::path& exe_dir) {
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(PortUserFolder(exe_dir) / L"trophy", ec)) {
    if (std::filesystem::exists(entry.path() / L"Xml" / L"TROPCONF.XML", ec)) {
      return entry.path();
    }
  }
  return PortUserFolder(exe_dir) / L"trophy";
}

// The points a grade is worth on the console.
uint32_t GradePoints(char grade) {
  switch (grade) {
    case 'P': return 180;
    case 'G': return 90;
    case 'S': return 30;
    default: return 15;
  }
}

std::optional<Achievements> LoadTrophies(const std::filesystem::path& exe_dir) {
  const std::filesystem::path folder = TrophyFolder(exe_dir);
  std::vector<TrophyNode> list = ReadTrophyNodes(folder / L"Xml" / L"TROPCONF.XML");
  if (list.empty()) return std::nullopt;

  // Player 1's unlocks: id -> Unix seconds.
  std::vector<std::pair<int, uint64_t>> unlocks;
  const std::filesystem::path save =
      PortUserFolder(exe_dir) / L"home" / L"1000" / L"trophy" / (folder.filename().wstring() + L".xml");
  for (const TrophyNode& node : ReadTrophyNodes(save)) {
    if (Attribute(node.tag, "unlockstate") == "true") {
      unlocks.emplace_back(std::atoi(Attribute(node.tag, "id").c_str()),
                           std::strtoull(Attribute(node.tag, "timestamp").c_str(), nullptr, 10));
    }
  }

#ifdef _WIN32
  IWICImagingFactory* factory = nullptr;
  bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
  CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
#endif

  constexpr uint64_t kUnixEpoch = 116'444'736'000'000'000ULL;  // 1970-01-01 in FILETIME units
  Achievements result;
  for (const TrophyNode& node : list) {
    Achievement a;
    const std::string id = Attribute(node.tag, "id");
    a.id = uint32_t(std::atoi(id.c_str()));
    const std::string ttype = Attribute(node.tag, "ttype");
    a.grade = ttype.empty() ? 'B' : ttype[0];
    a.gamerscore = GradePoints(a.grade);
    // Shown while locked unless hidden (the Xbox flag 0x8, achievements.h).
    a.flags = Attribute(node.tag, "hidden") == "yes" ? 0 : 0x8;
    a.label = Child(node.body, "name");
    a.description = Child(node.body, "detail");
    a.unachieved_description = a.description;
    for (const auto& [unlocked_id, seconds] : unlocks) {
      if (unlocked_id == int(a.id)) {
        a.unlocked = kUnixEpoch + seconds * 10'000'000ULL;
        if (a.unlocked == kUnixEpoch) a.unlocked = kUnixEpoch + 1;
      }
    }
    wchar_t icon[16];
    std::swprintf(icon, std::size(icon), L"TROP%03u.PNG", a.id);
#ifdef _WIN32
    if (factory) DecodeImage(factory, folder / L"Icons" / icon, a);
#else
    DecodeImage(folder / L"Icons" / icon, a);
#endif
    result.total_gamerscore += a.gamerscore;
    if (a.unlocked) {
      result.unlocked++;
      result.gamerscore += a.gamerscore;
    }
    result.items.push_back(std::move(a));
  }

#ifdef _WIN32
  if (factory) factory->Release();
  if (com) CoUninitialize();
#endif
  return result;
}

}  // namespace

// Once, at the launcher's start: %APPDATA%\RB4Recomp, where 0.1.4 to 0.1.8 kept the player's data (saves, trophies),
// into user\ next to the game, which the game and the launcher then read (PortUserFolder). Only with no user\ yet: one
// there is newer, and stays. On the same drive a rename; else a copy into user.moving\, renamed user\ once whole, and
// the old folder renamed RB4Recomp.old (kept: nothing is deleted).
void MoveOldUserFolder(const std::filesystem::path& exe_dir) {
#ifdef _WIN32
  std::error_code ec;
  const std::filesystem::path portable = exe_dir / L"user";
  if (std::filesystem::exists(portable, ec)) return;
  PWSTR appdata = nullptr;
  std::filesystem::path roaming;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_DEFAULT, nullptr, &appdata))) {
    roaming = std::filesystem::path(appdata) / L"RB4Recomp";
  }
  CoTaskMemFree(appdata);
  if (roaming.empty() || !std::filesystem::is_directory(roaming / L"home", ec)) return;
  std::filesystem::rename(roaming, portable, ec);
  if (!ec) {
    Log("saves: moved from %%APPDATA%%\\RB4Recomp to user\\");
    return;
  }
  const std::filesystem::path partial = exe_dir / L"user.moving";
  std::filesystem::remove_all(partial, ec);  // a copy an earlier start left unfinished
  ec.clear();
  std::filesystem::copy(roaming, partial, std::filesystem::copy_options::recursive, ec);
  if (!ec) std::filesystem::rename(partial, portable, ec);
  if (ec) {
    Log("saves: not moved from %%APPDATA%%\\RB4Recomp (%s); still read there", ec.message().c_str());
    return;
  }
  std::filesystem::path old = roaming;
  old += L".old";
  std::filesystem::rename(roaming, old, ec);
  Log("saves: copied from %%APPDATA%%\\RB4Recomp to user\\; the old folder %s", ec ? "stays (unused)" : "is RB4Recomp.old");
#else
  (void)exe_dir;
#endif
}

namespace {

// A TOML basic string's contents.
std::string TomlText(std::string_view text) {
  std::string out;
  for (char c : text) {
    switch (c) {
      case '\\': out += "\\\\"; break;
      case '"': out += "\\\""; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          char escaped[8];
          std::snprintf(escaped, sizeof(escaped), "\\u%04X", unsigned(static_cast<unsigned char>(c)));
          out += escaped;
        } else {
          out += c;
        }
    }
  }
  return out;
}

bool WriteIfChanged(const std::filesystem::path& path, const std::string& content) {
  {
    std::ifstream file(path, std::ios::binary);
    std::string existing((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (file && existing == content) return true;
  }
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::filesystem::path temp = path;
  temp += L".tmp";
  {
    std::ofstream file(temp, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file.write(content.data(), std::streamsize(content.size()));
    if (!file) return false;
  }
  std::filesystem::rename(temp, path, ec);
  return !ec;
}

}  // namespace

bool ExportTrophies(const std::filesystem::path& exe_dir, const profiles::Store& store) {
  if (store.read_only || store.root.empty()) return false;
  const std::filesystem::path trophies = TrophyFolder(exe_dir);
  std::vector<TrophyNode> list = ReadTrophyNodes(trophies / L"Xml" / L"TROPCONF.XML");
  if (list.empty()) return false;
  wchar_t title_w[16];
  std::swprintf(title_w, std::size(title_w), L"%08X", game::kTitleId);
  char title[16];
  std::snprintf(title, sizeof(title), "%08X", game::kTitleId);
  const std::filesystem::path to = profiles::GameAchievementsFolder(store, game::kTitleId);
  std::error_code ec;

  // The icons first: a reader that finds the list finds them.
  std::filesystem::create_directories(to / title_w, ec);
  std::string info =
      "# The game's trophies for the launcher's profiles, written by the launcher from the port's list.\n"
      "default_language = \"en\"\n\n";
  for (const TrophyNode& node : list) {
    const uint32_t id = uint32_t(std::atoi(Attribute(node.tag, "id").c_str()));
    const std::string ttype = Attribute(node.tag, "ttype");
    const char grade = ttype.empty() ? 'B' : ttype[0];
    wchar_t icon_w[16];
    std::swprintf(icon_w, std::size(icon_w), L"TROP%03u.PNG", id);
    char icon[16];
    std::snprintf(icon, sizeof(icon), "TROP%03u.PNG", id);
    const std::filesystem::path from_icon = trophies / L"Icons" / icon_w;
    const std::filesystem::path to_icon = to / title_w / icon_w;
    bool has_icon = std::filesystem::exists(from_icon, ec);
    if (has_icon && (!std::filesystem::exists(to_icon, ec) ||
                     std::filesystem::file_size(to_icon, ec) != std::filesystem::file_size(from_icon, ec))) {
      has_icon = std::filesystem::copy_file(from_icon, to_icon, std::filesystem::copy_options::overwrite_existing, ec);
    }
    const std::string name = TomlText(Child(node.body, "name"));
    const std::string detail = TomlText(Child(node.body, "detail"));
    info += "[[achievements]]\n";
    info += "id = " + std::to_string(id) + "\n";
    info += "gamerscore = " + std::to_string(GradePoints(grade)) + "\n";
    info += std::string("grade = \"") + grade + "\"\n";
    info += std::string("flags = ") + (Attribute(node.tag, "hidden") == "yes" ? "0" : "8") + "\n";
    if (has_icon) info += std::string("icon = \"") + title + "/" + icon + "\"\n";
    info += "label = { en = \"" + name + "\" }\n";
    info += "description = { en = \"" + detail + "\" }\n";
    info += "unachieved_description = { en = \"" + detail + "\" }\n\n";
  }
  if (!WriteIfChanged(to / (std::wstring(title_w) + L".info.toml"), info)) return false;

  // Player 1's unlocks, added to the current profile's (the earliest time of each kept).
  const profiles::Profile* profile = store.Current();
  if (!profile) return true;
  constexpr int64_t kUnixEpoch = 116'444'736'000'000'000LL;  // 1970-01-01 in FILETIME units
  const std::filesystem::path unlocks_file = profiles::UnlocksFile(*profile, game::kTitleId);
  std::map<uint32_t, int64_t> unlocks = profiles::Unlocks(unlocks_file);
  bool changed = false;
  const std::filesystem::path save =
      PortUserFolder(exe_dir) / L"home" / L"1000" / L"trophy" / (trophies.filename().wstring() + L".xml");
  for (const TrophyNode& node : ReadTrophyNodes(save)) {
    if (Attribute(node.tag, "unlockstate") != "true") continue;
    const uint32_t id = uint32_t(std::atoi(Attribute(node.tag, "id").c_str()));
    const int64_t seconds = std::strtoll(Attribute(node.tag, "timestamp").c_str(), nullptr, 10);
    const int64_t filetime = seconds > 0 ? kUnixEpoch + seconds * 10'000'000LL : 0;
    auto it = unlocks.find(id);
    if (it == unlocks.end()) {
      unlocks[id] = filetime;
      changed = true;
    } else if (filetime && (!it->second || filetime < it->second)) {
      it->second = filetime;
      changed = true;
    }
  }
  if (changed) {
    std::string content = "# Trophy unlocks - written by the launcher from the game's trophies\n\n";
    for (const auto& [id, filetime] : unlocks) {
      content += "[unlocked." + std::to_string(id) + "]\nfiletime = " + std::to_string(filetime) + "\n\n";
    }
    WriteIfChanged(unlocks_file, content);
  }
  return true;
}
#endif  // GAME_PS4_TITLE_ID

// The game's user data folder: userdata\ next to it, or Documents\<game::kDocumentsFolder> (src/startup.cpp,
// ConfigureUserData).
// The one that has the list.
std::filesystem::path AchievementsFolder(const std::filesystem::path& exe_dir) {
#ifdef GAME_PS4_TITLE_ID
  return TrophyFolder(exe_dir);
#endif
  wchar_t name[16];
  std::swprintf(name, std::size(name), L"%08X.info.toml", game::kTitleId);
  std::error_code ec;
  // RecompLauncher's data folder (gxnova_mode.h): the game's user data is there, and nothing is looked for elsewhere.
  if (const std::filesystem::path data = gxnova::DataUserFolder(); !data.empty()) {
    return data / L"achievements";
  }
  std::filesystem::path portable = exe_dir / L"userdata" / L"achievements";
  if (std::filesystem::exists(portable / name, ec)) {
    return portable;
  }
  std::filesystem::path result;
#ifdef _WIN32
  PWSTR documents = nullptr;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &documents))) {
    std::filesystem::path other = std::filesystem::path(documents) / game::kDocumentsFolder / L"achievements";
    if (std::filesystem::exists(other / name, ec)) {
      result = other;
    }
  }
  CoTaskMemFree(documents);
#else
  // The SDK's default user data folder on Linux (~/.local/share/<name>).
  std::filesystem::path other = posix::DataHome() / game::kDocumentsFolder / "achievements";
  if (std::filesystem::exists(other / name, ec)) {
    result = other;
  }
#endif
  return result.empty() ? portable : result;
}

std::optional<Achievements> LoadAchievements(const std::filesystem::path& exe_dir, uint32_t language) {
#ifdef GAME_PS4_TITLE_ID
  (void)language;
  return LoadTrophies(exe_dir);
#endif
  // The unlocks: the profile's the game runs with (profile_store.h), else the installation's.
  std::filesystem::path folder = AchievementsFolder(exe_dir);
  wchar_t title[16];
  std::swprintf(title, std::size(title), L"%08X", game::kTitleId);
  std::filesystem::path unlocks = folder / (std::wstring(title) + L".toml");
  if (std::optional<profiles::GameProfile> profile = profiles::ForGame(GameUserDataFolder(exe_dir))) {
    unlocks = profile->folder / L"achievements" / (std::wstring(title) + L".toml");
  }
  return LoadAchievementsFrom(folder, game::kTitleId, unlocks, language);
}

std::optional<Achievements> LoadAchievementsFrom(const std::filesystem::path& folder, uint32_t title_id,
                                                 const std::filesystem::path& unlocks_file, uint32_t language) {
  wchar_t title[16];
  std::swprintf(title, std::size(title), L"%08X", title_id);
  std::optional<toml::table> read = ReadToml(folder / (std::wstring(title) + L".info.toml"));
  if (!read) {
    return std::nullopt;
  }
  const toml::table& info = *read;
  const toml::array* list = info["achievements"].as_array();
  if (!list) {
    return std::nullopt;
  }

  // The texts: the launcher's language, else the game's default, else English, else any.
  std::string wanted = LanguageKey(language);
  std::string fallback = info["default_language"].value_or<std::string>("en");
  auto text = [&](const toml::table& achievement, const char* field) -> std::string {
    const toml::table* texts = achievement[field].as_table();
    if (!texts) {
      return {};
    }
    for (const std::string& key : {wanted, fallback, std::string("en")}) {
      if (auto value = (*texts)[key].value<std::string>()) {
        return *value;
      }
    }
    for (const auto& [key, value] : *texts) {
      if (auto string = value.value<std::string>()) {
        return *string;
      }
    }
    return {};
  };

  toml::table unlocks = ReadToml(unlocks_file).value_or(toml::table{});  // none yet
  const toml::table* unlocked = unlocks["unlocked"].as_table();

#ifdef _WIN32
  HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  IWICImagingFactory* factory = nullptr;
  CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
#else
  const bool factory = true;
#endif

  Achievements result;
  for (const toml::node& node : *list) {
    const toml::table* entry = node.as_table();
    if (!entry) {
      continue;
    }
    Achievement a;
    a.id = uint32_t((*entry)["id"].value_or<int64_t>(0));
    a.gamerscore = uint32_t((*entry)["gamerscore"].value_or<int64_t>(0));
    a.flags = uint32_t((*entry)["flags"].value_or<int64_t>(0));
    // A PlayStation 4 trophy's grade (ExportTrophies).
    if (auto grade = (*entry)["grade"].value<std::string>(); grade && !grade->empty()) a.grade = (*grade)[0];
    a.label = text(*entry, "label");
    a.description = text(*entry, "description");
    a.unachieved_description = text(*entry, "unachieved_description");
    if (unlocked) {
      if (const toml::table* unlock = (*unlocked)[std::to_string(a.id)].as_table()) {
        a.unlocked = uint64_t((*unlock)["filetime"].value_or<int64_t>(0));
        if (!a.unlocked) {
          a.unlocked = 1;  // unlocked at an unknown time
        }
      }
    }
    if (auto icon = (*entry)["icon"].value<std::string>(); icon && factory) {
      std::filesystem::path path = folder / FromUtf8(*icon);
      // Only inside the achievements folder.
      std::filesystem::path relative = path.lexically_normal().lexically_relative(folder.lexically_normal());
      if (!relative.empty() && *relative.begin() != L"..") {
#ifdef _WIN32
        DecodeImage(factory, path, a);
#else
        DecodeImage(path, a);
#endif
      }
    }
    result.total_gamerscore += a.gamerscore;
    if (a.unlocked) {
      ++result.unlocked;
      result.gamerscore += a.gamerscore;
    }
    result.items.push_back(std::move(a));
  }
#ifdef _WIN32
  if (factory) {
    factory->Release();
  }
  if (SUCCEEDED(com)) {
    CoUninitialize();
  }
#endif
  return result;
}

std::optional<GameIcon> FindGameIcon(const std::filesystem::path& exe_dir) {
  GameIcon icon;
  // The project's own icon, embedded in the launcher (IDR_GAME_ICON), before any picture from the game's files.
#ifdef _WIN32
  if (HRSRC info = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_GAME_ICON), MAKEINTRESOURCEW(10))) {  // RT_RCDATA
    if (HGLOBAL data = LoadResource(nullptr, info)) {
      const auto* bytes = static_cast<const uint8_t*>(LockResource(data));
      if (bytes) icon.png.assign(bytes, bytes + SizeofResource(nullptr, info));
    }
  }
#else
  if (std::string_view data = posix::Resource(IDR_GAME_ICON); !data.empty()) {
    icon.png.assign(reinterpret_cast<const uint8_t*>(data.data()),
                    reinterpret_cast<const uint8_t*>(data.data()) + data.size());
  }
#endif
  if (std::filesystem::path game_files = GameFilesFolder(exe_dir); icon.png.empty() && !game_files.empty()) {
    icon.png = PackageTitleThumbnail(game_files / L"nxeart");
  }
  if (icon.png.empty()) {
    wchar_t title[16];
    std::swprintf(title, std::size(title), L"%08X", game::kTitleId);
    std::ifstream file(AchievementsFolder(exe_dir) / title / L"title.png", std::ios::binary);
    icon.png.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  }
  std::optional<Rgba> picture = DecodePicture(icon.png);
  if (!picture) {
    return std::nullopt;
  }
  icon.picture = std::move(*picture);
  return icon;
}

bool WriteAchievementList(const std::filesystem::path& exe_dir) {
#ifdef GAME_PS4_TITLE_ID
  // The port writes the trophy list each time the game starts; nothing to ask for.
  (void)exe_dir;
  return false;
#endif
  std::filesystem::path game = exe_dir / game::kRecompExecutable;
#ifndef _WIN32
  posix::Child child;
  posix::Child::Options options;
  options.folder = exe_dir;
  options.quiet = true;
  std::string error;
  if (!child.Start(game, {"--achievements_cache_only=true"}, options, &error)) {
    Log("achievements: the game could not be started to write their list (%s)", error.c_str());
    return false;
  }
  Log("achievements: the game writes their list (process %u)", child.id());
  if (!child.Wait(30000)) {
    Log("achievements: the game did not finish in 30 s: stopped");
    child.Kill();
    child.Wait(5000);
  } else {
    Log("achievements: the list written");
  }
  return true;
#else
  std::wstring command_line = GameCommandLine(game) + L" --achievements_cache_only=true";
  STARTUPINFOW startup = {sizeof(startup)};
  PROCESS_INFORMATION process = {};
  if (!CreateProcessW(game.c_str(), command_line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                      exe_dir.c_str(), &startup, &process)) {
    Log("achievements: the game could not be started to write their list (%lu)", GetLastError());
    return false;
  }
  CloseHandle(process.hThread);
  Log("achievements: the game writes their list (process %lu)", process.dwProcessId);
  if (WaitForSingleObject(process.hProcess, 30000) != WAIT_OBJECT_0) {
    Log("achievements: the game did not finish in 30 s: stopped");
    TerminateProcess(process.hProcess, 1);
    WaitForSingleObject(process.hProcess, 5000);
  } else {
    Log("achievements: the list written");
  }
  CloseHandle(process.hProcess);
  return true;
#endif
}

std::string FormatDate(uint64_t filetime, uint32_t language) {
  constexpr uint64_t kUnixEpoch = 116'444'736'000'000'000ULL;  // 1970-01-01 in FILETIME units (100 ns)
  if (filetime < kUnixEpoch) {
    return {};
  }
  std::time_t seconds = std::time_t((filetime - kUnixEpoch) / 10'000'000ULL);
  std::tm local = {};
  if (localtime_s(&local, &seconds) != 0) {
    return {};
  }
  char text[32];
  if (language == 1) {  // English: month first
    std::snprintf(text, sizeof(text), "%02d/%02d/%04d", local.tm_mon + 1, local.tm_mday, local.tm_year + 1900);
  } else if (language == 3) {  // German
    std::snprintf(text, sizeof(text), "%02d.%02d.%04d", local.tm_mday, local.tm_mon + 1, local.tm_year + 1900);
  } else {
    std::snprintf(text, sizeof(text), "%02d/%02d/%04d", local.tm_mday, local.tm_mon + 1, local.tm_year + 1900);
  }
  return text;
}

}  // namespace launcher
