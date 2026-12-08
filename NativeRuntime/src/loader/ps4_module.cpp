#include "ps4_module.h"

#include <cstring>
#include <fstream>
#include <algorithm>
#include <map>

namespace rb4 {
namespace {

constexpr uint32_t kSelfMagic = 0x1D3D154F;
constexpr uint32_t PT_LOAD = 1, PT_DYNAMIC = 2, PT_TLS = 7;
constexpr uint32_t PT_SCE_DYNLIBDATA = 0x61000000, PT_SCE_PROCPARAM = 0x61000001,
                   PT_SCE_RELRO = 0x61000010;

constexpr int64_t DT_NULL = 0, DT_INIT = 12, DT_FINI = 13, DT_INIT_ARRAY = 25,
                  DT_INIT_ARRAYSZ = 27;
constexpr int64_t DT_SCE_MODULE_INFO = 0x6100000D, DT_SCE_NEEDED_MODULE = 0x6100000F,
                  DT_SCE_EXPORT_LIB = 0x61000013, DT_SCE_IMPORT_LIB = 0x61000015,
                  DT_SCE_JMPREL = 0x61000029, DT_SCE_PLTRELSZ = 0x6100002D,
                  DT_SCE_RELA = 0x6100002F, DT_SCE_RELASZ = 0x61000031,
                  DT_SCE_STRTAB = 0x61000035, DT_SCE_STRSZ = 0x61000037,
                  DT_SCE_SYMTAB = 0x61000039, DT_SCE_SYMTABSZ = 0x6100003F;

constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-";

template <typename T>
bool Get(const std::vector<uint8_t>& bytes, uint64_t offset, T& out) {
    if (offset + sizeof(T) > bytes.size()) return false;
    std::memcpy(&out, bytes.data() + offset, sizeof(T));
    return true;
}

struct ProgramHeader {
    uint32_t type, flags;
    uint64_t offset, vaddr, paddr, filesz, memsz, align;
};

}  // namespace

uint32_t DecodeId(const std::string& text) {
    uint32_t value = 0;
    for (char c : text) {
        const char* at = std::strchr(kAlphabet, c);
        if (!at || !c) return 0xFFFFFFFF;
        value = value * 64 + uint32_t(at - kAlphabet);
    }
    return value;
}

std::optional<Module> ReadModule(const std::string& path, std::string& error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "cannot open " + path;
        return std::nullopt;
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                               std::istreambuf_iterator<char>());

    // A fake SELF: a header, a table of segments (each with the program header it belongs to),
    // then the ELF header and program headers. A plain ELF starts with the ELF header.
    uint64_t elf = 0;
    struct SelfSegment {
        uint64_t flags, offset, filesz, memsz;
    };
    std::vector<SelfSegment> self_segments;
    uint32_t magic = 0;
    Get(bytes, 0, magic);
    if (magic == kSelfMagic) {
        uint16_t count = 0;
        Get(bytes, 0x18, count);
        for (uint16_t i = 0; i < count; ++i) {
            SelfSegment s{};
            Get(bytes, 0x20 + 0x20 * i, s);
            self_segments.push_back(s);
        }
        elf = 0x20 + 0x20 * uint64_t(count);
    }
    if (bytes.size() < elf + 0x40 || std::memcmp(bytes.data() + elf, "\x7F" "ELF", 4) != 0) {
        error = path + ": not an ELF or a fake SELF (a real SELF needs decrypting first)";
        return std::nullopt;
    }

    Module m;
    m.path = path;
    uint16_t e_type = 0, phentsize = 0, phnum = 0;
    uint64_t phoff = 0;
    Get(bytes, elf + 0x10, e_type);
    Get(bytes, elf + 0x18, m.entry);
    Get(bytes, elf + 0x20, phoff);
    Get(bytes, elf + 0x36, phentsize);
    Get(bytes, elf + 0x38, phnum);
    m.is_executable = e_type == 0xFE10 || e_type == 0xFE00 || e_type == 2;  // ET_SCE_EXEC(_ASLR)

