// libkernel: the first functions the game needs to start. Each is written from what the PS4 API
// is documented or observed to do.

#include <cstdlib>
#include <cstring>
#include <vector>

#include <windows.h>

#include "game.h"
#include "imports.h"
#include "log.h"

namespace rb4 {
namespace {

// ---- TLS: the standard x86-64 dynamic model. The game asks for (module, offset) and gets the
// address of that offset in this thread's copy of the module's TLS block.

struct TlsIndex {
    u64 module;
    u64 offset;
};

thread_local std::vector<u8*> t_blocks;

SYSV void* __tls_get_addr(const TlsIndex* index) {
    const u64 module = index->module;
    if (t_blocks.size() <= module) t_blocks.resize(module + 1, nullptr);
    if (!t_blocks[module]) {
        for (const LoadedModule& m : Modules()) {
            if (m.tls_index == module) {
                u8* block = static_cast<u8*>(_aligned_malloc(m.tls_size ? m.tls_size : 16,
                                                             m.tls_align < 16 ? 16 : m.tls_align));
                std::memset(block, 0, m.tls_size);
                std::memcpy(block, m.tls_image.data(), m.tls_image.size());
                t_blocks[module] = block;
            }
        }
        if (!t_blocks[module]) {
            Log("__tls_get_addr: no module with TLS index %llu", (unsigned long long)module);
            return nullptr;
        }
    }
    return t_blocks[module] + index->offset;
}

// ---- Process and modules

SYSV s32 sceKernelIsNeoMode() {
    return 0;  // a standard PS4, not a Pro
}

SYSV void* sceKernelGetProcParam() {
    for (const LoadedModule& m : Modules()) {
        if (m.is_executable) return reinterpret_cast<void*>(m.proc_param);
    }
    return nullptr;
}

u64 g_stack_chk_guard = 0x2B992DDFA23249D6ULL;

SYSV void __stack_chk_fail() {
    Log("__stack_chk_fail: the game found its stack overwritten");
    std::abort();
}

// int sceKernelLoadStartModule(const char* path, size_t args, const void* argp, u32 flags,
//                              const void* option, int* result): the runtime linked every module
// already; this runs the module's start function the first time and returns its id.
SYSV s32 sceKernelLoadStartModule(const char* path, u64 args, const void* argp, u32 flags,
                                  const void* option, s32* result) {
    (void)flags;
    (void)option;
    const std::string wanted = path ? path : "";
    const std::string file = wanted.substr(wanted.find_last_of('/') + 1);
    auto& modules = Modules();
    for (size_t i = 0; i < modules.size(); ++i) {
        LoadedModule& m = modules[i];
        const std::string own = m.path.substr(m.path.find_last_of("/\\") + 1);
        if (_stricmp(own.c_str(), file.c_str()) == 0) {
            s32 status = 0;
            if (!m.started && m.entry) {
                m.started = true;
                // A .prx's start: (args, argp, then) runs its constructors, then `then(args, argp)` if given,
        // else its own module_start.
        using Start = SYSV s32 (*)(u64, const void*, void*);
                status = reinterpret_cast<Start>(m.entry)(args, argp, nullptr);
            }
            Log("sceKernelLoadStartModule(%s): module %zu, start returned %d", wanted.c_str(), i,
                status);
            if (result) *result = status;
            return s32(i + 1);
        }
    }
    Log("sceKernelLoadStartModule(%s): not one of the game's modules", wanted.c_str());
    return s32(0x80020002);  // SCE_KERNEL_ERROR_ENOENT
}

// sceLibcHeapGetTraceInfo(info): libc's heap asks where to keep its trace data. libc reads two
// pointers back (at +0x10 and +0x18) and writes through them, so they point at storage of the
// runtime's; the flags (at +0xC) stay 0: no heap tracing.
struct HeapTraceInfo {
    u64 size;
    u32 flags0;
    u32 flags1;
    u64* data0;
    u64* data1;
};
u64 g_heap_trace[2][64] = {};
SYSV s32 sceLibcHeapGetTraceInfo(HeapTraceInfo* info) {
    info->data0 = g_heap_trace[0];
    info->data1 = g_heap_trace[1];
    return 0;
}

}  // namespace

void RegisterKernel() {
    RB4_REGISTER(libSceLibcInternalExt, "NWtTN10cJzE", sceLibcHeapGetTraceInfo);
    RB4_REGISTER(libkernel, "vNe1w4diLCs", __tls_get_addr);
    RB4_REGISTER(libkernel, "WslcK1FQcGI", sceKernelIsNeoMode);
    RB4_REGISTER(libkernel, "959qrazPIrg", sceKernelGetProcParam);
    RB4_REGISTER(libkernel, "Ou3iL1abvng", __stack_chk_fail);
    RB4_REGISTER(libkernel, "wzvqT4UqKX8", sceKernelLoadStartModule);
    RegisterImport("libkernel", "f7uOxY9mM1U", "__stack_chk_guard", &g_stack_chk_guard);
}

}  // namespace rb4
