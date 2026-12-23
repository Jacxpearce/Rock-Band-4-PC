// GXNova's shell (Gustavo's redesign of 2026-12-11): the background, the bar of sections at the top, the hints at the
// bottom, the question before quitting and "Starting the game…". On the 1920 x 1080 board (ui/board.h); the screens not
// redrawn yet keep shell.cpp's.

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "app.h"
#include "game.h"
#include "launcher_log.h"
#include "launcher_version.h"
#include "online_run.h"
#include "pages.h"
#include "ui/backdrop.h"
#include "ui/board.h"

namespace launcher {

using namespace ui;

namespace {

// A hint's key, the mouse's only: a click on it (`width` pixels, its label too) is its button's press.
bool HintItem(const char* id, PadButton key, float x, float center_y, float width) {
  ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
  ItemState state = Item(id, ImRect(ImVec2(x - Px(6.0f), center_y - Px(22.0f)),
                                    ImVec2(x + width + Px(6.0f), center_y + Px(22.0f))));
  ImGui::PopItemFlag();
  DrawKey(key, x, center_y, KeyStyle::kHint);
  return state.pressed;
}

}  // namespace

void App::Background(ImVec2 size, float dim) {
  const ImRect window = BoardWindow(size);
  FillRect(window, col::kBackground);
  if (!DrawBackdrop(window)) {
    // A game without a picture: its art, cropped around its focus (game.h) where the window's shape cuts it.
    DrawArt(Art::kBackground, window, ImVec2(game::kArtFocusX, game::kArtFocusY));
  }
  // Darker at the left, where the text is, and at the top and the bottom.
  const float w = window.GetWidth();
  const float h = window.GetHeight();
  auto across = [&](float from, float to, float alpha_from, float alpha_to) {
    FillGradient(ImRect(ImVec2(window.Min.x + w * from, window.Min.y), ImVec2(window.Min.x + w * to, window.Max.y)),
                 Fade(col::kBackground, alpha_from), Fade(col::kBackground, alpha_to), false);
  };
  across(0.0f, 0.34f, 0.92f, 0.7f);
  across(0.34f, 0.58f, 0.7f, 0.15f);
  across(0.58f, 0.7f, 0.15f, 0.0f);
  auto down = [&](float from, float to, float alpha_from, float alpha_to) {
    FillGradient(ImRect(ImVec2(window.Min.x, window.Min.y + h * from), ImVec2(window.Max.x, window.Min.y + h * to)),
                 Fade(col::kBackground, alpha_from), Fade(col::kBackground, alpha_to), true);
  };
  down(0.0f, 0.18f, 0.7f, 0.0f);
  down(0.58f, 1.0f, 0.0f, 0.94f);
  if (dim > 0.0f) {
    FillRect(window, Fade(col::kDim, dim));
  }
}

void App::PageBackground(const ImRect& window) {
  FillRect(window, col::kBackground);
  if (!DrawBlurredBackdrop(window)) {
    DrawArt(Art::kBackground, window, ImVec2(game::kArtFocusX, game::kArtFocusY), 0.0f, 0, 0.04f);
  }
}

void App::OnlineBoard(const ImRect& window) {
  // Hosting, inviting and joining: a row each. Hosting and joining run online\'s scripts without a window, and what they
  // say is shown under the rows; inviting asks for a name, in a window.
  static OnlineRun run;
  const bool running = run.Running();
  constexpr Type kTitle{Font::kTitle, 44, -0.02f};
  constexpr Type kIntro{Font::kUiRegular, 20};
  constexpr Type kName{Font::kUiBold, 22};
  constexpr Type kText{Font::kUiRegular, 17};
  struct Action {
    const char* label;
    const wchar_t* script;
    bool window = false;
  };
  struct Row {
    Icon icon;
    const char* name;
    const char* text;
    std::vector<Action> actions;
  };
  const Row rows[] = {
      {Icon::kUpload, "Join a friend", "Through Steam: they host, you join. Over a VPN: open the invitation they sent you.",
       {{"Through Steam", L"join-steam.cmd"}, {"Open an invitation", L"join-friend.cmd"}}},
      {Icon::kGlobe, "Host a game", "Starts the server on this PC, then the game. Needs Node.js 24.",
       {{"Through Steam", L"host-online-steam.cmd"}, {"Over a VPN", L"host-online.cmd"}}},
      {Icon::kPlus, "Invite a friend", "Not needed through Steam. For a VPN: a file for one friend. Send it to no one else.",
       {{"For a VPN", L"invite-friend.cmd", true}, {"For Steam", L"invite-friend-steam.cmd", true}}},
  };
  const std::filesystem::path scripts = exe_dir_ / L"online";
  std::error_code ec;
  const bool enabled = !game_running_ && std::filesystem::exists(scripts / L"join-friend.cmd", ec);
  const float left = window.Min.x + Px(72.0f);
  const float right = window.Max.x - Px(72.0f);
  float y = window.Min.y + Px(150.0f);
  DrawLabel(kTitle, ImVec2(left, y), col::kText, t_.nav_online, Px(44.0f * 1.1f));
  y += Px(44.0f * 1.1f + 8.0f);
  y += DrawParagraph(kIntro, ImVec2(left, y), right - left, 1.4f, ink::kWarmQuiet,
                     "Play with friends. Through Steam there is nothing to send: one of you hosts, and your Steam friends "
                     "join. Everyone needs the same version of Rock Band 4 PC.");
  y += Px(24.0f);
  std::vector<std::array<ImGuiID, 2>> nav;
  for (const Row& row : rows) {
    const ImRect card(ImVec2(left, y), ImVec2(right, y + Px(114.0f)));
    const float cy = card.GetCenter().y;
    FillRect(card, Hex(0xFFFFFF, 9), 18.0f);
    StrokeRect(card, Hex(0xFFFFFF, 22), 18.0f);
    const ImRect tile(ImVec2(card.Min.x + Px(24.0f), cy - Px(26.0f)), ImVec2(card.Min.x + Px(76.0f), cy + Px(26.0f)));
    FillRect(tile, Fade(col::kAccent, 0.16f), 12.0f);
    DrawIcon(row.icon, ImVec2(tile.GetCenter().x - Px(13.0f), tile.GetCenter().y - Px(13.0f)), 26.0f, col::kAccent, 1.9f);
    PillSpec spec = SoftPill(PadButton::kA);
    spec.has_key = false;
    spec.height = 48.0f;
    spec.font = 18.0f;
    spec.pad = 22.0f;
    float x = card.Max.x - Px(10.0f);
    for (const Action& action : row.actions) x -= Px(12.0f) + PillWidth(spec, action.label);
    const float text_right = x - Px(24.0f);
    std::array<ImGuiID, 2> ids{};
    ImGui::PushID(row.name);  // two rows have a "Through Steam"
    for (const Action& action : row.actions) {
      const bool pressed =
          PillButton(action.label, ImVec2(x, cy - Px(24.0f)), spec, action.label, enabled && (action.window || !running)).pressed;
      const ImGuiID id = ImGui::GetItemID();
      if (!ids[0]) ids[0] = id;
      ids[1] = id;
      if (!page_focus_) page_focus_ = id;
      x += Px(12.0f) + PillWidth(spec, action.label);
      if (pressed) {
        Log("online: %ls", action.script);
        if (action.window) {
          OpenFolder(scripts / action.script);  // the shell's "open": a script runs
        } else {
          run.Start(exe_dir_, action.script);
        }
      }
    }
    ImGui::PopID();
    nav.push_back(ids);
    const float tx = tile.Max.x + Px(20.0f);
    LabelMid(kName, tx, cy - Px(15.0f), col::kText, row.name);
    LabelMid(kText, tx, cy + Px(16.0f), ink::kWarmQuiet, Ellipsize(kText, row.text, text_right - tx));
    y = card.Max.y + Px(16.0f);
  }
  // What the scripts say, the newest lines that fit, and Stop while one runs.
  const std::vector<std::string>& lines = run.Lines();
  if (running || !lines.empty()) {
    constexpr float kLine = 26.0f;
    const ImRect card(ImVec2(left, y), ImVec2(right, window.Max.y - Px(180.0f)));
    FillRect(card, Hex(0xFFFFFF, 9), 18.0f);
    StrokeRect(card, Hex(0xFFFFFF, 22), 18.0f);
    float text_right = card.Max.x - Px(24.0f);
    if (running) {
      PillSpec spec = SoftPill(PadButton::kA);
      spec.has_key = false;
      spec.height = 48.0f;
      spec.font = 18.0f;
      spec.pad = 22.0f;
      const char* label = run.Stopping() ? "Stopping" : "Stop";
      const float x = card.Max.x - Px(22.0f) - PillWidth(spec, label);
      const bool pressed = PillButton("online_stop", ImVec2(x, card.Min.y + Px(20.0f)), spec, label, !run.Stopping()).pressed;
      const ImGuiID id = ImGui::GetItemID();
      nav.push_back({id, id});
      text_right = x - Px(24.0f);
      if (pressed) {
        Log("online: stop");
        run.Stop();
      }
    }
    const size_t fit = size_t(std::max(1.0f, (card.GetHeight() - Px(32.0f)) / Px(kLine)));
    float line_y = card.Min.y + Px(16.0f + kLine * 0.5f);
    for (size_t i = lines.size() > fit ? lines.size() - fit : 0; i < lines.size(); ++i) {
      LabelMid(kText, card.Min.x + Px(24.0f), line_y, i + 1 == lines.size() ? col::kText : ink::kWarmQuiet,
               Ellipsize(kText, lines[i], text_right - card.Min.x - Px(24.0f)));
      line_y += Px(kLine);
    }
    y = card.Max.y + Px(8.0f);
  }
  ColumnNav(nav);
  DrawParagraph(kText, ImVec2(left, y + Px(8.0f)), right - left, 1.4f, ink::kWarmQuiet,
                enabled || game_running_
                    ? "Online play uses a copy of your saves, so your normal ones do not change. Never open the server to the "
                      "internet: use Steam or a VPN."
                    : "The online folder is missing next to the launcher. Unzip the whole release again.");
}

void App::PageBar(const ImRect& window, float margin, float bottom, bool version) {
  const std::vector<Hint> hints = PageHints();
  const BarPress press = BottomBar(window, hints, margin, bottom, version);
  if (press.pressed) {
    hint_next_ = true;
    hint_key_ = press.key;
  }
}

float App::SupportButton(float right, float cy) {
  constexpr Type kText{Font::kUiSemiBold, 17};
  const float w = Px(18.0f + 20.0f + 10.0f) + MeasureText(kText, t_.support).x + Px(18.0f);
  const ImRect r(ImVec2(right - w, cy - Px(24.0f)), ImVec2(right, cy + Px(24.0f)));
  ItemState state = Item("##support", r);
  header_items_.push_back(ImGui::GetItemID());
  if (!header_focus_) header_focus_ = header_items_.back();
  FillRect(r, col::kGlass, kPill);
  if (state.hovered) FillRect(r, Hex(0xFFFFFF, 20), kPill);
  StrokeRect(r, Hex(0xFFFFFF, state.hovered ? 64 : 20), kPill);
  DrawIcon(Icon::kHeartOpen, ImVec2(r.Min.x + Px(18.0f), cy - Px(10.0f)), 20.0f, ink::kRed, 2.0f);
  LabelMid(kText, r.Min.x + Px(48.0f), cy, ink::kWhite, t_.support);
  if (state.focused) FocusHalo(r, kPill, 3.0f, 3.0f);
  if (state.pressed) Donate();
  return r.Min.x;
}

void App::TopBar(const ImRect& window) {
  const float cy = window.Min.y + Px(76.0f);

  // The sections, between LB and RB, in one pill.
  struct Section {
    const char* label;
    Page page;
  };
  std::vector<Section> sections = {{t_.nav_home, Page::kPlay}};
  if (game::kHasDlcPage) sections.push_back({t_.nav_dlc, Page::kDlc});
#ifdef GAME_PS4_TITLE_ID
  // A PlayStation 4 game: no Customize (no mods' rows): its custom characters, and its trophies.
  sections.push_back({t_.nav_mods, Page::kCharacters});
  sections.push_back({t_.nav_achievements, Page::kAchievements});
  sections.push_back({t_.nav_online, Page::kOnlineTab});
#else
  sections.push_back({t_.nav_customize, Page::kModsImport});
#endif
  sections.push_back({t_.nav_controls, Page::kControls});
  sections.push_back({t_.nav_settings, Page::kDisplay});
  // Achievements are Home's, unless they have a section of their own (a PlayStation 4 game's Trophies).
  const bool trophies = std::any_of(sections.begin(), sections.end(), [](const Section& s) { return s.page == Page::kAchievements; });
  auto is_active = [&](Page page) { return page_ == Page::kAchievements && !trophies ? page == Page::kPlay : OnTab(page); };
  constexpr Type kActive{Font::kUiBold, 18};
  constexpr Type kOther{Font::kUiSemiBold, 18};
  const float lb = KeyWidth(PadButton::kLB, KeyStyle::kBumper);
  const float rb = KeyWidth(PadButton::kRB, KeyStyle::kBumper);
  std::vector<float> widths;
  float width = Px(13.0f) + lb + Px(8.0f) + Px(4.0f) + Px(8.0f) + rb + Px(13.0f);
  for (const Section& section : sections) {
    const bool active = is_active(section.page);
    widths.push_back(MeasureText(active ? kActive : kOther, section.label).x + Px(active ? 48.0f : 44.0f));
    width += Px(4.0f) + widths.back();
  }
  const float left = window.Min.x + Px(72.0f);
  ImRect nav(ImVec2(left, cy - Px(31.0f)), ImVec2(left + width, cy + Px(31.0f)));
  FillRect(nav, col::kGlass, kPill);
  StrokeRect(nav, Hex(0xFFFFFF, 20), kPill);
  float x = nav.Min.x + Px(13.0f);
  DrawKey(PadButton::kLB, x, cy, KeyStyle::kBumper);
  x += lb + Px(8.0f);
  // The sections' places, then the white pill under the current one: it glides from the one before (180 ms, eased
  // out), the labels it passes over turning dark as it covers them.
  std::vector<ImRect> tabs;
  int current = -1;
  for (size_t i = 0; i < sections.size(); ++i) {
    x += Px(4.0f);
    tabs.emplace_back(ImVec2(x, cy - Px(24.0f)), ImVec2(x + widths[i], cy + Px(24.0f)));
    if (is_active(sections[i].page)) current = int(i);
    x = tabs.back().Max.x;
  }
  float pill_left = 0.0f, pill_right = 0.0f;
  if (current < 0) {
    top_pill_start_ = -1.0;  // none (the profile's pages): the next one shows at once
    top_pill_moving_ = false;
  } else {
    constexpr double kGlide = 0.18;
    const double now = ImGui::GetTime();
    auto at = [&](double when) {
      const float t = MotionEnabled() ? float(std::clamp((when - top_pill_start_) / kGlide, 0.0, 1.0)) : 1.0f;
      const float e = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
      return std::pair{top_pill_from_[0] + (top_pill_to_[0] - top_pill_from_[0]) * e,
                       top_pill_from_[1] + (top_pill_to_[1] - top_pill_from_[1]) * e};
    };
    const float to_left = tabs[size_t(current)].Min.x - nav.Min.x;
    const float to_right = tabs[size_t(current)].Max.x - nav.Min.x;
    if (top_pill_start_ < 0.0) {
      top_pill_from_[0] = top_pill_to_[0] = to_left;
      top_pill_from_[1] = top_pill_to_[1] = to_right;
      top_pill_start_ = now - kGlide;
    } else if (to_left != top_pill_to_[0] || to_right != top_pill_to_[1]) {
      const auto [l, r] = at(now);  // from where it is now, mid-glide or not
      top_pill_from_[0] = l, top_pill_from_[1] = r;
      top_pill_to_[0] = to_left, top_pill_to_[1] = to_right;
      top_pill_start_ = now;
    }
    const auto [l, r] = at(now);
    top_pill_moving_ = MotionEnabled() && now - top_pill_start_ < kGlide;
    pill_left = nav.Min.x + l;
    pill_right = nav.Min.x + r;
    FillRect(ImRect(ImVec2(pill_left, cy - Px(24.0f)), ImVec2(pill_right, cy + Px(24.0f))), ink::kWhite, kPill);
  }
  for (size_t i = 0; i < sections.size(); ++i) {
    const Section& section = sections[i];
    const bool active = int(i) == current;
    const ImRect tab = tabs[i];
    ItemState state;
    // Home always (from Achievements and the profile's pages); the other sections are not redrawn yet: they open with
    // --launcher_old_pages only.
    if (IsBoardPage(section.page) || old_pages_) {
      ImGui::PushID(int(i));
      state = Item("##section", tab);
      header_items_.push_back(ImGui::GetItemID());
      if (active) header_focus_ = header_items_.back();
      ImGui::PopID();
      // Settings opens on its section shown last (General first).
      if (state.pressed) Navigate(section.page == Page::kDisplay ? settings_last_ : section.page, PressedByNav());
    }
    if (!active && state.hovered) FillRect(tab, Hex(0xFFFFFF, 20), kPill);
    // How much of the label the pill covers: its color from the tab's to the dark one on white.
    const float covered = std::clamp((std::min(pill_right, tab.Max.x) - std::max(pill_left, tab.Min.x)) / tab.GetWidth(),
                                     0.0f, 1.0f);
    const ImU32 idle = state.hovered ? ink::kWhite : ink::kTab;
    LabelMid(active ? kActive : kOther, tab.Min.x + Px(active ? 24.0f : 22.0f), cy,
             covered > 0.0f ? ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(idle),
                                                                    ImGui::ColorConvertU32ToFloat4(ink::kOnWhite), covered))
                            : idle,
             section.label);
    if (state.focused) FocusHalo(tab, kPill, 3.0f, 3.0f);
  }
  DrawKey(PadButton::kRB, x + Px(12.0f), cy, KeyStyle::kBumper);

  // Right: the profile's avatar, Support and the connected controller, 14 apart.
  ImDrawList* draw = ImGui::GetWindowDrawList();
  x = window.Max.x - Px(72.0f);
  constexpr float kAvatar = 56.0f;
  if (const profiles::Profile* profile = installing_ ? nullptr : store_.Current()) {
    ImRect avatar(ImVec2(x - Px(kAvatar), cy - Px(kAvatar * 0.5f)), ImVec2(x, cy + Px(kAvatar * 0.5f)));
    ItemState state = Item("##avatar", avatar);
    header_items_.push_back(ImGui::GetItemID());
    if (state.pressed) {
      profiles_selected_ = profile->id;
      Navigate(Page::kProfiles, PressedByNav());
    }
    // On the profile's pages it is what is open: a light ring around it.
    const bool open = TabOf(page_) == Page::kCount;
    if (open) header_focus_ = header_items_.back();
    if (state.hovered && !open) draw->AddCircleFilled(avatar.GetCenter(), Px(kAvatar * 0.5f + 4.0f), Hex(0xFFFFFF, 31), 64);
    if (open && !state.focused) DrawHalo(avatar, kPill, 3.0f, 3.0f);
    DrawAvatar(avatar.Min, kAvatar, profile->avatar, AvatarTexture(*profile), profile->color);
    if (state.focused) FocusHalo(avatar, kPill, 3.0f, 3.0f);
    x = avatar.Min.x - Px(14.0f);
  }
  constexpr Type kText{Font::kUiSemiBold, 17};
