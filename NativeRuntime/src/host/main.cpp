// RB4Native.exe: runs Rock Band 4's own x86-64 code directly on Windows, without an emulator.
//
//   RB4Native.exe <game folder>
//
// It reads the game's modules from the player's folder (eboot.bin, sce_module\*.prx, the game's
// .prx files), links them at fixed addresses (src/loader), maps them into this process, points
// every import at the runtime's implementation of that PS4 system function (or at a stub that logs
// it), starts the game's libraries and calls the executable's entry point. Everything is logged to
// RB4Native.log next to the executable.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

#include <windows.h>

#include "../loader/linker.h"
#include "game.h"
#include "imports.h"
#include "log.h"

namespace fs = std::filesystem;

namespace rb4 {

void RegisterKernel();
void RegisterPthread();
void RegisterTime();
void RegisterMemory();
void RegisterFiles();
void RegisterServices();
extern std::filesystem::path g_app0;
extern std::filesystem::path g_data_root;

void RegisterAllImports() {
    RegisterKernel();
    RegisterPthread();
    RegisterTime();
    RegisterMemory();
    RegisterFiles();
    RegisterServices();
}

std::vector<LoadedModule>& Modules() {
    static std::vector<LoadedModule> modules;
    return modules;
}

const LoadedModule* ModuleAt(u64 address) {
    for (const LoadedModule& m : Modules()) {
        if (address >= m.base && address < m.base + m.size) return &m;
    }
    return nullptr;
}

namespace {

constexpr u64 kBase = 0x40000000ULL;

std::string Where(u64 address) {
    char text[256];
    if (const LoadedModule* m = ModuleAt(address)) {
        std::snprintf(text, sizeof(text), "%s+%#llx", m->name.c_str(),
                      (unsigned long long)(address - m->base));
    } else {
        std::snprintf(text, sizeof(text), "%#llx (outside the game)", (unsigned long long)address);
    }
    return text;
}

LONG CALLBACK OnException(EXCEPTION_POINTERS* info) {
    const DWORD code = info->ExceptionRecord->ExceptionCode;
    // Only faults; Windows and C++ use other codes in normal operation.
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION &&
        code != EXCEPTION_PRIV_INSTRUCTION && code != EXCEPTION_INT_DIVIDE_BY_ZERO &&
        code != EXCEPTION_STACK_OVERFLOW) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const CONTEXT* c = info->ContextRecord;
    Log("fault %#lx at %s", code, Where(c->Rip).c_str());
    if (code == EXCEPTION_ACCESS_VIOLATION) {
        Log("  %s address %#llx",
            info->ExceptionRecord->ExceptionInformation[0] == 8   ? "executing"
            : info->ExceptionRecord->ExceptionInformation[0] == 1 ? "writing"
                                                                  : "reading",
            (unsigned long long)info->ExceptionRecord->ExceptionInformation[1]);
    }
    Log("  rax %llx rbx %llx rcx %llx rdx %llx rsi %llx rdi %llx", c->Rax, c->Rbx, c->Rcx, c->Rdx,
        c->Rsi, c->Rdi);
    Log("  rsp %llx rbp %llx r8 %llx r9 %llx", c->Rsp, c->Rbp, c->R8, c->R9);
    // The return addresses on the stack that point into the game: a rough call stack.
    const u64* stack = reinterpret_cast<const u64*>(c->Rsp);
    int shown = 0;
    for (int i = 0; i < 512 && shown < 12; ++i) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(stack + i, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) break;
        if (ModuleAt(stack[i])) {
            Log("  stack: %s", Where(stack[i]).c_str());
            ++shown;
        }
    }
    LogRecentCalls(GetCurrentThreadId(), 16);
    Log("stopping");
    ExitProcess(3);
}

struct EntryParams {
    s32 argc;
    u32 padding;
    const char* argv[3];
};

SYSV void GameExit() {
    Log("the game called its exit function");
    ExitProcess(0);
}

DWORD WINAPI GameThread(void*) {
    auto& modules = Modules();
    // The libraries the PS4 starts with the process (the game's own copies of libc and Fios2);
    // the others start when the game asks for them (sceKernelLoadStartModule).
    for (LoadedModule& m : modules) {
        if (m.is_executable || m.started || !m.entry) continue;
        if (m.name != "libc" && m.name != "libSceFios2") continue;
        m.started = true;
        Log("starting %s", m.name.c_str());
        // A .prx's start: (args, argp, then) runs its constructors, then `then(args, argp)` if given,
        // else its own module_start.
        using Start = SYSV s32 (*)(u64, const void*, void*);
        const s32 status = reinterpret_cast<Start>(m.entry)(0, nullptr, nullptr);
        Log("%s started: %d", m.name.c_str(), status);
    }
    for (LoadedModule& m : modules) {
        if (!m.is_executable) continue;
        static EntryParams params{1, 0, {"eboot.bin", nullptr, nullptr}};
        Log("entering %s at %s", m.name.c_str(), Where(m.entry).c_str());
        using Entry = SYSV void (*)(EntryParams*, SYSV void (*)());
        reinterpret_cast<Entry>(m.entry)(&params, &GameExit);
        Log("the game's entry point returned");
    }
    return 0;
}

}  // namespace
}  // namespace rb4

