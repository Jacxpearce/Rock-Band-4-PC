#pragma once

// Online play (online\online.cmd, client/online.mjs) runs without a window while the Online tab's switch is on: what it
// and the programs it starts say goes to logs\online.log, which the tab shows. RB4_ONLINE_HIDDEN tells them that nobody
// can see or answer them. It ends with the launcher, or when Stop() makes userdata\online\stop.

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
  // The user folder the game goes online with (RB4_USER_DIR), once this PC is online; else empty.
  std::filesystem::path Ready();

 private:
  void* process_ = nullptr;  // a HANDLE; kept until it has ended
  bool stopping_ = false;
  std::filesystem::path log_, stop_file_, ready_file_;
  std::vector<std::string> lines_;
  std::chrono::steady_clock::time_point read_at_{};
};

}  // namespace launcher