#ifndef GAME_PS4_TITLE_ID  // PS4: no Support button
  x = SupportButton(x, cy) - Px(14.0f);
#endif
  {
    const Device device = ConnectedDevice();
    const char* names[] = {t_.device_keyboard, t_.device_guitar, t_.device_drums, t_.device_gamepad};
    const char* name = names[device.kind];
    const float w = Px(18.0f + 10.0f + 10.0f) + MeasureText(kText, name).x + Px(18.0f);
    ImRect r(ImVec2(x - w, cy - Px(24.0f)), ImVec2(x, cy + Px(24.0f)));
    ItemState state;
    state = Item("##device", r);
    if (state.pressed) Navigate(Page::kControls, PressedByNav());
    FillRect(r, col::kGlass, kPill);
    StrokeRect(r, Hex(0xFFFFFF, state.hovered ? 64 : 20), kPill);
    draw->AddCircleFilled(ImVec2(r.Min.x + Px(23.0f), cy), Px(5.0f), device.connected ? ink::kGreen : ink::kFaint, 24);
    LabelMid(kText, r.Min.x + Px(38.0f), cy, col::kText, name);
    if (state.focused) FocusHalo(r, kPill, 3.0f, 3.0f);
  }
}

App::BarPress App::BottomBar(const ImRect& window, std::span<const Hint> hints, float margin, float bottom,
                             bool version) {
  BarPress press;
  const float cy = window.Max.y - Px(bottom) - Px(18.0f);
  if (version) {
    constexpr Type kVersionType{Font::kMono, 15, 0.08f};
    LabelMid(kVersionType, window.Min.x + Px(margin), cy, ink::kFaint, "GXNOVA v" RECOMP_LAUNCHER_VERSION_STR);
  }
  constexpr Type kText{Font::kUiSemiBold, 18};
  const float gap = Px(10.0f);
  const float lb = KeyWidth(PadButton::kLB, KeyStyle::kHint);
  const float rb = KeyWidth(PadButton::kRB, KeyStyle::kHint);
  auto key_width = [&](HintKey key) {
    return key == HintKey::kBumpers  ? lb + gap + rb
           : key == HintKey::kArrows ? ArrowsWidth()
           : key == HintKey::kUpDown ? Px(32.0f)
                                     : KeyWidth(PadButton(int(key)), KeyStyle::kHint);
  };
  float width = 0.0f;
  for (size_t i = 0; i < hints.size(); ++i) {
    width += key_width(hints[i].key) + gap + MeasureText(kText, hints[i].label).x;
    if (i + 1 < hints.size()) width += Px(32.0f);
  }
  float x = window.Max.x - Px(margin) - width;
  for (size_t i = 0; i < hints.size(); ++i) {
    const Hint& hint = hints[i];
    const float label = MeasureText(kText, hint.label).x;
    ImGui::PushID(int(i));
    if (hint.key == HintKey::kBumpers) {
      if (HintItem("##lb", PadButton::kLB, x, cy, lb - Px(8.0f))) press = {true, HintKey::kLB};
      if (HintItem("##rb", PadButton::kRB, x + lb + gap, cy, rb + gap + label)) press = {true, HintKey::kRB};
    } else if (hint.key == HintKey::kArrows) {
      DrawArrows(x, cy);
    } else if (hint.key == HintKey::kUpDown) {
      DrawUpDown(x, cy);
    } else if (HintItem("##hint", PadButton(int(hint.key)), x, cy, key_width(hint.key) + gap + label)) {
      press = {true, hint.key};
    }
    ImGui::PopID();
    x += key_width(hint.key) + gap;
    LabelMid(kText, x, cy, ink::kSoft, hint.label);
    x += label + Px(32.0f);
  }
  return press;
}

