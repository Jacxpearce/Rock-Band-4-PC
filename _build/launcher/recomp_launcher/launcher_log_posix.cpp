// The launcher's log and watchdog (launcher_log.h), on Linux: logs\launcher_NNN.log next to the executable (the
// game's user data folder when that cannot be written), the last 20 runs kept. The watchdog logs a main loop that has
// not come round for 3 seconds; no dumps (a core dump is the system's). launcher_log.cpp is the Windows build's.

#ifndef _WIN32

#include "launcher_log.h"

#include <sys/time.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <cwctype>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "game.h"
#include "gxnova_mode.h"
#include "posix.h"

namespace launcher {
namespace {

constexpr int kKeptRuns = 20;
constexpr auto kStallAfter = std::chrono::seconds(3);

std::mutex g_mutex;
std::filesystem::path g_folder;  // where the log is
FILE* g_file = nullptr;
int g_run = 0;

int RunOf(const std::string& name) {
  const std::string prefix = "launcher_";
  if (name.rfind(prefix, 0) != 0) return -1;
  size_t i = prefix.size();
  int run = 0;
  size_t digits = 0;
  while (i < name.size() && name[i] >= '0' && name[i] <= '9' && digits < 9) {
    run = run * 10 + (name[i] - '0');
    ++i;
    ++digits;
  }
  if (!digits || i >= name.size() || (name[i] != '.' && name[i] != '_')) return -1;
  return run;
}

FILE* OpenIn(const std::filesystem::path& folder, int& run_out) {
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  std::vector<std::pair<int, std::filesystem::path>> files;
  int last = 0;
  for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
    int run = RunOf(it->path().filename().string());
    if (run >= 0) {
      last = std::max(last, run);
      files.emplace_back(run, it->path());
    }
  }
  int run = last + 1;
  for (const auto& [old_run, path] : files) {
    if (old_run <= run - kKeptRuns) std::filesystem::remove(path, error);
  }
  char name[32];
  std::snprintf(name, sizeof(name), "launcher_%03d.log", run);
  run_out = run;
  return std::fopen((folder / name).c_str(), "wb");
}

std::atomic<int64_t> g_beat{0};
std::atomic<bool> g_waiting{false};

int64_t NowNs() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

struct WatchdogState {
  std::mutex mutex;
  std::condition_variable wake;
  std::thread thread;
  bool stop = false;
  bool closing = false;
};
WatchdogState* g_watchdog = nullptr;

void WatchdogRun(WatchdogState* state) {
  bool stalled = false;
  int64_t stall_beat = 0;
  std::unique_lock lock(state->mutex);
  while (!state->wake.wait_for(lock, std::chrono::milliseconds(500), [state] { return state->stop; })) {
    if (state->closing) continue;
    lock.unlock();
    const int64_t beat = g_beat.load(std::memory_order_relaxed);
    const bool late = beat && !g_waiting.load(std::memory_order_relaxed) &&
                      NowNs() - beat > std::chrono::duration_cast<std::chrono::nanoseconds>(kStallAfter).count();
    if (late && !stalled) {
      stalled = true;
      stall_beat = beat;
      Log("watchdog: the main loop has not come round for %lld s", static_cast<long long>(kStallAfter.count()));
    } else if (stalled && beat != stall_beat) {
      stalled = false;
      Log("watchdog: the main loop came round again, after %.1f s", double(beat - stall_beat) / 1e9);
    }
    lock.lock();
  }
}

}  // namespace

std::filesystem::path LogFolder() {
  std::lock_guard lock(g_mutex);
  return g_folder;
}

void OpenLog(const std::filesystem::path& exe_dir) {
  // RecompLauncher's data folder (gxnova_mode.h), as on Windows.
  const std::filesystem::path data_logs = gxnova::DataLogFolder();
  std::filesystem::path folder = data_logs.empty() ? exe_dir / "logs" : data_logs;
  int run = 0;
  FILE* file = OpenIn(folder, run);
  if (!file) {
    // A folder that cannot be written: the game's user data folder then (~/.local/share/<name>/logs).
    folder = posix::DataHome() / game::kDocumentsFolder / "logs";
    file = OpenIn(folder, run);
  }
  if (!file) return;
  std::lock_guard lock(g_mutex);
  g_file = file;
  g_run = run;
  g_folder = folder;
}

void Log(const char* format, ...) {
  std::lock_guard lock(g_mutex);
  if (!g_file) return;
  timeval now = {};
  gettimeofday(&now, nullptr);
  std::tm local = {};
  localtime_r(&now.tv_sec, &local);
  std::fprintf(g_file, "[%04d-%02d-%02d %02d:%02d:%02d.%03d] [t%u] ", local.tm_year + 1900, local.tm_mon + 1,
               local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec, int(now.tv_usec / 1000), posix::ThreadId());
  va_list arguments;
  va_start(arguments, format);
  std::vfprintf(g_file, format, arguments);
  va_end(arguments);
  std::fputc('\n', g_file);
  std::fflush(g_file);
}

std::string LogText(const std::wstring& text) { return posix::Utf8(text); }

void Heartbeat() { g_beat.store(NowNs(), std::memory_order_relaxed); }

void SetWaiting(bool waiting) { g_waiting.store(waiting, std::memory_order_relaxed); }

Watchdog::Watchdog(void*) {
  if (g_watchdog) return;
  g_watchdog = new WatchdogState;
  g_watchdog->thread = std::thread(WatchdogRun, g_watchdog);
}

Watchdog::~Watchdog() {
  WatchdogState* state = g_watchdog;
  if (!state) return;
  {
    std::lock_guard lock(state->mutex);
    state->stop = true;
  }
  state->wake.notify_all();
  state->thread.join();
  g_watchdog = nullptr;
  delete state;
}

void Watchdog::Closing() {
  if (WatchdogState* state = g_watchdog) {
    std::lock_guard lock(state->mutex);
    state->closing = true;
  }
}

}  // namespace launcher

#endif  // _WIN32
