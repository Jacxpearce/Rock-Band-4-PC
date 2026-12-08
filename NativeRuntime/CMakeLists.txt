# RB4 Native Runtime: Rock Band 4's own code run directly on Windows, with a runtime of its own
# (no emulator). Built with clang-cl: the game's code uses the System V calling convention.
cmake_minimum_required(VERSION 3.20)
project(RB4Native CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(rb4loader STATIC src/loader/ps4_module.cpp src/loader/linker.cpp)
target_include_directories(rb4loader PUBLIC src/loader)

add_executable(rb4link tools/rb4link.cpp)
target_link_libraries(rb4link rb4loader)

if(WIN32)
  add_executable(RB4Native
    src/host/main.cpp src/host/log.cpp src/host/imports.cpp src/host/lib_kernel.cpp
    src/host/lib_pthread.cpp src/host/lib_time.cpp src/host/lib_memory.cpp src/host/lib_files.cpp src/host/lib_services.cpp)
  target_link_libraries(RB4Native rb4loader)
  target_compile_definitions(RB4Native PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
  # The game's memory starts at 0x40000000: keep the executable out of its way.
  target_link_options(RB4Native PRIVATE /BASE:0x7FF700000000 /DYNAMICBASE:NO /STACK:16777216)
endif()
