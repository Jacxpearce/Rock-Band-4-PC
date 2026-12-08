#include "imports.h"

#include <cstring>
#include <atomic>
#include <map>
#include <mutex>
#include <vector>

#include <windows.h>

#include "log.h"

namespace rb4 {
namespace {

struct Implementation {
    void* address;
    std::string name;
};
std::map<std::pair<std::string, std::string>, Implementation>& Registry() {
    static std::map<std::pair<std::string, std::string>, Implementation> registry;
    return registry;
}

struct StubInfo {
    std::string library;
    std::string nid;
    bool called = false;
};
std::vector<StubInfo> g_stubs;
std::mutex g_stub_mutex;

// The last calls into the runtime, for when the game stops or hangs: (thread id, import index).
struct TraceEntry {
    std::atomic<u32> thread{0};
    std::atomic<u32> index{0};
};
constexpr size_t kTrace = 4096;
TraceEntry g_trace[kTrace];
std::atomic<u64> g_trace_next{0};
std::vector<std::string> g_import_names;  // by import index

SYSV void TraceCall(u64 index) {
    TraceEntry& e = g_trace[g_trace_next.fetch_add(1) % kTrace];
    e.thread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    e.index.store(u32(index), std::memory_order_relaxed);
}

// The stubs' code, in one executable block.
u8* g_code = nullptr;
size_t g_code_used = 0;
constexpr size_t kCodeSize = 1 << 20;

// Called by a stub with its index (System V: in rdi). Logs the first call; returns 0.
SYSV u64 StubCalled(u64 index) {
    TraceCall(0x80000000u | index);
    std::lock_guard lock(g_stub_mutex);
    if (index < g_stubs.size() && !g_stubs[index].called) {
        g_stubs[index].called = true;
        Log("not implemented: %s %s (returns 0)", g_stubs[index].library.c_str(),
            g_stubs[index].nid.c_str());
    }
    return 0;
}

// A stub keeps the six argument registers, calls StubCalled(index) with the stack aligned, and
// returns its value:
//   push rdi; push rsi; push rdx; push rcx; push r8; push r9
//   mov rdi, index; mov rax, StubCalled; sub rsp, 8; call rax; add rsp, 8
//   pop r9; pop r8; pop rcx; pop rdx; pop rsi; pop rdi; ret
// An implementation's entry: records the call (TraceCall), then jumps to the implementation with
// the registers as they came (r11 carries the address: rax holds the vector-register count of a
// variadic call).
u64 MakeTraced(u64 index, u64 target);

u64 MakeStub(u64 index) {
    if (!g_code) {
        g_code = static_cast<u8*>(
            VirtualAlloc(nullptr, kCodeSize, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    }
    u8* p = g_code + g_code_used;
    const u8 head[] = {0x57, 0x56, 0x52, 0x51, 0x41, 0x50, 0x41, 0x51};
    std::memcpy(p, head, sizeof(head));
    p += sizeof(head);
    *p++ = 0x48; *p++ = 0xBF;  // mov rdi, imm64
    std::memcpy(p, &index, 8);
    p += 8;
    const u64 target = reinterpret_cast<u64>(&StubCalled);
    *p++ = 0x48; *p++ = 0xB8;  // mov rax, imm64
    std::memcpy(p, &target, 8);
    p += 8;
    const u8 tail[] = {0x48, 0x83, 0xEC, 0x08,  // sub rsp, 8
                       0xFF, 0xD0,              // call rax
                       0x48, 0x83, 0xC4, 0x08,  // add rsp, 8
                       0x41, 0x59, 0x41, 0x58, 0x59, 0x5A, 0x5E, 0x5F,  // pops
                       0xC3};
    std::memcpy(p, tail, sizeof(tail));
    p += sizeof(tail);
    const u64 address = reinterpret_cast<u64>(g_code + g_code_used);
    g_code_used = ((p - g_code) + 15) & ~size_t(15);
    return address;
}

u64 MakeTraced(u64 index, u64 target) {
    if (!g_code) {
        g_code = static_cast<u8*>(
            VirtualAlloc(nullptr, kCodeSize, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    }
    u8* p = g_code + g_code_used;
    const u8 head[] = {0x50, 0x57, 0x56, 0x52, 0x51, 0x41, 0x50, 0x41, 0x51};  // push rax, args
    std::memcpy(p, head, sizeof(head));
    p += sizeof(head);
    *p++ = 0x48; *p++ = 0xBF;  // mov rdi, index
    std::memcpy(p, &index, 8);
    p += 8;
    const u64 trace = reinterpret_cast<u64>(&TraceCall);
    *p++ = 0x48; *p++ = 0xB8;  // mov rax, TraceCall
    std::memcpy(p, &trace, 8);
    p += 8;
    // 7 pushes: rsp is 16-aligned here (entry rsp = 8 mod 16, + 56).
    const u8 mid[] = {0xFF, 0xD0,  // call rax
                      0x41, 0x59, 0x41, 0x58, 0x59, 0x5A, 0x5E, 0x5F, 0x58};  // pops, pop rax
    std::memcpy(p, mid, sizeof(mid));
    p += sizeof(mid);
    *p++ = 0x49; *p++ = 0xBB;  // mov r11, target
    std::memcpy(p, &target, 8);
    p += 8;
    *p++ = 0x41; *p++ = 0xFF; *p++ = 0xE3;  // jmp r11
    const u64 address = reinterpret_cast<u64>(g_code + g_code_used);
    g_code_used = ((p - g_code) + 15) & ~size_t(15);
    return address;
}

}  // namespace

void RegisterImport(const char* library, const char* nid, const char* name, void* address) {
    Registry()[{library, nid}] = {address, name};
}

u64 ResolveImport(const std::string& library, const std::string& nid, int symbol_type) {
    auto it = Registry().find({library, nid});
    if (it != Registry().end()) {
        if (symbol_type == 1) return reinterpret_cast<u64>(it->second.address);  // a variable
        static std::map<std::pair<std::string, std::string>, u64> traced;
        auto& thunk = traced[{library, nid}];
        if (!thunk) {
            g_import_names.push_back(it->second.name);
            thunk = MakeTraced(g_import_names.size() - 1,
                               reinterpret_cast<u64>(it->second.address));
        }
        return thunk;
    }
    if (symbol_type == 1) {
        // A variable no implementation provides: a zeroed block of its own.
        static std::map<std::pair<std::string, std::string>, u64> blocks;
        auto& block = blocks[{library, nid}];
        if (!block) {
            block = reinterpret_cast<u64>(
                VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            Log("variable not implemented: %s %s (zeroed)", library.c_str(), nid.c_str());
        }
        return block;
    }
    // One stub per function, shared by all its slots.
    static std::map<std::pair<std::string, std::string>, u64> stubs;
    auto& stub = stubs[{library, nid}];
    if (!stub) {
        g_stubs.push_back({library, nid});
        stub = MakeStub(g_stubs.size() - 1);
    }
    return stub;
}

size_t StubCount() {
    return g_stubs.size();
}

void LogRecentCalls(u32 thread, size_t count) {
    const u64 end = g_trace_next.load();
    std::vector<std::string> lines;
    for (u64 i = end; i > 0 && end - i < kTrace && lines.size() < count; --i) {
        const TraceEntry& e = g_trace[(i - 1) % kTrace];
        if (thread && e.thread.load() != thread) continue;
        const u32 index = e.index.load();
        std::string name;
        if (index & 0x80000000u) {
            const u32 stub = index & 0x7FFFFFFF;
            name = stub < g_stubs.size() ? g_stubs[stub].library + " " + g_stubs[stub].nid +
                                               " (not implemented)"
                                         : "?";
        } else {
            name = index < g_import_names.size() ? g_import_names[index] : "?";
        }
        lines.push_back(name);
    }
    Log("  the last %zu calls into the runtime%s, newest first:", lines.size(),
        thread ? " from this thread" : "");
    for (const auto& line : lines) Log("    %s", line.c_str());
}

}  // namespace rb4
