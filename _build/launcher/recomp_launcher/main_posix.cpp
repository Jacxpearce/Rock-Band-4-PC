// The game's launcher on Linux (the Steam Deck's SteamOS, a desktop): main.cpp's program on SDL's GPU API instead of
// Direct3D 11, with the game started as a child process (killed if the launcher is: Steam stops both). The same pages,
// settings, options file and behaviour as on Windows; see main.cpp for the whole story.
//
// What differs: the launcher cannot see the game's window on Wayland or gamescope, so it hides 3 seconds after the
// game started (on Windows, when the game's window appears), and it comes back when the game exits.

#ifndef _WIN32

#include <SDL3/SDL.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>

#include <clocale>
#include <csignal>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <unordered_map>

#include "app.h"
#include "controllers.h"
#include "game.h"
#include "launcher_log.h"
#include "launcher_version.h"
#include "posix.h"
#include "resources.h"
#include "ui/gfx.h"
#include "ui/ui.h"

namespace {

using launcher::App;
namespace posix = launcher::posix;

constexpr float kDesignWidth = 1280.0f;
constexpr float kDesignHeight = 760.0f;
constexpr float kLayoutWidth = 1200.0f;
constexpr float kMinWidth = 1000.0f;
constexpr float kMinHeight = 600.0f;
// The game's window is not visible to the launcher here: it hides this long after the game started.
constexpr uint64_t kHideAfterMs = 3000;

float ScaleFor(int width, int height) {
  float scale = std::min(float(height) / kDesignHeight, float(width) / kLayoutWidth);
  return std::clamp(std::round(scale * 40.0f) / 40.0f, 0.5f, 4.0f);
}

bool EnvironmentIs(const char* name, const char* value) { return posix::Getenv(name) == value; }

// Steam sets SteamDeck=1 on the Steam Deck and SteamGamepadUI=1 in Big Picture and the Deck's Game Mode; gamescope
// (Game Mode's compositor) shows one window at a time, full screen.
bool SteamWantsFullscreen() {
  return EnvironmentIs("SteamDeck", "1") || EnvironmentIs("SteamGamepadUI", "1") ||
         !posix::Getenv("GAMESCOPE_WAYLAND_DISPLAY").empty();
}

// The arguments the launcher received, each with its leading space, without those starting with one of `drop`.
std::wstring ArgumentsWithout(std::initializer_list<const wchar_t*> drop) {
  std::wstring all = posix::CommandLineArguments();
  std::wstring kept;
  size_t at = 0;
  while (at < all.size()) {
    while (at < all.size() && (all[at] == L' ' || all[at] == L'\t')) ++at;
    if (at >= all.size()) break;
    size_t end = at;
    bool quoted = false;
    while (end < all.size() && (quoted || (all[end] != L' ' && all[end] != L'\t'))) {
      if (all[end] == L'"') quoted = !quoted;
      ++end;
    }
    std::wstring argument = all.substr(at, end - at);
    bool dropped = false;
    for (const wchar_t* prefix : drop) {
      std::wstring bare = argument;
      bare.erase(std::remove(bare.begin(), bare.end(), L'"'), bare.end());
      dropped = dropped || bare.rfind(prefix, 0) == 0;
    }
    if (!dropped) kept += L" " + argument;
    at = end;
  }
  return kept;
}

std::string Formatted(const char* format, const char* a, const char* b = "") {
  char text[1024];
  std::snprintf(text, sizeof(text), format, a, b);
  return text;
}

void ShowError(const char* text) {
  launcher::Log("error shown: %s", text);
  launcher::SetWaiting(true);
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, launcher::game::kLauncherName, text, nullptr);
  launcher::SetWaiting(false);
}

void LogGamepads(const char* when) { launcher::Log("controllers %s: %s", when, launcher::ControllersText().c_str()); }

const char* InputKind(uint32_t type) {
  switch (type) {
    case SDL_EVENT_KEY_DOWN:
      return "a key";
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      return "a mouse button";
    case SDL_EVENT_MOUSE_WHEEL:
      return "the mouse wheel";
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      return "a controller button";
    default:
      return nullptr;
  }
}

// As main.cpp's: a stick's or trigger's noise inside the dead zone, the sensors and the touchpad change nothing.
bool ChangesSomething(const SDL_Event& event, std::unordered_map<uint64_t, bool>& outside) {
  constexpr int kDeadZone = 8000;
  auto axis = [&outside](uint64_t key, int value) {
    bool out = std::abs(value) > kDeadZone;
    bool& was = outside[key];
    bool changed = out != was;
    was = out;
    return changed;
  };
  switch (event.type) {
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
      return axis((uint64_t(event.gaxis.which) << 8) | event.gaxis.axis, event.gaxis.value);
    case SDL_EVENT_JOYSTICK_AXIS_MOTION:
      return axis((uint64_t(event.jaxis.which) << 8) | 0x80 | event.jaxis.axis, event.jaxis.value);
    case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
    case SDL_EVENT_SENSOR_UPDATE:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION:
    case SDL_EVENT_JOYSTICK_BATTERY_UPDATED:
      return false;
    default:
      return true;
  }
}

