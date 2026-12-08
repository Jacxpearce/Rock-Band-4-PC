// RB4Native.log next to the executable: one line per event, flushed at once (the game may stop
// at any moment while the runtime is young).

#pragma once

#include <cstdarg>

namespace rb4 {

void OpenLog(const char* path);
void Log(const char* format, ...);

}  // namespace rb4
