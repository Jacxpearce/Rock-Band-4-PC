// PS4 error values: POSIX functions return FreeBSD errno numbers, sce* functions return
// 0x80020000 + the errno number (SCE_KERNEL_ERROR_*).

#pragma once

#include "sysv.h"

namespace rb4 {

enum Errno : s32 {
    kEPERM = 1,
    kENOENT = 2,
    kESRCH = 3,
    kEINTR = 4,
    kEIO = 5,
    kEBADF = 9,
    kEDEADLK = 11,
    kENOMEM = 12,
    kEACCES = 13,
    kEFAULT = 14,
    kEBUSY = 16,
    kEEXIST = 17,
    kENOTDIR = 20,
    kEISDIR = 21,
    kEINVAL = 22,
    kEMFILE = 24,
    kENOSPC = 28,
    kESPIPE = 29,
    kERANGE = 34,
    kEAGAIN = 35,
    kENOSYS = 78,
    kETIMEDOUT = 60,
    kENOTEMPTY = 66,
};

constexpr s32 SceError(s32 posix_errno) {
    return posix_errno == 0 ? 0 : s32(0x80020000u + u32(posix_errno));
}

/// The calling thread's errno as the game reads it (__error()).
s32* ErrnoLocation();
inline void SetErrno(s32 value) {
    *ErrnoLocation() = value;
}

}  // namespace rb4
