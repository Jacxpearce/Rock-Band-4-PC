// The launcher's first run (install.h).

#include "install.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#else
#include <strings.h>

#include "posix.h"
#endif

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string_view>
#include <vector>

#include "game.h"

namespace launcher {
namespace {

// Whether `folder` is inside the repository the build was made from (the parent of its assets\ folder): a
// development build run from out\build\. A copy anywhere else (a release package, an installation) is not, even
// on the machine that built it.
bool InsideRepository(const std::filesystem::path& folder, const std::filesystem::path& repository_assets) {
  std::error_code ec;
  auto normal = [&ec](const std::filesystem::path& p) {
    std::wstring s = std::filesystem::weakly_canonical(p, ec).generic_wstring();
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
    if (!s.empty() && s.back() != L'/') s += L'/';
    return s;
  };
  std::wstring root = normal(repository_assets.parent_path());
  std::wstring inside = normal(folder);
  return root.size() > 1 && inside.compare(0, root.size(), root) == 0;
}

std::string Utf8(const std::wstring& text) {
#ifndef _WIN32
  return posix::Utf8(text);
#else
  if (text.empty()) return {};
  int length = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), int(text.size()), nullptr, 0, nullptr, nullptr);
  std::string out(size_t(length), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text.c_str(), int(text.size()), out.data(), length, nullptr, nullptr);
  return out;
#endif
}

std::string SystemMessage(unsigned long code) {
#ifndef _WIN32
  return posix::ErrorText(int(code));
#else
  wchar_t* buffer = nullptr;
  DWORD length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                nullptr, DWORD(code), 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
  std::wstring text = length ? std::wstring(buffer, length) : L"Error " + std::to_wstring(code);
  LocalFree(buffer);
  while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r' || text.back() == L'.')) text.pop_back();
  return Utf8(text);
#endif
}

std::filesystem::path FromUtf8(const std::string& path) {
  return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(path.data()), path.size()));
}

#ifdef _WIN32
struct Handle {
  HANDLE h = INVALID_HANDLE_VALUE;
  ~Handle() {
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  }
};
#endif


// The package header's fields (big-endian): the magic, the content type (0x344), the content size (0x34C) and the
// title ID (0x360, in the execution info).
struct PackageHeader {
  uint32_t content_type = 0;
  uint64_t content_size = 0;
  uint32_t title_id = 0;
};

uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

bool ReadPackageHeader(const std::filesystem::path& path, PackageHeader& header) {
  uint8_t data[0x400];
#ifdef _WIN32
  Handle file;
  file.h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (file.h == INVALID_HANDLE_VALUE) return false;
  DWORD read = 0;
  if (!::ReadFile(file.h, data, sizeof(data), &read, nullptr) || read != sizeof(data)) return false;
#else
  std::ifstream file(path, std::ios::binary);
  if (!file.read(reinterpret_cast<char*>(data), sizeof(data))) return false;
#endif
  if (std::memcmp(data, "LIVE", 4) != 0 && std::memcmp(data, "PIRS", 4) != 0 && std::memcmp(data, "CON ", 4) != 0) {
    return false;
  }
  header.content_type = Be32(data + 0x344);
  header.content_size = uint64_t(Be32(data + 0x34C)) << 32 | Be32(data + 0x350);
  header.title_id = Be32(data + 0x360);
  return true;
}

#ifdef GAME_PS4_TITLE_ID
// A PlayStation 4 game (the profile's GAME_PS4_TITLE_ID): its package (.pkg, "\x7F" "CNT") says which game in its
// content ID (UP8802-CUSA02084_00-ROCKBAND4PS40000) at 0x40, the title ID at 7; a dump is its eboot.bin with
// sce_sys\param.sfo beside it. The game executable installs either (RunPackage): with a package, the game's other
// packages in its folder (the game, its updates, its add-ons).
bool ReadPs4Package(const std::filesystem::path& path, std::string& title_id) {
  std::ifstream file(path, std::ios::binary);
  char data[0x80];
  if (!file.read(data, sizeof(data)) || std::memcmp(data, "\x7F" "CNT", 4) != 0) return false;
  title_id.assign(data + 0x40 + 7, 9);
  return true;
}

