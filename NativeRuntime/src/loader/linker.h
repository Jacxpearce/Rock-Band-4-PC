// Places the game's modules at fixed addresses and links them together: each module's
// relocations are applied into one flat memory image, symbols one module exports are bound where
// another imports them, and what no module exports is left as an import the runtime provides
// (the PS4 system libraries: libkernel, libSceGnmDriver, ...).

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "ps4_module.h"

namespace rb4 {

struct PlacedModule {
    Module module;
    uint64_t base = 0;
    uint32_t tls_index = 0;  // 1-based; 0 without TLS
};

/// A place the runtime fills in: an imported symbol no module exports.
struct ImportSlot {
    uint64_t address = 0;  // absolute
    uint32_t type = 0;     // R_X86_64_JUMP_SLOT, GLOB_DAT, 64
    int64_t addend = 0;
    std::string library;
    std::string nid;
    std::string from_module;
    bool weak = false;
    uint8_t symbol_type = 0;  // STT_OBJECT 1 (a variable), STT_FUNC 2, STT_NOTYPE 0
};

struct LinkedImage {
    uint64_t base = 0;  // the first module's
    uint64_t end = 0;
    std::vector<uint8_t> memory;  // [base, end)
    std::vector<PlacedModule> modules;
    std::vector<ImportSlot> imports;
    std::vector<std::string> warnings;
    size_t relocations_applied = 0;
    size_t bound_to_libc = 0;  // libSceLibcInternal imports bound to the game's libc.prx
};

/// Links `modules` (the executable first) from `base`, each module 64 KiB aligned after the
/// previous one.
LinkedImage Link(std::vector<Module> modules, uint64_t base);

}  // namespace rb4
