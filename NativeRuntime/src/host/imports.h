// The PS4 system functions the runtime implements, by library and NID, and what the game gets for
// the others: a small piece of code per function that logs its first call and returns 0, so the
// log shows, in order, what the game needs next.

#pragma once

#include <string>

#include "sysv.h"

namespace rb4 {

/// Registers an implementation (a SYSV function, or a variable for a data import).
void RegisterImport(const char* library, const char* nid, const char* name, void* address);

/// What a slot of the game gets: the implementation, or else a logging stub (functions) or a
/// zeroed block (variables). `symbol_type` is the ELF symbol type (1 object, 2 function).
u64 ResolveImport(const std::string& library, const std::string& nid, int symbol_type);

/// How many imports were stubs, for the log.
size_t StubCount();

/// Logs the last calls into the runtime (of one thread, or all with 0), newest first.
void LogRecentCalls(u32 thread, size_t count);

/// Registers everything in src/host/lib_*.cpp; call once before linking.
void RegisterAllImports();

}  // namespace rb4

/// In a lib_*.cpp: REGISTER(libkernel, "vNe1w4diLCs", __tls_get_addr) with a SYSV function of
/// that name in scope.
#define RB4_REGISTER(library, nid, function) \
    ::rb4::RegisterImport(#library, nid, #function, reinterpret_cast<void*>(&function))
