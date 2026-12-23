#pragma once

// Online play's scripts (online\ next to the launcher) run without a window, for the Online tab: what they and the
// programs they start say goes to logs\online.log, which the tab shows. RB4_ONLINE_HIDDEN tells them that nobody can
// see or answer them (client/play.ps1, client/host.mjs): questions get boxes of their own, and everything ends with the
// game, or when Stop() makes userdata\online\stop.

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

namespace launcher {

class OnlineRun {
 public:
  // Runs a script of `exe_dir`'s online\ (one at a time). False, with why in Lines(), when it cannot be started.
  bool Start(const std::filesystem::path& exe_dir, const wchar_t* script);
  void Stop();
  bool Running();
  bool Stopping() const { return stopping_; }
  // What the last one has said, the newest last; read again at most twice a second.
  const std::vector<std::string>& Lines();

 private:
  void* process_ = nullptr;  // a HANDLE; kept until it has ended
  bool stopping_ = false;
  std::filesystem::path log_, stop_file_;
  std::vector<std::string> lines_;
  std::chrono::steady_clock::time_point read_at_{};
};

}  // namespace launcher
