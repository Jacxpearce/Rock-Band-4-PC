// The launcher's first run: what a disc image is for this game, and extracting its files next to the
// launcher (assets\) on a thread of its own. The screens are page_install.cpp.

#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

#include "iso.h"

namespace launcher {

// The game's files are installed: assets\default.xex next to the launcher, the repository's assets\ of a
// development build (the path the game itself falls back to), or a --game_data_root on the command line.
bool GameInstalled(const std::filesystem::path& exe_dir);
// The folder of the game's files: assets\ next to the launcher, or the repository's of a development build; empty if
// neither has them.
std::filesystem::path GameFilesFolder(const std::filesystem::path& exe_dir);
// The game files the game reads (launcher next, the base of the mod packs' patches): a --game_data_root on the
// launcher's command line, which Play passes on to the game (relative to the launcher's folder, the game's working
// folder), else GameFilesFolder.
std::filesystem::path GameDataRoot(const std::filesystem::path& exe_dir);

struct IsoCheck {
  enum class Result {
    kValid,
    kUnreadable,    // cannot be opened, or a damaged image
    kNotXbox,       // no Xbox game partition
    kNoExecutable,  // no default.xex at its root
    kOtherGame,     // another title ID
    kOtherVersion,  // this game, another executable (another region or version)
    kNoBase,        // a PlayStation 4 game: the game's own package is not in the chosen package's folder
    kNoUpdate,      // a PlayStation 4 game: the update the port needs is not in that folder
  };
  Result result = Result::kUnreadable;
  std::filesystem::path path;
  uint64_t file_size = 0;
  iso::Image image;
  uint32_t title_id = 0;
  uint32_t crc = 0;
  // An Xbox Live Arcade package (STFS: LIVE, PIRS or CON), not a disc image: the game executable extracts it
  // (Rock Band Blitz's RBBRecomp patch; its --extract_game_package tool mode). image.total_bytes is its content size.
  bool package = false;
  // A PlayStation 4 game: what the chosen package's folder holds ("Game 01.00 · update 02.21 · 3 add-ons"), or the
  // version of a dump.
  std::string ps4_found;
};

// An Xbox 360 package file (STFS: LIVE, PIRS or CON) rather than a disc image.
bool IsPackageFile(const std::filesystem::path& path);

// Reads the image and its executable (a few MB). Slow on a slow disk: run it off the UI thread.
IsoCheck CheckIso(const std::filesystem::path& path);

// Free bytes on the volume of `path`, or 0 if unknown.
uint64_t FreeSpace(const std::filesystem::path& path);

class Extraction {
 public:
  enum class State { kIdle, kRunning, kDone, kFailed, kCancelled };
  struct Progress {
    State state = State::kIdle;
    uint64_t done = 0;
    uint64_t total = 0;
    std::string current;  // the file being written, relative, UTF-8
    std::string error;    // with kFailed: the system's message
    std::string error_path;
  };

  ~Extraction();
  // Copies the image's files into `destination`, the disc executable last. Each file is written as name.part and
  // renamed when complete; a failed or cancelled extraction removes what it wrote.
  void Start(const std::filesystem::path& iso_path, const iso::Image& image, const std::filesystem::path& destination);
  // Stops the extraction and waits for its thread.
  void Cancel();
  Progress Get() const;

 private:
  void Run(std::filesystem::path iso_path, iso::Image image, std::filesystem::path destination);
  // A package: the game executable's --extract_game_package tool mode does the work, its progress read from its
  // standard output.
  void RunPackage(const std::filesystem::path& package, const std::filesystem::path& destination);
  void Fail(const std::string& path, unsigned long code);

  std::thread worker_;
  mutable std::mutex mutex_;
  Progress progress_;
  std::atomic<bool> cancel_{false};
};

}  // namespace launcher
