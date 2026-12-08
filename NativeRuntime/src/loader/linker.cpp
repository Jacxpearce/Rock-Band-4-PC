#include "linker.h"

#include <cstring>

namespace rb4 {
namespace {

constexpr uint32_t R_NONE = 0, R_64 = 1, R_GLOB_DAT = 6, R_JUMP_SLOT = 7, R_RELATIVE = 8,
                   R_DTPMOD64 = 16, R_DTPOFF64 = 17, R_TPOFF64 = 18;

uint64_t AlignUp(uint64_t value, uint64_t alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

}  // namespace

LinkedImage Link(std::vector<Module> modules, uint64_t base) {
    LinkedImage image;
    image.base = base;
    uint64_t next = base;
    uint32_t tls_count = 0;
    for (Module& m : modules) {
        PlacedModule placed;
        placed.base = next;
        if (m.tls) placed.tls_index = ++tls_count;
        next = AlignUp(next + m.size, 0x10000);
        placed.module = std::move(m);
        image.modules.push_back(std::move(placed));
    }
    image.end = next;
    image.memory.assign(image.end - image.base, 0);

    for (const PlacedModule& p : image.modules) {
        for (const Segment& s : p.module.segments) {
            std::memcpy(image.memory.data() + (p.base + s.vaddr - image.base), s.data.data(),
                        s.data.size());
        }
    }

    // Every module's exports, by library and NID.
    struct Export {
        uint64_t address;
        uint32_t tls_index;
        uint64_t value;
        uint8_t type;
    };
    std::map<std::pair<std::string, std::string>, Export> exports;
    std::map<std::string, Export> libc_exports;  // the game's own libc.prx, by NID
    for (const PlacedModule& p : image.modules) {
        for (const Symbol& s : p.module.symbols) {
            if (s.defined && s.bind != 0 && !s.nid.empty() && s.library != "?") {
                exports.emplace(std::make_pair(s.library, s.nid),
                                Export{p.base + s.value, p.tls_index, s.value, s.type});
                if (s.library == "libc") {
                    libc_exports.emplace(s.nid,
                                         Export{p.base + s.value, p.tls_index, s.value, s.type});
                }
            }
        }
    }

    auto write64 = [&](uint64_t address, uint64_t value) {
        if (address < image.base || address + 8 > image.end) {
            image.warnings.push_back("relocation outside the image");
            return;
        }
        std::memcpy(image.memory.data() + (address - image.base), &value, 8);
    };

    for (const PlacedModule& p : image.modules) {
        const Module& m = p.module;
        for (const Relocation& r : m.relocations) {
            const uint64_t where = p.base + r.offset;
            const Symbol* symbol = r.symbol && r.symbol < m.symbols.size() ? &m.symbols[r.symbol]
                                                                            : nullptr;
            // The symbol's address: this module's own, another module's export, or an import.
            bool resolved = false;
            uint64_t s_address = 0, s_value = 0;
            uint32_t s_tls = p.tls_index;
            if (symbol && symbol->defined) {
                resolved = true;
                s_address = p.base + symbol->value;
                s_value = symbol->value;
            } else if (symbol) {
                auto it = exports.find({symbol->library, symbol->nid});
                if (it != exports.end()) {
                    resolved = true;
                    s_address = it->second.address;
                    s_value = it->second.value;
                    s_tls = it->second.tls_index;
                }
                // The system's copy of the C library (libSceLibcInternal): the game ships its own
                // libc.prx, and a function of the same name (the same NID) there does the same.
                if (!resolved && symbol->library.rfind("libSceLibcInternal", 0) == 0) {
                    auto lc = libc_exports.find(symbol->nid);
                    if (lc != libc_exports.end()) {
                        resolved = true;
                        s_address = lc->second.address;
                        s_value = lc->second.value;
                        s_tls = lc->second.tls_index;
                        ++image.bound_to_libc;
                    }
                }
            }
            switch (r.type) {
            case R_NONE:
                break;
            case R_RELATIVE:
                write64(where, p.base + r.addend);
                ++image.relocations_applied;
                break;
            case R_64:
            case R_GLOB_DAT:
            case R_JUMP_SLOT:
                if (!symbol) {
                    image.warnings.push_back("symbol relocation without a symbol");
                } else if (resolved) {
                    write64(where, s_address + (r.type == R_64 ? r.addend : 0));
                    ++image.relocations_applied;
                } else {
                    image.imports.push_back({where, r.type, r.addend, symbol->library, symbol->nid,
                                             m.name, symbol->bind == 2, symbol->type});
                }
                break;
            case R_DTPMOD64:
                write64(where, s_tls);
                ++image.relocations_applied;
                break;
            case R_DTPOFF64:
                write64(where, s_value + r.addend);
                ++image.relocations_applied;
                break;
            case R_TPOFF64:
                // Static TLS offsets depend on how the runtime lays out TLS blocks: left for it.
                image.imports.push_back({where, r.type, r.addend, "<static tls>",
                                         symbol ? symbol->nid : "", m.name, false, 6});
                break;
            default:
                image.warnings.push_back("relocation type " + std::to_string(r.type) + " in " +
                                         m.name);
                break;
            }
        }
    }
    return image;
}

}  // namespace rb4
