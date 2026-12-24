// What the launcher asks of the system on Linux (the Steam Deck's SteamOS, a desktop): the counterparts of the Win32
// calls the Windows build makes, used where a file has `#ifndef _WIN32` code. Not compiled on Windows.

#pragma once

#ifndef _WIN32

#include <sys/types.h>

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace launcher::posix {

// UTF-8 <-> wide (UTF-32 on Linux). Invalid bytes become U+FFFD.
std::wstring Wide(std::string_view utf8);
std::string Utf8(std::wstring_view wide);

// This executable (in the folder RECOMP_APP_HOME names, when the AppImage's AppRun set it).
std::filesystem::path ExecutablePath();

// An environment variable, empty when it is not set.
std::string Getenv(const char* name);

// $XDG_DATA_HOME, else ~/.local/share; $XDG_CONFIG_HOME, else ~/.config; the home folder.
std::filesystem::path DataHome();
std::filesystem::path HomeFolder();

// The system's message for an errno value.
std::string ErrorText(int code);

// `from` renamed to `to`, replacing it (atomic on one file system); false with errno set.
bool Replace(const std::filesystem::path& from, const std::filesystem::path& to);

// A file or folder opened with the desktop's program for it, a web page in the browser (xdg-open, detached).
void Open(const std::string& path_or_url);

// The freedesktop trash (~/.local/share/Trash): false when the move failed.
bool MoveToTrash(const std::filesystem::path& path);

// The user's full name (the passwd entry's comment), else the login name.
std::string UserDisplayName();

// The language of the user's locale ("de" of LANG=de_DE.UTF-8; LC_ALL and LC_MESSAGES first), else "en".
std::string LocaleLanguage();

// The thread's own id, the process's.
uint32_t ThreadId();
uint32_t ProcessId();

// Free bytes on the file system of `path`; 0 when unknown.
uint64_t FreeSpace(const std::filesystem::path& path);

// The arguments of a Windows-style command line (the launcher forwards its own to the game): quoted parts kept
// whole, the quotes removed.
std::vector<std::string> SplitArguments(std::wstring_view command_line);

// The arguments this process was started with (after the program's name), as one command line with each argument
// after a space, quoted when it has a space: what the Windows build's GetCommandLineW gives the launcher's code.
std::wstring CommandLineArguments();
void SetCommandLine(int argc, char** argv);

// SHA-256, fed in pieces (what the Windows build asks of CNG).
class Sha256 {
 public:
  Sha256();
  void Add(const void* data, size_t size);
  // The digest; true (the counterpart of CNG's success).
  bool Finish(uint8_t digest[32]);

 private:
  void Block(const uint8_t* block);
  uint32_t state_[8];
  uint8_t buffer_[64];
  size_t buffered_ = 0;
  uint64_t length_ = 0;
};

// A file the launcher's executable carries (the RC script's RCDATA on Windows: fonts, art, the icon), by its
// resources.h id; empty when it has none. The build generates it from the same script (RecompLauncher.cmake).
std::string_view Resource(int id);

// A program the launcher starts.
class Child {
 public:
  struct Options {
    std::filesystem::path folder;  // its working folder; empty: the launcher's
    bool capture_output = false;   // its standard output (and error) to ReadOutput
    bool quiet = false;            // its standard output and error to /dev/null
    // Killed when the thread that started it ends (the game from Play, started on the main thread: when Steam stops
    // the launcher the game goes too). Not for a start from a worker thread, which ends before the program.
    bool die_with_launcher = false;
    std::vector<std::string> environment;  // "NAME=value", over the launcher's own environment
  };

  Child() = default;
  ~Child();
  Child(const Child&) = delete;
  Child& operator=(const Child&) = delete;

  // False with `error` set when it could not start.
  bool Start(const std::filesystem::path& exe, const std::vector<std::string>& arguments, const Options& options,
             std::string* error = nullptr);
  bool Started() const { return pid_ > 0; }
  uint32_t id() const { return uint32_t(pid_ > 0 ? pid_ : 0); }
  // Whether it ended (reaped); its exit code then (128 + the signal when a signal ended it).
  bool Exited();
  uint32_t ExitCode() const { return exit_code_; }
  // Waits up to `milliseconds` (< 0: without end) for it to end.
  bool Wait(int milliseconds);
  void Kill();
  // Up to `size` bytes of its output, waiting up to `milliseconds`; 0 when none came, -1 at its end.
  long ReadOutput(char* buffer, size_t size, int milliseconds);

 private:
  pid_t pid_ = -1;
  int output_ = -1;
  bool exited_ = false;
  uint32_t exit_code_ = 0;
};

}  // namespace launcher::posix

// The Microsoft C library's names the shared code uses, with the C library's counterparts.
inline int localtime_s(std::tm* out, const std::time_t* time) { return localtime_r(time, out) ? 0 : 1; }
inline int gmtime_s(std::tm* out, const std::time_t* time) { return gmtime_r(time, out) ? 0 : 1; }
inline std::time_t _mkgmtime(std::tm* time) { return timegm(time); }
#define sscanf_s std::sscanf
// Case-insensitive comparisons (Windows' _wcsicmp, _stricmp).
#include <strings.h>
#include <wchar.h>
inline int _wcsicmp(const wchar_t* a, const wchar_t* b) { return wcscasecmp(a, b); }
inline int _stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
// a * b / c, rounded to the nearest (Windows' MulDiv; -1 when c is 0).
inline int MulDiv(int a, int b, int c) {
  if (c == 0) return -1;
  int64_t product = int64_t(a) * b;
  int64_t half = (c < 0 ? -c : c) / 2;
  return int((product >= 0) == (c >= 0) ? (product + (product >= 0 ? half : -half)) / c
                                        : (product - (product >= 0 ? half : -half)) / c);
}
// Windows' count of 100 ns units that stops while the computer sleeps: CLOCK_MONOTONIC does not count a suspend either.
inline int QueryUnbiasedInterruptTime(uint64_t* time) {
  timespec now = {};
  clock_gettime(CLOCK_MONOTONIC, &now);
  *time = uint64_t(now.tv_sec) * 10'000'000ULL + uint64_t(now.tv_nsec) / 100;
  return 1;
}  // only with numeric conversions (no %s or %c, which take a size there)

#endif  // _WIN32
