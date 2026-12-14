// A PlayStation 4 game's Mods tab (launcher next; character_mods.h): Guitar Hero World Tour character mods, each worn
// as a Rock Band 4 costume. The Convert tab's layout: the title and its line; at the left (56 dp, 340 wide) what the
// tab does, the head and hair to wear, the buttons and what happened last; a hairline at 432; at the right the
// characters, a row each (64 dp): its name, its gender and costume, Switch to Male / Female, Remove, its switch.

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
  characters_focus_kind_ = 0;
  if (!characters_ && !characters_read_.valid()) ReadCharacters({}, false);
  const float page_left = rect.Min.x;
  const float page_top = rect.Min.y;
  constexpr Type kTitle{Font::kDisplaySemiBold, 44, 0.015f};
  constexpr Type kIntro{Font::kRegular, 16};
  constexpr Type kHeading{Font::kDisplayMedium, 22, 0.015f};
  constexpr Type kText{Font::kRegular, 14};
  constexpr Type kSmall{Font::kRegular, 13};
  constexpr Type kName{Font::kSemiBold, 16};
  DrawLabel(kTitle, ImVec2(page_left + Px(56.0f), page_top + Px(20.0f)), col::kText, Title(t_.nav_mods),
            Px(44.0f * 1.1f));
  DrawLabel(kIntro, ImVec2(page_left + Px(56.0f), page_top + Px(74.0f)), col::kTextMuted, t_.chars_subtitle);
  const float columns_top = page_top + Px(124.0f);
  const float foot = rect.Max.y - Px(28.0f);
  FillRect(ImRect(ImVec2(page_left + Px(432.0f), columns_top + Px(4.0f)),
                  ImVec2(page_left + Px(432.0f) + Snap(Px(1.0f)), foot - Px(10.0f))),
           col::kHairline);

  const characters::Build::Progress progress = characters_build_.Get();
  const bool building = progress.state == characters::Build::State::kRunning;
  const bool reading = characters_read_.valid();
  const bool busy = building || reading;
  std::vector<std::array<ImGuiID, 2>> ids;
  ImGuiID first = 0;

  // --- The left column ---
  {
    BeginScroll("##chars_left", ImRect(ImVec2(page_left + Px(56.0f), columns_top),
                                       ImVec2(page_left + Px(56.0f) + Px(340.0f) + Px(16.0f), foot)));
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float x = origin.x;
    const float width = Px(340.0f);
    float y = origin.y;
    DrawLabel(kHeading, ImVec2(x, y), col::kText, t_.chars_heading);
    y += LineHeight(kHeading) + Px(10.0f);
    y += DrawParagraph(kText, ImVec2(x, y), width, 1.4f, col::kTextMuted, t_.chars_text) + Px(14.0f);
    FillRect(ImRect(ImVec2(x, y), ImVec2(x + width, y + Snap(Px(1.0f)))), col::kHairline);
    y += Px(14.0f);
    // The head and hair to wear, for each gender.
    for (int male = 0; male < 2; ++male) {
      DrawIcon(Icon::kInfo, ImVec2(x, y + Px(1.0f)), 18.0f, col::kTextMuted, 1.8f);
      const std::string line = std::string(male ? t_.chars_male : t_.chars_female) + ": " +
                               Fmt(t_.chars_hidden_parts, male ? "7" : "6");
      y += DrawParagraph(kSmall, ImVec2(x + Px(28.0f), y), width - Px(28.0f), 1.4f, col::kTextSoft, line) + Px(6.0f);
    }
    y += DrawParagraph(kSmall, ImVec2(x, y), width, 1.4f, col::kTextDim, t_.chars_shop_note) + Px(12.0f);
    FillRect(ImRect(ImVec2(x, y), ImVec2(x + width, y + Snap(Px(1.0f)))), col::kHairline);
    y += Px(16.0f);

    ButtonSpec add_spec{ButtonKind::kPrimary, Type{Font::kSemiBold, 15}, 44, 18, 10, Icon::kPlus, 16, 2.2f};
    if (Button("##chars_add", ImVec2(x, y), add_spec, t_.chars_add, !busy)) {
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
      first = ImGui::GetItemID();
      ids.push_back({first, first});
    }
    y += Px(44.0f) + Px(16.0f);

    std::string notice = characters_notice_;
    ImU32 color = characters_notice_error_ ? col::kError : col::kSuccess;
    if (reading) {
      notice = t_.chars_reading;
      color = col::kTextMuted;
    } else if (building) {
      notice = FmtCount(t_.chars_building, progress.current, int(progress.index + 1), int(std::max<size_t>(progress.count, 1)));
      color = col::kTextMuted;
    }
    if (!notice.empty()) y += DrawParagraph(kSmall, ImVec2(x, y), width, 1.45f, color, notice) + Px(12.0f);
    if (Link("##chars_open", ImVec2(x, y), t_.chars_open_folder, 15.0f)) {
      const std::filesystem::path folder = characters::CharactersFolder(exe_dir_);
      std::error_code ec;
      std::filesystem::create_directories(folder, ec);
      OpenFolder(folder);
    }
    ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
    if (!first) first = ImGui::GetItemID();
    y += LineHeight(Type{Font::kSemiBold, 15.0f}) + Px(10.0f);
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, y - origin.y + Px(8.0f)));
    EndScroll();
  }

  // --- The right column: the characters ---
  const float list_left = page_left + Px(472.0f);
  const float list_right = rect.Max.x - Px(56.0f);
  const float width = list_right - list_left;
  ImRect area(ImVec2(list_left, columns_top), ImVec2(list_right + Px(16.0f), foot));
  const size_t count = characters_ ? characters_->characters.size() : 0;
  bool changed = false;
  size_t removed = SIZE_MAX;
  if (count == 0) {
    constexpr Type kEmptyTitle{Font::kSemiBold, 17};
    const char* title = characters_ ? t_.chars_empty_title : "\xE2\x80\xA6";
    ImRect space(area.Min, ImVec2(list_right, area.Max.y));
    float cy = space.GetCenter().y - (LineHeight(kEmptyTitle) + Px(4.0f) + LineHeight(kSmall)) * 0.5f;
    DrawLabel(kEmptyTitle, ImVec2(space.GetCenter().x - MeasureText(kEmptyTitle, title).x * 0.5f, cy), col::kTextSoft,
              title);
    if (characters_) {
      DrawLabel(kSmall, ImVec2(space.GetCenter().x - MeasureText(kSmall, t_.chars_empty_text).x * 0.5f,
                               cy + LineHeight(kEmptyTitle) + Px(4.0f)),
                col::kTextDim, t_.chars_empty_text);
    }
  } else {
    BeginScroll("##chars_list", area);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    float row_y = origin.y;
    for (size_t i = 0; i < count; ++i) {
      characters::Character& c = characters_->characters[i];
      ImRect row(ImVec2(origin.x, row_y), ImVec2(origin.x + width, row_y + Px(64.0f)));
      ImGui::PushID(int(i));
      ImGui::SetNextItemAllowOverlap();
      ItemState state = Item("##character", row, !busy);
      if (!busy) ids.push_back({ImGui::GetItemID(), ImGui::GetItemID()});
      if (state.focused) {
        FocusRow(row, 12.0f);
        characters_focus_kind_ = 1;
      } else {
        if (state.hovered) FillRect(row, Fade(col::kFocus, 0.03f), 12.0f);
        FillRect(ImRect(ImVec2(row.Min.x, row.Max.y - Snap(Px(1.0f))), row.Max), col::kHairline);
      }
      const float center_y = row.GetCenter().y;
      // On or off (A on the row, or a click).
      const float toggle_x = row.Max.x - Px(16.0f) - Px(52.0f);
      DrawToggle(ImVec2(toggle_x, center_y - Px(15.0f)), c.on, !busy, false, state.hovered);
      if (state.pressed && !busy) {
        c.on = !c.on;
        characters_confirm_.clear();
        changed = true;
      }
      float text_right = toggle_x - Px(14.0f);
      // Remove, pressed twice (X on the row, or a click).
      const bool confirming = characters_confirm_ == c.folder;
      const char* remove_label = confirming ? t_.chars_remove_confirm : t_.chars_remove;
      ButtonSpec remove_spec{ButtonKind::kDanger, Type{Font::kSemiBold, 14}, 34, 14, 10, Icon::kTrash, 16, 2.0f};
      const float remove_width = ButtonWidth(remove_spec, remove_label);
      ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
      const bool remove_pressed =
          Button("##remove", ImVec2(text_right - remove_width, center_y - Px(17.0f)), remove_spec, remove_label, !busy);
      ImGui::PopItemFlag();
      if (!busy && (remove_pressed || (state.focused && ButtonPressed(PadButton::kX)))) {
        if (confirming) removed = i;
        else characters_confirm_ = c.folder;
      }
      text_right -= remove_width + Px(10.0f);
      // The other gender (Y on the row, or a click).
      const std::string gender_label = Fmt(t_.chars_switch_gender, c.male ? t_.chars_female : t_.chars_male);
      ButtonSpec gender_spec{ButtonKind::kGhost, Type{Font::kSemiBold, 14}, 34, 14, 10, Icon::kNone};
      const float gender_width = ButtonWidth(gender_spec, gender_label);
      ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
      const bool gender_pressed = Button("##gender", ImVec2(text_right - gender_width, center_y - Px(17.0f)),
                                         gender_spec, gender_label, !busy);
      ImGui::PopItemFlag();
      if (!busy && (gender_pressed || (state.focused && ButtonPressed(PadButton::kY)))) {
        c.male = !c.male;
        c.costume.clear();
        characters_confirm_.clear();
        changed = true;
      }
      text_right -= gender_width + Px(14.0f);

      const float icon_x = row.Min.x + Px(16.0f);
      const bool failed = !c.error.empty();
      DrawIcon(failed ? Icon::kAlert : Icon::kPackage, ImVec2(icon_x, center_y - Px(11.0f)), 22.0f,
               failed ? col::kError : col::kTextMuted, 1.9f);
      const float text_x = icon_x + Px(22.0f) + Px(14.0f);
      const float text_width = std::max(Px(40.0f), text_right - text_x);
      const float text_y = center_y - (LineHeight(kName) + LineHeight(kSmall)) * 0.5f;
      DrawLabel(kName, ImVec2(text_x, text_y), c.on ? col::kText : col::kTextMuted, Ellipsize(kName, c.name, text_width));
      const std::string gender = c.male ? t_.chars_male : t_.chars_female;
      std::string line;
      ImU32 color = col::kTextDim;
      if (failed && c.on) {
        line = gender + " \xC2\xB7 " + c.error;
        color = col::kError;
      } else if (!c.on) {
        line = Fmt(t_.chars_off, gender);
      } else if (c.costume.empty()) {
        line = Fmt(t_.chars_no_costume, gender);
        color = col::kGlyphY;
      } else {
        line = Fmt(t_.chars_wear, gender, characters::CostumeDisplayName(c.costume));
        color = col::kTextSoft;
      }
      DrawLabel(kSmall, ImVec2(text_x, text_y + LineHeight(kName)), color, Ellipsize(kSmall, line, text_width));
      ImGui::PopID();
      row_y = row.Max.y;
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, row_y - origin.y));
    EndScroll();
  }
  if (removed != SIZE_MAX && characters_) {
    Log("characters: %s removed", characters_->characters[removed].folder.c_str());
    characters::Remove(*characters_, removed);
    characters_confirm_.clear();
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
