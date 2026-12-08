#include "log.h"

#include <chrono>
#include <cstdio>
#include <mutex>

namespace rb4 {
namespace {
std::FILE* g_file = nullptr;
std::mutex g_mutex;
const auto g_start = std::chrono::steady_clock::now();
}  // namespace

void OpenLog(const char* path) {
    g_file = std::fopen(path, "w");
}

void Log(const char* format, ...) {
    char text[2048];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
    std::lock_guard lock(g_mutex);
    std::FILE* out = g_file ? g_file : stderr;
    std::fprintf(out, "[%9.3f] %s\n", seconds, text);
    std::fflush(out);
}

}  // namespace rb4
