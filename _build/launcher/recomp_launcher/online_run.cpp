#include "online_run.h"

#include <fstream>
#include <iterator>
#include <string_view>

#ifdef _WIN32
#include <windows.h>
#endif

namespace launcher {

bool OnlineRun::Start(const std::filesystem::path& exe_dir, const wchar_t* script) {
#ifdef _WIN32
  if (Running()) return false;
  log_ = exe_dir / L"logs" / L"online.log";
  stop_file_ = exe_dir / L"userdata" / L"online" / L"stop";
  ready_file_ = exe_dir / L"userdata" / L"online" / L"ready";
  lines_.clear();
  stopping_ = false;
  read_at_ = {};
  std::error_code ec;
  std::filesystem::create_directories(log_.parent_path(), ec);
  std::filesystem::create_directories(stop_file_.parent_path(), ec);
  std::filesystem::remove(stop_file_, ec);
  std::filesystem::remove(ready_file_, ec);  // of one that was killed

  SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
  HANDLE out = CreateFileW(log_.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
  HANDLE in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
  if (out == INVALID_HANDLE_VALUE || in == INVALID_HANDLE_VALUE) {
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    lines_ = {"logs\\online.log could not be written."};
    return false;
  }
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdInput = in;
  startup.hStdOutput = startup.hStdError = out;
  wchar_t shell[MAX_PATH]{};
  GetSystemDirectoryW(shell, MAX_PATH - 16);
  wcscat_s(shell, L"\\cmd.exe");
  const std::filesystem::path folder = exe_dir / L"online";
  // The quotes around the quoted path are cmd's own.
  std::wstring command = std::wstring(L"cmd.exe /d /c \"\"") + (folder / script).wstring() + L"\"\"";
  // For the scripts only: taken back once they are started.
  SetEnvironmentVariableW(L"RB4_ONLINE_HIDDEN", L"1");
  SetEnvironmentVariableW(L"RB4_LAUNCHER_PID", std::to_wstring(GetCurrentProcessId()).c_str());
  SetEnvironmentVariableW(L"NODE_NO_WARNINGS", L"1");
  PROCESS_INFORMATION process{};
  const BOOL started = CreateProcessW(shell, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                      folder.c_str(), &startup, &process);
  const DWORD error = GetLastError();
  for (const wchar_t* name : {L"RB4_ONLINE_HIDDEN", L"RB4_LAUNCHER_PID", L"NODE_NO_WARNINGS"}) {
    SetEnvironmentVariableW(name, nullptr);
  }
  CloseHandle(in);
  CloseHandle(out);
  if (!started) {
    lines_ = {"Online play could not be started (error " + std::to_string(error) + ")."};
    log_.clear();
    return false;
  }
  CloseHandle(process.hThread);
  process_ = process.hProcess;
  return true;
#else
  (void)exe_dir, (void)script;
  return false;
#endif
}

void OnlineRun::Stop() {
  if (!Running()) return;
  std::ofstream{stop_file_};
  stopping_ = true;
}

bool OnlineRun::Running() {
#ifdef _WIN32
  if (!process_) return false;
  if (WaitForSingleObject(process_, 0) == WAIT_TIMEOUT) return true;
  CloseHandle(process_);
  process_ = nullptr;
  stopping_ = false;
  read_at_ = {};  // its last words
  std::error_code ec;
  std::filesystem::remove(stop_file_, ec);
#endif
  return false;
}

std::filesystem::path OnlineRun::Ready() {
  if (!Running()) return {};
  std::ifstream file(ready_file_, std::ios::binary);
  const std::string path((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  return std::filesystem::path(std::u8string(path.begin(), path.end()));
}

const std::vector<std::string>& OnlineRun::Lines() {
  const auto now = std::chrono::steady_clock::now();
  if (log_.empty() || now - read_at_ < std::chrono::milliseconds(500)) return lines_;
  read_at_ = now;
  std::ifstream file(log_, std::ios::binary);
  if (!file) return lines_;
  lines_.clear();
  for (std::string line; std::getline(file, line);) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    const std::string_view view = line;
    // Steam's own chatter as its library starts.
    if (view.empty() || view.starts_with("Setting breakpad") || view.starts_with("SteamInternal_")) continue;
    lines_.push_back(std::move(line));
  }
  return lines_;
}

}  // namespace launcher
