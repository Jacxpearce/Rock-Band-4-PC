// The game's code follows the System V x86-64 calling convention (arguments in rdi, rsi, rdx, rcx,
// r8, r9); Windows code follows Microsoft's. Every function the game calls into the runtime is
// declared with SYSV, which clang-cl supports.

#pragma once

#include <cstdint>

#if defined(__clang__) || defined(__GNUC__)
#define SYSV __attribute__((sysv_abi))
#else
#error "The runtime needs clang-cl (or clang/gcc): MSVC cannot call System V functions."
#endif

namespace rb4 {
using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;
using s8 = int8_t;
using s16 = int16_t;
using s32 = int32_t;
using s64 = int64_t;
}  // namespace rb4
