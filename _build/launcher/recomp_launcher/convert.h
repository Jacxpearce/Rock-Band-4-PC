// The Convert tab (launcher next, page_convert.cpp, game::kHasConvert): Clone Hero songs (a folder with song.ini, or a
// .sng file) made into Rock Band 3 packages (rb3con files) by Onyx (github.com/mtolly/onyx, its command line), into
// RB3-Blitz Conversions\ in the player's DLC folder, where the DLC page lists them like any other package.
//
// Onyx is a program of its own (GPL v3), next to the launcher in onyx\: onyx\onyx.exe on Windows (its command-line
// build), onyx/AppRun on Linux (its AppImage, extracted). Each song is two runs of it: `onyx import <song> --to
// <project>` makes an Onyx project of it, the launcher adds a Rock Band 3 target to the project's song.yml (Magma when
// it works, else without it: `magma: try`), and `onyx build <project>\song.yml --target rb3 --to <file>` makes the
// package, which the launcher marks as downloadable content (Onyx makes saved-game content, which the game does not
// read from the DLC folder). The projects are made in <user data>\Convert (not in the DLC folder, which the DLC page reads) and deleted
// after each song.

#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// The game: GAME_PS4_TITLE_ID (src\project.h) chooses ForgeTool over Onyx, here and in convert.cpp.
#include "game.h"

namespace launcher {

// Custom songs' conversion (ForgeTool, Onyx; the DLC tab's Clone Hero and Convert sections) is Windows-only for now:
// on Linux those sections are hidden and no Clone Hero library is read.
#ifdef _WIN32
inline constexpr bool kSongConversion = true;
#else
inline constexpr bool kSongConversion = false;
#endif

// A song to convert: a Clone Hero song folder (its song.ini) or a .sng file, with what its metadata names.
struct ConvertSource {
  std::filesystem::path path;
  bool sng = false;
  // A Rock Band 3 package (an rb3con: an Xbox 360 CON/LIVE file), converted too for a PlayStation 4 game.
  bool con = false;
  std::string title;   // UTF-8; the folder's or file's name when the song has none
  std::string artist;  // UTF-8; may be empty
  // A PlayStation 4 game: this song's source code (ForgeTool's --origin), over the conversion's (SetOrigin).
  std::string origin;
  // "Artist - Title", or the title alone.
  std::string Label() const { return artist.empty() ? title : artist + " - " + title; }
};

// The songs at `path`: the folder itself when it has a song.ini, the file when it is a .sng (or, for a PlayStation 4
// game, an rb3con), else every song folder and .sng file (and rb3con) below it (6 folders deep at most, 50000 songs at most). Sorted by their labels.
std::vector<ConvertSource> FindConvertSources(const std::filesystem::path& path);

// Onyx's program next to the launcher (empty when it is not there).
std::filesystem::path OnyxProgram(const std::filesystem::path& exe_dir);

// A song source's code, as ForgeTool makes it for a song's game_origin (17 characters: lower case letters, digits,
// underscores): "Clone Hero" -> "clone_hero". Empty when the name has none of those.
std::string SourceCode(const std::string& name);
// A song source of community songs ported from other games (Guitar Hero III, ...), typed as its code ("gh3") or its
// name in any case: true, with the code and the name every player gets for it.
bool KnownSource(const std::string& typed, std::string* code, std::string* name);
// rb4_sources.txt next to the game ("code = Name" lines): the name the game's song list shows for a source of the
// player's (RB4Native.exe, song_sources.cpp). The code's line is replaced, the others kept.
void SaveSourceName(const std::filesystem::path& exe_dir, const std::string& code, const std::string& name);
// A made song's source changed without making it again: its add-on folder (as named in the DLC folder, UTF-8) gets the
// new code in its song data and moves to that source's folder. False when the add-on or its song data is not found.
bool ChangeSongOrigin(const std::filesystem::path& exe_dir, const std::string& folder, const std::string& origin);
// The same for any add-on folder, where it is (one of the player's own folder too): its songs' game_origin written
// (at most 17 characters); how many songs, -1 when one could not be.
int SetAddOnOrigin(const std::filesystem::path& addon, const std::string& origin);
// One song's: its .songdta_ps4's game_origin written; false when it could not be.
bool SetSongDataOrigin(const std::filesystem::path& data, const std::string& origin);

// Where the packages go: <DLC folder>\RB3-Blitz Conversions.
inline std::filesystem::path ConversionsFolder(const std::filesystem::path& dlc_folder) {
#ifdef GAME_PS4_TITLE_ID
  // A PlayStation 4 game: ForgeTool's add-on folders, which the DLC page and the game read where they are.
  return dlc_folder / "RB4 Conversions";
#else
  return dlc_folder / "RB3-Blitz Conversions";
#endif
}

// The conversion of a list of songs, one after the other on a thread of its own.
class Conversion {
 public:
  enum class State { kIdle, kRunning, kDone, kCancelled };
  enum class SongState { kWaiting, kImporting, kBuilding, kDone, kFailed, kSkipped };
  struct Song {
    ConvertSource source;
    SongState state = SongState::kWaiting;
    std::string output;  // the package's file name (UTF-8), once made
    std::string error;   // why it failed (UTF-8): Onyx's last error line
  };
  struct Progress {
    State state = State::kIdle;
    std::vector<Song> songs;
    size_t current = 0;  // the song being converted
    double seconds = 0.0;
    std::filesystem::path log;  // the current or last song's Onyx output
  };

  Conversion() = default;
  ~Conversion();
  Conversion(const Conversion&) = delete;
  Conversion& operator=(const Conversion&) = delete;

  // False when one runs already.
  bool Start(const std::filesystem::path& onyx, const std::filesystem::path& work_folder,
             const std::filesystem::path& output_folder, std::vector<ConvertSource> songs);
  void Cancel();
  Progress Get() const;
  // Back to kIdle once it ended (the page's list emptied).
  void Reset();
  // A PlayStation 4 game: the source the next conversion gives its songs (ForgeTool's --origin, a SourceCode);
  // empty: each song's own.
  void SetOrigin(std::string code) { origin_ = std::move(code); }

 private:
  void Run(std::filesystem::path onyx, std::filesystem::path work, std::filesystem::path output);
#ifdef GAME_PS4_TITLE_ID
  void RunForgeTool(std::filesystem::path forgetool, std::filesystem::path work, std::filesystem::path output);
  void RunOnyxSongs(std::filesystem::path onyx, std::filesystem::path work, std::filesystem::path output);
#endif
  void SetSong(size_t index, SongState state, const std::string& output = {}, const std::string& error = {});

  mutable std::mutex mutex_;
  Progress progress_;
  std::thread thread_;
  std::atomic<bool> cancel_{false};
  std::string origin_;
};

}  // namespace launcher