int main(int argc, char** argv) {
    using namespace rb4;
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    const fs::path folder = fs::path(exe).parent_path();
    OpenLog((folder / "RB4Native.log").string().c_str());
    if (argc < 3) {
        Log("usage: RB4Native.exe <code folder> <game files folder (/app0)>");
        return 2;
    }
    const fs::path game = argv[1];
    g_app0 = argv[2];
    g_data_root = folder / "data";
    Log("/app0 is %s; writable places under %s", g_app0.string().c_str(),
        g_data_root.string().c_str());
    AddVectoredExceptionHandler(1, OnException);

    // Reserve the game's addresses before anything else takes them.
    const char* order[] = {"eboot.bin",           "sce_module/libSceFios2.prx",
                           "sce_module/libc.prx", "sce_module/libSceNpToolkit2.prx",
                           "libfmod.prx",         "libfmodstudio.prx"};
    std::vector<Module> read;
    for (const char* relative : order) {
        std::string error;
        auto m = ReadModule((game / relative).string(), error);
        if (!m) {
            Log("%s", error.c_str());
            return 1;
        }
        read.push_back(std::move(*m));
    }
    RegisterAllImports();
    LinkedImage image = Link(std::move(read), kBase);
    Log("linked %zu modules: %#llx-%#llx, %zu relocations, %zu imports (%zu system C library "
        "calls bound to the game's libc)",
        image.modules.size(), (unsigned long long)image.base, (unsigned long long)image.end,
        image.relocations_applied, image.imports.size(), image.bound_to_libc);

    u8* memory = static_cast<u8*>(VirtualAlloc(reinterpret_cast<void*>(image.base),
                                               image.end - image.base, MEM_RESERVE | MEM_COMMIT,
                                               PAGE_READWRITE));
    if (memory != reinterpret_cast<u8*>(image.base)) {
        Log("cannot map the game at %#llx (error %lu)", (unsigned long long)image.base,
            GetLastError());
        return 1;
    }
    std::memcpy(memory, image.memory.data(), image.memory.size());

    for (const ImportSlot& slot : image.imports) {
        if (slot.library == "<static tls>") {
            Log("static TLS relocation in %s: not supported yet", slot.from_module.c_str());
            continue;
        }
        u64 value = ResolveImport(slot.library, slot.nid, slot.symbol_type);
        if (slot.type == 1) value += slot.addend;  // R_X86_64_64
        std::memcpy(reinterpret_cast<void*>(slot.address), &value, 8);
    }
    Log("imports: %zu functions are stubs that log their first call", StubCount());

    for (PlacedModule& p : image.modules) {
        LoadedModule m;
        m.name = p.module.name;
        m.path = p.module.path;
        m.base = p.base;
        m.size = p.module.size;
        // A .prx's entry is often at its very start (e_entry 0): its start function, which runs
        // its constructors and module_start.
        m.entry = p.base + p.module.entry;
        m.is_executable = p.module.is_executable;
        m.tls_index = p.tls_index;
        if (p.module.tls) {
            m.tls_image = p.module.tls->image;
            m.tls_size = p.module.tls->memsz;
            m.tls_align = p.module.tls->align ? p.module.tls->align : 16;
        }
        m.proc_param = p.module.proc_param ? p.base + p.module.proc_param : 0;
        // Page protections from the segments' flags (PF_X 1, PF_W 2, PF_R 4).
        for (const Segment& s : p.module.segments) {
            const bool x = s.flags & 1, w = s.flags & 2;
            const DWORD protect = x ? (w ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ)
                                    : (w ? PAGE_READWRITE : PAGE_READONLY);
            const u64 start = (p.base + s.vaddr) & ~u64(0xFFF);
            const u64 end = (p.base + s.vaddr + s.memsz + 0xFFF) & ~u64(0xFFF);
            DWORD old = 0;
            // RELRO stays writable for now: relocations into it were applied above.
            if (s.type == 1) VirtualProtect(reinterpret_cast<void*>(start), end - start, protect, &old);
        }
        Log("module %-20s at %#llx, %llu KiB, entry %#llx, TLS %u", m.name.c_str(),
            (unsigned long long)m.base, (unsigned long long)(m.size / 1024),
            (unsigned long long)m.entry, m.tls_index);
        Modules().push_back(std::move(m));
    }
    FlushInstructionCache(GetCurrentProcess(), memory, image.end - image.base);

    // The game's main thread, with a stack like the PS4 gives it.
    HANDLE thread = CreateThread(nullptr, 16 << 20, GameThread, nullptr,
                                 STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    // While the runtime is young the game often waits forever on something not implemented: after
    // a while, say where its main thread is, and stop (RB4NATIVE_TIMEOUT seconds, default 20).
    DWORD timeout_ms = 20000;
    if (const char* value = std::getenv("RB4NATIVE_TIMEOUT")) timeout_ms = DWORD(std::atoi(value)) * 1000;
    if (WaitForSingleObject(thread, timeout_ms) == WAIT_TIMEOUT) {
        SuspendThread(thread);
        CONTEXT context{};
        context.ContextFlags = CONTEXT_FULL;
        GetThreadContext(thread, &context);
        Log("still running after %lu s; the main thread is at %s", timeout_ms / 1000,
            Where(context.Rip).c_str());
        const u64* stack = reinterpret_cast<const u64*>(context.Rsp);
        int shown = 0;
        for (int i = 0; i < 1024 && shown < 12; ++i) {
            MEMORY_BASIC_INFORMATION mbi{};
            if (!VirtualQuery(stack + i, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) break;
            if (ModuleAt(stack[i])) {
                Log("  stack: %s", Where(stack[i]).c_str());
                ++shown;
            }
        }
        LogRecentCalls(GetThreadId(thread), 24);
        Log("stopping");
        ExitProcess(4);
    }
    Log("main thread ended");
    return 0;
}