bool GamepadHeld() {
  constexpr ImGuiKey kNavigation[] = {
      ImGuiKey_GamepadDpadUp,     ImGuiKey_GamepadDpadDown,    ImGuiKey_GamepadDpadLeft,  ImGuiKey_GamepadDpadRight,
      ImGuiKey_GamepadFaceDown,   ImGuiKey_GamepadFaceRight,   ImGuiKey_GamepadFaceLeft,  ImGuiKey_GamepadFaceUp,
      ImGuiKey_GamepadL1,         ImGuiKey_GamepadR1,          ImGuiKey_GamepadStart,     ImGuiKey_GamepadBack,
      ImGuiKey_GamepadLStickUp,   ImGuiKey_GamepadLStickDown,  ImGuiKey_GamepadLStickLeft, ImGuiKey_GamepadLStickRight};
  for (ImGuiKey key : kNavigation) {
    if (ImGui::IsKeyDown(key)) return true;
  }
  return false;
}

const char* FocusText(SDL_Window* window) {
  return SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS ? "with the keyboard focus"
                                                             : "without the keyboard focus";
}

std::string SystemText() {
  std::string text = posix::Getenv("SteamDeck") == "1" ? "Steam Deck" : "Linux";
  if (const char* driver = SDL_GetCurrentVideoDriver()) text += std::string(", ") + driver;
  return text;
}

}  // namespace

