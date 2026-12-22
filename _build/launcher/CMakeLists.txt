# Rock Band 4 Launcher: RecompLauncher (ElGuslml, MIT; recomp_launcher/, version 4.0.0 with its PlayStation 4
# support, GAME_PS4_TITLE_ID) with Rock Band 4's profile (launcher/, src/project.h, res/). Its Play button starts
# RB4.exe, which also installs the player's packages on the first run. Since 4.0 the launcher is gxnova.dll, opened by
# "Rock Band 4 Launcher.exe" (rb4_launcher); both ship.
#
# The launcher's libraries come from a ReXGlue SDK tree (REXSDK_DIR): Dear ImGui, SDL3, toml++, inja's nlohmann
# json and stb, built here as the SDK builds them (static SDL3, imgui as an object library).

cmake_minimum_required(VERSION 3.25)
project(rb4_launcher LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The parts of the SDK the launcher uses are kept in sdk\ next to this file (copied from the ReXGlue SDK:
# thirdparty\imgui, sdl3, tomlplusplus, stb, gameinput, inja's third_party\include, src\input\sdl), so the
# project builds on its own. -DREXSDK_DIR=<a full SDK tree> still works.
if(NOT REXSDK_DIR)
    set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sdk")
endif()
if(NOT EXISTS "${REXSDK_DIR}/thirdparty/imgui/imgui.cpp")
    message(FATAL_ERROR "No ReXGlue SDK at ${REXSDK_DIR} (set REXSDK_DIR)")
endif()

# Dear ImGui, as the SDK builds it.
set(IMGUI_DIR "${REXSDK_DIR}/thirdparty/imgui")
add_library(imgui OBJECT
    ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_demo.cpp ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_widgets.cpp)
target_include_directories(imgui PUBLIC "${IMGUI_DIR}")
target_compile_definitions(imgui PUBLIC IMGUI_DEFINE_MATH_OPERATORS)

# SDL3, static, with the SDK's subsystem choices (no renderer, no OpenGL; dialogs on).
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL_RENDER OFF CACHE BOOL "" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
set(SDL_POWER OFF CACHE BOOL "" FORCE)
set(SDL_FILESYSTEM OFF CACHE BOOL "" FORCE)
set(SDL_LOCALE ON CACHE BOOL "" FORCE)
set(SDL_FILE OFF CACHE BOOL "" FORCE)
set(SDL_MISC OFF CACHE BOOL "" FORCE)
set(SDL_DIALOG ON CACHE BOOL "" FORCE)
set(SDL_TRAY OFF CACHE BOOL "" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
# Linux draws with SDL's GPU API, which needs Vulkan; Windows draws with Direct3D 11.
if(WIN32)
    set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
else()
    set(SDL_VULKAN ON CACHE BOOL "" FORCE)
endif()
set(SDL_DISKAUDIO OFF CACHE BOOL "" FORCE)
set(SDL_DUMMYAUDIO OFF CACHE BOOL "" FORCE)
set(SDL_DUMMYVIDEO OFF CACHE BOOL "" FORCE)
add_subdirectory("${REXSDK_DIR}/thirdparty/sdl3" sdl3 EXCLUDE_FROM_ALL)
if(NOT TARGET SDL3::SDL3)
    add_library(SDL3::SDL3 ALIAS SDL3-static)
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/recomp_launcher/RecompLauncher.cmake")
recomp_launcher_add(rb4_launcher
    OUTPUT_NAME "Rock Band 4 Launcher"
    GAME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/launcher"
    RC "${CMAKE_CURRENT_SOURCE_DIR}/res/launcher.rc"
    SDK_DIR "${REXSDK_DIR}"
    INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/res")
target_compile_definitions(rb4_launcher PRIVATE RECOMP_HAS_ICON)

if(WIN32)
    # RB4Native.exe: a small stand-in that starts RB4.exe (src/rb4native_stub.c), so that the launchers of releases up to
    # 0.7.2, whose updater wants a file of that name in a release, can update.
    add_executable(rb4native_stub WIN32 src/rb4native_stub.c)
    set_target_properties(rb4native_stub PROPERTIES OUTPUT_NAME "RB4Native")
    target_compile_definitions(rb4native_stub PRIVATE UNICODE _UNICODE)
endif()
