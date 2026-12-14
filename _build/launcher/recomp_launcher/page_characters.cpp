// A PlayStation 4 game's Mods tab (launcher next; character_mods.h): Guitar Hero World Tour character mods, each worn
// as a Rock Band 4 costume. A list of the characters at the left, the chosen one's details at the right.

#include <SDL3/SDL_dialog.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "app.h"
#include "character_mods.h"
#include "launcher_log.h"
#include "pages.h"

namespace launcher {

using namespace ui;

namespace {

std::string Fmt(const char* format, const std::string& a, const std::string& b = std::string()) {
  char text[1024];
  std::snprintf(text, sizeof(text), format, a.c_str(), b.c_str());
  return text;
}

std::string FmtCount(const char* format, const std::string& a, int i, int n) {
  char text[1024];
  std::snprintf(text, sizeof(text), format, a.c_str(), i, n);
  return text;
}

}  // namespace

void App::ReadCharacters(std::vector<std::string> add, bool rebuild) {
  if (characters_read_.valid()) return;
  const std::filesystem::path exe_dir = exe_dir_;
  const Texts& t = t_;
  characters_read_ = std::async(std::launch::async, [exe_dir, add, rebuild, &t] {
    CharactersRead read;
    read.rebuild = rebuild;
    read.library = characters::Scan(exe_dir);
    for (const std::string& path : add) {
      const characters::AddResult r =
          characters::Add(exe_dir, read.library, std::filesystem::path(std::u8string(path.begin(), path.end())));
      Log("characters: add %s: %s", path.c_str(), r.ok ? r.folder.c_str() : r.error.c_str());
      if (r.ok) {
        read.notice = Fmt(t.chars_added, r.folder);
        read.rebuild = true;
      } else {
        read.notice = Fmt(t.chars_add_failed, r.error);
        read.error = true;
      }
    }
    std::string error;
    if (!characters::AssignCostumes(exe_dir, read.library, &error)) {
      Log("characters: costumes not given out: %s", error.c_str());
      read.notice = Fmt(t.chars_build_failed, error);
      read.error = true;
      read.rebuild = false;
    }
    return read;
  });
}

void App::PollCharacters() {
#ifdef GAME_PS4_TITLE_ID
  // The game's screen fixes built once with this launcher, characters or not.
  if (!characters_files_checked_) {
    characters_files_checked_ = true;
    if (!characters::FilesCurrent(exe_dir_ / "mods")) ReadCharacters({}, true);
  }
  {
    std::vector<std::string> chosen;
    {
      std::lock_guard lock(characters_dialog_->mutex);
      chosen.swap(characters_dialog_->paths);
    }
    if (!chosen.empty()) ReadCharacters(std::move(chosen), true);
  }
  if (characters_read_.valid() && characters_read_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    CharactersRead read = characters_read_.get();
    // Errors of the last build stay shown until the next one.
    if (characters_) {
      for (characters::Character& c : read.library.characters) {
        if (!c.error.empty()) continue;
        for (const characters::Character& old : characters_->characters)
          if (old.folder == c.folder) c.error = old.error;
      }
    }
    characters_ = std::move(read.library);
    if (!read.notice.empty()) {
      characters_notice_ = read.notice;
      characters_notice_error_ = read.error;
    }
    if (read.rebuild && !characters_build_.Running()) {
      Log("characters: building");
      characters_build_.Start(exe_dir_, *characters_);
      characters_build_seen_ = characters::Build::State::kRunning;
    }
  }
  const characters::Build::Progress progress = characters_build_.Get();
  if (characters_build_seen_ == characters::Build::State::kRunning && progress.state != characters::Build::State::kRunning) {
    characters_build_seen_ = progress.state;
    if (characters_) {
      for (const auto& [folder, error] : characters_build_.Errors())
        for (characters::Character& c : characters_->characters)
          if (c.folder == folder) c.error = error;
    }
    if (progress.state == characters::Build::State::kFailed) {
      characters_notice_ = Fmt(t_.chars_build_failed, progress.error);
      characters_notice_error_ = true;
    } else {
      char text[256];
      if (progress.built) std::snprintf(text, sizeof(text), t_.chars_built, int(progress.built));
      characters_notice_ = progress.built ? std::string(text) : std::string(t_.chars_built_none);
      characters_notice_error_ = false;
    }
  }
  if (play_after_characters_ && !characters_read_.valid() && !characters_build_.Running()) {
    play_after_characters_ = false;
    if (profile_notice_ == t_.chars_play_waits) profile_notice_.clear();
    result_ = Result::kPlay;
  }
#endif
}

void App::CharactersPage(const ImRect& rect) {
  // Layout B (launcher next): the title; at the left (56 dp, 380 wide) the characters, a row each with its switch,
  // then Add character, the folder's link and what happened last; at the right the chosen character: its name and
  // author, Female / Male, its Rock Shop costume, Remove.
  characters_focus_kind_ = 0;
  if (!characters_ && !characters_read_.valid()) ReadCharacters({}, false);
  const float page_left = rect.Min.x;
  const float page_top = rect.Min.y;
  constexpr Type kTitle{Font::kDisplaySemiBold, 44, 0.015f};
  constexpr Type kIntro{Font::kRegular, 16};
  constexpr Type kSmall{Font::kRegular, 13};
  constexpr Type kName{Font::kSemiBold, 16};
  constexpr Type kBig{Font::kDisplayMedium, 28, 0.015f};
  constexpr Type kLabel{Font::kMedium, 17};
  DrawLabel(kTitle, ImVec2(page_left + Px(56.0f), page_top + Px(20.0f)), col::kText, Title(t_.nav_mods),
            Px(44.0f * 1.1f));
  DrawLabel(kIntro, ImVec2(page_left + Px(56.0f), page_top + Px(74.0f)), col::kTextMuted, t_.chars_subtitle);
  const float top = page_top + Px(124.0f);
  const float foot = rect.Max.y - Px(28.0f);

  const characters::Build::Progress progress = characters_build_.Get();
  const bool building = progress.state == characters::Build::State::kRunning;
  const bool reading = characters_read_.valid();
  const bool busy = building || reading;
  std::vector<std::array<ImGuiID, 2>> ids;
  ImGuiID first = 0;
  bool changed = false;
  size_t removed = SIZE_MAX;
  const size_t count = characters_ ? characters_->characters.size() : 0;
  // The chosen character: the one picked last, else the first.
  size_t chosen = SIZE_MAX;
  for (size_t i = 0; i < count; ++i)
    if (characters_->characters[i].folder == characters_selected_) chosen = i;
  if (chosen == SIZE_MAX && count) {
    chosen = 0;
    characters_selected_ = characters_->characters[0].folder;
  }

  // --- The left column: the list, then Add character ---
  const float list_x = page_left + Px(56.0f);
  const float list_w = Px(380.0f);
  {
    BeginScroll("##chars_list", ImRect(ImVec2(list_x, top), ImVec2(list_x + list_w + Px(16.0f), foot)));
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    float y = origin.y;
    for (size_t i = 0; i < count; ++i) {
      characters::Character& c = characters_->characters[i];
      ImRect row(ImVec2(origin.x, y), ImVec2(origin.x + list_w, y + Px(52.0f)));
      ImGui::PushID(int(i));
      ImGui::SetNextItemAllowOverlap();
      ItemState state = Item("##character", row, !busy);
      if (!busy) ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
      if (!first && !busy) first = ImGui::GetItemID();
      if (state.focused) {
        FocusRow(row, 12.0f);
        characters_focus_kind_ = 1;
        if (characters_selected_ != c.folder) characters_selected_ = c.folder;
      } else {
        if (i == chosen) FillRect(row, Fade(col::kFocus, 0.06f), 12.0f);
        else if (state.hovered) FillRect(row, Fade(col::kFocus, 0.03f), 12.0f);
      }
      const ImVec2 toggle(row.Max.x - Px(14.0f) - Px(52.0f), row.GetCenter().y - Px(15.0f));
      const ImRect toggle_hit(ImVec2(toggle.x - Px(8.0f), toggle.y - Px(8.0f)), ImVec2(toggle.x + Px(60.0f), toggle.y + Px(38.0f)));
      DrawToggle(toggle, c.on, !busy, false, state.hovered && toggle_hit.Contains(ImGui::GetIO().MousePos));
      if (state.pressed && !busy) {
        characters_selected_ = c.folder;
        // A switches it; a click switches it on its switch, else picks it.
        if (PressedByNav() || toggle_hit.Contains(ImGui::GetIO().MouseClickedPos[0])) {
          c.on = !c.on;
          characters_confirm_.clear();
          changed = true;
        }
      }
      if (i == chosen && !state.focused) {
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(row.Min.x + Px(12.0f), row.GetCenter().y), Px(4.0f),
                                                    col::kAccent, 12);
      }
      const bool failed = c.on && (!c.error.empty() || c.costume.empty());
      const float tx = row.Min.x + Px(26.0f);
      DrawLabel(kName, ImVec2(tx, row.GetCenter().y - LineHeight(kName) * 0.5f),
                failed ? col::kError : c.on ? col::kText : col::kTextMuted,
                Ellipsize(kName, c.name, toggle.x - Px(12.0f) - tx));
      ImGui::PopID();
      y = row.Max.y + Px(2.0f);
    }
    y += Px(10.0f);
    ButtonSpec add_spec{ButtonKind::kGhost, Type{Font::kSemiBold, 15}, 40, 16, 10, Icon::kPlus, 16, 2.2f};
    if (Button("##chars_add", ImVec2(origin.x, y), add_spec, t_.chars_add, !busy)) {
      auto* holder = new std::shared_ptr<PathsDialog>(characters_dialog_);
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
    if (!busy) {
      ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
      if (!first) first = ImGui::GetItemID();
    }
    y += Px(40.0f) + Px(14.0f);
    std::string notice = characters_notice_;
    ImU32 color = characters_notice_error_ ? col::kError : col::kSuccess;
    if (reading) {
      notice = t_.chars_reading;
      color = col::kTextMuted;
    } else if (building) {
      notice = FmtCount(t_.chars_building, progress.current, int(progress.index + 1), int(std::max<size_t>(progress.count, 1)));
      color = col::kTextMuted;
    } else if (count == 0 && notice.empty()) {
      notice = t_.chars_empty_text;
      color = col::kTextDim;
    }
    if (!notice.empty()) y += DrawParagraph(kSmall, ImVec2(origin.x, y), list_w, 1.45f, color, notice) + Px(10.0f);
    if (Link("##chars_open", ImVec2(origin.x, y), t_.chars_open_folder, 15.0f)) {
      const std::filesystem::path folder = characters::CharactersFolder(exe_dir_);
      std::error_code ec;
      std::filesystem::create_directories(folder, ec);
      OpenFolder(folder);
    }
    ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    y += LineHeight(Type{Font::kSemiBold, 15.0f}) + Px(10.0f);
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(list_w, y - origin.y + Px(8.0f)));
    EndScroll();
  }

