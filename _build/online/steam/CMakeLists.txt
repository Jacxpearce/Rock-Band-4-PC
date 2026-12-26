cmake_minimum_required(VERSION 3.20)
project(rb4_steam CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# The friend's program must run on a PC without Visual Studio's runtime.
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)

# No Steamworks SDK is needed to build: Valve's steam_api64.dll is looked up when the program starts.
add_library(steam_common STATIC src/steam.cpp src/tunnel.cpp src/notice.cpp)
target_link_libraries(steam_common PUBLIC ws2_32 winmm)

# The host's side and the friend's side.
add_executable(steam_host src/host.cpp)
target_link_libraries(steam_host PRIVATE steam_common)
add_executable(steam_join src/join.cpp)
target_link_libraries(steam_join PRIVATE steam_common)
