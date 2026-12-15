// The Clone Hero library of a PlayStation 4 game (the DLC tab's "Clone Hero songs" folder): each of its songs made once
// into an add-on of the game's by ForgeTool's ch2folder --stems (its chart, song data and a stem mogg: the audio stems
// left where they are, played by RB4Native.exe), in addcont\<title ID>\Clone Hero, under the Clone Hero source. At the
// launcher's start the folder is read again: songs new or changed since are made, the add-ons of songs no longer
// there are deleted. Nothing is ever converted while the game plays.

#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "convert.h"

namespace launcher {

// The folder chosen (rb4_clone_hero.txt next to the launcher); empty when none.
std::filesystem::path CloneHeroFolder(const std::filesystem::path& exe_dir);
void SaveCloneHeroFolder(const std::filesystem::path& exe_dir, const std::filesystem::path& folder);

// The import's own folder next to the launcher (clone_hero\): its index, the .sng files' stems (stems\<key>), its work.
std::filesystem::path CloneHeroData(const std::filesystem::path& exe_dir);
// A song's key: its path's hash (16 hex digits), the name of its stems' folder.
std::string CloneHeroKey(const std::filesystem::path& song);

// The library's folders' own sources (clone_hero\sources.txt, "folder<TAB>Source name" lines): a song anywhere in one
// of the library's top-level folders goes under that folder's source, the others under Clone Hero. A song whose source
// changed is made again at the next reading. Folders and names in UTF-8.
std::map<std::string, std::string> CloneHeroSources(const std::filesystem::path& exe_dir);
void SaveCloneHeroSources(const std::filesystem::path& exe_dir, const std::map<std::string, std::string>& sources);
// The library's top-level folders (their names, sorted).
std::vector<std::string> CloneHeroTopFolders(const std::filesystem::path& exe_dir);
// A typed source as its code and the name the game shows (convert.h's SourceCode and KnownSource): "Clone Hero" when empty.
std::pair<std::string, std::string> CloneHeroSourceOf(std::string name);

struct CloneHeroScan {
  std::vector<ConvertSource> to_make;  // new or changed since they were made
  int known = 0;                       // made before (or failed before), unchanged
  int removed = 0;                     // no longer in the folder: their add-ons deleted
  bool available = true;               // false: the folder is not there (a drive unplugged): nothing deleted
};
// Reads the folder against the index (a thread's work: a big library takes a while).
CloneHeroScan ScanCloneHero(const std::filesystem::path& exe_dir);
// Records what a conversion of the library made, and what failed (not tried again until it changes).
void SaveCloneHeroIndex(const std::filesystem::path& exe_dir, const Conversion::Progress& made);

}  // namespace launcher