// A PSF's (param.sfo's) strings by key.
std::map<std::string, std::string> ParseSfo(const std::vector<char>& sfo) {
  std::map<std::string, std::string> values;
  auto le = [&](size_t at, size_t size) {
    uint32_t value = 0;
    for (size_t i = 0; i < size && at + i < sfo.size(); ++i) value |= uint32_t(uint8_t(sfo[at + i])) << (8 * i);
    return value;
  };
  if (sfo.size() < 20 || std::memcmp(sfo.data(), "\0PSF", 4) != 0) return values;
  const uint32_t keys = le(8, 4), data = le(12, 4), count = le(16, 4);
  for (uint32_t i = 0; i < count && 20 + size_t(i) * 16 + 16 <= sfo.size(); ++i) {
    const size_t entry = 20 + size_t(i) * 16;
    const size_t key = keys + le(entry, 2);
    const uint32_t format = le(entry + 2, 2), length = le(entry + 4, 4);
    const size_t value = data + le(entry + 12, 4);
    if (format != 0x0204 || key >= sfo.size() || value + length > sfo.size()) continue;  // strings only
    std::string name(sfo.data() + key, strnlen(sfo.data() + key, sfo.size() - key));
    std::string text(sfo.data() + value, length);
    while (!text.empty() && text.back() == '\0') text.pop_back();
    values[name] = text;
  }
  return values;
}

// A package's param.sfo: entry 0x1000 of its entry table (big-endian: the count at 0x10, the table at 0x18, 32 bytes
// an entry: ID, name, flags, flags, offset, size), stored as it is in a fake package. Empty when it is encrypted or
// cannot be read: then the game's installer judges.
std::map<std::string, std::string> Ps4PackageSfo(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  unsigned char head[0x20];
  if (!file.read(reinterpret_cast<char*>(head), sizeof(head)) || std::memcmp(head, "\x7F" "CNT", 4) != 0) return {};
  auto be = [](const unsigned char* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; };
  const uint32_t count = be(head + 0x10), table = be(head + 0x18);
  if (count > 4096) return {};
  file.seekg(std::streamoff(table));
  for (uint32_t i = 0; i < count; ++i) {
    unsigned char entry[32];
    if (!file.read(reinterpret_cast<char*>(entry), sizeof(entry))) return {};
    if (be(entry) != 0x1000) continue;
    if (be(entry + 8) & 0x80000000u) return {};  // encrypted
    const uint32_t offset = be(entry + 0x10), size = be(entry + 0x14);
    if (size == 0 || size > (1u << 20)) return {};
    std::vector<char> sfo(size);
    file.seekg(std::streamoff(offset));
    if (!file.read(sfo.data(), std::streamsize(size))) return {};
    return ParseSfo(sfo);
  }
  return {};
}

// The packages of the chosen one's folder that are this game's: the game's own (CATEGORY gd), its updates (gp) and
// add-ons (ac), as the game's installer will take them (src/rb4/game_install.cpp, InstallPackages); the result
// kNoBase or kNoUpdate when the folder lacks the game or its update kPs4Version, which the port runs as.
void CheckPs4Folder(IsoCheck& check) {
  constexpr const char* kPs4Version = "02.21";
  std::string base_version, newest_update;
  bool base = false, unknown = false;
  int updates = 0, addons = 0;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(check.path.parent_path(), ec)) {
    std::wstring ext = entry.path().extension().wstring();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
    std::error_code file_ec;
    if (ext != L".pkg" || !entry.is_regular_file(file_ec)) continue;
    std::string title_id;
    if (!ReadPs4Package(entry.path(), title_id) || title_id != GAME_PS4_TITLE_ID) continue;
    const auto sfo = Ps4PackageSfo(entry.path());
    const auto category = sfo.find("CATEGORY");
    const auto version = sfo.find("APP_VER");
    if (category == sfo.end()) {
      unknown = true;
      continue;
    }
    const std::string v = version != sfo.end() ? version->second : std::string();
    if (category->second.rfind("ac", 0) == 0) {
      ++addons;
    } else if (category->second.rfind("gp", 0) == 0) {
      ++updates;
      if (v > newest_update) newest_update = v;
    } else {
      base = true;
      base_version = v;
    }
  }
  std::string found;
  if (base) found = "Game " + (base_version.empty() ? std::string("?") : base_version);
  if (!newest_update.empty()) found += (found.empty() ? "" : " \xC2\xB7 ") + std::string("update ") + newest_update;
  if (base && updates == 0 && base_version != kPs4Version) found += " \xC2\xB7 no update";
  if (addons > 0) {
    found += (found.empty() ? "" : " \xC2\xB7 ") + std::to_string(addons) + (addons == 1 ? " add-on" : " add-ons");
  }
  check.ps4_found = found;
  if (unknown) return;  // a package whose param.sfo cannot be read here: the installer checks it
  if (!base) {
    check.result = IsoCheck::Result::kNoBase;
  } else if (base_version != kPs4Version && newest_update != kPs4Version) {
    check.result = IsoCheck::Result::kNoUpdate;
  }
}

