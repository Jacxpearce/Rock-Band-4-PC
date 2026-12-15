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
  if (!game::kHasConvert) return;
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
  if (clone_hero_folder_.empty()) return;
  clone_hero_note_ = t_.clone_hero_reading;
  clone_hero_scan_ = std::async(std::launch::async, [dir = exe_dir_] { return ScanCloneHero(dir); });
#endif
}

void App::PollCloneHero() {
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
        clone_hero_conversion_.SetStems(CloneHeroData(exe_dir_) / "stems");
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
void App::ConvertColumn(const ImRect& area, bool dlc_busy) {
  constexpr Type kSmall{Font::kRegular, 13};
  constexpr Type kPath{Font::kSemiBold, 14};
  constexpr Type kCard{Font::kSemiBold, 17};
  const Conversion::Progress progress = conversion_.Get();
  const bool running = progress.state == Conversion::State::kRunning;
  std::vector<std::array<ImGuiID, 2>> ids;
  ImGuiID first = 0;
  convert_focus_kind_ = 0;

  BeginScroll("##dlc_add", ImRect(area.Min, ImVec2(area.Max.x + Px(16.0f), area.Max.y)));
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const float card_x = origin.x;
  const float card_w = area.GetWidth();
  const float x = card_x + Px(16.0f);
  const float width = card_w - Px(32.0f);
  float y = origin.y;
  ButtonSpec small{ButtonKind::kGhost, Type{Font::kSemiBold, 13}, 30, 12, 8, Icon::kNone};
  // A card: its title and a control at its right, its lines (drawn on the draw list's top channel), its background
  // drawn under them once their height is known.
  auto card = [&](const char* title, auto&& header_control, auto&& body) {
    const float top = y;
    draw->ChannelsSplit(2);
    draw->ChannelsSetCurrent(1);
    y += Px(14.0f);
    DrawLabel(kCard, ImVec2(x, y + Px(4.0f)), col::kText, title);
    header_control(top + Px(10.0f));
    y += Px(34.0f);
    body();
    y += Px(10.0f);
    draw->ChannelsSetCurrent(0);
    FillRect(ImRect(ImVec2(card_x, top), ImVec2(card_x + card_w, y)), Fade(col::kFocus, 0.04f), 14.0f);
    draw->ChannelsMerge();
    y += Px(12.0f);
  };
  auto path_line = [&](const char* label, const std::filesystem::path& path, const char* id, bool has, auto&& choose) {
    DrawLabel(kSmall, ImVec2(x, y), col::kTextDim, label);
    y += LineHeight(kSmall) + Px(2.0f);
    const char* change = has ? t_.dlc_change_folder : t_.dlc_choose_folder;
    // Its words and its arrow (ui.cpp's Link), so it ends where the card's buttons do.
    const float link_w = MeasureText(Type{Font::kSemiBold, 14.0f}, change).x + Px(4.0f) + Px(14.0f * 0.95f);
    const std::string text = has ? Utf8Of(path) : std::string("\xE2\x80\x94");
    DrawLabel(kPath, ImVec2(x, y), has ? col::kText : col::kTextDim, FitPath(kPath, text, width - link_w - Px(16.0f)));
    if (Link(id, ImVec2(x + width - link_w, y + Px(1.0f)), change, 14.0f)) choose();
    ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    y += LineHeight(kPath) + Px(6.0f);
  };
  auto note_line = [&](const std::string& note) {
    if (!note.empty()) y += DrawParagraph(kSmall, ImVec2(x, y), width, 1.4f, col::kTextMuted, note) + Px(4.0f);
  };

  // Packages: Install .pkg, what the install is doing or did, and the songs folder read where it is.
  card(
      t_.dlc_card_packages,
      [&](float top) {
        const float bw = ButtonWidth(small, t_.dlc_install_pkg);
        if (Button("##dlc_install_pkg", ImVec2(x + width - bw, top), small, t_.dlc_install_pkg, !dlc_busy)) {
          BrowseDlcPackages();
        }
        first = ImGui::GetItemID();
        ids.push_back({first, first});
      },
      [&] {
        const DlcInstall::Progress install = dlc_install_.Get();
        std::string state;
        if (install.state == DlcInstall::State::kRunning) {
          const int percent = install.total ? int(install.done * 100 / install.total) : 0;
          char text[512];
          std::snprintf(text, sizeof(text), t_.dlc_pkg_installing, int(install.index + 1), int(install.count),
                        install.current.c_str(), percent);
          state = text;
        } else if (dlc_search_.valid()) {
          state = t_.dlc_pkg_reading;
        } else {
          state = dlc_install_note_;
        }
        note_line(state);
        if (install.state == DlcInstall::State::kRunning && install.total) {
          Progress(ImRect(ImVec2(x, y), ImVec2(x + width, y + Px(6.0f))),
                   float(double(install.done) / double(install.total)), col::kChip, col::kAccent);
          y += Px(14.0f);
        }
        const bool has = dlc_library_ && !dlc_library_->folder.empty();
        path_line(t_.dlc_library_title, has ? dlc_library_->folder : std::filesystem::path(), "##dlc_choose", has,
                  [&] { BrowseDlc(); });
      });

  // Clone Hero Songs: Sources (each top folder's source, at the right), the library's folder, what it is doing.
  card(
      t_.clone_hero_title,
      [&](float top) {
        const char* label = dlc_sources_open_ ? t_.convert_close : t_.clone_hero_sources;
        const float bw = ButtonWidth(small, label);
        if (Button("##clone_hero_sources", ImVec2(x + width - bw, top), small, label)) {
          dlc_sources_open_ = !dlc_sources_open_;
          dlc_convert_open_ = false;
          if (dlc_sources_open_) {
            clone_hero_folders_ = CloneHeroTopFolders(exe_dir_);
            clone_hero_sources_ = CloneHeroSources(exe_dir_);
          }
        }
        ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
        sources_card_id_ = ImGui::GetItemID();
      },
      [&] {
        const bool has = !clone_hero_folder_.empty();
        path_line(t_.clone_hero_folder, clone_hero_folder_, "##clone_hero_choose", has, [&] { BrowseCloneHero(); });
        const Conversion::Progress making = clone_hero_conversion_.Get();
        std::string note = has ? clone_hero_note_ : std::string(t_.clone_hero_none);
        if (making.state == Conversion::State::kRunning) {
          size_t at = 0;
          while (at < making.songs.size() && making.songs[at].state != Conversion::SongState::kWaiting &&
                 making.songs[at].state != Conversion::SongState::kBuilding) {
            ++at;
          }
          const std::string name = at < making.songs.size() ? making.songs[at].source.Label() : std::string();
          char text[512];
          std::snprintf(text, sizeof(text), t_.clone_hero_making, int(std::min(at + 1, making.songs.size())),
                        int(making.songs.size()), name.c_str());
          note = text;
        }
        note_line(note);
      });

  // Convert songs: Open (or Close) its list at the right; a line of what it holds or is doing.
  card(
      t_.dlc_card_convert,
      [&](float top) {
        const char* label = dlc_convert_open_ ? t_.convert_close : t_.convert_open;
        const float bw = ButtonWidth(small, label);
        if (Button("##convert_open", ImVec2(x + width - bw, top), small, label)) {
          dlc_convert_open_ = !dlc_convert_open_;
          dlc_sources_open_ = false;
          if (dlc_convert_open_ && convert_panel_first_) RequestFocus(convert_panel_first_);
        }
        ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
        convert_card_id_ = ImGui::GetItemID();
      },
      [&] {
        std::string line = t_.convert_card_line;
        if (running) {
          line = Format(t_.convert_card_running, int(progress.songs.size()));
        } else if (!convert_list_.empty()) {
          line = Format(t_.convert_card_count, int(convert_list_.size()));
        }
        note_line(line);
      });

  // Under the cards: Clone Hero songs need no converting.
  y += Px(4.0f);
  y += DrawParagraph(kSmall, ImVec2(card_x, y), card_w, 1.45f, col::kTextDim, t_.dlc_clone_hero_note) + Px(8.0f);

  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(card_w, y - origin.y + Px(8.0f)));
  ColumnNav(ids);
  // Right from the column: the convert list while it is open, else the add-ons (ImGui would not reach their rows).
  ImGuiContext& g = *GImGui;
  const ImGuiID right_target = dlc_convert_open_   ? convert_panel_first_
                               : dlc_sources_open_ ? sources_panel_first_
                                                   : dlc_list_entry_;
  if (right_target && g.NavMoveSubmitted && g.NavMoveDir == ImGuiDir_Right &&
      std::any_of(ids.begin(), ids.end(), [&](const auto& id) { return id[0] == g.NavId || id[1] == g.NavId; })) {
    RequestFocus(right_target);
    ImGui::NavMoveRequestCancel();
  }
  EndScroll();
  page_focus_ = first;
}

