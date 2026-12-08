// Memory: the PS4's flexible memory (plain allocations), direct memory (a pool of "physical"
// memory the game first allocates, then maps, often for the GPU) and mmap, on VirtualAlloc.

#include <cstring>
#include <map>
#include <mutex>
#include <string>

#include <windows.h>

#include "errors.h"
#include "imports.h"
#include "log.h"

namespace rb4 {
namespace {

constexpr u64 kDirectMemorySize = 0x140000000ULL;  // 5 GiB, a PS4 game's direct memory
constexpr s32 kMapFixed = 0x10;

std::mutex g_mutex;
u64 g_direct_next = 0;  // the direct memory handed out so far (offsets in the pool)

struct Mapping {
    u64 size;
    std::string name;
    s64 direct_offset;  // -1 for flexible memory
};
std::map<u64, Mapping> g_mappings;  // by address

u64 AlignUp(u64 value, u64 alignment) {
    return alignment ? (value + alignment - 1) / alignment * alignment : value;
}

DWORD Protection(s32 prot) {
    const bool exec = prot & 0x4;
    const bool write = prot & 0x22;  // CPU or GPU write
    const bool read = prot & 0x33;
    if (exec) return write ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ;
    if (write) return PAGE_READWRITE;
    if (read) return PAGE_READONLY;
    return PAGE_NOACCESS;
}

// Maps `size` bytes: at *address if fixed (or as a hint), else anywhere, aligned.
s32 Map(void** address, u64 size, s32 prot, s32 flags, u64 alignment, s64 direct_offset,
        const char* name) {
    if (size == 0) return SceError(kEINVAL);
    size = AlignUp(size, 0x4000);
    void* wanted = *address;
    void* result = nullptr;
    if (wanted) {
        result = VirtualAlloc(wanted, size, MEM_RESERVE | MEM_COMMIT, Protection(prot));
        if (!result && (flags & kMapFixed)) {
            Log("map at %p (%llu KiB) failed: %lu", wanted, (unsigned long long)(size / 1024),
                GetLastError());
            return SceError(kENOMEM);
        }
    }
    if (!result) {
        if (alignment > 0x10000) {
            // Reserve more, then take an aligned piece of it.
            void* probe = VirtualAlloc(nullptr, size + alignment, MEM_RESERVE, PAGE_NOACCESS);
            if (!probe) return SceError(kENOMEM);
            const u64 aligned = AlignUp(reinterpret_cast<u64>(probe), alignment);
            VirtualFree(probe, 0, MEM_RELEASE);
            result = VirtualAlloc(reinterpret_cast<void*>(aligned), size, MEM_RESERVE | MEM_COMMIT,
                                  Protection(prot));
        }
        if (!result) result = VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, Protection(prot));
    }
    if (!result) return SceError(kENOMEM);
    *address = result;
    std::lock_guard lock(g_mutex);
    g_mappings[reinterpret_cast<u64>(result)] = {size, name ? name : "", direct_offset};
    return 0;
}

SYSV s32 sceKernelMapNamedFlexibleMemory(void** address, u64 size, s32 prot, s32 flags,
                                         const char* name) {
    const s32 result = Map(address, size, prot, flags, 0, -1, name);
    Log("flexible memory \"%s\": %llu KiB at %p%s", name ? name : "",
        (unsigned long long)(size / 1024), *address, result ? " (failed)" : "");
    return result;
}

SYSV u64 sceKernelGetDirectMemorySize() {
    return kDirectMemorySize;
}

// sceKernelAllocateDirectMemory(search start, search end, length, alignment, memory type,
// offset out): a range of the pool, not mapped yet.
SYSV s32 sceKernelAllocateDirectMemory(s64 start, s64 end, u64 length, u64 alignment, s32 type,
                                       s64* offset) {
    (void)end;
    (void)type;
    std::lock_guard lock(g_mutex);
    u64 at = AlignUp(g_direct_next > u64(start) ? g_direct_next : u64(start),
                     alignment ? alignment : 0x10000);
    if (at + length > kDirectMemorySize) return SceError(kENOMEM);
    *offset = s64(at);
    g_direct_next = at + length;
    return 0;
}

SYSV s32 sceKernelAvailableDirectMemorySize(s64 start, s64 end, u64 alignment, s64* offset,
                                            u64* size) {
    (void)end;
    std::lock_guard lock(g_mutex);
    const u64 at = AlignUp(g_direct_next > u64(start) ? g_direct_next : u64(start),
                           alignment ? alignment : 0x10000);
    *offset = s64(at);
    *size = at < kDirectMemorySize ? kDirectMemorySize - at : 0;
    return 0;
}

// sceKernelMapDirectMemory(address in/out, length, prot, flags, direct offset, alignment)
SYSV s32 sceKernelMapDirectMemory(void** address, u64 length, s32 prot, s32 flags, s64 offset,
                                  u64 alignment) {
    const s32 result = Map(address, length, prot, flags, alignment, offset, "direct");
    Log("direct memory %#llx (%llu KiB) mapped at %p%s", (unsigned long long)offset,
        (unsigned long long)(length / 1024), *address, result ? " (failed)" : "");
    return result;
}

SYSV s32 sceKernelMunmap(void* address, u64 length) {
    std::lock_guard lock(g_mutex);
    auto it = g_mappings.find(reinterpret_cast<u64>(address));
    if (it != g_mappings.end() && AlignUp(length, 0x4000) >= it->second.size) {
        VirtualFree(address, 0, MEM_RELEASE);
        g_mappings.erase(it);
    } else {
        VirtualFree(address, length, MEM_DECOMMIT);
    }
    return 0;
}

// mmap(address, length, prot, flags, fd, offset): anonymous memory only (MAP_ANON 0x1000).
SYSV void* mmap(void* address, u64 length, s32 prot, s32 flags, s32 fd, s64 offset) {
    (void)offset;
    if (fd != -1 && !(flags & 0x1000)) {
        Log("mmap of a file (fd %d): not supported", fd);
        SetErrno(kENOSYS);
        return reinterpret_cast<void*>(-1);
    }
    void* where = address;
    // POSIX PROT_* are READ 1, WRITE 2, EXEC 4: the same low bits as the PS4's CPU flags.
    if (Map(&where, length, prot, flags, 0, -1, "mmap")) {
        SetErrno(kENOMEM);
        return reinterpret_cast<void*>(-1);
    }
    return where;
}

SYSV s32 sceKernelMlock(void* address, u64 length) {
    (void)address;
    (void)length;
    return 0;
}
SYSV s32 msync(void* address, u64 length, s32 flags) {
    (void)address;
    (void)length;
    (void)flags;
    return 0;
}
SYSV s32 getpagesize() {
    return 0x4000;
}

// sceKernelVirtualQuery(address, flags, info, info size): the mapping at or after an address.
struct VirtualQueryInfo {
    void* start;
    void* end;
    s64 offset;
    s32 protection;
    s32 memory_type;
    u32 bits;  // IsFlexibleMemory 1, IsDirectMemory 2, IsStack 4, IsPooledMemory 8, IsCommitted 16
    char name[32];
};
SYSV s32 sceKernelVirtualQuery(const void* address, s32 flags, VirtualQueryInfo* info, u64 size) {
    (void)size;
    std::lock_guard lock(g_mutex);
    const u64 at = reinterpret_cast<u64>(address);
    for (const auto& [base, m] : g_mappings) {
        if (at < base + m.size && (at >= base || (flags & 1))) {
            std::memset(info, 0, sizeof(*info));
            info->start = reinterpret_cast<void*>(base);
            info->end = reinterpret_cast<void*>(base + m.size);
            info->offset = m.direct_offset < 0 ? 0 : m.direct_offset;
            info->protection = 0x33;
            info->bits = (m.direct_offset < 0 ? 1u : 2u) | 16u;
            strncpy_s(info->name, m.name.c_str(), _TRUNCATE);
            return 0;
        }
    }
    return SceError(kEACCES);
}

}  // namespace

void RegisterMemory() {
    RB4_REGISTER(libkernel, "mL8NDH86iQI", sceKernelMapNamedFlexibleMemory);
    RB4_REGISTER(libkernel, "pO96TwzOm5E", sceKernelGetDirectMemorySize);
    RB4_REGISTER(libkernel, "rTXw65xmLIA", sceKernelAllocateDirectMemory);
    RB4_REGISTER(libkernel, "C0f7TJcbfac", sceKernelAvailableDirectMemorySize);
    RB4_REGISTER(libkernel, "L-Q3LEjIbgA", sceKernelMapDirectMemory);
    RB4_REGISTER(libkernel, "cQke9UuBQOk", sceKernelMunmap);
    RB4_REGISTER(libkernel, "BPE9s9vQQXo", mmap);
    RB4_REGISTER(libkernel, "3k6kx-zOOSQ", sceKernelMlock);
    RB4_REGISTER(libkernel, "tZY4+SZNFhA", msync);
    RB4_REGISTER(libkernel, "k+AXqu2-eBc", getpagesize);
    RB4_REGISTER(libkernel, "rVjRvHJ0X6c", sceKernelVirtualQuery);
}

}  // namespace rb4