int main(int argc, char** argv) {
  posix::SetCommandLine(argc, argv);
  // Case mapping of accented letters (ui::Upper): a UTF-8 character type, whatever the environment's.
  if (!std::setlocale(LC_CTYPE, "C.UTF-8") && !std::setlocale(LC_CTYPE, "en_US.UTF-8")) std::setlocale(LC_CTYPE, "");
  std::signal(SIGPIPE, SIG_IGN);

  std::filesystem::path exe_dir = posix::ExecutablePath().parent_path();
  launcher::OpenLog(exe_dir);

  SDL_SetMainReady();
  SDL_SetHint(SDL_HINT_APP_ID, "rbb-launcher");
  // X11 first (XWayland under a Wayland desktop): its window coordinates are pixels, as the pages are laid out (the
  // Windows build's per-monitor DPI awareness). SDL_VIDEO_DRIVER in the environment still decides.
  if (posix::Getenv("SDL_VIDEO_DRIVER").empty()) SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11,wayland");
  launcher::ChooseGameInputReports();
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
    launcher::Log("SDL: %s", SDL_GetError());
    ShowError(SDL_GetError());
    return 1;
  }
  launcher::Log("%s %s, %s %s, %s", launcher::game::kLauncherName, RECOMP_LAUNCHER_VERSION_STR,
                launcher::game::kRecompExecutable, launcher::game::kVersion, SystemText().c_str());
  launcher::Log("folder: %s", exe_dir.string().c_str());
  if (std::wstring arguments = posix::CommandLineArguments(); !arguments.empty()) {
    launcher::Log("arguments:%s", launcher::LogText(arguments).c_str());
  }
  launcher::Settings settings = launcher::LoadSettings(exe_dir);
  uint32_t language = launcher::TextsLanguage(settings.o.launcher_language);
  const launcher::Texts& t = launcher::TextsFor(language);

  // On the primary display, centered, at the size it had (or the mockup's), no larger than its usable area. SDL's
  // window sizes are in its coordinates: pixels on X11, the compositor's scaled units on Wayland.
  SDL_DisplayID display = SDL_GetPrimaryDisplay();
  SDL_Rect work = {0, 0, 1280, 800};
  if (!SDL_GetDisplayUsableBounds(display, &work)) SDL_GetDisplayBounds(display, &work);
  const bool wayland = SDL_GetCurrentVideoDriver() && std::strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0;
  float dpi_scale = wayland ? 1.0f : std::max(1.0f, SDL_GetDisplayContentScale(display));
  int work_width = work.w;
  int work_height = work.h;
  launcher::Size logical = settings.o.ui_size.first > 0 && settings.o.ui_size.second > 0
                               ? settings.o.ui_size
                               : launcher::Size{int(kDesignWidth), int(kDesignHeight)};
  float width = float(logical.first) * dpi_scale;
  float height = float(logical.second) * dpi_scale;
  float fit = std::min({1.0f, float(work_width) * 0.92f / width, float(work_height) * 0.92f / height});
  int window_width = int(width * fit);
  int window_height = int(height * fit);
  int min_width = std::min(int(kMinWidth * dpi_scale), work_width);
  int min_height = std::min(int(kMinHeight * dpi_scale), work_height);
  window_width = std::max(window_width, min_width);
  window_height = std::max(window_height, min_height);

  SDL_Window* window = SDL_CreateWindow(launcher::game::kLauncherName, window_width, window_height,
                                        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!window) {
    ShowError(SDL_GetError());
    SDL_Quit();
    return 1;
  }
  SDL_SetWindowPosition(window, work.x + (work_width - window_width) / 2, work.y + (work_height - window_height) / 2);
  SDL_SetWindowMinimumSize(window, min_width, min_height);
  // The window's icon: the project's (IDR_GAME_ICON), as the Windows executable's.
  if (std::optional<launcher::Rgba> icon = launcher::DecodePicture([] {
        std::string_view png = posix::Resource(IDR_GAME_ICON);
        return std::vector<uint8_t>(png.begin(), png.end());
      }())) {
    if (SDL_Surface* surface = SDL_CreateSurfaceFrom(icon->width, icon->height, SDL_PIXELFORMAT_RGBA32,
                                                     icon->pixels.data(), icon->width * 4)) {
      SDL_SetWindowIcon(window, surface);
      SDL_DestroySurface(surface);
    }
  }
  bool fullscreen = settings.o.ui_fullscreen || SteamWantsFullscreen() ||
                    work_width < int(kMinWidth * dpi_scale) || work_height < int(kMinHeight * dpi_scale);
  if (settings.o.ui_maximized) SDL_MaximizeWindow(window);
  if (fullscreen) SDL_SetWindowFullscreen(window, true);
  launcher::Log("window %dx%d on a %dx%d work area at %.0f %%%s%s", window_width, window_height, work_width,
                work_height, dpi_scale * 100.0f, fullscreen ? ", fullscreen" : "",
                settings.o.ui_maximized ? ", maximized" : "");
  launcher::Watchdog watchdog(window);
  if (!ui::gfx::Init(window)) {
    ShowError((std::string(launcher::game::kLauncherName) +
               " needs Vulkan to draw its window, and no Vulkan device could be opened (see logs/).")
                  .c_str());
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }
  (void)t;

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  ImGui::GetStyle().FontSizeBase = 16.0f;
  ImGui::GetStyle().Colors[ImGuiCol_NavCursor] = ImVec4(0, 0, 0, 0);
  ImGui_ImplSDL3_InitForSDLGPU(window);
  ImGui_ImplSDLGPU3_InitInfo gpu_info = {};
  gpu_info.Device = ui::gfx::Device();
  gpu_info.ColorTargetFormat = SDL_GPUTextureFormat(ui::gfx::ColorTargetFormat());
  gpu_info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
  ImGui_ImplSDLGPU3_Init(&gpu_info);
  if (!ui::LoadFonts()) {
    ShowError((std::string(launcher::game::kLauncherName) + ": the fonts are missing from the executable.").c_str());
    return 1;
  }

  App app(std::move(settings), language);
  app.SetWindow(window);
  auto save = [&] {
    SDL_WindowFlags flags = SDL_GetWindowFlags(window);
    launcher::Options& o = app.settings().o;
    o.ui_maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
    if (!(flags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN))) {
      int w = 0;
      int h = 0;
      SDL_GetWindowSize(window, &w, &h);
      o.ui_size = {int(float(w) / dpi_scale + 0.5f), int(float(h) / dpi_scale + 0.5f)};
    }
    app.settings().profile_name = app.CurrentProfileName();
    return launcher::SaveOptions(app.settings());
  };
  launcher::OpenControllers();
  LogGamepads("at the start");
  posix::Child game;
  uint64_t game_started_at = 0;
  uint64_t returned_at = 0;
  bool log_first_input = false;
  bool logged_unprimed = false;
  std::unordered_map<uint64_t, bool> axes_outside;
  uint64_t last_drawn = 0;
  uint64_t window_start = 0;
  uint32_t window_frames = 0;
  std::unordered_map<uint32_t, uint32_t> window_events;
  launcher::Page logged_page = launcher::Page::kCount;
  bool hidden = false;
  bool shown = false;
  bool primed = false;
  int idle_frames = 0;
  float scale = 0.0f;
  for (;;) {
    launcher::Heartbeat();
    launcher::SetWaiting(app.GameRunning());
    if (app.result() == App::Result::kPlay) {
      if (!save()) {
        ShowError(Formatted(app.texts().save_failed, launcher::game::kOptionsFile).c_str());
      }
      if (app.PreparePipelinesFirst(ArgumentsWithout({L"--launcher_"}))) {
        continue;
      }
      launcher::CloseControllers();
      SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
      std::filesystem::path exe = exe_dir / launcher::game::kRecompExecutable;
      bool found = std::filesystem::exists(exe);
      if (!found) {
        ShowError(Formatted(app.texts().game_missing, launcher::game::kRecompExecutable, launcher::game::kLauncherName)
                      .c_str());
      }
      std::wstring game_arguments = ArgumentsWithout({L"--launcher_"});
      launcher::Log("Play: starting %s%s", exe.string().c_str(), launcher::LogText(game_arguments).c_str());
      posix::Child::Options options;
      options.folder = exe_dir;
      options.die_with_launcher = true;  // started on the main thread: Steam stopping the launcher stops the game
      std::string error;
      bool started = found && game.Start(exe, posix::SplitArguments(game_arguments), options, &error);
      if (started) {
        launcher::Log("the game runs (process %u)", game.id());
        game_started_at = SDL_GetTicks();
        app.GameStarted();
      } else {
        if (found) ShowError(error.c_str());
        launcher::Log("the game did not start");
        launcher::ChooseGameInputReports();
        SDL_InitSubSystem(SDL_INIT_GAMEPAD);
        launcher::OpenControllers();
        app.GameExited(0);
      }
    }
    if (app.GameRunning()) {
      app.GameTick();
      if (game.Exited()) {
        uint32_t exit_code = game.ExitCode();
        launcher::Log("the game exited (code %u) after %.1f s", exit_code,
                      double(SDL_GetTicks() - game_started_at) / 1000.0);
        launcher::ChooseGameInputReports();
        SDL_InitSubSystem(SDL_INIT_GAMEPAD);
        launcher::OpenControllers();
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
        io.ClearInputKeys();
        io.ClearInputMouse();
        app.GameExited(exit_code);
        if (hidden) {
          SDL_ShowWindow(window);
          hidden = false;
        }
        SDL_RaiseWindow(window);
        ui::gfx::RecreateSwapChain("back from the game");
        launcher::Log("back: %s", FocusText(window));
        LogGamepads("after the game");
        returned_at = SDL_GetTicks();
        log_first_input = true;
        logged_unprimed = false;
        primed = false;
        idle_frames = 0;
      } else if (!hidden && SDL_GetTicks() - game_started_at >= kHideAfterMs) {
        launcher::Log("the game has had %.0f s to open its window: the launcher hides", kHideAfterMs / 1000.0);
        SDL_HideWindow(window);
        hidden = true;
      }
      if (hidden) {
        // Nothing to draw: wait for the game, answering the window system's events, writing the playtime meanwhile
        // (App::GameTick, each minute).
        SDL_WaitEventTimeout(nullptr, 250);
        SDL_PumpEvents();
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
        continue;
      }
    }

    const bool idle = idle_frames > 30 && !app.Busy() && !GamepadHeld();
    if (idle) {
      SDL_WaitEventTimeout(nullptr, 250);
    }
    bool input = false;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      ++window_events[event.type];
      input = ChangesSomething(event, axes_outside) || input;
      if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        launcher::Log("focus lost");
      } else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
        launcher::Log("focus back");
      } else if (event.type == SDL_EVENT_WINDOW_OCCLUDED || event.type == SDL_EVENT_WINDOW_MINIMIZED ||
                 event.type == SDL_EVENT_WINDOW_RESTORED) {
        launcher::Log("window %s", event.type == SDL_EVENT_WINDOW_OCCLUDED   ? "occluded"
                                   : event.type == SDL_EVENT_WINDOW_MINIMIZED ? "minimized"
                                                                              : "restored");
      }
      if (event.type == SDL_EVENT_JOYSTICK_ADDED || event.type == SDL_EVENT_GAMEPAD_ADDED ||
          event.type == SDL_EVENT_GAMEPAD_REMOVED) {
        launcher::OpenControllers();
      }
      if (event.type == SDL_EVENT_GAMEPAD_ADDED || event.type == SDL_EVENT_GAMEPAD_REMOVED) {
        const char* name = SDL_GetGamepadNameForID(event.gdevice.which);
        launcher::Log("controller %s: %s", event.type == SDL_EVENT_GAMEPAD_ADDED ? "connected" : "disconnected",
                      name ? name : "?");
      }
      if (log_first_input && !app.GameRunning()) {
        if (const char* kind = InputKind(event.type)) {
          log_first_input = false;
          launcher::Log("first input after the game, %.1f s after it: %s, the window %s",
                        double(SDL_GetTicks() - returned_at) / 1000.0, kind, FocusText(window));
        }
      }
      if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
        ui::gfx::Resize(event.window.data1, event.window.data2);
      }
      if (app.GameRunning()) {
        continue;
      }
      if (event.type == SDL_EVENT_QUIT ||
          (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(window))) {
        launcher::Log("closing: %s", event.type == SDL_EVENT_QUIT ? "the system asked" : "the window was closed");
        app.Quit();
        break;
      }
      if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && !app.Listening() &&
          (event.key.key == SDLK_F11 || (event.key.key == SDLK_RETURN && (event.key.mod & SDL_KMOD_ALT)))) {
        fullscreen = !fullscreen;
        launcher::Log("fullscreen %s", fullscreen ? "on" : "off");
        SDL_SetWindowFullscreen(window, fullscreen);
        if (!SteamWantsFullscreen()) {
          app.settings().o.ui_fullscreen = fullscreen;
          launcher::SaveOptions(app.settings());
        }
        continue;
      }
      if (app.OnEvent(event)) {
        continue;
      }
      ImGui_ImplSDL3_ProcessEvent(&event);
    }
    idle_frames = input ? 0 : idle_frames + 1;
    if (app.result() == App::Result::kQuit || app.result() == App::Result::kRestart) {
      break;
    }
    if (app.result() == App::Result::kPlay) {
      continue;
    }
    if (idle && !input && SDL_GetTicks() - last_drawn < 250) {
      continue;
    }
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
      SDL_WaitEventTimeout(nullptr, 100);
      continue;
    }

    int pixel_width = 0;
    int pixel_height = 0;
    SDL_GetWindowSizeInPixels(window, &pixel_width, &pixel_height);
    if (float s = ScaleFor(pixel_width, pixel_height); s != scale) {
      scale = s;
      ui::SetScale(scale);
      ui::ReleasePictures();
    }
    if (!primed && !ui::AnyGamepadButtonDown()) {
      primed = true;
    }
    if (!primed && !logged_unprimed && returned_at && SDL_GetTicks() - returned_at > 3000) {
      logged_unprimed = true;
      std::string held;
      for (int key = ImGuiKey_GamepadStart; key <= ImGuiKey_GamepadR3; ++key) {
        if (ImGui::IsKeyDown(ImGuiKey(key))) {
          held += std::string(held.empty() ? "" : ", ") + ImGui::GetKeyName(ImGuiKey(key));
        }
      }
      launcher::Log("the controller does not navigate yet: %s held", held.c_str());
    }
    if (app.page() != logged_page) {
      logged_page = app.page();
      launcher::Log("page: %s", launcher::PageName(logged_page));
    }
    if (primed && !app.Listening() && !app.GamepadLocked() && !app.GameRunning()) {
      io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    } else {
      io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
    }

    ImGui_ImplSDLGPU3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    app.Frame(ImVec2(float(pixel_width), float(pixel_height)));
    ImGui::Render();
    ui::gfx::Render(ImGui::GetDrawData(), ui::col::kBackground);
    last_drawn = SDL_GetTicks();
    ++window_frames;
    if (last_drawn - window_start >= 10'000) {
      if (window_frames > 300) {
        std::string busy = app.BusyReasons();
        launcher::Log("drawing all the time: %u frames in %.1f s; busy: %s; a controller held: %s", window_frames,
                      double(last_drawn - window_start) / 1000.0, busy.empty() ? "no" : busy.c_str(),
                      GamepadHeld() ? "yes" : "no");
      }
      window_start = last_drawn;
      window_frames = 0;
      window_events.clear();
    }
    if (!shown) {
      SDL_ShowWindow(window);
      SDL_RaiseWindow(window);
      shown = true;
    }
  }

  launcher::Log(app.result() == App::Result::kRestart ? "closing for the new version" : "closing");
  watchdog.Closing();
  launcher::Log(save() ? "options saved" : "the options could not be saved");
  // The game, if it still runs (the launcher closed by the system): it goes with the launcher.
  game.Kill();
  app.WaitForTasks();
  app.ReleaseTextures();
  ui::ReleasePictures();
  ImGui_ImplSDLGPU3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  ui::gfx::Shutdown();
  launcher::Log("closing: ImGui and SDL GPU done");
  SDL_DestroyWindow(window);
  SDL_Quit();
  launcher::Log("closed");
  return 0;
}

#endif  // _WIN32