// The Clone Hero Songs card's Sources, at the right of the DLC tab while open: a row for each of the library's top
// folders, its name and the source typed for it (empty: Clone Hero). Leaving a field changed keeps it and reads the
// library again: that folder's songs are made again under their new source.
void App::CloneHeroSourcesPanel(const ImRect& area) {
  constexpr Type kHeading{Font::kDisplayMedium, 26, 0.015f};
  constexpr Type kSmall{Font::kRegular, 13};
  constexpr Type kName{Font::kSemiBold, 15};
  std::vector<std::array<ImGuiID, 2>> ids;
  const float x = area.Min.x;
  const float width = area.GetWidth();
  DrawLabel(kHeading, ImVec2(x, area.Min.y), col::kText, t_.clone_hero_sources);
  const float back_w = MeasureText(Type{Font::kSemiBold, 14.0f}, t_.dlc_back_to_list).x + Px(4.0f) + Px(14.0f * 0.95f);
  if (Link("##sources_back", ImVec2(area.Max.x - back_w, area.Min.y + Px(8.0f)), t_.dlc_back_to_list, 14.0f)) {
    dlc_sources_open_ = false;
    if (sources_card_id_) RequestFocus(sources_card_id_);
  }
  const ImGuiID back_id = ImGui::GetItemID();
  float top = area.Min.y + LineHeight(kHeading) + Px(6.0f);
  top += DrawParagraph(kSmall, ImVec2(x, top), width, 1.4f, col::kTextMuted,
                       clone_hero_folder_.empty() ? t_.clone_hero_sources_empty : t_.clone_hero_sources_intro) +
         Px(10.0f);
  FillRect(ImRect(ImVec2(x, top), ImVec2(area.Max.x, top + Snap(Px(1.0f)))), col::kHairline);

  BeginScroll("##sources_panel", ImRect(ImVec2(x, top + Px(8.0f)), ImVec2(area.Max.x + Px(16.0f), area.Max.y)));
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  float y = origin.y;
  const float field_w = std::min(Px(260.0f), width * 0.5f);
  bool changed = false;
  for (const std::string& folder : clone_hero_folders_) {
    ImGui::PushID(folder.c_str());
    const ImRect row(ImVec2(x, y), ImVec2(x + width, y + Px(48.0f)));
    DrawLabel(kName, ImVec2(x, row.GetCenter().y - LineHeight(kName) * 0.5f), col::kText,
              Ellipsize(kName, folder, width - field_w - Px(16.0f)));
    std::string& value = clone_hero_sources_[folder];
    TextField("##source", ImRect(ImVec2(row.Max.x - field_w, row.Min.y + Px(4.0f)), ImVec2(row.Max.x, row.Max.y - Px(4.0f))),
              &value, 40, "Clone Hero");
    if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
    ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    FillRect(ImRect(ImVec2(row.Min.x, row.Max.y - Snap(Px(1.0f))), row.Max), col::kHairline);
    ImGui::PopID();
    y = row.Max.y;
  }
  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(width, y - origin.y + Px(8.0f)));
  sources_panel_first_ = ids.empty() ? back_id : ids.front()[0];
  ColumnNav(ids);
  ImGuiContext& g = *GImGui;
  if (g.NavMoveSubmitted && g.NavMoveDir == ImGuiDir_Left &&
      std::any_of(ids.begin(), ids.end(), [&](const auto& id) { return id[0] == g.NavId; })) {
    if (sources_card_id_) RequestFocus(sources_card_id_);
    ImGui::NavMoveRequestCancel();
  }
  back_focus_ = sources_card_id_;
  EndScroll();
  if (changed) {
    SaveCloneHeroSources(exe_dir_, clone_hero_sources_);
    Log("clone hero: the folders' sources changed: reading the library again");
    StartCloneHeroScan();
  }
}

