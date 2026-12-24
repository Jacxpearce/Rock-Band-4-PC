// The launcher's system calls on Linux (posix.h).

#ifndef _WIN32

#include "posix.h"

#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <thread>

namespace launcher::posix {

std::wstring Wide(std::string_view utf8) {
  std::wstring out;
  out.reserve(utf8.size());
  const auto* s = reinterpret_cast<const unsigned char*>(utf8.data());
  size_t n = utf8.size();
  for (size_t i = 0; i < n;) {
    unsigned char c = s[i];
    uint32_t code = 0xFFFD;
    size_t extra = c < 0x80 ? 0 : (c >> 5) == 0x6 ? 1 : (c >> 4) == 0xE ? 2 : (c >> 3) == 0x1E ? 3 : 99;
    if (extra == 0) {
      code = c;
      i += 1;
    } else if (extra <= 3 && i + extra < n + 1) {
      bool ok = true;
      uint32_t value = c & (0x3F >> extra);
      for (size_t k = 1; ok && k <= extra; ++k) {
        if ((s[i + k] & 0xC0) != 0x80) {
          ok = false;
        } else {
          value = (value << 6) | (s[i + k] & 0x3F);
        }
      }
      if (ok) {
        code = value;
        i += extra + 1;
      } else {
        i += 1;
      }
    } else {
      i += 1;
    }
    out.push_back(wchar_t(code));
  }
  return out;
}

std::string Utf8(std::wstring_view wide) {
  std::string out;
  out.reserve(wide.size());
  for (wchar_t w : wide) {
    uint32_t c = uint32_t(w);
    if (c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) c = 0xFFFD;
    if (c < 0x80) {
      out.push_back(char(c));
    } else if (c < 0x800) {
      out.push_back(char(0xC0 | (c >> 6)));
      out.push_back(char(0x80 | (c & 0x3F)));
    } else if (c < 0x10000) {
      out.push_back(char(0xE0 | (c >> 12)));
      out.push_back(char(0x80 | ((c >> 6) & 0x3F)));
      out.push_back(char(0x80 | (c & 0x3F)));
    } else {
      out.push_back(char(0xF0 | (c >> 18)));
      out.push_back(char(0x80 | ((c >> 12) & 0x3F)));
      out.push_back(char(0x80 | ((c >> 6) & 0x3F)));
      out.push_back(char(0x80 | (c & 0x3F)));
    }
  }
  return out;
}

std::filesystem::path ExecutablePath() {
  std::error_code ec;
  std::filesystem::path path = std::filesystem::read_symlink("/proc/self/exe", ec);
  if (ec) return {};
  // In the AppImage: its AppRun links the program's files into this writable folder, which stands for the program's
  // folder (as the SDK's GetExecutablePath does for the game).
  if (std::string home = Getenv("RECOMP_APP_HOME"); !home.empty() && home[0] == '/') {
    return std::filesystem::path(home) / path.filename();
  }
  return path;
}

std::string Getenv(const char* name) {
  const char* value = std::getenv(name);
  return value ? std::string(value) : std::string();
}

std::filesystem::path HomeFolder() {
  if (std::string home = Getenv("HOME"); !home.empty()) return home;
  if (const passwd* entry = getpwuid(getuid()); entry && entry->pw_dir) return entry->pw_dir;
  return "/tmp";
}

std::filesystem::path DataHome() {
  if (std::string data = Getenv("XDG_DATA_HOME"); !data.empty() && data[0] == '/') return data;
  return HomeFolder() / ".local" / "share";
}

std::string ErrorText(int code) { return std::strerror(code); }

bool Replace(const std::filesystem::path& from, const std::filesystem::path& to) {
  return ::rename(from.c_str(), to.c_str()) == 0;
}

void Open(const std::string& path_or_url) {
  // Twice forked: the opener is no child of the launcher's to wait for.
  pid_t pid = fork();
  if (pid == 0) {
    if (fork() == 0) {
      setsid();
      int null = ::open("/dev/null", O_RDWR);
      if (null >= 0) {
        dup2(null, 0);
        dup2(null, 1);
        dup2(null, 2);
      }
      execlp("xdg-open", "xdg-open", path_or_url.c_str(), static_cast<char*>(nullptr));
      _exit(127);
    }
    _exit(0);
  }
  if (pid > 0) waitpid(pid, nullptr, 0);
}

bool MoveToTrash(const std::filesystem::path& path) {
  std::error_code ec;
  std::filesystem::path trash = DataHome() / "Trash";
  std::filesystem::create_directories(trash / "files", ec);
  std::filesystem::create_directories(trash / "info", ec);
  std::string base = path.filename().string();
  std::string name = base;
  for (int i = 2; std::filesystem::exists(trash / "files" / name, ec) ||
                  std::filesystem::exists(trash / "info" / (name + ".trashinfo"), ec);
       ++i) {
    name = base + "." + std::to_string(i);
  }
  {
    std::ofstream info(trash / "info" / (name + ".trashinfo"), std::ios::binary);
    if (!info) return false;
    char date[32];
    std::time_t now = std::time(nullptr);
    std::tm local = {};
    localtime_r(&now, &local);
    std::strftime(date, sizeof(date), "%Y-%m-%dT%H:%M:%S", &local);
    std::string encoded;
    for (unsigned char c : std::filesystem::absolute(path, ec).string()) {
      if (std::isalnum(c) || std::strchr("/-_.~", c)) {
        encoded.push_back(char(c));
      } else {
        char hex[4];
        std::snprintf(hex, sizeof(hex), "%%%02X", c);
        encoded += hex;
      }
    }
    info << "[Trash Info]\nPath=" << encoded << "\nDeletionDate=" << date << "\n";
  }
  std::filesystem::rename(path, trash / "files" / name, ec);
  if (ec) {
    // Another file system (an SD card): the trash would mean a copy; removed instead.
    std::filesystem::remove(trash / "info" / (name + ".trashinfo"), ec);
    std::error_code remove_ec;
    std::filesystem::remove_all(path, remove_ec);
    return !remove_ec;
  }
  return true;
}

std::string UserDisplayName() {
  if (const passwd* entry = getpwuid(getuid())) {
    if (entry->pw_gecos && *entry->pw_gecos) {
      std::string name = entry->pw_gecos;
      name = name.substr(0, name.find(','));
      if (!name.empty()) return name;
    }
    if (entry->pw_name) return entry->pw_name;
  }
  return Getenv("USER");
}

std::string LocaleLanguage() {
  for (const char* variable : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
    std::string value = Getenv(variable);
    if (value.empty() || value == "C" || value == "POSIX" || value.rfind("C.", 0) == 0) continue;
    return value.substr(0, value.find_first_of("_.@"));
  }
  return "en";
}

uint32_t ThreadId() { return uint32_t(syscall(SYS_gettid)); }
uint32_t ProcessId() { return uint32_t(getpid()); }

uint64_t FreeSpace(const std::filesystem::path& path) {
  struct statvfs info = {};
  if (statvfs(path.c_str(), &info) != 0) return 0;
  return uint64_t(info.f_bavail) * uint64_t(info.f_frsize);
}

std::vector<std::string> SplitArguments(std::wstring_view command_line) {
  std::vector<std::string> arguments;
  std::wstring current;
  bool in_argument = false, quoted = false;
  for (wchar_t c : command_line) {
    if (c == L'"') {
      quoted = !quoted;
      in_argument = true;
    } else if (!quoted && (c == L' ' || c == L'\t')) {
      if (in_argument) arguments.push_back(Utf8(current));
      current.clear();
      in_argument = false;
    } else {
      current.push_back(c);
      in_argument = true;
    }
  }
  if (in_argument) arguments.push_back(Utf8(current));
  return arguments;
}

namespace {
std::wstring g_command_line;
}

void SetCommandLine(int argc, char** argv) {
  g_command_line.clear();
  for (int i = 1; i < argc; ++i) {
    std::wstring argument = Wide(argv[i]);
    bool quote = argument.empty() || argument.find_first_of(L" \t") != std::wstring::npos;
    g_command_line += quote ? L" \"" + argument + L"\"" : L" " + argument;
  }
}

std::wstring CommandLineArguments() { return g_command_line; }

namespace {
constexpr uint32_t kSha256K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
    0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
    0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
    0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
inline uint32_t Rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
}  // namespace

Sha256::Sha256()
    : state_{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19} {}

void Sha256::Block(const uint8_t* p) {
  uint32_t w[64];
  for (int i = 0; i < 16; ++i) {
    w[i] = uint32_t(p[i * 4]) << 24 | uint32_t(p[i * 4 + 1]) << 16 | uint32_t(p[i * 4 + 2]) << 8 | p[i * 4 + 3];
  }
  for (int i = 16; i < 64; ++i) {
    uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
    uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
  uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
  for (int i = 0; i < 64; ++i) {
    uint32_t t1 = h + (Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25)) + ((e & f) ^ (~e & g)) + kSha256K[i] + w[i];
    uint32_t t2 = (Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
    h = g;
    g = f;
    f = e;
    e = d + t1;
    d = c;
    c = b;
    b = a;
    a = t1 + t2;
  }
  state_[0] += a;
  state_[1] += b;
  state_[2] += c;
  state_[3] += d;
  state_[4] += e;
  state_[5] += f;
  state_[6] += g;
  state_[7] += h;
}

void Sha256::Add(const void* data, size_t size) {
  const auto* p = static_cast<const uint8_t*>(data);
  length_ += size;
  while (size) {
    size_t take = std::min(size, sizeof(buffer_) - buffered_);
    std::memcpy(buffer_ + buffered_, p, take);
    buffered_ += take;
    p += take;
    size -= take;
    if (buffered_ == sizeof(buffer_)) {
      Block(buffer_);
      buffered_ = 0;
    }
  }
}

bool Sha256::Finish(uint8_t digest[32]) {
  const uint64_t bits = length_ * 8;
  const uint8_t one = 0x80, zero = 0;
  Add(&one, 1);
  while (buffered_ != 56) Add(&zero, 1);
  uint8_t tail[8];
  for (int i = 0; i < 8; ++i) tail[i] = uint8_t(bits >> (56 - 8 * i));
  Add(tail, 8);
  for (int i = 0; i < 8; ++i) {
    digest[i * 4] = uint8_t(state_[i] >> 24);
    digest[i * 4 + 1] = uint8_t(state_[i] >> 16);
    digest[i * 4 + 2] = uint8_t(state_[i] >> 8);
    digest[i * 4 + 3] = uint8_t(state_[i]);
  }
  return true;
}

Child::~Child() {
  if (output_ >= 0) ::close(output_);
  // Not waited for: a program still running goes on (the game after the launcher closed is Kill()'s to stop).
  if (pid_ > 0 && !exited_) waitpid(pid_, nullptr, WNOHANG);
}

bool Child::Start(const std::filesystem::path& exe, const std::vector<std::string>& arguments,
                  const Options& options, std::string* error) {
  int pipe_ends[2] = {-1, -1};
  if (options.capture_output && pipe2(pipe_ends, O_CLOEXEC) != 0) {
    if (error) *error = "pipe: " + ErrorText(errno);
    return false;
  }
  // The exec's failure comes back through this pipe (closed on a successful exec).
  int status_pipe[2] = {-1, -1};
  if (pipe2(status_pipe, O_CLOEXEC) != 0) {
    if (error) *error = "pipe: " + ErrorText(errno);
    return false;
  }
  std::vector<std::string> argv_text;
  argv_text.push_back(exe.string());
  argv_text.insert(argv_text.end(), arguments.begin(), arguments.end());
  std::vector<char*> argv;
  for (std::string& a : argv_text) argv.push_back(a.data());
  argv.push_back(nullptr);
  // Made before the fork: after it, only calls that take no memory.
  std::vector<std::string> added = options.environment;
  std::vector<char*> envp;
  for (char** variable = environ; variable && *variable; ++variable) {
    const std::string_view text = *variable;
    const std::string_view name = text.substr(0, text.find('=') + 1);  // with its '='
    const bool replaced = !name.empty() && std::any_of(added.begin(), added.end(), [&](const std::string& other) {
      return other.compare(0, name.size(), name) == 0;
    });
    if (!replaced) envp.push_back(*variable);
  }
  for (std::string& variable : added) envp.push_back(variable.data());
  envp.push_back(nullptr);
  const pid_t parent = getpid();

  pid_t pid = fork();
  if (pid < 0) {
    if (error) *error = "fork: " + ErrorText(errno);
    return false;
  }
  if (pid == 0) {
    if (options.die_with_launcher) {
      prctl(PR_SET_PDEATHSIG, SIGKILL);
      if (getppid() != parent) _exit(1);
    }
    signal(SIGPIPE, SIG_DFL);
    if (options.capture_output) {
      dup2(pipe_ends[1], 1);
      dup2(pipe_ends[1], 2);
    } else if (options.quiet) {
      int null = ::open("/dev/null", O_WRONLY);
      if (null >= 0) {
        dup2(null, 1);
        dup2(null, 2);
      }
    }
    if (!options.folder.empty() && chdir(options.folder.c_str()) != 0) {
      int code = errno;
      (void)!write(status_pipe[1], &code, sizeof(code));
      _exit(127);
    }
    execve(argv_text[0].c_str(), argv.data(), envp.data());
    int code = errno;
    (void)!write(status_pipe[1], &code, sizeof(code));
    _exit(127);
  }
  ::close(status_pipe[1]);
  int code = 0;
  ssize_t got;
  do {
    got = ::read(status_pipe[0], &code, sizeof(code));
  } while (got < 0 && errno == EINTR);
  ::close(status_pipe[0]);
  if (options.capture_output) ::close(pipe_ends[1]);
  if (got == sizeof(code)) {
    waitpid(pid, nullptr, 0);
    if (options.capture_output) ::close(pipe_ends[0]);
    if (error) *error = exe.string() + ": " + ErrorText(code);
    return false;
  }
  pid_ = pid;
  output_ = options.capture_output ? pipe_ends[0] : -1;
  exited_ = false;
  exit_code_ = 0;
  return true;
}

bool Child::Exited() {
  if (pid_ <= 0) return true;
  if (exited_) return true;
  int status = 0;
  pid_t r = waitpid(pid_, &status, WNOHANG);
  if (r == pid_ || (r < 0 && errno == ECHILD)) {
    exited_ = true;
    if (r == pid_) {
      exit_code_ = WIFEXITED(status) ? uint32_t(WEXITSTATUS(status))
                   : WIFSIGNALED(status) ? uint32_t(128 + WTERMSIG(status))
                                         : 1;
    }
  }
  return exited_;
}

bool Child::Wait(int milliseconds) {
  auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
  while (!Exited()) {
    if (milliseconds >= 0 && std::chrono::steady_clock::now() >= until) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return true;
}

void Child::Kill() {
  if (pid_ > 0 && !Exited()) {
    ::kill(pid_, SIGKILL);
    Wait(5000);
  }
}

long Child::ReadOutput(char* buffer, size_t size, int milliseconds) {
  if (output_ < 0) return -1;
  pollfd fd = {output_, POLLIN, 0};
  int ready = poll(&fd, 1, milliseconds);
  if (ready <= 0) return 0;
  ssize_t got = ::read(output_, buffer, size);
  if (got > 0) return long(got);
  if (got < 0 && (errno == EINTR || errno == EAGAIN)) return 0;
  ::close(output_);
  output_ = -1;
  return -1;
}

}  // namespace launcher::posix

#endif  // _WIN32
