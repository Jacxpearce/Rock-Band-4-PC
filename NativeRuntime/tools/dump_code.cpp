// dump_code: writes a module's executable segments as raw files (<out>.<vaddr hex>.bin) for
// inspection with a disassembler. For local analysis of the player's own files only.
#include <cstdio>
#include <fstream>
#include "../src/loader/ps4_module.h"
int main(int argc, char** argv) {
    if (argc < 3) return 2;
    std::string error;
    auto m = rb4::ReadModule(argv[1], error);
    if (!m) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
    for (const auto& s : m->segments) {
        if (!(s.flags & 1)) continue;
        char name[512];
        std::snprintf(name, sizeof(name), "%s.%llx.bin", argv[2], (unsigned long long)s.vaddr);
        std::ofstream(name, std::ios::binary).write((const char*)s.data.data(), s.data.size());
        std::printf("%s %zu bytes\n", name, s.data.size());
    }
}
