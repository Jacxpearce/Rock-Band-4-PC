// A PlayStation 4 game's Mods tab (launcher next; character_mods.h): Guitar Hero World Tour character mods, each worn
// as a Rock Band 4 costume. GXNova's board: the characters at the left, the chosen one's panel at the right.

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
#include "ui/backdrop.h"
#include "ui/board.h"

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
  // The game's screen fixes built once with this launcher, characters or not, and again when the song title's switch
  // or the buttons it shows change. Not while the game runs: it has the files open.
  bool song_title = false;
  for (size_t i = 0; i < game::kToggles.size(); ++i)
    if (std::string_view(game::kToggles[i].cvar) == "rb4_song_title") song_title = settings_.o.toggles[i];
  // The buttons in the game's prompts (rb4_game_glyphs); with Automatic, the controller in use's, and with none in use
  // yet those that are there.
  using characters::ButtonArt;
  std::string_view glyphs = "colors";
  for (size_t i = 0; i < game::kChoices.size(); ++i)
    if (std::string_view(game::kChoices[i].cvar) == "rb4_game_glyphs") glyphs = game::kChoices[i].values[size_t(settings_.o.choices[i])];
  ButtonArt buttons = glyphs == "colors"       ? ButtonArt::kColours
                      : glyphs == "steam_deck" ? ButtonArt::kSteamDeck
                      : glyphs == "switch"     ? ButtonArt::kSwitch
                                               : ButtonArt::kGame;
  if (glyphs == "auto") {
    if (glyph_style_ == ui::GlyphStyle::kKeyboard) {
      buttons = characters_files_checked_ ? characters_files_checked_->second : characters::BuiltButtons(exe_dir_ / "mods");
      if (buttons == ButtonArt::kColours) buttons = ButtonArt::kGame;
    } else if (auto_glyph_set_ == kGlyphSetSteamDeck) {
      buttons = ButtonArt::kSteamDeck;
    } else if (auto_glyph_set_ == kGlyphSetSwitch) {
      buttons = ButtonArt::kSwitch;
    }
  }
  const std::pair files{song_title, buttons};
  if (characters_files_checked_ != files && !game_running_ && !characters_read_.valid() &&
      !characters_build_.Running()) {
    characters_files_checked_ = files;
    if (!characters::FilesCurrent(exe_dir_ / "mods", song_title, buttons)) ReadCharacters({}, true);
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
      characters_->song_title = song_title;
      characters_->buttons = buttons;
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

void App::CharactersBoard(const ImRect& window) {
  // GXNova's board (as the DLC tab's add-ons): the title and its line; a card with Add character, the Characters
  // folder and what happened last; the characters a row each with its switch; at the right the chosen one's panel:
  // its gender, its Rock Shop costume, the gender switched (Y) and Remove (X, pressed twice).
  ImGuiContext& g = *GImGui;
  ImDrawList* draw = ImGui::GetWindowDrawList();
  characters_focus_kind_ = 0;
  if (!characters_ && !characters_read_.valid()) ReadCharacters({}, false);
  constexpr float kTop = 150.0f, kBottom = 90.0f, kLeft = 72.0f, kPanelWidth = 550.0f, kMargin = 72.0f, kGap = 40.0f;
  constexpr Type kTitle{Font::kTitle, 44, -0.02f};
  constexpr Type kIntro{Font::kUiRegular, 20};
  constexpr Type kCaps{Font::kMono, 13, 0.16f};
  constexpr Type kSub{Font::kUiRegular, 16};
  constexpr ImU32 kRowText = Hex(0xE9E1DC);
  const float top = window.Min.y + Px(kTop);
  const float bottom = window.Max.y - Px(kBottom);
  const float left = window.Min.x + Px(kLeft);
  const ImRect panel(ImVec2(window.Max.x - Px(kMargin + kPanelWidth), top), ImVec2(window.Max.x - Px(kMargin), bottom));
  const float right = panel.Min.x - Px(kGap);
  const bool popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || confirm_.open || info_.open ||
                     text_sheet_.open || game_running_;

  const characters::Build::Progress progress = characters_build_.Get();
  const bool building = progress.state == characters::Build::State::kRunning;
  const bool reading = characters_read_.valid();
  const bool busy = building || reading;
  bool changed = false;
  size_t removed = SIZE_MAX;
  const size_t count = characters_ ? characters_->characters.size() : 0;
  // The chosen character: the one picked last (the focus, the mouse), else the first.
  size_t chosen = SIZE_MAX;
  for (size_t i = 0; i < count; ++i)
    if (characters_->characters[i].folder == characters_selected_) chosen = i;
  if (chosen == SIZE_MAX && count) {
    chosen = 0;
    characters_selected_ = characters_->characters[0].folder;
  }
  const bool mouse_moved = mouse_moved_frame_ >= ImGui::GetFrameCount() - 1 &&
                           (ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f);

  // --- The title and its line ---
  DrawLabel(kTitle, ImVec2(left, top), col::kText, t_.nav_mods, Px(44.0f * 1.1f));
  float y = top + Px(44.0f * 1.1f + 8.0f);
  y += DrawParagraph(kIntro, ImVec2(left, y), right - left, 1.4f, ink::kWarmQuiet, t_.chars_subtitle);

  // --- The card: Add character, Open the folder, what happened last ---
  std::vector<std::array<ImGuiID, 2>> nav;
  const ImRect card(ImVec2(left, y + Px(22.0f)), ImVec2(right, y + Px(22.0f + 114.0f)));
  {
    FillRect(card, Hex(0xFFFFFF, 9), 18.0f);
    StrokeRect(card, Hex(0xFFFFFF, 22), 18.0f);
    const float cy = card.GetCenter().y;
    const ImRect tile(ImVec2(card.Min.x + Px(24.0f), cy - Px(26.0f)), ImVec2(card.Min.x + Px(76.0f), cy + Px(26.0f)));
    FillRect(tile, Fade(col::kAccent, 0.16f), 12.0f);
    if (busy) {
      const ImVec2 c = tile.GetCenter();
      const float start = float(ImGui::GetTime()) * 5.0f;
      draw->PathArcTo(c, Px(11.0f), start, start + 4.7f, 32);
      draw->PathStroke(col::kAccent, ImDrawFlags_None, Px(2.4f));
    } else {
      DrawIcon(Icon::kStar, ImVec2(tile.GetCenter().x - Px(13.0f), tile.GetCenter().y - Px(13.0f)), 26.0f, col::kAccent, 1.9f);
    }
    PillSpec add = count ? SoftPill(PadButton::kA) : MainPill(PadButton::kA, 48.0f, 18.0f);
    add.has_key = false;
    add.icon = Icon::kPlus;
    add.height = 48.0f;
    add.font = 18.0f;
    add.pad = 22.0f;
    PillSpec open = SoftPill(PadButton::kA);
    open.has_key = false;
    open.icon = Icon::kFolder;
    open.height = 48.0f;
    open.font = 18.0f;
    open.pad = 22.0f;
    const ImVec2 open_pos(card.Max.x - Px(22.0f) - PillWidth(open, t_.chars_open_folder_short), cy - Px(24.0f));
    const ImVec2 add_pos(open_pos.x - Px(12.0f) - PillWidth(add, t_.chars_add), cy - Px(24.0f));
    if (PillButton("##chars_add", add_pos, add, t_.chars_add, !busy).pressed) {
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
    const ImGuiID add_id = ImGui::GetItemID();
    if (PillButton("##chars_open", open_pos, open, t_.chars_open_folder_short).pressed) {
      const std::filesystem::path folder = characters::CharactersFolder(exe_dir_);
      std::error_code ec;
      std::filesystem::create_directories(folder, ec);
      OpenFolder(folder);
    }
    const ImGuiID open_id = ImGui::GetItemID();
    nav.push_back({busy ? open_id : add_id, open_id});
    page_focus_ = busy ? open_id : add_id;
    // What happened last, or what runs now.
    std::string notice = characters_notice_;
    ImU32 dot = characters_notice_error_ ? ink::kRed : ink::kGreen;
    if (reading) {
      notice = t_.chars_reading;
      dot = col::kAccent;
    } else if (building) {
      notice = FmtCount(t_.chars_building, progress.current, int(progress.index + 1), int(std::max<size_t>(progress.count, 1)));
      dot = col::kAccent;
    } else if (notice.empty()) {
      notice = count ? Fmt(t_.chars_count, std::to_string(count)) : std::string(t_.chars_empty_text);
      dot = ink::kWarmOff;
    }
    const float tx = tile.Max.x + Px(20.0f);
    const float tw = add_pos.x - Px(24.0f) - tx;
    LabelMid(kCaps, tx, card.Min.y + Px(30.0f), ink::kWarmNote, Upper(t_.chars_heading));
    LabelMid(Type{Font::kUiBold, 19}, tx, card.Min.y + Px(56.0f), col::kText,
             Ellipsize(Type{Font::kUiBold, 19}, t_.chars_card_title, tw));
    const float sub_cy = card.Min.y + Px(84.0f);
    draw->AddCircleFilled(ImVec2(tx + Px(4.0f), sub_cy), Px(4.0f), dot, 16);
    LabelMid(kSub, tx + Px(16.0f), sub_cy, characters_notice_error_ && !busy ? ink::kRed : ink::kWarmQuiet,
             Ellipsize(kSub, notice, tw - Px(16.0f)));
  }

  // --- The characters ---
  y = card.Max.y + Px(30.0f);
  {
    const float cy = y + LineHeight(kCaps) * 0.5f;
    LabelMid(Type{Font::kMonoBold, 13, 0.16f}, left + Px(6.0f), cy, ink::kWarmNote, Upper(t_.chars_heading));
    LabelMid(kSub, right - Px(6.0f) - MeasureText(kSub, t_.chars_list_note).x, cy, ink::kWarmQuiet, t_.chars_list_note);
    y += LineHeight(kCaps) + Px(14.0f);
  }
  const ImRect area(ImVec2(left, y), ImVec2(right + Px(16.0f), bottom));
  ImGuiID chosen_id = 0;
  if (count == 0) {
    constexpr Type kEmptyTitle{Font::kUiBold, 20};
    const char* title = characters_ ? t_.chars_empty_title : "\xE2\x80\xA6";
    const float cy = area.GetCenter().y - Px(20.0f);
    LabelMid(kEmptyTitle, (left + right) * 0.5f - MeasureText(kEmptyTitle, title).x * 0.5f, cy, ink::kWarm, title);
    if (characters_) {
      LabelMid(kSub, (left + right) * 0.5f - MeasureText(kSub, t_.chars_empty_text).x * 0.5f, cy + Px(32.0f), ink::kWarmOff,
               t_.chars_empty_text);
    }
  } else {
    BeginScroll("##chars_board_list", area);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float row_left = origin.x + Px(2.0f);
    const float row_right = origin.x + (right - left) - Px(2.0f);
    float ry = origin.y + Px(2.0f);
    for (size_t i = 0; i < count; ++i) {
      characters::Character& c = characters_->characters[i];
      const ImRect r(ImVec2(row_left, ry), ImVec2(row_right, ry + Px(64.0f)));
      ImGui::PushID(int(i));
      const ItemState state = Item("##character", r, !busy);
      const ImGuiID id = ImGui::GetItemID();
      if (!busy) nav.push_back({id, id});
      if ((g.NavId == id && g.NavCursorVisible) || (state.hovered && mouse_moved) || state.pressed) characters_selected_ = c.folder;
      const bool on = characters_selected_ == c.folder;
      if (on) chosen_id = id;
      if (on && g.NavCursorVisible && g.NavId == id) {
        DrawShadow(r, 14.0f, 8.0f, 24.0f, Fade(col::kAccent, 0.12f));
        FillRect(r, Fade(col::kAccent, 0.12f), 14.0f);
        StrokeRect(r, col::kAccent, 14.0f, 2.0f);
      } else {
        FillRect(r, Hex(0xFFFFFF, on ? 16 : state.hovered ? 12 : 8), 14.0f);
      }
      if (state.focused) characters_focus_kind_ = 1;
      // A switches it; a click on the row too.
      const float tgx = r.Max.x - Px(20.0f) - Px(52.0f);
      DrawToggle(ImVec2(tgx, r.GetCenter().y - Px(15.0f)), c.on, !busy, false, state.hovered);
      if (state.pressed && !busy) {
        c.on = !c.on;
        characters_confirm_.clear();
        changed = true;
      }
      const bool failed = c.on && (!c.error.empty() || c.costume.empty());
      std::string sub = c.male ? t_.chars_male : t_.chars_female;
      if (!c.on) {
        sub += std::string(" \xC2\xB7 ") + t_.chars_off_value;
      } else if (!c.error.empty()) {
        sub += " \xC2\xB7 " + c.error;
      } else if (c.costume.empty()) {
        sub += std::string(" \xC2\xB7 ") + t_.chars_no_costume_value;
      } else {
        sub += " \xC2\xB7 " + characters::CostumeDisplayName(c.costume);
      }
      DrawIcon(Icon::kStar, ImVec2(r.Min.x + Px(18.0f), r.GetCenter().y - Px(11.0f)), 22.0f,
               c.on ? col::kAccent : ink::kWarmOff, 1.8f);
      const float tx = r.Min.x + Px(56.0f);
      const float tw = tgx - Px(16.0f) - tx;
      const Type name_type{on ? Font::kUiBold : Font::kUiSemiBold, 18};
      LabelMid(name_type, tx, r.GetCenter().y - Px(11.0f), c.on ? (on ? col::kText : kRowText) : ink::kWarmQuiet,
               Ellipsize(name_type, c.name, tw));
      LabelMid(kSub, tx, r.GetCenter().y + Px(13.0f), failed ? ink::kRed : ink::kWarmQuiet, Ellipsize(kSub, sub, tw));
      ImGui::PopID();
      ry = r.Max.y + Px(6.0f);
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(row_right - origin.x, ry - origin.y + Px(40.0f)));
    FadeScrollEnd(window, area);
    EndScroll();
  }
  ColumnNav(nav);
  if (chosen_id && GImGui->NavCursorVisible) page_focus_ = chosen_id;

  // --- The panel: the chosen character ---
  DrawPanel(panel, 24.0f);
  const ImRect inner(ImVec2(panel.Min.x + Px(36.0f), panel.Min.y + Px(36.0f)),
                     ImVec2(panel.Max.x - Px(36.0f), panel.Max.y - Px(30.0f)));
  float py = inner.Min.y;
  if (chosen == SIZE_MAX) {
    py = PanelHeading(inner, py, t_.chars_heading, t_.chars_empty_title, t_.chars_text);
  } else {
    characters::Character& c = characters_->characters[chosen];
    py = PanelHeading(inner, py, t_.chars_heading, c.name, c.author.empty() ? std::string() : "by " + c.author);
    py += PanelFact(inner, py, t_.chars_gender, c.male ? t_.chars_male : t_.chars_female);
    std::string costume = !c.on              ? std::string(t_.chars_off_value)
                          : !c.error.empty() ? std::string("\xE2\x80\x94")
                          : c.costume.empty() ? std::string(t_.chars_no_costume_value)
                                              : characters::CostumeDisplayName(c.costume);
    py += PanelFact(inner, py, t_.chars_costume, costume);
    py += Px(18.0f);
    if (c.on && !c.error.empty()) {
      py += PanelNote(inner, py, Icon::kAlert, ink::kRed, Fade(ink::kRed, 0.1f), kRowText, c.error) + Px(12.0f);
    } else if (c.on && !c.costume.empty()) {
      py += PanelNote(inner, py, Icon::kInfo, col::kAccent, Fade(col::kAccent, 0.1f), kRowText, t_.chars_shop_note) + Px(12.0f);
    }
    // The other gender (Y) and Remove (X, twice): their pills at the panel's foot.
    const bool confirming = characters_confirm_ == c.folder;
    PillSpec gender = SoftPill(PadButton::kY);
    gender.height = 48.0f;
    gender.font = 17.0f;
    PillSpec remove = SoftPill(PadButton::kX);
    remove.look = confirming ? PillLook::kDangerSolid : PillLook::kDanger;
    remove.height = 48.0f;
    remove.font = 17.0f;
    const std::string other = Fmt(t_.chars_switch_gender, c.male ? t_.chars_female : t_.chars_male);
    const float foot_y = inner.Max.y - Px(48.0f);
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
    const bool by_gender = PillButton("##gender", ImVec2(inner.Min.x, foot_y), gender, other, !busy).pressed;
    const bool by_remove = PillButton("##remove", ImVec2(inner.Min.x + PillWidth(gender, other) + Px(12.0f), foot_y), remove,
                                      confirming ? t_.chars_remove_confirm : t_.chars_remove, !busy).pressed;
    ImGui::PopItemFlag();
    const bool keys = characters_focus_kind_ == 1 && !busy && !popup;
    if (by_remove || (keys && ButtonPressed(PadButton::kX))) {
      if (confirming) removed = chosen;
      else characters_confirm_ = c.folder;
    } else if (by_gender || (keys && ButtonPressed(PadButton::kY))) {
      c.male = !c.male;
      c.costume.clear();
      changed = true;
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
}

}  // namespace launcher