bool IsPs4Executable(const std::filesystem::path& path) {
  std::wstring name = path.filename().wstring();
  std::transform(name.begin(), name.end(), name.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
  return name == L"eboot.bin";
}

// TITLE_ID from a dump's sce_sys\param.sfo (a PSF: keys and values in two tables); empty if there is none.
std::string Ps4DumpTitleId(const std::filesystem::path& eboot) {
  std::ifstream file(eboot.parent_path() / "sce_sys" / "param.sfo", std::ios::binary);
  std::vector<char> sfo((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  auto le = [&](size_t at, size_t size) {
    uint32_t value = 0;
    for (size_t i = 0; i < size && at + i < sfo.size(); ++i) value |= uint32_t(uint8_t(sfo[at + i])) << (8 * i);
    return value;
  };
  if (sfo.size() < 20 || std::memcmp(sfo.data(), "\0PSF", 4) != 0) return {};
  const uint32_t keys = le(8, 4), values = le(12, 4), count = le(16, 4);
  for (uint32_t i = 0; i < count && 20 + i * 16 + 16 <= sfo.size(); ++i) {
    const size_t entry = 20 + i * 16;
    const size_t key = keys + le(entry, 2);
    const size_t value = values + le(entry + 12, 4);
    if (key < sfo.size() && value + 9 <= sfo.size() && std::strcmp(sfo.data() + key, "TITLE_ID") == 0) {
      return std::string(sfo.data() + value, 9);
    }
  }
  return {};
}
#endif

void RemovePartFiles(const std::filesystem::path& folder) {
  std::error_code ec;
  for (auto it = std::filesystem::recursive_directory_iterator(folder, ec);
       !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
    if (it->is_regular_file(ec) && it->path().extension() == L".part") std::filesystem::remove(it->path(), ec);
  }
}

}  // namespace

bool IsPackageFile(const std::filesystem::path& path) {
#ifdef GAME_PS4_TITLE_ID
  std::string title_id;
  if (ReadPs4Package(path, title_id) || IsPs4Executable(path)) return true;
#endif
  PackageHeader header;
  return ReadPackageHeader(path, header);
}

std::filesystem::path GameFilesFolder(const std::filesystem::path& exe_dir) {
  std::error_code ec;
  if (std::filesystem::exists(exe_dir / "assets" / game::kDiscExecutable, ec)) return exe_dir / "assets";
#ifdef LAUNCHER_DEFAULT_GAME_ROOT
  // A development build run from the repository: the game falls back to the repository's assets\ (src/startup.cpp,
  // DefaultGameRoot). A package or an installation asks for the ISO, even on the machine that built it.
  std::filesystem::path repository(LAUNCHER_DEFAULT_GAME_ROOT);
  if (InsideRepository(exe_dir, repository) && std::filesystem::exists(repository / game::kDiscExecutable, ec)) {
    return repository;
  }
#endif
  return {};
}

std::filesystem::path GameDataRoot(const std::filesystem::path& exe_dir) {
  // The SDK's forms: --game_data_root=<folder> and --game_data_root <folder>.
  std::filesystem::path root;
#ifndef _WIN32
  const std::vector<std::string> list = posix::SplitArguments(posix::CommandLineArguments());
  for (size_t i = 0; i < list.size(); ++i) {
    std::string_view argument(list[i]);
    constexpr std::string_view kName = "--game_data_root";
    if (argument.rfind(kName, 0) != 0) continue;
    if (argument.size() > kName.size() && argument[kName.size()] == '=') {
      root = FromUtf8(std::string(argument.substr(kName.size() + 1)));
    } else if (argument.size() == kName.size() && i + 1 < list.size()) {
      root = FromUtf8(list[i + 1]);
    }
  }
#else
  int count = 0;
  LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &count);
  for (int i = 1; arguments && i < count; ++i) {
    std::wstring_view argument(arguments[i]);
    constexpr std::wstring_view kName = L"--game_data_root";
    if (argument.rfind(kName, 0) != 0) continue;
    if (argument.size() > kName.size() && argument[kName.size()] == L'=') {
      root = std::wstring(argument.substr(kName.size() + 1));
    } else if (argument.size() == kName.size() && i + 1 < count) {
      root = arguments[i + 1];
    }
  }
  LocalFree(arguments);
#endif
  if (root.empty()) return GameFilesFolder(exe_dir);
  return root.is_absolute() ? root : exe_dir / root;
}

bool GameInstalled(const std::filesystem::path& exe_dir) {
#ifdef _WIN32
  const std::wstring command_line = GetCommandLineW();
#else
  const std::wstring command_line = posix::CommandLineArguments();
#endif
  return !GameFilesFolder(exe_dir).empty() || command_line.find(L"--game_data_root") != std::wstring::npos;
}

IsoCheck CheckIso(const std::filesystem::path& path) {
  IsoCheck check;
  check.path = path;
  std::error_code ec;
  check.file_size = std::filesystem::file_size(path, ec);
#ifdef GAME_PS4_TITLE_ID
  // A PlayStation 4 package or dump: the right game by its title ID; the executable checks the rest (fake package,
  // version, the game's own package beside an update) and says what is wrong (RunPackage).
  if (std::string title_id; ReadPs4Package(path, title_id) || IsPs4Executable(path)) {
    if (title_id.empty()) title_id = Ps4DumpTitleId(path);
    check.package = true;
    check.image.total_bytes = game::kInstalledBytes;
    check.result = title_id.empty() ? IsoCheck::Result::kNoExecutable
                   : title_id != GAME_PS4_TITLE_ID ? IsoCheck::Result::kOtherGame
                                                   : IsoCheck::Result::kValid;
    if (check.result == IsoCheck::Result::kValid) {
      if (IsPs4Executable(path)) {
        // A dump: its version from its param.sfo, which must be the update's.
        std::ifstream file(path.parent_path() / "sce_sys" / "param.sfo", std::ios::binary);
        std::vector<char> sfo((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        const auto values = ParseSfo(sfo);
        const auto version = values.find("APP_VER");
        if (version != values.end() && !version->second.empty()) {
          check.ps4_found = "Version " + version->second;
          if (version->second != "02.21") check.result = IsoCheck::Result::kOtherVersion;
        }
      } else {
        CheckPs4Folder(check);
      }
    }
    return check;
  }
#endif
  // An Xbox Live Arcade package: its header says which game; the executable extracts it (RunPackage).
  if (PackageHeader header; ReadPackageHeader(path, header)) {
    check.package = true;
    check.title_id = header.title_id;
    check.crc = game::kExecutableCrc32;
    check.image.total_bytes = header.content_size;
    check.result = header.title_id != game::kTitleId ? IsoCheck::Result::kOtherGame
                   : header.content_type != 0x000D0000 ? IsoCheck::Result::kNotXbox  // not the game (an add-on)
                                                       : IsoCheck::Result::kValid;
    return check;
  }
  switch (iso::Read(path, check.image)) {
    case iso::Status::kOk:
      break;
    case iso::Status::kNotXdvdfs:
      check.result = IsoCheck::Result::kNotXbox;
      return check;
    default:
      check.result = IsoCheck::Result::kUnreadable;
      return check;
  }
  auto xex = std::find_if(check.image.files.begin(), check.image.files.end(), [](const iso::File& f) {
#ifdef _WIN32
    return _stricmp(f.path.c_str(), game::kDiscExecutable) == 0;
#else
    return strcasecmp(f.path.c_str(), game::kDiscExecutable) == 0;
#endif
  });
  if (xex == check.image.files.end()) {
    check.result = IsoCheck::Result::kNoExecutable;
    return check;
  }
  std::vector<uint8_t> data;
  if (!iso::ReadFile(path, *xex, data)) {
    check.result = IsoCheck::Result::kUnreadable;
    return check;
  }
  check.title_id = iso::XexTitleId(data);
  check.crc = iso::Crc32(data.data(), data.size());
  check.result = check.title_id != game::kTitleId        ? IsoCheck::Result::kOtherGame
                 : check.crc != game::kExecutableCrc32 ? IsoCheck::Result::kOtherVersion
                                                       : IsoCheck::Result::kValid;
  return check;
}

uint64_t FreeSpace(const std::filesystem::path& path) {
#ifndef _WIN32
  return posix::FreeSpace(path);
#else
  ULARGE_INTEGER available;
  return GetDiskFreeSpaceExW(path.c_str(), &available, nullptr, nullptr) ? available.QuadPart : 0;
#endif
}

Extraction::~Extraction() { Cancel(); }

void Extraction::Start(const std::filesystem::path& iso_path, const iso::Image& image,
                       const std::filesystem::path& destination) {
  Cancel();
  cancel_ = false;
  {
    std::lock_guard lock(mutex_);
    progress_ = {};
    progress_.state = State::kRunning;
    progress_.total = image.total_bytes;
  }
  worker_ = std::thread(&Extraction::Run, this, iso_path, image, destination);
}

void Extraction::Cancel() {
  cancel_ = true;
  if (worker_.joinable()) worker_.join();
}

Extraction::Progress Extraction::Get() const {
  std::lock_guard lock(mutex_);
  return progress_;
}

void Extraction::Fail(const std::string& path, unsigned long code) {
  std::lock_guard lock(mutex_);
  progress_.state = State::kFailed;
  progress_.error_path = path;
  progress_.error = SystemMessage(code);
}

void Extraction::RunPackage(const std::filesystem::path& package, const std::filesystem::path& destination) {
#ifndef _WIN32
  const std::filesystem::path folder = posix::ExecutablePath().parent_path();
  const std::filesystem::path executable = folder / FromUtf8(game::kRecompExecutable);
  posix::Child process;
  {
    posix::Child::Options options;
    options.folder = folder;
    options.capture_output = true;
    std::string error;
    if (!process.Start(executable,
                       {"--extract_game_package=" + package.string(),
                        "--extract_game_package_to=" + destination.string()},
                       options, &error)) {
      std::lock_guard lock(mutex_);
      progress_.state = State::kFailed;
      progress_.error_path = executable.string();
      progress_.error = error;
      return;
    }
  }
#else
  wchar_t self[MAX_PATH];
  GetModuleFileNameW(nullptr, self, MAX_PATH);
  const std::filesystem::path folder = std::filesystem::path(self).parent_path();
  const std::filesystem::path executable = folder / FromUtf8(game::kRecompExecutable);
  std::wstring command = L"\"" + executable.wstring() + L"\" \"--extract_game_package=" + package.wstring() +
                         L"\" \"--extract_game_package_to=" + destination.wstring() + L"\"";
  SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
  HANDLE read_end = nullptr, write_end = nullptr;
  if (!CreatePipe(&read_end, &write_end, &inherit, 0)) {
    Fail(Utf8(executable.wstring()), GetLastError());
    return;
  }
  SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW startup{sizeof(startup)};
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdOutput = write_end;
  startup.hStdError = write_end;
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                      folder.c_str(), &startup, &process)) {
    const DWORD error = GetLastError();
    CloseHandle(read_end);
    CloseHandle(write_end);
    Fail(Utf8(executable.wstring()), error);
    return;
  }
  CloseHandle(write_end);
  CloseHandle(process.hThread);

#endif
  std::string pending, error_kind, error_detail;
  bool done = false;
  auto take_line = [&](const std::string& line) {
    std::lock_guard lock(mutex_);
    if (line.rfind("total ", 0) == 0) {
      progress_.total = std::strtoull(line.c_str() + 6, nullptr, 10);
    } else if (line.rfind("file ", 0) == 0) {
      char* end = nullptr;
      progress_.done = std::strtoull(line.c_str() + 5, &end, 10);
      progress_.current = end && *end == ' ' ? std::string(end + 1) : std::string();
    } else if (line == "done") {
      done = true;
    } else if (line.rfind("error ", 0) == 0) {
      const size_t space = line.find(' ', 6);
      error_kind = line.substr(6, space == std::string::npos ? std::string::npos : space - 6);
      error_detail = space == std::string::npos ? std::string() : line.substr(space + 1);
    }
  };
#ifndef _WIN32
  auto drain = [&](int wait_ms) {
    char buffer[4096];
    for (long read; (read = process.ReadOutput(buffer, sizeof(buffer), wait_ms)) > 0; wait_ms = 0) {
      pending.append(buffer, size_t(read));
      for (size_t newline; (newline = pending.find('\n')) != std::string::npos;) {
        std::string line = pending.substr(0, newline);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        pending.erase(0, newline + 1);
        take_line(line);
      }
    }
  };
  bool cancelled = false;
  for (;;) {
    drain(50);
    if (cancel_) {
      process.Kill();
      cancelled = true;
      break;
    }
    if (process.Exited()) {
      drain(0);
      break;
    }
  }
  const uint32_t exit_code = process.ExitCode();
#else
  auto drain = [&] {
    DWORD available = 0;
    while (PeekNamedPipe(read_end, nullptr, 0, nullptr, &available, nullptr) && available) {
      char buffer[4096];
      DWORD read = 0;
      if (!::ReadFile(read_end, buffer, std::min<DWORD>(available, sizeof(buffer)), &read, nullptr) || !read) break;
      pending.append(buffer, read);
      for (size_t newline; (newline = pending.find('\n')) != std::string::npos;) {
        std::string line = pending.substr(0, newline);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        pending.erase(0, newline + 1);
        take_line(line);
      }
    }
  };
  bool cancelled = false;
  for (;;) {
    drain();
    if (cancel_) {
      TerminateProcess(process.hProcess, 1);
      WaitForSingleObject(process.hProcess, 5000);
      cancelled = true;
      break;
    }
    if (WaitForSingleObject(process.hProcess, 50) == WAIT_OBJECT_0) {
      drain();
      break;
    }
  }
  DWORD exit_code = 1;
  GetExitCodeProcess(process.hProcess, &exit_code);
  CloseHandle(process.hProcess);
  CloseHandle(read_end);
#endif
  if (cancelled) {
    RemovePartFiles(destination);
    std::lock_guard lock(mutex_);
    progress_.state = State::kCancelled;
    return;
  }
  if (!done || exit_code != 0) {
    RemovePartFiles(destination);
#ifdef GAME_PS4_TITLE_ID
    RemovePartFiles(destination.parent_path() / "addcont");  // the add-ons, beside the game
#endif
    std::lock_guard lock(mutex_);
    progress_.state = State::kFailed;
    progress_.error_path = error_detail.empty() ? Utf8(package.wstring()) : error_detail;
#ifdef GAME_PS4_TITLE_ID
    progress_.error =
        error_kind == "othergame"      ? "This package is another game's."
        : error_kind == "notpackage"   ? "This is not a PlayStation 4 package."
        : error_kind == "notfake"      ? "This is a retail package. Make a fake package (fPKG) of your copy first."
        : error_kind == "damaged"      ? "The package is damaged or incomplete."
        : error_kind == "unsupported"  ? "The package uses a format the installer cannot read."
        : error_kind == "nobase"       ? "The game's own package is not in the same folder as the update."
        : error_kind == "noupdate"     ? "Update 2.21's package is not in the same folder as the game's."
        : error_kind == "otherversion" ? "This is another version of the game. Install its update too."
        : error_kind == "noexecutable" ? "The folder has no eboot.bin."
        : error_kind == "build"        ? "The game's code could not be built for this PC."
        : error_kind == "write"        ? "A file could not be written (is the disk full?)."
        : error_kind == "open"         ? "The package could not be read (damaged or incomplete?)."
                                       : "The game executable could not install the package.";
#else
    progress_.error = error_kind == "othergame"      ? "This package is another game's."
                      : error_kind == "notpackage"   ? "This is not the game's Xbox Live Arcade package."
                      : error_kind == "noexecutable" ? "The package has no default.xex."
                      : error_kind == "write"        ? "A file could not be written (is the disk full?)."
                      : error_kind == "open"         ? "The package could not be read (damaged or incomplete?)."
                                                     : "The game executable could not extract the package.";
#endif
    return;
  }
  std::lock_guard lock(mutex_);
  progress_.current.clear();
  progress_.done = progress_.total;
  progress_.state = State::kDone;
}

void Extraction::Run(std::filesystem::path iso_path, iso::Image image, std::filesystem::path destination) {
  if (IsPackageFile(iso_path)) {
    RunPackage(iso_path, destination);
    return;
  }
#ifndef _WIN32
  // Rock Band Blitz comes as an Xbox Live Arcade package (RunPackage); the Linux build reads no disc images.
  (void)image;
  (void)destination;
  std::lock_guard lock(mutex_);
  progress_.state = State::kFailed;
  progress_.error_path = iso_path.string();
  progress_.error = "This is not the game's Xbox Live Arcade package.";
#else
  // The disc executable last: assets\default.xex appears only when everything else is there.
  std::stable_sort(image.files.begin(), image.files.end(), [](const iso::File& a, const iso::File& b) {
    bool a_last = _stricmp(a.path.c_str(), game::kDiscExecutable) == 0;
    bool b_last = _stricmp(b.path.c_str(), game::kDiscExecutable) == 0;
    return a_last != b_last ? b_last : a.offset < b.offset;  // otherwise in disc order, for sequential reads
  });

  std::vector<std::filesystem::path> written;
  std::filesystem::path partial;
  auto undo = [&] {
    std::error_code ec;
    if (!partial.empty()) std::filesystem::remove(partial, ec);
    for (const auto& file : written) std::filesystem::remove(file, ec);
    // The directories this extraction made, deepest first; remove() leaves one that is not empty (assets\ with its
    // README).
    for (auto it = image.directories.rbegin(); it != image.directories.rend(); ++it) {
      std::filesystem::remove(destination / FromUtf8(*it), ec);
    }
  };

  Handle source;
  source.h = CreateFileW(iso_path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                         FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
  if (source.h == INVALID_HANDLE_VALUE) {
    Fail(Utf8(iso_path.wstring()), GetLastError());
    return;
  }
  std::error_code ec;
  std::filesystem::create_directories(destination, ec);
  for (const std::string& directory : image.directories) {
    std::filesystem::create_directories(destination / FromUtf8(directory), ec);
  }

  constexpr DWORD kChunk = 8 * 1024 * 1024;
  std::unique_ptr<uint8_t[]> buffer(new uint8_t[kChunk]);
  uint64_t done = 0;
  for (const iso::File& file : image.files) {
    std::filesystem::path target = destination / FromUtf8(file.path);
    partial = target;
    partial += L".part";
    {
      std::lock_guard lock(mutex_);
      progress_.current = file.path;
    }
    std::filesystem::create_directories(target.parent_path(), ec);
    Handle out;
    out.h = CreateFileW(partial.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (out.h == INVALID_HANDLE_VALUE) {
      Fail(Utf8(target.wstring()), GetLastError());
      partial.clear();
      undo();
      return;
    }
    LARGE_INTEGER position;
    position.QuadPart = LONGLONG(file.offset);
    if (!SetFilePointerEx(source.h, position, nullptr, FILE_BEGIN)) {
      Fail(Utf8(iso_path.wstring()), GetLastError());
      CloseHandle(out.h);
      out.h = INVALID_HANDLE_VALUE;
      undo();
      return;
    }
    uint64_t left = file.size;
    while (left) {
      if (cancel_) {
        CloseHandle(out.h);
        out.h = INVALID_HANDLE_VALUE;
        undo();
        std::lock_guard lock(mutex_);
        progress_.state = State::kCancelled;
        return;
      }
      DWORD chunk = DWORD(std::min<uint64_t>(left, kChunk));
      DWORD read = 0;
      DWORD wrote = 0;
      if (!::ReadFile(source.h, buffer.get(), chunk, &read, nullptr) || read != chunk) {
        Fail(Utf8(iso_path.wstring()), read != chunk && GetLastError() == ERROR_SUCCESS ? ERROR_HANDLE_EOF : GetLastError());
        CloseHandle(out.h);
        out.h = INVALID_HANDLE_VALUE;
        undo();
        return;
      }
      if (!WriteFile(out.h, buffer.get(), chunk, &wrote, nullptr) || wrote != chunk) {
        Fail(Utf8(target.wstring()), GetLastError());
        CloseHandle(out.h);
        out.h = INVALID_HANDLE_VALUE;
        undo();
        return;
      }
      left -= chunk;
      done += chunk;
      std::lock_guard lock(mutex_);
      progress_.done = done;
    }
    CloseHandle(out.h);
    out.h = INVALID_HANDLE_VALUE;
    if (!MoveFileExW(partial.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) {
      Fail(Utf8(target.wstring()), GetLastError());
      undo();
      return;
    }
    partial.clear();
    written.push_back(target);
  }
  std::lock_guard lock(mutex_);
  progress_.current.clear();
  progress_.state = State::kDone;
#endif
}

}  // namespace launcher