    std::vector<ProgramHeader> headers(phnum);
    for (uint16_t i = 0; i < phnum; ++i) {
        if (!Get(bytes, elf + phoff + uint64_t(i) * phentsize, headers[i])) {
            error = path + ": program headers cut short";
            return std::nullopt;
        }
    }
    // A segment's file contents: in a SELF, the SELF segment whose id (flags bits 20-31) is the
    // program header's index and that has its own data (flag 0x800); a program header without
    // one lies inside another's file range (PT_DYNAMIC inside PT_SCE_DYNLIBDATA).
    auto contents = [&](size_t index) -> std::vector<uint8_t> {
        const ProgramHeader& h = headers[index];
        if (self_segments.empty()) {
            if (h.offset + h.filesz > bytes.size()) return {};
            return {bytes.begin() + h.offset, bytes.begin() + h.offset + h.filesz};
        }
        auto own = [&](size_t i) -> const SelfSegment* {
            for (const SelfSegment& s : self_segments) {
                if (((s.flags >> 20) & 0xFFF) == i && (s.flags & 0x800)) return &s;
            }
            return nullptr;
        };
        uint64_t start = 0;
        if (const SelfSegment* s = own(index)) {
            start = s->offset;
        } else {
            bool found = false;
            for (size_t j = 0; j < headers.size() && !found; ++j) {
                const ProgramHeader& o = headers[j];
                const SelfSegment* s = own(j);
                if (j != index && s && o.offset <= h.offset &&
                    h.offset + h.filesz <= o.offset + o.filesz) {
                    start = s->offset + (h.offset - o.offset);
                    found = true;
                }
            }
            if (!found) return {};
        }
        if (start + h.filesz > bytes.size()) return {};
        return {bytes.begin() + start, bytes.begin() + start + h.filesz};
    };

    std::vector<uint8_t> dynamic, dynlib;
    for (size_t i = 0; i < headers.size(); ++i) {
        const ProgramHeader& h = headers[i];
        switch (h.type) {
        case PT_LOAD:
        case PT_SCE_RELRO: {
            Segment s;
            s.type = h.type;
            s.flags = h.flags;
            s.vaddr = h.vaddr;
            s.memsz = h.memsz;
            s.align = h.align;
            s.data = contents(i);
            if (s.data.size() != h.filesz) {
                error = path + ": a loaded segment's contents are missing";
                return std::nullopt;
            }
            m.size = std::max<uint64_t>(m.size, (h.vaddr + h.memsz + 0x3FFF) & ~uint64_t(0x3FFF));
            m.segments.push_back(std::move(s));
            break;
        }
        case PT_DYNAMIC:
            dynamic = contents(i);
            break;
        case PT_SCE_DYNLIBDATA:
            dynlib = contents(i);
            break;
        case PT_TLS: {
            Tls t;
            t.vaddr = h.vaddr;
            t.filesz = h.filesz;
            t.memsz = h.memsz;
            t.align = h.align;
            m.tls = t;
            break;
        }
        case PT_SCE_PROCPARAM:
            m.proc_param = h.vaddr;
            m.proc_param_size = h.memsz;
            break;
        default:
            break;
        }
    }
    // The TLS initialisation image is part of a loaded segment.
    if (m.tls) {
        for (const Segment& s : m.segments) {
            if (s.vaddr <= m.tls->vaddr && m.tls->vaddr + m.tls->filesz <= s.vaddr + s.data.size()) {
                const auto at = s.data.begin() + (m.tls->vaddr - s.vaddr);
                m.tls->image.assign(at, at + m.tls->filesz);
            }
        }
    }
    if (dynamic.empty() || dynlib.empty()) {
        error = path + ": no dynamic tables";
        return std::nullopt;
    }