void App::ConfirmWindow(ImVec2 size) {
  if (!confirm_.open) {
    return;
  }
  constexpr const char* kPopup = "##confirm";
  // The press that asked (B, Escape, A on a button) is still down this frame: the dialog's own keys from the next.
  const bool first = !confirm_.opened;
  if (first) {
    ImGui::OpenPopup(kPopup);
  }
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->Pos);
  ImGui::SetNextWindowSize(size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 0));
  if (ImGui::BeginPopupModal(kPopup, nullptr,
                             ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoBackground)) {
    Board board(size);
    const ImRect window = BoardWindow(size);
    FillRect(window, col::kVeil);
    constexpr Type kTitle{Font::kTitle, 36, -0.02f};
    constexpr Type kText{Font::kUiRegular, 20};
    const float padding = Px(53.0f);
    const float inner = Px(800.0f) - padding * 2.0f;
    const float title_height = DrawParagraph(kTitle, ImVec2(0, 0), inner, 1.2f, 0, confirm_.title, false);
    const float text_height =
        confirm_.text.empty() ? 0.0f : DrawParagraph(kText, ImVec2(0, 0), inner, 1.5f, 0, confirm_.text, false);
    const float buttons_height = confirm_.buttons > 0 ? Px(36.0f + 68.0f + 45.0f) : Px(49.0f);
    const float height = Px(49.0f + 72.0f + 26.0f) + title_height + (text_height > 0.0f ? Px(14.0f) + text_height : 0.0f) +
                         buttons_height;
    const ImVec2 middle = window.GetCenter();
    ImRect card(Snap(ImVec2(middle.x - Px(400.0f), middle.y - height * 0.5f)),
                Snap(ImVec2(middle.x + Px(400.0f), middle.y + height * 0.5f)));
    DrawShadow(card, 28.0f, 40.0f, 120.0f, Hex(0x000000, 179));
    // Not the design's #0B0B0C: over the picture that gives #0D0B0C, which something outside the launcher turns black on
    // some PCs (palette.h, kGhostFill).
    FillRect(card, Hex(0x0F0C0D, 247), 28.0f);
    StrokeRect(card, Hex(0xFFFFFF, 31), 28.0f);
    float y = card.Min.y + Px(49.0f);
    const ImVec2 disc(middle.x, y + Px(36.0f));
    ImGui::GetWindowDrawList()->AddCircleFilled(disc, Px(36.0f), Fade(col::kAccent, 0.16f), 64);
    if (confirm_.busy) {
      const float start = float(ImGui::GetTime()) * 5.0f;
      ImGui::GetWindowDrawList()->PathArcTo(disc, Px(17.0f), start, start + 4.7f, 32);
      ImGui::GetWindowDrawList()->PathStroke(col::kAccent, ImDrawFlags_None, Px(3.0f));
    } else {
      DrawIcon(confirm_.icon, ImVec2(disc.x - Px(17.0f), disc.y - Px(17.0f)), 34.0f, col::kAccent, 2.0f);
    }
    y += Px(72.0f + 26.0f);
    y += DrawParagraph(kTitle, ImVec2(card.Min.x + padding, y), inner, 1.2f, col::kText, confirm_.title, true, 0.5f);
    if (text_height > 0.0f) {
      y += Px(14.0f);
      y += DrawParagraph(kText, ImVec2(card.Min.x + padding, y), inner, 1.5f, Hex(0xCFC4BE), confirm_.text, true, 0.5f);
    }
    y += Px(36.0f);
    // No buttons: a step that runs; its owner changes or closes the dialog. The veil and the keys do nothing meanwhile.
    if (confirm_.buttons <= 0) {
      confirm_.opened = true;
      ImGui::EndPopup();
      ImGui::PopStyleColor();
      ImGui::PopStyleVar(3);
      return;
    }
    const bool with_cancel = confirm_.buttons >= 2;
    PillSpec cancel_spec;
    cancel_spec.has_key = true;
    cancel_spec.key = PadButton::kB;
    PillSpec accept_spec;
    accept_spec.look = PillLook::kPrimary;
    accept_spec.glow = true;
    accept_spec.pad = 32.0f;
    accept_spec.font = 22.0f;
    accept_spec.has_key = true;
    accept_spec.key = PadButton::kA;
    // The main one has the ring while nothing shows the focus (Enter presses it).
    accept_spec.halo = !GImGui->NavCursorVisible;
    const std::string cancel_label = confirm_.cancel_label.empty() ? std::string(t_.cancel) : confirm_.cancel_label;
    const float cancel_width = with_cancel ? PillWidth(cancel_spec, cancel_label) + Px(18.0f) : 0.0f;
    const float accept_width = PillWidth(accept_spec, confirm_.action);
    const float x = middle.x - (cancel_width + accept_width) * 0.5f;
    bool cancel = with_cancel && PillButton("##confirm_cancel", ImVec2(x, y), cancel_spec, cancel_label).pressed;
    if (first && with_cancel) {
      ImGui::SetKeyboardFocusHere();
    }
    bool accept = PillButton("##confirm_action", ImVec2(x + cancel_width, y), accept_spec, confirm_.action).pressed;
    if (first && !with_cancel) {
      ImGui::SetItemDefaultFocus();
    }
    std::vector<Hint> hints = {{HintKey::kA, confirm_.action.c_str()}};
    if (with_cancel) hints.push_back({HintKey::kB, cancel_label.c_str()});
    const BarPress press = BottomBar(window, hints, 72.0f, 30.0f, false);
    if (press.pressed && press.key == HintKey::kA) accept = true;
    if (press.pressed && press.key == HintKey::kB && with_cancel) cancel = true;
    // B, Escape, or a click on the veil outside the card (not on the hints): Cancel, where there is one.
    if (with_cancel &&
        (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) ||
         (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !card.Contains(ImGui::GetIO().MousePos) &&
          ImGui::GetIO().MousePos.y < window.Max.y - Px(80.0f)))) {
      cancel = true;
    }
    if (first) accept = cancel = false;
    confirm_.opened = true;
    if (accept || cancel) {
      std::function<void()> action = accept ? std::move(confirm_.accept) : std::move(confirm_.decline);
      confirm_ = ConfirmDialog{};
      ImGui::CloseCurrentPopup();
      if (action) action();
    }
    ImGui::EndPopup();
  }
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(3);
}

