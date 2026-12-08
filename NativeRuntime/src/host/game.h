// The game as the runtime loaded it: its modules, where they are, their TLS templates.

#pragma once

#include <string>
#include <vector>

#include "sysv.h"

namespace rb4 {

struct LoadedModule {
    std::string name;
    std::string path;
    u64 base = 0;
    u64 size = 0;
    u64 entry = 0;  // absolute
    bool is_executable = false;
    bool started = false;
    // TLS: index (1-based, 0 = none), initialised bytes and total size.
    u32 tls_index = 0;
    std::vector<u8> tls_image;
    u64 tls_size = 0;
    u64 tls_align = 16;
    u64 proc_param = 0;  // absolute (executable)
};

std::vector<LoadedModule>& Modules();
/// The module an address is in, or null.
const LoadedModule* ModuleAt(u64 address);

}  // namespace rb4
