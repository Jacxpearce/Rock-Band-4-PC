// The Convert tab (launcher next; convert.h, game::kHasConvert): Clone Hero songs made into Rock Band 3 packages by
// Onyx, into the DLC folder's RB3-Blitz Conversions folder. The DLC page's layout: the title and its line; at the left (56 dp,
// 340 wide) what the tab does, where the packages go, the buttons; a hairline at 432; at the right the songs, a row
// each (64 dp), with what is being done to each.

#include <SDL3/SDL_dialog.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <future>
#include <string>
#include <vector>

#include "app.h"
#include "convert.h"
#include "dlc.h"
#include "game.h"
#include "launcher_log.h"
#include "pages.h"
#include "ui/backdrop.h"
#include "ui/board.h"

namespace launcher {

using namespace ui;

namespace {

std::string Utf8Of(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
}

std::filesystem::path PathOf(const std::string& utf8) {
  return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

std::string Format(const char* format, const std::string& a) {
  char text[1024];
  std::snprintf(text, sizeof(text), format, a.c_str());
  return text;
}

std::string Format(const char* format, int a, int b = 0) {
  char text[256];
  std::snprintf(text, sizeof(text), format, a, b);
  return text;
}

// A path cut in its middle to fit `width` ("D:\Songs\…\RB3-Blitz Conversions").
std::string FitPath(const Type& type, const std::string& text, float width) {
  if (MeasureText(type, text).x <= width) return text;
  // By UTF-8 characters: their first bytes.
  std::vector<size_t> starts;
  for (size_t i = 0; i < text.size(); ++i) {
    if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) starts.push_back(i);
  }
  size_t front = starts.size() / 2, back = starts.size() - front;
  while (front + back > 2) {
    if (front > back) --front; else --back;
    std::string candidate = text.substr(0, front < starts.size() ? starts[front] : text.size()) + "\xE2\x80\xA6" +
                            text.substr(starts[starts.size() - back]);
    if (MeasureText(type, candidate).x <= width) return candidate;
  }
  return "\xE2\x80\xA6";
}

// Where the converted songs go. A PlayStation 4 game: its add-ons folder next to it (addcont\<title ID>), where they
// are installed like any other add-on (the DLC page lists them, on, off or removed) with no folder to choose first.
// Otherwise <DLC folder>\RB3-Blitz Conversions, empty while no DLC folder is chosen.
std::filesystem::path ConvertOutput(const std::filesystem::path& exe_dir, const std::optional<DlcLibrary>& library) {
#ifdef GAME_PS4_TITLE_ID
  (void)library;
  return DlcFolder(exe_dir);
#else
  (void)exe_dir;
  return library && !library->folder.empty() ? ConversionsFolder(library->folder) : std::filesystem::path();
#endif
}

// GXNova's board (page_dlc_board.cpp's columns, dp): the page from 402 to the panel's left less 40; the panel 550 wide
// 72 from the right; all from 150 to 90 above the bottom.
constexpr float kBoardTop = 150.0f;
constexpr float kBoardBottom = 90.0f;
constexpr float kBoardListLeft = 402.0f;
constexpr float kBoardPanelWidth = 550.0f;
constexpr float kBoardMargin = 72.0f;
constexpr float kBoardPanelGap = 40.0f;
constexpr Type kBoardTitle{Font::kTitle, 44, -0.02f};
constexpr Type kBoardIntro{Font::kUiRegular, 20};
constexpr Type kBoardCaps{Font::kMono, 13, 0.16f};
constexpr Type kBoardPath{Font::kMonoBold, 19};
constexpr Type kBoardSub{Font::kUiRegular, 16};
constexpr Type kBoardNote{Font::kUiRegular, 16};
constexpr Type kBoardRow{Font::kUiSemiBold, 18};
constexpr Type kBoardEmpty{Font::kUiRegular, 17};
constexpr ImU32 kBoardRowText = Hex(0xE9E1DC);

}  // namespace

void App::BrowseConvertFolder() {
  // As BrowseDlc: the dialog answers on a thread of its own, PollConvert takes what was chosen on the UI thread.
  auto* holder = new std::shared_ptr<PathsDialog>(convert_dialog_);
  SDL_ShowOpenFolderDialog(
      [](void* userdata, const char* const* folders, int) {
        auto* result = static_cast<std::shared_ptr<PathsDialog>*>(userdata);
        if (folders) {
          std::lock_guard lock((*result)->mutex);
          for (const char* const* f = folders; *f; ++f) (*result)->paths.emplace_back(*f);
        }
        delete result;
      },
      holder, window_, nullptr, true);
}

void App::BrowseConvertFiles() {
#ifdef GAME_PS4_TITLE_ID
  // Rock Band 3 packages have no extension of their own (often _rb3con at the end of the name): all files.
  static const SDL_DialogFileFilter kFilters[] = {{"Clone Hero song or Rock Band 3 package", "*"}};
#else
  static const SDL_DialogFileFilter kFilters[] = {{"Clone Hero song (.sng, song.ini)", "sng;ini"}};
#endif
  auto* holder = new std::shared_ptr<PathsDialog>(convert_dialog_);
  SDL_ShowOpenFileDialog(
      [](void* userdata, const char* const* files, int) {
        auto* result = static_cast<std::shared_ptr<PathsDialog>*>(userdata);
        if (files) {
          std::lock_guard lock((*result)->mutex);
          for (const char* const* f = files; *f; ++f) (*result)->paths.emplace_back(*f);
        }
        delete result;
      },
      holder, window_, kFilters, 1, nullptr, true);
}

void App::AddConvertPaths(std::vector<std::string> paths) {
  if (paths.empty()) return;
  if (conversion_.Get().state == Conversion::State::kRunning) {
    convert_notice_ = t_.convert_busy;
    convert_notice_error_ = true;
    return;
  }
  // Songs of a conversion that ended make way for the new ones.
  if (conversion_.Get().state != Conversion::State::kIdle) {
    conversion_.Reset();
    convert_list_.clear();
  }
  convert_pending_.insert(convert_pending_.end(), paths.begin(), paths.end());
  if (convert_scan_.valid()) return;  // taken when the search under way ends
  std::vector<std::string> searched;
  searched.swap(convert_pending_);
  convert_searched_ = searched.size() == 1 ? Utf8Of(PathOf(searched[0]).filename()) : std::string();
  for (const std::string& p : searched) Log("convert: looking for songs in %s", p.c_str());
  convert_notice_.clear();
  convert_scan_ = std::async(std::launch::async, [searched] {
    std::vector<ConvertSource> found;
    for (const std::string& p : searched) {
      std::vector<ConvertSource> some = FindConvertSources(PathOf(p));
      found.insert(found.end(), std::make_move_iterator(some.begin()), std::make_move_iterator(some.end()));
    }
    return found;
  });
}

void App::PollConvert() {
  if (!game::kHasConvert || !kSongConversion) return;
  {
    std::vector<std::string> chosen;
    {
      std::lock_guard lock(convert_dialog_->mutex);
      chosen.swap(convert_dialog_->paths);
    }
    if (!chosen.empty()) AddConvertPaths(std::move(chosen));
  }
  if (convert_scan_.valid() && convert_scan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    std::vector<ConvertSource> found = convert_scan_.get();
    int added = 0;
    for (ConvertSource& source : found) {
      const bool listed = std::any_of(convert_list_.begin(), convert_list_.end(),
                                      [&](const ConvertSource& s) { return s.path == source.path; });
      if (listed) continue;
      convert_list_.push_back(std::move(source));
      ++added;
    }
    Log("convert: %d songs found, %d new in the list", int(found.size()), added);
    if (found.empty()) {
      convert_notice_ = Format(t_.convert_none_found, convert_searched_.empty() ? std::string("\xE2\x80\xA6")
                                                                                 : convert_searched_);
      convert_notice_error_ = true;
    } else {
      convert_notice_ = added == 1 ? std::string(t_.convert_added_one) : Format(t_.convert_added, added);
      convert_notice_error_ = false;
    }
    if (!convert_pending_.empty()) {
      std::vector<std::string> more;
      more.swap(convert_pending_);
      AddConvertPaths(std::move(more));
    }
  }
  // A conversion ended: the DLC page reads the folder again (its new packages are on in the game's list), and a
  // PlayStation 4 game's installed add-ons, where the songs went.
  const Conversion::State state = conversion_.Get().state;
  if (state != convert_state_seen_) {
    if (convert_state_seen_ == Conversion::State::kRunning && state != Conversion::State::kRunning) {
      ReadDlcLibrary();
#ifdef GAME_PS4_TITLE_ID
      ListDlc();
#endif
    }
    convert_state_seen_ = state;
  }
}

void App::BrowseCloneHero() {
  // As BrowseDlc: the dialog answers on a thread of its own, PollCloneHero takes the folder.
  auto* holder = new std::shared_ptr<DialogResult>(clone_hero_dialog_);
  SDL_ShowOpenFolderDialog(
      [](void* userdata, const char* const* folders, int) {
        auto* result = static_cast<std::shared_ptr<DialogResult>*>(userdata);
        if (folders && folders[0]) {
          std::lock_guard lock((*result)->mutex);
          (*result)->path = folders[0];
        }
        delete result;
      },
      holder, window_, nullptr, false);
}

void App::StartCloneHeroScan() {
#ifdef GAME_PS4_TITLE_ID
  if (clone_hero_scan_.valid() || clone_hero_conversion_.Get().state == Conversion::State::kRunning) {
    clone_hero_rescan_ = true;
    return;
  }
  clone_hero_folder_ = CloneHeroFolder(exe_dir_);
  clone_hero_left_ = 0;
  if (clone_hero_folder_.empty()) return;
  clone_hero_note_ = t_.clone_hero_reading;
  clone_hero_scan_ = std::async(std::launch::async, [dir = exe_dir_] { return ScanCloneHero(dir); });
#endif
}

void App::PollCloneHero() {
  if (!kSongConversion) return;  // not on Linux for now (convert.h)
#ifdef GAME_PS4_TITLE_ID
  if (!clone_hero_started_) {
    clone_hero_started_ = true;
    StartCloneHeroScan();
  }
  {
    std::optional<std::string> chosen;
    {
      std::lock_guard lock(clone_hero_dialog_->mutex);
      chosen.swap(clone_hero_dialog_->path);
    }
    if (chosen) {
      SaveCloneHeroFolder(exe_dir_, PathOf(*chosen));
      Log("clone hero: the folder is now %s", chosen->c_str());
      StartCloneHeroScan();
    }
  }
  if (clone_hero_scan_.valid() && clone_hero_scan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    CloneHeroScan scan = clone_hero_scan_.get();
    clone_hero_known_ = scan.known;
    char text[256];
    std::snprintf(text, sizeof(text), t_.clone_hero_ready, scan.known);
    clone_hero_note_ = scan.available ? text : t_.clone_hero_missing;
    if (scan.removed) ListDlc();
    if (!scan.to_make.empty()) {
      const std::filesystem::path forgetool = OnyxProgram(exe_dir_);
      if (forgetool.empty()) {
        clone_hero_note_ = t_.convert_no_onyx;
      } else {
        // Their source, for ForgeTool's game_origin and the game's song list.
        SaveSourceName(exe_dir_, "clone_hero", "Clone Hero");
        clone_hero_conversion_.SetOrigin("clone_hero");
        if (clone_hero_conversion_.Start(forgetool, CloneHeroData(exe_dir_) / "work", DlcFolder(exe_dir_),
                                         std::move(scan.to_make))) {
          clone_hero_seen_ = Conversion::State::kRunning;
        }
      }
    } else if (clone_hero_rescan_) {
      clone_hero_rescan_ = false;
      StartCloneHeroScan();
    }
  }
  const Conversion::State state = clone_hero_conversion_.Get().state;
  if (clone_hero_seen_ == Conversion::State::kRunning && state != Conversion::State::kRunning) {
    const Conversion::Progress progress = clone_hero_conversion_.Get();
    SaveCloneHeroIndex(exe_dir_, progress);
    int made = 0, failed = 0;
    for (const Conversion::Song& song : progress.songs) {
      made += song.state == Conversion::SongState::kDone;
      failed += song.state == Conversion::SongState::kFailed;
    }
    char text[256];
    std::snprintf(text, sizeof(text), t_.clone_hero_ready, clone_hero_known_ + made);
    clone_hero_note_ = text;
    if (failed) {
      std::snprintf(text, sizeof(text), t_.clone_hero_failed, failed);
      clone_hero_note_ += text;
    }
    if (state == Conversion::State::kCancelled) {
      clone_hero_left_ = int(progress.songs.size()) - made - failed;
      if (clone_hero_left_ > 0) {
        std::snprintf(text, sizeof(text), t_.clone_hero_stopped, clone_hero_left_);
        clone_hero_note_ += text;
        // A folder or a source changed meanwhile waits for Continue too, which reads the library again.
        clone_hero_folder_ = CloneHeroFolder(exe_dir_);
        clone_hero_rescan_ = false;
      }
    }
    clone_hero_conversion_.Reset();
    ListDlc();
    if (clone_hero_rescan_) {
      clone_hero_rescan_ = false;
      clone_hero_seen_ = Conversion::State::kIdle;
      StartCloneHeroScan();
    }
  }
  clone_hero_seen_ = clone_hero_conversion_.Get().state;
#endif
}

void App::StartConversion() {
  if (convert_list_.empty() || conversion_.Get().state == Conversion::State::kRunning) return;
  const std::filesystem::path onyx = OnyxProgram(exe_dir_);
  const std::filesystem::path output = ConvertOutput(exe_dir_, dlc_library_);
  if (onyx.empty() || output.empty()) return;
#ifdef GAME_PS4_TITLE_ID
  // The source typed for these songs: its code for ForgeTool, its name for the game (rb4_sources.txt).
  std::string name = convert_source_;
  while (!name.empty() && name.back() == ' ') name.pop_back();
  while (!name.empty() && name.front() == ' ') name.erase(name.begin());
  // A source of ported community songs ("gh3", "Guitar Hero III") gets its own code and name, as every player's.
  std::string code = SourceCode(name);
  KnownSource(name, &code, &name);
  if (!code.empty()) SaveSourceName(exe_dir_, code, name);
  conversion_.SetOrigin(code);
#endif
  const std::filesystem::path work = GameUserDataFolder(exe_dir_) / "Convert";
  convert_notice_.clear();
  if (conversion_.Start(onyx, work, output, convert_list_)) {
    convert_state_seen_ = Conversion::State::kRunning;
  }
}

void App::ConvertPage(const ImRect& rect) {
  ImGuiContext& g = *GImGui;
  convert_focus_kind_ = 0;
  const float page_left = rect.Min.x;
  const float page_top = rect.Min.y;
  constexpr Type kTitle{Font::kDisplaySemiBold, 44, 0.015f};
  constexpr Type kIntro{Font::kRegular, 16};
  constexpr Type kHeading{Font::kDisplayMedium, 22, 0.015f};
  constexpr Type kText{Font::kRegular, 14};
  constexpr Type kSmall{Font::kRegular, 13};
  constexpr Type kPath{Font::kSemiBold, 15};
  constexpr Type kName{Font::kSemiBold, 16};
  DrawLabel(kTitle, ImVec2(page_left + Px(56.0f), page_top + Px(20.0f)), col::kText, Title(t_.nav_convert),
            Px(44.0f * 1.1f));
  DrawLabel(kIntro, ImVec2(page_left + Px(56.0f), page_top + Px(74.0f)), col::kTextMuted, t_.convert_subtitle);
  const float columns_top = page_top + Px(124.0f);
  const float foot = rect.Max.y - Px(28.0f);
  FillRect(ImRect(ImVec2(page_left + Px(432.0f), columns_top + Px(4.0f)),
                  ImVec2(page_left + Px(432.0f) + Snap(Px(1.0f)), foot - Px(10.0f))),
           col::kHairline);

  const Conversion::Progress progress = conversion_.Get();
  const bool running = progress.state == Conversion::State::kRunning;
  const bool ended = progress.state == Conversion::State::kDone || progress.state == Conversion::State::kCancelled;
  const bool scanning = convert_scan_.valid();
  const std::filesystem::path onyx = OnyxProgram(exe_dir_);
  const std::filesystem::path output = ConvertOutput(exe_dir_, dlc_library_);
#ifdef GAME_PS4_TITLE_ID
  const bool has_folder = true;  // the game's own add-ons folder
  const bool folder_ready = true;
#else
  const bool has_folder = !output.empty();
  const bool folder_ready = has_folder && dlc_library_->available;
#endif
  std::vector<std::array<ImGuiID, 2>> ids;
  ImGuiID first = 0;

  // --- The left column: what the tab does, where the packages go (or what is missing), the buttons. It scrolls when
  // the window is too short for it, so its buttons stay reachable. ---
  {
    BeginScroll("##convert_left", ImRect(ImVec2(page_left + Px(56.0f), columns_top),
                                         ImVec2(page_left + Px(56.0f) + Px(340.0f) + Px(16.0f), foot)));
    const ImVec2 left_origin = ImGui::GetCursorScreenPos();
    const float x = left_origin.x;
    const float width = Px(340.0f);
    float y = left_origin.y;
    DrawLabel(kHeading, ImVec2(x, y), col::kText, t_.convert_heading);
    y += LineHeight(kHeading) + Px(10.0f);
    y += DrawParagraph(kText, ImVec2(x, y), width, 1.4f, col::kTextMuted, t_.convert_text) + Px(16.0f);

    // Where they go: <DLC folder>\RB3-Blitz Conversions between two hairlines; or why nothing can be converted yet.
    FillRect(ImRect(ImVec2(x, y), ImVec2(x + width, y + Snap(Px(1.0f)))), col::kHairline);
    y += Px(14.0f);
    const bool ok = folder_ready && !onyx.empty();
    DrawIcon(ok ? Icon::kFolder : Icon::kAlert, ImVec2(x, y + Px(2.0f)), 22.0f, ok ? col::kTextMuted : col::kGlyphY,
             1.9f);
    const float tx = x + Px(22.0f) + Px(12.0f);
    const float tw = width - (tx - x);
    if (!has_folder || !folder_ready) {
      y += DrawParagraph(kSmall, ImVec2(tx, y), tw, 1.45f, col::kTextSoft,
                         !has_folder ? t_.convert_no_dlc_folder : t_.dlc_library_unavailable);
    } else if (onyx.empty()) {
      y += DrawParagraph(kSmall, ImVec2(tx, y), tw, 1.45f, col::kTextSoft, t_.convert_no_onyx);
    } else {
      DrawLabel(kSmall, ImVec2(tx, y), col::kTextDim, t_.convert_output);
      DrawLabel(kPath, ImVec2(tx, y + LineHeight(kSmall)), col::kText,
                FitPath(kPath, Utf8Of(output), tw));
      y += LineHeight(kSmall) + LineHeight(kPath);
    }
    y += Px(12.0f);
    FillRect(ImRect(ImVec2(x, y), ImVec2(x + width, y + Snap(Px(1.0f)))), col::kHairline);
    y += Px(16.0f);
#ifdef GAME_PS4_TITLE_ID
    // The songs' source in the game's song list: one typed for them all, or each song's own.
    DrawLabel(kSmall, ImVec2(x, y), col::kTextDim, t_.convert_source);
    y += LineHeight(kSmall) + Px(6.0f);
    if (!running) {
      TextField("##convert_source", ImRect(ImVec2(x, y), ImVec2(x + width, y + Px(44.0f))), &convert_source_, 40,
                t_.convert_source_hint);
      ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    } else {
      DrawLabel(kPath, ImVec2(x, y + Px(10.0f)), col::kText,
                convert_source_.empty() ? std::string(t_.convert_source_hint) : convert_source_);
    }
    y += Px(44.0f) + Px(6.0f);
    y += DrawParagraph(kSmall, ImVec2(x, y), width, 1.35f, col::kTextMuted, t_.convert_source_note) + Px(14.0f);
#endif

    // The buttons: Convert (the main one, once there are songs), then the two ways to add some; Stop while it runs.
    const int waiting = int(convert_list_.size());
    ButtonSpec main_spec{ButtonKind::kPrimary, Type{Font::kSemiBold, 15}, 44, 18, 10, Icon::kArrowRight, 16, 2.2f};
    main_spec.icon_after = true;
    if (running) {
      ButtonSpec stop{ButtonKind::kDanger, Type{Font::kSemiBold, 15}, 44, 18, 10, Icon::kNone};
      if (Button("##convert_stop", ImVec2(x, y), stop, t_.convert_stop)) {
        Log("convert: stopped by the player");
        conversion_.Cancel();
      }
      first = ImGui::GetItemID();
      ids.push_back({first, first});
      y += Px(44.0f) + Px(12.0f);
    } else {
      const bool can = ok && waiting > 0 && !scanning && !ended;
      const std::string label = waiting == 1 ? std::string(t_.convert_start_one) : Format(t_.convert_start, waiting);
      if (Button("##convert_start", ImVec2(x, y), main_spec, label, can)) StartConversion();
      if (can) {
        first = ImGui::GetItemID();
        ids.push_back({first, first});
      }
      y += Px(44.0f) + Px(12.0f);
    }
    ButtonSpec add_spec{ButtonKind::kGhost, Type{Font::kSemiBold, 15}, 40, 16, 10, Icon::kPlus, 16, 2.2f};
    const float add_folder_width = ButtonWidth(add_spec, t_.convert_add_folder);
    if (Button("##convert_folder", ImVec2(x, y), add_spec, t_.convert_add_folder, !running)) BrowseConvertFolder();
    const ImGuiID folder_id = ImGui::GetItemID();
    if (Button("##convert_files", ImVec2(x + add_folder_width + Px(10.0f), y), add_spec, t_.convert_add_files,
               !running)) {
      BrowseConvertFiles();
    }
    const ImGuiID files_id = ImGui::GetItemID();
    if (!running) {
      ids.push_back({folder_id, files_id});
      if (!first) first = folder_id;
    }
    y += Px(40.0f) + Px(16.0f);

    // What happened last (songs added, none found, a conversion's result), then the links.
    std::string notice = convert_notice_;
    ImU32 notice_color = convert_notice_error_ ? col::kError : col::kSuccess;
    if (scanning) {
      notice = t_.convert_searching;
      notice_color = col::kTextMuted;
    } else if (ended) {
      int made = 0, failed = 0;
      for (const Conversion::Song& song : progress.songs) {
        made += song.state == Conversion::SongState::kDone;
        failed += song.state == Conversion::SongState::kFailed;
      }
      notice = Format(t_.convert_summary, made, int(progress.songs.size()));
      notice_color = failed ? col::kGlyphY : col::kSuccess;
    }
    if (!notice.empty()) {
      y += DrawParagraph(kSmall, ImVec2(x, y), width, 1.45f, notice_color, notice) + Px(12.0f);
    }
    const float link_size = 15.0f;
    if (folder_ready) {
      if (Link("##convert_open", ImVec2(x, y), t_.convert_open_folder, link_size)) {
        std::error_code ec;
        std::filesystem::create_directories(output, ec);
        OpenFolder(output);
      }
      ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
      y += LineHeight(Type{Font::kSemiBold, link_size}) + Px(10.0f);
    }
    if (!running && (!convert_list_.empty() || ended)) {
      if (Link("##convert_clear", ImVec2(x, y), t_.convert_clear, link_size)) {
        conversion_.Reset();
        convert_list_.clear();
        convert_notice_.clear();
      }
      ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
      y += LineHeight(Type{Font::kSemiBold, link_size}) + Px(10.0f);
    }
    ImGui::SetCursorScreenPos(left_origin);
    ImGui::Dummy(ImVec2(width, y - left_origin.y + Px(8.0f)));
    EndScroll();
  }

  // --- The right column: the songs. While a conversion runs (or after it), its songs and their states; before, the
  // list being made, each removable. ---
  const float list_left = page_left + Px(472.0f);
  const float list_right = rect.Max.x - Px(56.0f);
  const float width = list_right - list_left;
  ImRect area(ImVec2(list_left, columns_top), ImVec2(list_right + Px(16.0f), foot));
  const bool show_progress = progress.state != Conversion::State::kIdle;
  const size_t count = show_progress ? progress.songs.size() : convert_list_.size();
  size_t removed = SIZE_MAX;
  if (count == 0) {
    constexpr Type kEmptyTitle{Font::kSemiBold, 17};
    ImRect space(area.Min, ImVec2(list_right, area.Max.y));
    float cy = space.GetCenter().y - (LineHeight(kEmptyTitle) + Px(4.0f) + LineHeight(kSmall)) * 0.5f;
    DrawLabel(kEmptyTitle, ImVec2(space.GetCenter().x - MeasureText(kEmptyTitle, t_.convert_empty_title).x * 0.5f, cy),
              col::kTextSoft, t_.convert_empty_title);
    DrawLabel(kSmall, ImVec2(space.GetCenter().x - MeasureText(kSmall, t_.convert_empty_text).x * 0.5f,
                             cy + LineHeight(kEmptyTitle) + Px(4.0f)),
              col::kTextDim, t_.convert_empty_text);
  } else {
    BeginScroll("##convert_songs", area);
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float row_y = origin.y;
    for (size_t i = 0; i < count; ++i) {
      const ConvertSource& source = show_progress ? progress.songs[i].source : convert_list_[i];
      const Conversion::Song* song = show_progress ? &progress.songs[i] : nullptr;
      const bool current = running && song &&
                           (song->state == Conversion::SongState::kImporting ||
                            song->state == Conversion::SongState::kBuilding);
      const float height = Px(64.0f);
      ImRect row(ImVec2(origin.x, row_y), ImVec2(origin.x + width, row_y + height));
      ImGui::PushID(int(i));
      ImGui::SetNextItemAllowOverlap();
      ItemState state = Item("##song", row);
      ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
      if (state.focused) {
        FocusRow(row, 12.0f);
        convert_focus_kind_ = show_progress ? 2 : 1;
        // Kept in view while a controller goes down the list.
        if (current) ImGui::SetScrollHereY(0.5f);
      } else {
        if (state.hovered) FillRect(row, Fade(col::kFocus, 0.03f), 12.0f);
        FillRect(ImRect(ImVec2(row.Min.x, row.Max.y - Snap(Px(1.0f))), row.Max), col::kHairline);
      }
      const float center_y = row.Min.y + Px(32.0f);
      float text_right = row.Max.x - Px(16.0f);
      // Before a conversion: Remove (X on the row, or a click).
      if (!show_progress) {
        ButtonSpec spec{ButtonKind::kDanger, Type{Font::kSemiBold, 14}, 34, 14, 10, Icon::kTrash, 16, 2.0f};
        const float remove_width = ButtonWidth(spec, t_.convert_remove);
        ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
        const bool pressed =
            Button("##remove", ImVec2(text_right - remove_width, center_y - Px(17.0f)), spec, t_.convert_remove);
        ImGui::PopItemFlag();
        if (pressed || (state.focused && ButtonPressed(PadButton::kX))) removed = i;
        text_right -= remove_width + Px(14.0f);
      }
      // Its icon: a spinning arc while it is converted, a check when done, an alert when it failed.
      const float icon_x = row.Min.x + Px(16.0f);
      if (current) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        ImVec2 c(icon_x + Px(11.0f), center_y);
        float start = float(ImGui::GetTime()) * 5.0f;
        draw->PathArcTo(c, Px(8.0f), start, start + 4.7f, 32);
        draw->PathStroke(col::kAccent, ImDrawFlags_None, Px(2.2f));
      } else {
        Icon icon = source.sng || source.con ? Icon::kPackage : Icon::kFolder;
        ImU32 color = col::kTextMuted;
        if (song && song->state == Conversion::SongState::kDone) {
          icon = Icon::kCheck;
          color = col::kSuccess;
        } else if (song && song->state == Conversion::SongState::kFailed) {
          icon = Icon::kAlert;
          color = col::kError;
        }
        DrawIcon(icon, ImVec2(icon_x, center_y - Px(11.0f)), 22.0f, color, 1.9f);
      }
      const float text_x = icon_x + Px(22.0f) + Px(14.0f);
      const float text_width = std::max(Px(40.0f), text_right - text_x);
      const float text_y = center_y - (LineHeight(kName) + LineHeight(kSmall)) * 0.5f;
      DrawLabel(kName, ImVec2(text_x, text_y), col::kText, Ellipsize(kName, source.Label(), text_width));
      // Its second line: what it is and where (before), or what is being done to it.
      std::string line = std::string(source.con   ? t_.convert_kind_con
                                     : source.sng ? t_.convert_kind_sng
                                                  : t_.convert_kind_folder) +
                         " \xC2\xB7 " +
                         Utf8Of(source.path);
      ImU32 color = col::kTextDim;
      if (song) {
        switch (song->state) {
          case Conversion::SongState::kWaiting:
            line = t_.convert_waiting;
            break;
          case Conversion::SongState::kImporting:
            line = t_.convert_importing;
            color = col::kTextMuted;
            break;
          case Conversion::SongState::kBuilding:
            line = t_.convert_building;
            color = col::kTextMuted;
            break;
          case Conversion::SongState::kDone:
            line = Format(t_.convert_done, song->output);
            color = col::kSuccess;
            break;
          case Conversion::SongState::kFailed:
            line = Format(t_.convert_failed, song->error);
            color = col::kError;
            break;
          case Conversion::SongState::kSkipped:
            line = t_.convert_skipped;
            break;
        }
      }
      DrawLabel(kSmall, ImVec2(text_x, text_y + LineHeight(kName)), color,
                song ? Ellipsize(kSmall, line, text_width) : FitPath(kSmall, line, text_width));
      ImGui::PopID();
      row_y = row.Max.y;
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, row_y - origin.y));
    EndScroll();
  }
  if (removed != SIZE_MAX && removed < convert_list_.size()) {
    Log("convert: %s removed from the list", convert_list_[removed].Label().c_str());
    convert_list_.erase(convert_list_.begin() + ptrdiff_t(removed));
  }

  ColumnNav(ids);
  page_focus_ = first;
  (void)g;
}