// The Convert songs card's list, at the right of the DLC tab while it is open: the source, the two ways to add songs,
// the songs and their states, Convert (or Stop), what happened, Clear; Back to your add-ons closes it.
void App::ConvertPanel(const ImRect& area) {
  constexpr Type kHeading{Font::kDisplayMedium, 26, 0.015f};
  constexpr Type kSmall{Font::kRegular, 13};
  constexpr Type kPath{Font::kSemiBold, 15};
  constexpr Type kName{Font::kSemiBold, 15};
  const Conversion::Progress progress = conversion_.Get();
  const bool running = progress.state == Conversion::State::kRunning;
  const bool ended = progress.state == Conversion::State::kDone || progress.state == Conversion::State::kCancelled;
  const bool scanning = convert_scan_.valid();
  const std::filesystem::path onyx = OnyxProgram(exe_dir_);
  std::vector<std::array<ImGuiID, 2>> ids;

  const float x = area.Min.x;
  const float width = area.GetWidth();
  DrawLabel(kHeading, ImVec2(x, area.Min.y), col::kText, t_.dlc_card_convert);
  const float back_w = MeasureText(Type{Font::kSemiBold, 14.0f}, t_.dlc_back_to_list).x;
  if (Link("##convert_back", ImVec2(area.Max.x - back_w, area.Min.y + Px(8.0f)), t_.dlc_back_to_list, 14.0f)) {
    dlc_convert_open_ = false;
    if (convert_card_id_) RequestFocus(convert_card_id_);
  }
  const ImGuiID back_id = ImGui::GetItemID();
  const float top = area.Min.y + LineHeight(kHeading) + Px(18.0f);
  FillRect(ImRect(ImVec2(x, top), ImVec2(area.Max.x, top + Snap(Px(1.0f)))), col::kHairline);

  BeginScroll("##convert_panel", ImRect(ImVec2(x, top + Px(14.0f)), ImVec2(area.Max.x + Px(16.0f), area.Max.y)));
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  float y = origin.y;
  // Songs to convert: the source, the two ways to add some.
  if (onyx.empty()) {
    y += DrawParagraph(kSmall, ImVec2(x, y), width, 1.45f, col::kTextSoft, t_.convert_no_onyx) + Px(10.0f);
  }
  DrawLabel(kSmall, ImVec2(x, y), col::kTextDim, t_.convert_source);
  y += LineHeight(kSmall) + Px(6.0f);
  if (!running) {
    TextField("##convert_source", ImRect(ImVec2(x, y), ImVec2(x + width, y + Px(40.0f))), &convert_source_, 40,
              t_.convert_source_hint);
    ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
  } else {
    DrawLabel(kPath, ImVec2(x, y + Px(9.0f)), col::kText,
              convert_source_.empty() ? std::string(t_.convert_source_hint) : convert_source_);
  }
  y += Px(40.0f) + Px(10.0f);
  ButtonSpec add_spec{ButtonKind::kGhost, Type{Font::kSemiBold, 14}, 36, 14, 10, Icon::kPlus, 16, 2.2f};
  const float folder_width = ButtonWidth(add_spec, t_.convert_add_folder);
  if (Button("##convert_folder", ImVec2(x, y), add_spec, t_.convert_add_folder, !running)) BrowseConvertFolder();
  const ImGuiID folder_id = ImGui::GetItemID();
  if (Button("##convert_files", ImVec2(x + folder_width + Px(8.0f), y), add_spec, t_.convert_add_files, !running)) {
    BrowseConvertFiles();
  }
  if (!running) ids.push_back({folder_id, ImGui::GetItemID()});
  y += Px(36.0f) + Px(10.0f);

  // The songs: a row each (44 dp), its name and its state; X (or its trash) removes one before converting.
  const bool show_progress = progress.state != Conversion::State::kIdle;
  const size_t count = show_progress ? progress.songs.size() : convert_list_.size();
  size_t removed = SIZE_MAX;
  for (size_t i = 0; i < count; ++i) {
    const ConvertSource& source = show_progress ? progress.songs[i].source : convert_list_[i];
    const Conversion::Song* song = show_progress ? &progress.songs[i] : nullptr;
    ImRect row(ImVec2(x, y), ImVec2(x + width, y + Px(44.0f)));
    ImGui::PushID(int(i));
    ImGui::SetNextItemAllowOverlap();
    ItemState state = Item("##song", row);
    ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    if (state.focused) {
      FocusRow(row, 10.0f);
      convert_focus_kind_ = show_progress ? 2 : 1;
    } else {
      FillRect(ImRect(ImVec2(row.Min.x, row.Max.y - Snap(Px(1.0f))), row.Max), col::kHairline);
    }
    float right = row.Max.x - Px(8.0f);
    std::string line;
    ImU32 color = col::kTextDim;
    if (!song) {
      ButtonSpec trash{ButtonKind::kDanger, Type{Font::kSemiBold, 13}, 28, 8, 6, Icon::kTrash, 14, 2.0f};
      const float tw = ButtonWidth(trash, "");
      ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
      const bool pressed = Button("##remove", ImVec2(right - tw, row.GetCenter().y - Px(14.0f)), trash, "");
      ImGui::PopItemFlag();
      if (pressed || (state.focused && ButtonPressed(PadButton::kX))) removed = i;
      right -= tw + Px(8.0f);
      line = source.con ? t_.convert_kind_con : source.sng ? t_.convert_kind_sng : t_.convert_kind_folder;
    } else {
      switch (song->state) {
        case Conversion::SongState::kWaiting: line = t_.convert_waiting; break;
        case Conversion::SongState::kImporting: line = t_.convert_importing; color = col::kTextMuted; break;
        case Conversion::SongState::kBuilding: line = t_.convert_building; color = col::kTextMuted; break;
        case Conversion::SongState::kDone: line = Format(t_.convert_done, song->output); color = col::kSuccess; break;
        case Conversion::SongState::kFailed: line = Format(t_.convert_failed, song->error); color = col::kError; break;
        case Conversion::SongState::kSkipped: line = t_.convert_skipped; break;
      }
    }
    const float tx = row.Min.x + Px(10.0f);
    const float tw = std::max(Px(40.0f), right - tx);
    const float ty = row.GetCenter().y - (LineHeight(kName) + LineHeight(kSmall)) * 0.5f;
    DrawLabel(kName, ImVec2(tx, ty), col::kText, Ellipsize(kName, source.Label(), tw));
    DrawLabel(kSmall, ImVec2(tx, ty + LineHeight(kName)), color, Ellipsize(kSmall, line, tw));
    ImGui::PopID();
    y = row.Max.y;
  }
  if (count) y += Px(12.0f);

  // Convert (once there are songs), or Stop while it runs; then what happened, and Clear.
  ButtonSpec main_spec{ButtonKind::kPrimary, Type{Font::kSemiBold, 15}, 42, 18, 10, Icon::kArrowRight, 16, 2.2f};
  main_spec.icon_after = true;
  if (running) {
    ButtonSpec stop{ButtonKind::kDanger, Type{Font::kSemiBold, 15}, 42, 18, 10, Icon::kNone};
    if (Button("##convert_stop", ImVec2(x, y), stop, t_.convert_stop)) conversion_.Cancel();
    ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    y += Px(42.0f) + Px(12.0f);
  } else if (!convert_list_.empty() && !ended) {
    const int waiting = int(convert_list_.size());
    const std::string label = waiting == 1 ? std::string(t_.convert_start_one) : Format(t_.convert_start, waiting);
    const bool can = !onyx.empty() && !scanning;
    if (Button("##convert_start", ImVec2(x, y), main_spec, label, can)) StartConversion();
    if (can) ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    y += Px(42.0f) + Px(12.0f);
  }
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
  } else if (count == 0 && notice.empty()) {
    notice = t_.dlc_add_hint;
    notice_color = col::kTextDim;
  }
  if (!notice.empty()) y += DrawParagraph(kSmall, ImVec2(x, y), width, 1.45f, notice_color, notice) + Px(10.0f);
  if (!running && ended) {
    if (Link("##convert_clear", ImVec2(x, y), t_.convert_clear, 15.0f)) {
      conversion_.Reset();
      convert_list_.clear();
      convert_notice_.clear();
    }
    ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    y += LineHeight(Type{Font::kSemiBold, 15.0f}) + Px(10.0f);
  }
  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(width, y - origin.y + Px(8.0f)));
  convert_panel_first_ = ids.empty() ? back_id : ids.front()[0];
  ColumnNav(ids);
  // Left from the list: back to the card's Close; up from its first control: Back to your add-ons.
  ImGuiContext& g = *GImGui;
  if (g.NavMoveSubmitted && g.NavMoveDir == ImGuiDir_Left &&
      std::any_of(ids.begin(), ids.end(), [&](const auto& id) { return id[0] == g.NavId || id[1] == g.NavId; })) {
    if (convert_card_id_) RequestFocus(convert_card_id_);
    ImGui::NavMoveRequestCancel();
  }
  back_focus_ = convert_card_id_;
  EndScroll();
  if (removed != SIZE_MAX && removed < convert_list_.size()) {
    convert_list_.erase(convert_list_.begin() + ptrdiff_t(removed));
  }
}

}  // namespace launcher