void App::StartingOverlay(ImVec2 size) {
  // A window over the page. The launcher has let the controllers go (the game is opening them): the mouse and Escape
  // reach it, and cancel the start (main.cpp).
  Board board(size);
  const ImRect window = BoardWindow(size);
  ImGui::SetNextWindowPos(window.Min);
  ImGui::SetNextWindowSize(size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::Begin("##starting", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing);
  ImGui::PopStyleVar(2);
  ImDrawList* draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(window.Min, window.Max, Fade(col::kBackground, 0.85f));
  // The keyboard's key for Cancel, whatever the player used: the controllers are the game's already.
  SetGlyphStyle(GlyphStyle::kKeyboard);
  constexpr Type kText{Font::kTitle, 40, -0.02f};
  const float text_height = LineHeight(kText);
  const ImVec2 middle = window.GetCenter();
  float y = middle.y - (Px(96.0f + 30.0f) + text_height + Px(30.0f + 68.0f)) * 0.5f;
  // A turning ring.
  constexpr float kPi = 3.14159265f;
  const float radius = Px(48.0f - 3.5f);
  const ImVec2 center(middle.x, y + Px(48.0f));
  draw->AddCircle(center, radius, Hex(0xFFFFFF, 36), 96, Px(7.0f));
  const float start = float(std::fmod(ImGui::GetTime() / 0.9, 1.0)) * kPi * 2.0f - kPi * 0.75f;
  draw->PathArcTo(center, radius, start, start + kPi * 0.5f, 32);
  draw->PathStroke(col::kAccent, ImDrawFlags_None, Px(7.0f));
  y += Px(96.0f + 30.0f);
  DrawLabel(kText, ImVec2(middle.x - MeasureText(kText, t_.starting_game).x * 0.5f, y), col::kText, t_.starting_game);
  y += text_height + Px(30.0f);
  PillSpec cancel;
  cancel.has_key = true;
  cancel.key = PadButton::kB;
  const float width = PillWidth(cancel, t_.cancel);
  if (PillButton("##cancel_start", ImVec2(middle.x - width * 0.5f, y), cancel, t_.cancel, !cancel_start_).pressed) {
    cancel_start_ = true;
  }
  const Hint hints[] = {{HintKey::kB, t_.cancel}};
  if (BottomBar(window, hints, 72.0f, 30.0f, false).pressed) {
    cancel_start_ = true;
  }
  ui::SetGlyphStyle(glyph_style_, view_label_);
  ImGui::End();
}

}  // namespace launcher