// A PlayStation 4 game's DLC tab (launcher next): its left column, adding songs. Install packages (.pkg, the DLC
// page's search), then the Convert tab's songs (Clone Hero songs, Rock Band 3 packages): their source, the two ways to
// add some, the songs a row each (removable before, their state during and after), Convert or Stop, what happened.
// The DLC tab's left column (launcher next, option B): three cards, Packages (Install .pkg and the songs folder), Clone
// Hero Songs (the library's folder and what it is doing) and Convert songs (Open shows its list at the right, in place
// of the add-ons: ConvertPanel); under them, that Clone Hero songs need no converting.
// A PlayStation 4 game's DLC > Clone Hero (GXNova's board, as the add-ons' section): the library's folder in a card
// (Choose folder…, what its last reading or making did), its top folders a row each with the source their songs go
// under (typed in place; empty: Clone Hero), the chosen row's panel at the right. A source is kept when its field is
// left, and the library read again: that folder's songs are made again under it.
void App::CloneHeroBoard(const ImRect& window) {
  ImGuiContext& g = *GImGui;
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const float top = window.Min.y + Px(kBoardTop);
  const float bottom = window.Max.y - Px(kBoardBottom);
  const float left = window.Min.x + Px(kBoardListLeft);
  const ImRect panel(ImVec2(window.Max.x - Px(kBoardMargin + kBoardPanelWidth), top),
                     ImVec2(window.Max.x - Px(kBoardMargin), bottom));
  const float right = panel.Min.x - Px(kBoardPanelGap);
  const bool has = !clone_hero_folder_.empty();
  const std::string folder_text = has ? Utf8Of(clone_hero_folder_) : std::string();
  // The top folders and their sources: read again when the library's folder changes.
  if (clone_hero_sources_for_ != folder_text) {
    clone_hero_folders_ = has ? CloneHeroTopFolders(exe_dir_) : std::vector<std::string>();
    clone_hero_sources_ = CloneHeroSources(exe_dir_);
    clone_hero_sources_for_ = folder_text;
  }
  const Conversion::Progress making = clone_hero_conversion_.Get();
  const bool running = making.state == Conversion::State::kRunning;
  const bool reading = clone_hero_scan_.valid();
  std::string state = has ? clone_hero_note_ : std::string(t_.gx_dlc_no_folder);
  if (reading) state = t_.clone_hero_reading;
  if (running) {
    size_t at = 0;
    while (at < making.songs.size() && making.songs[at].state != Conversion::SongState::kWaiting &&
           making.songs[at].state != Conversion::SongState::kBuilding) {
      ++at;
    }
    const std::string name = at < making.songs.size() ? making.songs[at].source.Label() : std::string();
    char text[512];
    std::snprintf(text, sizeof(text), t_.clone_hero_making, int(std::min(at + 1, making.songs.size())),
                  int(making.songs.size()), name.c_str());
    state = text;
  }
  std::string& chosen = ps4_board_chosen_;
  ImGuiID chosen_id = 0;
  auto choose = [&](const std::string& key, bool hovered, ImGuiID id) {
    if ((g.NavId == id && g.NavCursorVisible) || hovered) chosen = key;
    if (chosen == key) chosen_id = id;
  };

  // --- The title and its line ---
  DrawLabel(kBoardTitle, ImVec2(left, top), col::kText, t_.clone_hero_title, Px(44.0f * 1.1f));
  float y = top + Px(44.0f * 1.1f + 8.0f);
  y += DrawParagraph(kBoardIntro, ImVec2(left, y), right - left, 1.4f, ink::kWarmQuiet, t_.clone_hero_intro);

  // --- The library's card ---
  std::vector<std::array<ImGuiID, 2>> nav;
  const ImRect card(ImVec2(left, y + Px(22.0f)), ImVec2(right, y + Px(22.0f + 114.0f)));
  {
    FillRect(card, Hex(0xFFFFFF, 9), 18.0f);
    StrokeRect(card, Hex(0xFFFFFF, 22), 18.0f);
    const float cy = card.GetCenter().y;
    const ImRect tile(ImVec2(card.Min.x + Px(24.0f), cy - Px(26.0f)), ImVec2(card.Min.x + Px(76.0f), cy + Px(26.0f)));
    FillRect(tile, Fade(col::kAccent, 0.16f), 12.0f);
    if (running || reading) {
      const ImVec2 c = tile.GetCenter();
      const float start = float(ImGui::GetTime()) * 5.0f;
      draw->PathArcTo(c, Px(11.0f), start, start + 4.7f, 32);
      draw->PathStroke(col::kAccent, ImDrawFlags_None, Px(2.4f));
    } else {
      DrawIcon(Icon::kFolder, ImVec2(tile.GetCenter().x - Px(13.0f), tile.GetCenter().y - Px(13.0f)), 26.0f,
               col::kAccent, 1.9f);
    }
    PillSpec spec = SoftPill(PadButton::kA);
    spec.has_key = false;
    spec.icon = Icon::kFolder;
    spec.height = 48.0f;
    spec.font = 18.0f;
    spec.pad = 22.0f;
    const char* label = has ? t_.dlc_change_folder : t_.dlc_choose_folder;
    const ImVec2 pos(card.Max.x - Px(22.0f) - PillWidth(spec, label), cy - Px(24.0f));
    const ItemState pill = PillButton("##clone_hero_choose", pos, spec, label);
    const ImGuiID pill_id = ImGui::GetItemID();
    if (pill.pressed) BrowseCloneHero();
    choose("f", pill.hovered, pill_id);
    page_focus_ = pill_id;
    // While songs are made, Stop at its left; then Continue, for those left.
    float buttons_left = pos.x;
    ImGuiID stop_id = pill_id;
    if (running || (clone_hero_left_ > 0 && !reading)) {
      spec.icon = running ? Icon::kClose : Icon::kPlay;
      const char* stop_label = running ? t_.convert_stop : t_.clone_hero_continue;
      buttons_left -= Px(12.0f) + PillWidth(spec, stop_label);
      const ItemState stop = PillButton("##clone_hero_stop", ImVec2(buttons_left, pos.y), spec, stop_label);
      stop_id = ImGui::GetItemID();
      if (stop.focused || stop.hovered) chosen = "f";
      if (stop.pressed && running) {
        Log("clone hero: stopped by the player");
        clone_hero_conversion_.Cancel();
      } else if (stop.pressed) {
        StartCloneHeroScan();
      }
    }
    nav.push_back({stop_id, pill_id});
    const float tx = tile.Max.x + Px(20.0f);
    const float tw = buttons_left - Px(24.0f) - tx;
    LabelMid(kBoardCaps, tx, card.Min.y + Px(30.0f), ink::kWarmNote, Upper(t_.clone_hero_folder));
    LabelMid(kBoardPath, tx, card.Min.y + Px(56.0f), has ? col::kText : ink::kWarmQuiet,
             FitPath(kBoardPath, has ? folder_text : std::string(t_.gx_dlc_no_folder), tw));
    const float sub_cy = card.Min.y + Px(84.0f);
    draw->AddCircleFilled(ImVec2(tx + Px(4.0f), sub_cy), Px(4.0f), running || reading ? col::kAccent : has ? ink::kGreen : ink::kWarmOff, 16);
    LabelMid(kBoardSub, tx + Px(16.0f), sub_cy, ink::kWarmQuiet, Ellipsize(kBoardSub, state, tw - Px(16.0f)));
  }

  // --- The top folders' sources ---
  y = card.Max.y + Px(30.0f);
  {
    const float cy = y + LineHeight(kBoardCaps) * 0.5f;
    LabelMid(kBoardCaps, left + Px(6.0f), cy, ink::kWarmNote, Upper(t_.clone_hero_sources));
    LabelMid(kBoardNote, right - Px(6.0f) - MeasureText(kBoardNote, t_.clone_hero_sources_empty_is).x, cy,
             ink::kWarmQuiet, t_.clone_hero_sources_empty_is);
    y += LineHeight(kBoardCaps) + Px(14.0f);
  }
  const ImRect area(ImVec2(left, y), ImVec2(right + Px(16.0f), bottom));
  bool changed = false;
  if (clone_hero_folders_.empty()) {
    const char* text = has ? t_.clone_hero_no_folders : t_.clone_hero_sources_empty;
    LabelMid(kBoardEmpty, (left + right) * 0.5f - MeasureText(kBoardEmpty, text).x * 0.5f, area.GetCenter().y - Px(20.0f),
             ink::kWarmOff, text);
  } else {
    BeginScroll("##clone_hero_sources", area);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float row_left = origin.x + Px(2.0f);
    const float row_right = origin.x + (right - left) - Px(2.0f);
    float ry = origin.y + Px(2.0f);
    const float field_w = std::min(Px(320.0f), (row_right - row_left) * 0.5f);
    for (const std::string& folder : clone_hero_folders_) {
      ImGui::PushID(folder.c_str());
      const ImRect r(ImVec2(row_left, ry), ImVec2(row_right, ry + Px(64.0f)));
      const std::string key = "s" + folder;
      const bool on = chosen == key;
      FillRect(r, Hex(0xFFFFFF, on ? 16 : 8), 14.0f);
      std::string& value = clone_hero_sources_[folder];
      BoardField("##source", ImRect(ImVec2(r.Max.x - Px(10.0f) - field_w, r.Min.y + Px(8.0f)), ImVec2(r.Max.x - Px(10.0f), r.Max.y - Px(8.0f))),
                 &value, 40, "Clone Hero");
      if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
      const ImGuiID id = ImGui::GetItemID();
      nav.push_back({id, id});
      choose(key, ImGui::IsMouseHoveringRect(r.Min, r.Max), id);
      DrawIcon(Icon::kFolder, ImVec2(r.Min.x + Px(18.0f), r.GetCenter().y - Px(10.0f)), 20.0f, ink::kWarmQuiet, 1.8f);
      LabelMid(kBoardRow, r.Min.x + Px(52.0f), r.GetCenter().y, kBoardRowText,
               Ellipsize(kBoardRow, folder, r.Max.x - Px(26.0f) - field_w - (r.Min.x + Px(52.0f))));
      ImGui::PopID();
      ry = r.Max.y + Px(6.0f);
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(row_right - origin.x, ry - origin.y + Px(40.0f)));
    FadeScrollEnd(window, area);
    EndScroll();
  }
  ColumnNav(nav);
  if (chosen_id) page_focus_ = chosen_id;
  if (!chosen_id) chosen = "f";
  if (changed) {
    SaveCloneHeroSources(exe_dir_, clone_hero_sources_);
    Log("clone hero: the folders' sources changed: reading the library again");
    StartCloneHeroScan();
  }

  // --- The panel: the library, or the chosen folder's source ---
  DrawPanel(panel, 24.0f);
  const ImRect inner(ImVec2(panel.Min.x + Px(36.0f), panel.Min.y + Px(36.0f)),
                     ImVec2(panel.Max.x - Px(36.0f), panel.Max.y - Px(30.0f)));
  float py = inner.Min.y;
  if (chosen.size() > 1 && chosen[0] == 's') {
    const std::string folder = chosen.substr(1);
    const std::string& source = clone_hero_sources_[folder];
    py = PanelHeading(inner, py, t_.clone_hero_sources, folder, t_.clone_hero_sources_intro);
    py += PanelFact(inner, py, t_.dlc_change_sources_hint, source.empty() ? std::string("Clone Hero") : source);
  } else {
    py = PanelHeading(inner, py, t_.clone_hero_title, has ? std::string(t_.clone_hero_folder) : std::string(t_.gx_dlc_no_folder),
                           t_.clone_hero_none);
    if (has) py += PanelFact(inner, py, t_.gx_dlc_file, folder_text, true);
    if (!clone_hero_note_.empty()) PanelNote(inner, py + Px(18.0f), Icon::kInfo, col::kAccent, Fade(col::kAccent, 0.1f), kBoardRowText, clone_hero_note_);
  }
}