    std::multimap<int64_t, uint64_t> tags;
    for (uint64_t at = 0; at + 16 <= dynamic.size(); at += 16) {
        int64_t tag = 0;
        uint64_t value = 0;
        Get(dynamic, at, tag);
        Get(dynamic, at + 8, value);
        if (tag == DT_NULL) break;
        tags.emplace(tag, value);
    }
    auto tag = [&](int64_t t) -> uint64_t {
        auto it = tags.find(t);
        return it == tags.end() ? 0 : it->second;
    };
    const uint64_t strtab = tag(DT_SCE_STRTAB), strsz = tag(DT_SCE_STRSZ);
    auto string_at = [&](uint64_t offset) -> std::string {
        if (offset >= strsz || strtab + offset >= dynlib.size()) return {};
        const char* begin = reinterpret_cast<const char*>(dynlib.data() + strtab + offset);
        return std::string(begin, strnlen(begin, dynlib.size() - strtab - offset));
    };

    m.init = tag(DT_INIT);
    m.fini = tag(DT_FINI);
    m.init_array = tag(DT_INIT_ARRAY);
    m.init_array_size = tag(DT_INIT_ARRAYSZ);
    if (const uint64_t info = tag(DT_SCE_MODULE_INFO)) m.name = string_at(info & 0xFFFFFFFF);
    std::map<uint32_t, std::string> import_names, export_names, module_names;
    auto range = [&](int64_t t, auto&& each) {
        auto [first, last] = tags.equal_range(t);
        for (auto it = first; it != last; ++it) each(it->second);
    };
    range(DT_SCE_NEEDED_MODULE, [&](uint64_t v) {
        module_names[uint32_t(v >> 48)] = string_at(v & 0xFFFFFFFF);
        m.needed_modules.push_back(string_at(v & 0xFFFFFFFF));
    });
    range(DT_SCE_IMPORT_LIB, [&](uint64_t v) {
        Library l{uint16_t(v >> 48), string_at(v & 0xFFFFFFFF)};
        import_names[l.id] = l.name;
        m.imports.push_back(l);
    });
    range(DT_SCE_EXPORT_LIB, [&](uint64_t v) {
        Library l{uint16_t(v >> 48), string_at(v & 0xFFFFFFFF)};
        export_names[l.id] = l.name;
        m.exports.push_back(l);
    });

    const uint64_t symtab = tag(DT_SCE_SYMTAB), symsz = tag(DT_SCE_SYMTABSZ);
    for (uint64_t at = symtab; at + 24 <= symtab + symsz && at + 24 <= dynlib.size(); at += 24) {
        uint32_t st_name = 0;
        uint8_t st_info = 0;
        uint16_t st_shndx = 0;
        uint64_t st_value = 0;
        Get(dynlib, at, st_name);
        Get(dynlib, at + 4, st_info);
        Get(dynlib, at + 6, st_shndx);
        Get(dynlib, at + 8, st_value);
        Symbol s;
        s.bind = st_info >> 4;
        s.type = st_info & 0xF;
        s.defined = st_shndx != 0;
        s.value = st_value;
        // "NID#library id#module id"
        const std::string name = string_at(st_name);
        const size_t first = name.find('#'), second = name.find('#', first + 1);
        if (first != std::string::npos && second != std::string::npos) {
            s.nid = name.substr(0, first);
            const uint32_t lib = DecodeId(name.substr(first + 1, second - first - 1));
            const auto& names = s.defined ? export_names : import_names;
            auto it = names.find(lib);
            s.library = it == names.end() ? "?" : it->second;
            auto mod = module_names.find(DecodeId(name.substr(second + 1)));
            s.module = mod == module_names.end() ? m.name : mod->second;
        } else {
            s.nid = name;
        }
        m.symbols.push_back(std::move(s));
    }

    auto read_relocations = [&](uint64_t start, uint64_t size) {
        for (uint64_t at = start; at + 24 <= start + size && at + 24 <= dynlib.size(); at += 24) {
            uint64_t offset = 0, info = 0;
            int64_t addend = 0;
            Get(dynlib, at, offset);
            Get(dynlib, at + 8, info);
            Get(dynlib, at + 16, addend);
            m.relocations.push_back({offset, uint32_t(info & 0xFFFFFFFF), uint32_t(info >> 32),
                                     addend});
        }
    };
    read_relocations(tag(DT_SCE_RELA), tag(DT_SCE_RELASZ));
    read_relocations(tag(DT_SCE_JMPREL), tag(DT_SCE_PLTRELSZ));
    return m;
}

}  // namespace rb4
