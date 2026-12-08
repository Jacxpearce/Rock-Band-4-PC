// rb4link: links Rock Band 4's modules from the player's game folder and lists what the runtime
// must provide. Usage:
//   rb4link <game folder> [nid names .tsv] [output .tsv]
// The game folder holds eboot.bin, sce_module/*.prx and the game's own .prx files.

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "../src/loader/linker.h"

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: rb4link <game folder> [nid names .tsv] [output .tsv]\n");
        return 2;
    }
    const fs::path folder = argv[1];
    std::map<std::string, std::string> names;
    if (argc > 2) {
        std::ifstream in(argv[2]);
        std::string line;
        while (std::getline(in, line)) {
            const size_t tab = line.find('\t');
            if (tab != std::string::npos) names[line.substr(0, tab)] = line.substr(tab + 1);
        }
    }

    // The executable first, then the game's libraries in the order Rock Band 4 loads them.
    const char* order[] = {"eboot.bin",        "sce_module/libSceFios2.prx", "sce_module/libc.prx",
                           "sce_module/libSceNpToolkit2.prx", "libfmod.prx",
                           "libfmodstudio.prx"};
    std::vector<rb4::Module> modules;
    for (const char* relative : order) {
        const fs::path path = folder / relative;
        if (!fs::exists(path)) {
            std::printf("missing: %s\n", relative);
            continue;
        }
        std::string error;
        auto m = rb4::ReadModule(path.string(), error);
        if (!m) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        std::printf("%-34s %-24s %9llu KiB  %6zu symbols %7zu relocations  %2zu imported libraries"
                    "  %2zu exported%s\n",
                    relative, m->name.c_str(), (unsigned long long)(m->size / 1024),
                    m->symbols.size(), m->relocations.size(), m->imports.size(), m->exports.size(),
                    m->tls ? "  TLS" : "");
        uint64_t start = 0;
        for (const auto& sym : m->symbols) {
            if (sym.defined && sym.nid == "BaOKcng8g88") start = sym.value;  // module_start
        }
        std::printf("    entry %#llx  module_start %#llx  DT_INIT %#llx  init_array %#llx (%llu)  "
                    "DT_FINI %#llx  proc_param %#llx\n",
                    (unsigned long long)m->entry, (unsigned long long)start,
                    (unsigned long long)m->init, (unsigned long long)m->init_array,
                    (unsigned long long)(m->init_array_size / 8), (unsigned long long)m->fini,
                    (unsigned long long)m->proc_param);
        modules.push_back(std::move(*m));
    }

    const rb4::LinkedImage image = rb4::Link(std::move(modules), 0x40000000ULL);
    std::printf("\nimage %#llx-%#llx (%llu MiB), %zu relocations applied, %zu import slots, %zu "
                "warnings\n",
                (unsigned long long)image.base, (unsigned long long)image.end,
                (unsigned long long)((image.end - image.base) >> 20), image.relocations_applied,
                image.imports.size(), image.warnings.size());
    std::map<std::string, size_t> warning_counts;
    for (const auto& w : image.warnings) ++warning_counts[w];
    for (const auto& [w, n] : warning_counts) std::printf("  warning x%zu: %s\n", n, w.c_str());

    // The functions the runtime must provide, by library.
    struct Need {
        size_t slots = 0;
        std::set<std::string> modules;
        bool weak = true;
    };
    std::map<std::string, std::map<std::string, Need>> needs;
    for (const rb4::ImportSlot& slot : image.imports) {
        Need& need = needs[slot.library][slot.nid];
        ++need.slots;
        need.modules.insert(slot.from_module);
        need.weak = need.weak && slot.weak;
    }
    size_t total = 0;
    std::printf("\nwhat the runtime provides:\n");
    std::vector<std::pair<size_t, std::string>> by_size;
    for (const auto& [library, functions] : needs) by_size.push_back({functions.size(), library});
    std::sort(by_size.rbegin(), by_size.rend());
    for (const auto& [count, library] : by_size) {
        std::printf("  %4zu  %s\n", count, library.c_str());
        total += count;
    }
    std::printf("  %4zu  in all\n", total);

    if (argc > 3) {
        std::ofstream out(argv[3]);
        out << "library\tnid\tname\tslots\tmodules\tweak\n";
        for (const auto& [library, functions] : needs) {
            for (const auto& [nid, need] : functions) {
                std::string mods;
                for (const auto& m : need.modules) mods += (mods.empty() ? "" : ",") + m;
                auto it = names.find(nid);
                out << library << '\t' << nid << '\t' << (it == names.end() ? "" : it->second)
                    << '\t' << need.slots << '\t' << mods << '\t' << (need.weak ? "weak" : "")
                    << '\n';
            }
        }
    }
    return 0;
}