// A PlayStation 4 game's DLC > Convert: the source the songs go under and the two ways to add songs (a folder searched
// for songs, files) in a card, the songs a row each (X takes one out before converting), Convert (or Stop) at the foot
// with what happened, and the chosen song's panel. Rock Band 3 packages (.rb3con), or a song wanted fully converted,
// made into a Rock Band 4 add-on by ForgeTool (convert.h).
void App::ConvertBoard(const ImRect& window) {
  ImGuiContext& g = *GImGui;
  const float top = window.Min.y + Px(kBoardTop);
  const float bottom = window.Max.y - Px(kBoardBottom);
  const float left = window.Min.x + Px(kBoardListLeft);
  const ImRect panel(ImVec2(window.Max.x - Px(kBoardMargin + kBoardPanelWidth), top),
                     ImVec2(window.Max.x - Px(kBoardMargin), bottom));
  const float right = panel.Min.x - Px(kBoardPanelGap);
  const Conversion::Progress progress = conversion_.Get();
  const bool running = progress.state == Conversion::State::kRunning;
  const bool ended = progress.state == Conversion::State::kDone || progress.state == Conversion::State::kCancelled;
  const bool scanning = convert_scan_.valid();
  const std::filesystem::path onyx = OnyxProgram(exe_dir_);
  const bool popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || confirm_.open || info_.open ||
                     text_sheet_.open || game_running_;
  convert_focus_kind_ = 0;
  std::string& chosen = ps4_board_chosen_;
  ImGuiID chosen_id = 0;
  auto choose = [&](const std::string& key, bool hovered, ImGuiID id) {
    if ((g.NavId == id && g.NavCursorVisible) || hovered) chosen = key;
    if (chosen == key) chosen_id = id;
  };

  // --- The title and its line ---
  DrawLabel(kBoardTitle, ImVec2(left, top), col::kText, t_.dlc_card_convert, Px(44.0f * 1.1f));
  float y = top + Px(44.0f * 1.1f + 8.0f);
  y += DrawParagraph(kBoardIntro, ImVec2(left, y), right - left, 1.4f, ink::kWarmQuiet, t_.convert_card_line);

  // --- The card: the source, Add folder… and Add files… ---
  std::vector<std::array<ImGuiID, 2>> nav;
  const ImRect card(ImVec2(left, y + Px(22.0f)), ImVec2(right, y + Px(22.0f + 114.0f)));
  {
    FillRect(card, Hex(0xFFFFFF, 9), 18.0f);
    StrokeRect(card, Hex(0xFFFFFF, 22), 18.0f);
    PillSpec spec = SoftPill(PadButton::kA);
    spec.has_key = false;
    spec.icon = Icon::kPlus;
    spec.height = 48.0f;
    spec.font = 18.0f;
    spec.pad = 22.0f;
    const float files_w = PillWidth(spec, t_.convert_add_files);
    const float folder_w = PillWidth(spec, t_.convert_add_folder);
    const float pill_y = card.Max.y - Px(22.0f) - Px(48.0f);
    const ImVec2 files_pos(card.Max.x - Px(22.0f) - files_w, pill_y);
    const ImVec2 folder_pos(files_pos.x - Px(12.0f) - folder_w, pill_y);
    const ItemState add_folder = PillButton("##convert_folder", folder_pos, spec, t_.convert_add_folder, !running);
    const ImGuiID folder_id = ImGui::GetItemID();
    if (add_folder.pressed) BrowseConvertFolder();
    const ItemState add_files = PillButton("##convert_files", files_pos, spec, t_.convert_add_files, !running);
    const ImGuiID files_id = ImGui::GetItemID();
    if (add_files.pressed) BrowseConvertFiles();
    // The source: typed in place (empty: each song's own).
    const float fx = card.Min.x + Px(24.0f);
    LabelMid(kBoardCaps, fx, card.Min.y + Px(30.0f), ink::kWarmNote, Upper(t_.convert_source));
    const ImRect field(ImVec2(fx, pill_y), ImVec2(folder_pos.x - Px(20.0f), pill_y + Px(48.0f)));
    ImGuiID field_id = 0;
    if (running) {
      LabelMid(kBoardRow, fx, field.GetCenter().y, kBoardRowText,
               convert_source_.empty() ? std::string(t_.convert_source_hint) : convert_source_);
    } else {
      BoardField("##convert_source", field, &convert_source_, 40, t_.convert_source_hint);
      field_id = ImGui::GetItemID();
      choose("f", ImGui::IsMouseHoveringRect(field.Min, field.Max), field_id);
    }
    choose("f", add_folder.hovered, folder_id);
    choose("f", add_files.hovered, files_id);
    if (!running) nav.push_back({field_id, files_id});
    page_focus_ = running ? 0 : folder_id;
  }

  // --- The songs ---
  y = card.Max.y + Px(30.0f);
  const bool show_progress = progress.state != Conversion::State::kIdle;
  const size_t count = show_progress ? progress.songs.size() : convert_list_.size();
  {
    const float cy = y + LineHeight(kBoardCaps) * 0.5f;
    LabelMid(kBoardCaps, left + Px(6.0f), cy, ink::kWarmNote, Upper(t_.convert_songs));
    const std::string n = Format(count == 1 ? t_.convert_songs_one : t_.convert_songs_count, int(count));
    LabelMid(kBoardNote, right - Px(6.0f) - MeasureText(kBoardNote, n).x, cy, ink::kWarmQuiet, n);
    y += LineHeight(kBoardCaps) + Px(14.0f);
  }
  // The foot: Convert (or Stop), Clear once done, and what happened.
  const float foot_h = Px(56.0f);
  const ImRect area(ImVec2(left, y), ImVec2(right + Px(16.0f), bottom - foot_h - Px(18.0f)));
  size_t removed = SIZE_MAX;
  if (count == 0) {
    const char* text = onyx.empty() ? t_.convert_no_onyx : scanning ? t_.convert_searching : t_.dlc_add_hint;
    const float w = right - left - Px(80.0f);
    const float h = DrawParagraph(kBoardEmpty, ImVec2(0, 0), w, 1.4f, 0, text, false);
    DrawParagraph(kBoardEmpty, ImVec2(left + Px(40.0f), area.GetCenter().y - h * 0.5f), w, 1.4f,
                  onyx.empty() ? ink::kRed : ink::kWarmOff, text);
  } else {
    BeginScroll("##convert_songs", area);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float row_left = origin.x + Px(2.0f);
    const float row_right = origin.x + (right - left) - Px(2.0f);
    float ry = origin.y + Px(2.0f);
    for (size_t i = 0; i < count; ++i) {
      const ConvertSource& source = show_progress ? progress.songs[i].source : convert_list_[i];
      const Conversion::Song* song = show_progress ? &progress.songs[i] : nullptr;
      const ImRect r(ImVec2(row_left, ry), ImVec2(row_right, ry + Px(64.0f)));
      ImGui::PushID(int(i));
      ImGui::SetNextItemAllowOverlap();
      const ItemState state = Item("##song", r);
      const ImGuiID id = ImGui::GetItemID();
      nav.push_back({id, id});
      const std::string key = "c" + std::to_string(i);
      choose(key, state.hovered, id);
      const bool on = chosen == key;
      if (on && g.NavCursorVisible && g.NavId == id) {
        FillRect(r, Fade(col::kAccent, 0.12f), 14.0f);
        StrokeRect(r, col::kAccent, 14.0f, 2.0f);
      } else {
        FillRect(r, Hex(0xFFFFFF, on ? 16 : state.hovered ? 12 : 8), 14.0f);
      }
      if (state.focused) convert_focus_kind_ = song ? 2 : 1;
      float text_right = r.Max.x - Px(20.0f);
      std::string line;
      ImU32 color = ink::kWarmQuiet;
      if (!song) {
        // Its trash: the mouse's; X on the row does the same.
        const ImRect trash(ImVec2(text_right - Px(36.0f), r.GetCenter().y - Px(18.0f)), ImVec2(text_right, r.GetCenter().y + Px(18.0f)));
        ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
        const ItemState bin = Item("##remove", trash);
        ImGui::PopItemFlag();
        if (bin.hovered) FillRect(trash, Fade(ink::kRed, 0.16f), 10.0f);
        DrawIcon(Icon::kTrash, ImVec2(trash.GetCenter().x - Px(9.0f), trash.GetCenter().y - Px(9.0f)), 18.0f,
                 bin.hovered ? ink::kRed : ink::kWarmQuiet, 2.0f);
        if (bin.pressed || (state.focused && !popup && ButtonPressed(PadButton::kX))) removed = i;
        text_right = trash.Min.x - Px(12.0f);
        line = source.con ? t_.convert_kind_con : source.sng ? t_.convert_kind_sng : t_.convert_kind_folder;
      } else {
        switch (song->state) {
          case Conversion::SongState::kWaiting: line = t_.convert_waiting; break;
          case Conversion::SongState::kImporting: line = t_.convert_importing; color = col::kAccent; break;
          case Conversion::SongState::kBuilding: line = t_.convert_building; color = col::kAccent; break;
          case Conversion::SongState::kDone: line = Format(t_.convert_done, song->output); color = ink::kGreen; break;
          case Conversion::SongState::kFailed: line = Format(t_.convert_failed, song->error); color = ink::kRed; break;
          case Conversion::SongState::kSkipped: line = t_.convert_skipped; break;
        }
      }
      DrawIconSvg("note", "<path d='M9 18V5l11-2v13'/><circle cx='6' cy='18' r='3'/><circle cx='17' cy='16' r='3'/>",
                  ImVec2(r.Min.x + Px(18.0f), r.GetCenter().y - Px(11.0f)), 22.0f, ink::kWarmQuiet, 1.75f);
      const float tx = r.Min.x + Px(56.0f);
      const float tw = std::max(Px(40.0f), text_right - tx);
      const Type name_type{on ? Font::kUiBold : Font::kUiSemiBold, 18};
      LabelMid(name_type, tx, r.GetCenter().y - Px(11.0f), on ? col::kText : kBoardRowText, Ellipsize(name_type, source.Label(), tw));
      LabelMid(kBoardSub, tx, r.GetCenter().y + Px(13.0f), color, Ellipsize(kBoardSub, line, tw));
      ImGui::PopID();
      ry = r.Max.y + Px(6.0f);
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(row_right - origin.x, ry - origin.y + Px(40.0f)));
    FadeScrollEnd(window, area);
    EndScroll();
  }
  {
    const float cy = bottom - foot_h * 0.5f;
    float x = left;
    if (running) {
      PillSpec stop = MainPill(PadButton::kA, 52.0f, 18.0f);
      stop.look = PillLook::kDanger;
      stop.has_key = false;
      if (PillButton("##convert_stop", ImVec2(x, cy - Px(26.0f)), stop, t_.convert_stop).pressed) conversion_.Cancel();
      nav.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
      x += PillWidth(stop, t_.convert_stop) + Px(20.0f);
    } else if (!convert_list_.empty() && !ended) {
      const int waiting = int(convert_list_.size());
      const std::string label = waiting == 1 ? std::string(t_.convert_start_one) : Format(t_.convert_start, waiting);
      const bool can = !onyx.empty() && !scanning;
      PillSpec go = MainPill(PadButton::kA, 52.0f, 18.0f);
      go.has_key = false;
      go.icon = Icon::kArrowRight;
      if (PillButton("##convert_start", ImVec2(x, cy - Px(26.0f)), go, label, can).pressed) StartConversion();
      if (can) nav.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
      x += PillWidth(go, label) + Px(20.0f);
    } else if (ended) {
      PillSpec clear = SoftPill(PadButton::kA);
      clear.has_key = false;
      clear.icon = Icon::kReset;
      clear.height = 48.0f;
      clear.font = 17.0f;
      clear.pad = 22.0f;
      if (PillButton("##convert_clear", ImVec2(x, cy - Px(24.0f)), clear, t_.convert_clear).pressed) {
        conversion_.Reset();
        convert_list_.clear();
        convert_notice_.clear();
      }
      nav.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
      x += PillWidth(clear, t_.convert_clear) + Px(20.0f);
    }
    std::string notice = convert_notice_;
    ImU32 notice_color = convert_notice_error_ ? ink::kRed : ink::kGreen;
    if (scanning) {
      notice = t_.convert_searching;
      notice_color = ink::kWarmQuiet;
    } else if (ended) {
      int made = 0, failed = 0;
      for (const Conversion::Song& song : progress.songs) {
        made += song.state == Conversion::SongState::kDone;
        failed += song.state == Conversion::SongState::kFailed;
      }
      notice = Format(t_.convert_summary, made, int(progress.songs.size()));
      notice_color = failed ? ink::kYellow : ink::kGreen;
    }
    if (!notice.empty()) LabelMid(kBoardSub, x, cy, notice_color, Ellipsize(kBoardSub, notice, right - x));
  }
  ColumnNav(nav);
  if (chosen_id) page_focus_ = chosen_id;
  if (!chosen_id) chosen = "f";

  // --- The panel: the chosen song, or where the songs go ---
  DrawPanel(panel, 24.0f);
  const ImRect inner(ImVec2(panel.Min.x + Px(36.0f), panel.Min.y + Px(36.0f)),
                     ImVec2(panel.Max.x - Px(36.0f), panel.Max.y - Px(30.0f)));
  float py = inner.Min.y;
  const size_t at = chosen.size() > 1 && chosen[0] == 'c' ? size_t(std::stoul(chosen.substr(1))) : SIZE_MAX;
  if (at < count) {
    const ConvertSource& source = show_progress ? progress.songs[at].source : convert_list_[at];
    py = PanelHeading(inner, py, t_.dlc_card_convert, source.Label(),
                           source.con ? t_.convert_kind_con : source.sng ? t_.convert_kind_sng : t_.convert_kind_folder);
    if (!source.artist.empty()) py += PanelFact(inner, py, t_.convert_artist, source.artist);
    py += PanelFact(inner, py, t_.convert_source, convert_source_.empty() ? std::string(t_.convert_source_hint) : convert_source_);
    if (show_progress && progress.songs[at].state == Conversion::SongState::kFailed) {
      PanelNote(inner, py + Px(18.0f), Icon::kAlert, ink::kRed, Fade(ink::kRed, 0.1f), kBoardRowText, progress.songs[at].error);
    }
  } else {
    py = PanelHeading(inner, py, t_.dlc_card_convert, t_.convert_heading, t_.convert_text);
    py += PanelFact(inner, py, t_.convert_output, Utf8Of(ConvertOutput(exe_dir_, dlc_library_)), true);
    if (onyx.empty()) PanelNote(inner, py + Px(18.0f), Icon::kAlert, ink::kRed, Fade(ink::kRed, 0.1f), kBoardRowText, t_.convert_no_onyx);
  }
  if (removed != SIZE_MAX && removed < convert_list_.size()) {
    convert_list_.erase(convert_list_.begin() + ptrdiff_t(removed));
  }
}

}  // namespace launcher
