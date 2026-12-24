// Characters (the Mods tab's Characters section, page_characters.cpp; Rock Band 4): Guitar Hero World Tour
// (Definitive Edition) character mods, which the player gets themselves, turned into Rock Band 4 costumes.
// - The Characters folder: Characters\ in the game's user data folder. Adding a mod copies its character.ini, its
//   .skin.xen / .tex.xen models and its .ske.xen skeleton into Characters\<folder>\; rb4_character.txt beside them
//   keeps the launcher's choices (on, gender, the costume it takes).
// - Each character takes one Rock Band 4 costume that none of the game's ready-made characters wears (the costume's
//   model and colour map replaced, its other pieces hidden), so the player picks that costume in the Rock Shop (the
//   launcher's "Rock Shop: everything unlocked" gives it free) and one head and one hair no ready-made character uses,
//   hidden for every custom character of that gender.
// - Building: mods\main_ps4.hdr (the game's archive index with the replaced files pointing into mods\mods_ps4_0.ark)
//   and mods\mods_ps4_0.ark, next to the game, from the player's own game files (GameDataRoot) and the characters
//   on. RB4Native.exe reads a game file from mods\ when it is there (lib_files.cpp, ModPath). Nothing of the game is
//   shipped: every file written is made from the player's copy.

#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace launcher::characters {

struct Character {
  std::string folder;       // Characters\<folder>, UTF-8
  std::string name;         // character.ini's [CharacterInfo] Name, else [ModInfo] Name, else the folder
  std::string author;       // [ModInfo] Author
  bool male = false;        // [CharacterInfo] Gender (none: male), changeable
  bool on = true;
  std::string costume;      // the Rock Band 4 costume it takes (its folder's name, e.g. glam_glittertard); empty: none
  std::string error;        // why it cannot be built (read when added, or the last build), English
};

// The game's own button pictures (the PS4's and the Xbox's); the frets' colours alone in the place of both; or a
// Steam Deck's or a Switch's in the Xbox ones'.
enum class ButtonArt { kGame, kColours, kSteamDeck, kSwitch };

struct Library {
  std::filesystem::path folder;  // the Characters folder
  std::vector<Character> characters;
  bool song_title = false;  // the build's: the song's title stays on screen (Settings > Game)
  ButtonArt buttons = ButtonArt::kGame;  // the build's too
};

// <the game's user data>\Characters.
std::filesystem::path CharactersFolder(const std::filesystem::path& exe_dir);
// The Characters folder's characters, by folder name.
Library Scan(const std::filesystem::path& exe_dir);
// Writes a character's choices (rb4_character.txt). False when it could not be written.
bool Save(const Library& library, const Character& character);

// A mod added from its folder (the one holding character.ini, or a folder above it): copied into the Characters
// folder, its gender read, a free costume given. `error` set (English) when it is not a character mod or could not be
// copied.
struct AddResult {
  bool ok = false;
  std::string folder;
  std::string error;
};
AddResult Add(const std::filesystem::path& exe_dir, Library& library, const std::filesystem::path& source);
// A character deleted (its folder). False with nothing changed when it could not be.
bool Remove(Library& library, size_t index);

// A costume's name as the player sees it ("glam_glittertard" -> "Glam Glittertard").
std::string CostumeDisplayName(const std::string& costume);
// Gives each character on without a costume (or with one another character on of its gender holds) a free one, from
// the game's index (GameDataRoot): the costumes no ready-made character wears whose model and colour map no other
// character's costume shares. Characters it changes are saved. False when the game's index could not be read.
bool AssignCostumes(const std::filesystem::path& exe_dir, Library& library, std::string* error);

// The build (mods\main_ps4.hdr and mods\mods_ps4_0.ark), on a thread of its own. With no character on, the two files
// are deleted. Each character's error is set by it (empty when built).
class Build {
 public:
  enum class State { kIdle, kRunning, kDone, kFailed };
  struct Progress {
    State state = State::kIdle;
    std::string current;   // the character being built
    size_t index = 0, count = 0;
    std::string error;     // kFailed: why (English)
    size_t built = 0;      // kDone: the characters in the files
  };
  ~Build();
  void Start(const std::filesystem::path& exe_dir, const Library& library);
  Progress Get() const;
  bool Running() const { return Get().state == State::kRunning; }
  // The characters' errors from the last build (by folder), to copy into the library once it is done.
  std::vector<std::pair<std::string, std::string>> Errors() const;

 private:
  void Run(std::filesystem::path exe_dir, Library library);
  mutable std::mutex mutex_;
  Progress progress_;
  std::vector<std::pair<std::string, std::string>> errors_;
  std::thread thread_;
};

// The same, given the folders (the test tool's).
Library ScanFolder(const std::filesystem::path& characters_folder);
AddResult AddFrom(const std::filesystem::path& characters_folder, Library& library, const std::filesystem::path& source);
bool AssignCostumesIn(const std::filesystem::path& game_data, Library& library, std::string* error);

// Whether mods\ holds files built with this launcher's fixes, this setting and the player's logo.png and logo_title.png as
// they are now (else they are built once).
bool FilesCurrent(const std::filesystem::path& out_folder, bool song_title, ButtonArt buttons);
// The buttons that the files there were built with, whatever their logo.
ButtonArt BuiltButtons(const std::filesystem::path& out_folder);

// The whole build, on the calling thread (Build's work; the test tool's). `progress` told each character's name.
// Returns the error (empty: built). `errors` gets each character's own error.
std::string BuildFiles(const std::filesystem::path& game_data, const std::filesystem::path& characters_folder,
                       const std::vector<Character>& characters, const std::filesystem::path& out_folder,
                       const std::function<void(size_t, const std::string&)>& progress,
                       std::vector<std::pair<std::string, std::string>>& errors, bool song_title = false,
                       ButtonArt buttons = ButtonArt::kGame);

}  // namespace launcher::characters
