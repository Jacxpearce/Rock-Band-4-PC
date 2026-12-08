// A PlayStation 4 module (eboot.bin or a .prx) as the player's files have it: a fake-signed SELF
// (or a plain ELF) with Sony's dynamic tables. This reads what a loader needs: the segments to
// place in memory, the libraries it imports and exports, its symbols and relocations, its TLS
// block and its entry points. Written from the formats' public descriptions; no code from any
// emulator.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace rb4 {

struct Segment {
    uint32_t type = 0;   // PT_LOAD, PT_SCE_RELRO...
    uint32_t flags = 0;  // PF_X 1, PF_W 2, PF_R 4
    uint64_t vaddr = 0;  // relative to the module's base
    uint64_t memsz = 0;
    uint64_t align = 0;
    std::vector<uint8_t> data;  // filesz bytes; the rest of memsz is zeros
};

struct Library {
    uint16_t id = 0;
    std::string name;  // "libkernel", "libSceGnmDriver"...
};

struct Symbol {
    std::string nid;       // 11 characters
    std::string library;   // resolved from the symbol's library id
    std::string module;
    uint8_t bind = 0;      // STB_LOCAL 0, GLOBAL 1, WEAK 2
    uint8_t type = 0;      // STT_NOTYPE 0, OBJECT 1, FUNC 2, TLS 6
    bool defined = false;  // an export (st_shndx != 0)
    uint64_t value = 0;    // relative to the base when defined
};

struct Relocation {
    uint64_t offset = 0;  // relative to the base
    uint32_t type = 0;    // R_X86_64_*
    uint32_t symbol = 0;  // index into symbols
    int64_t addend = 0;
};

struct Tls {
    uint64_t vaddr = 0;
    uint64_t filesz = 0;
    uint64_t memsz = 0;
    uint64_t align = 0;
    std::vector<uint8_t> image;
};

struct Module {
    std::string path;
    std::string name;     // from DT_SCE_MODULE_INFO
    bool is_executable = false;
    uint64_t entry = 0;   // e_entry, relative
    uint64_t size = 0;    // highest loaded address, page aligned
    std::vector<Segment> segments;
    std::vector<Library> imports;
    std::vector<Library> exports;
    std::vector<std::string> needed_modules;
    std::vector<Symbol> symbols;
    std::vector<Relocation> relocations;  // DT_SCE_RELA, then DT_SCE_JMPREL
    std::optional<Tls> tls;
    uint64_t init = 0, fini = 0;                 // DT_INIT, DT_FINI (relative, 0 if none)
    uint64_t init_array = 0, init_array_size = 0;
    uint64_t proc_param = 0, proc_param_size = 0;  // PT_SCE_PROCPARAM (executable)
};

/// Reads a module. On failure returns nullopt and sets `error`.
std::optional<Module> ReadModule(const std::string& path, std::string& error);

/// The 11-character NID's library id character pair decoding ("A" = 0 ... "-" = 63).
uint32_t DecodeId(const std::string& text);

}  // namespace rb4