  // --- The right panel: the chosen character ---
  const ImRect panel(ImVec2(list_x + list_w + Px(40.0f), top), ImVec2(rect.Max.x - Px(56.0f), foot));
  FillRect(panel, Fade(col::kFocus, 0.04f), 14.0f);
  if (chosen == SIZE_MAX) {
    const char* title = characters_ ? t_.chars_empty_title : "\xE2\x80\xA6";
    DrawLabel(Type{Font::kSemiBold, 17}, ImVec2(panel.GetCenter().x - MeasureText(Type{Font::kSemiBold, 17}, title).x * 0.5f,
                                               panel.GetCenter().y - Px(10.0f)),
              col::kTextSoft, title);
  } else {
    characters::Character& c = characters_->characters[chosen];
    const float x = panel.Min.x + Px(28.0f);
    const float w = panel.GetWidth() - Px(56.0f);
    float y = panel.Min.y + Px(24.0f);
    DrawLabel(kBig, ImVec2(x, y), col::kText, Ellipsize(kBig, c.name, w));
    y += LineHeight(kBig) + Px(2.0f);
    if (!c.author.empty()) {
      DrawLabel(kSmall, ImVec2(x, y), col::kTextMuted, Ellipsize(kSmall, "by " + c.author, w));
      y += LineHeight(kSmall);
    }
    y += Px(18.0f);
    auto line = [&](float at) {
      FillRect(ImRect(ImVec2(x, at), ImVec2(x + w, at + Snap(Px(1.0f)))), col::kHairline);
    };
    // Gender: Female / Male.
    line(y);
    {
      const float h = Px(56.0f);
      DrawLabel(kLabel, ImVec2(x, y), col::kTextSoft, t_.chars_gender, h);
      ButtonSpec on{ButtonKind::kPrimary, Type{Font::kSemiBold, 14}, 34, 16, 10, Icon::kNone};
      ButtonSpec off{ButtonKind::kGhost, Type{Font::kSemiBold, 14}, 34, 16, 10, Icon::kNone};
      const float male_w = ButtonWidth(c.male ? on : off, t_.chars_male);
      const float female_w = ButtonWidth(c.male ? off : on, t_.chars_female);
      const float by = y + (h - Px(34.0f)) * 0.5f;
      if (Button("##female", ImVec2(x + w - male_w - Px(8.0f) - female_w, by), c.male ? off : on, t_.chars_female, !busy) && c.male) {
        c.male = false;
        c.costume.clear();
        changed = true;
      }
      if (!busy) ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
      if (Button("##male", ImVec2(x + w - male_w, by), c.male ? on : off, t_.chars_male, !busy) && !c.male) {
        c.male = true;
        c.costume.clear();
        changed = true;
      }
      if (!busy) ids.back()[1] = ImGui::GetItemID();
      y += h;
    }
    // The Rock Shop costume (or why it has none).
    line(y);
    {
      const float h = Px(56.0f);
      DrawLabel(kLabel, ImVec2(x, y), col::kTextSoft, t_.chars_costume, h);
      std::string value;
      ImU32 color = col::kText;
      if (!c.on) {
        value = t_.chars_off_value;
        color = col::kTextMuted;
      } else if (!c.error.empty()) {
        value = c.error;
        color = col::kError;
      } else if (c.costume.empty()) {
        value = t_.chars_no_costume_value;
        color = col::kGlyphY;
      } else {
        value = characters::CostumeDisplayName(c.costume);
        color = col::kAccent;
      }
      const float vw = w - MeasureText(kLabel, t_.chars_costume).x - Px(24.0f);
      value = Ellipsize(kName, value, vw);
      DrawLabel(kName, ImVec2(x + w - MeasureText(kName, value).x, y), color, value, h);
      y += h;
    }
    line(y);
    y += Px(22.0f);
    // Remove, pressed twice.
    const bool confirming = characters_confirm_ == c.folder;
    ButtonSpec remove_spec{ButtonKind::kDanger, Type{Font::kSemiBold, 14}, 36, 16, 10, Icon::kTrash, 16, 2.0f};
    if (Button("##remove", ImVec2(x, y), remove_spec, confirming ? t_.chars_remove_confirm : t_.chars_remove, !busy)) {
      if (confirming) removed = chosen;
      else characters_confirm_ = c.folder;
    }
    if (!busy) ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    // X on a row of the list: Remove (twice); Y: the other gender.
    if (characters_focus_kind_ == 1 && !busy) {
      if (ButtonPressed(PadButton::kX)) {
        if (confirming) removed = chosen;
        else characters_confirm_ = c.folder;
      } else if (ButtonPressed(PadButton::kY)) {
        c.male = !c.male;
        c.costume.clear();
        changed = true;
      }
    }
  }

  if (removed != SIZE_MAX && characters_) {
    Log("characters: %s removed", characters_->characters[removed].folder.c_str());
    characters::Remove(*characters_, removed);
    characters_confirm_.clear();
    characters_selected_.clear();
    changed = true;
  }
  if (changed && characters_) {
    for (const characters::Character& c : characters_->characters) characters::Save(*characters_, c);
    ReadCharacters({}, true);
  }

  ColumnNav(ids);
  page_focus_ = first;
}

}  // namespace launcher
