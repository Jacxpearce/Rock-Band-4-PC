// errno and time: __error, clocks, sleeping.

#include <chrono>
#include <thread>

#include <intrin.h>

#include <windows.h>

#include "errors.h"
#include "imports.h"

namespace rb4 {

thread_local s32 t_errno = 0;
s32* ErrnoLocation() {
    return &t_errno;
}

namespace {

struct Timespec {
    s64 sec;
    s64 nsec;
};
struct Timeval {
    s64 sec;
    s64 usec;
};

u64 Counter() {
    LARGE_INTEGER value;
    QueryPerformanceCounter(&value);
    return u64(value.QuadPart);
}
u64 CounterFrequency() {
    static const u64 frequency = [] {
        LARGE_INTEGER value;
        QueryPerformanceFrequency(&value);
        return u64(value.QuadPart);
    }();
    return frequency;
}
const u64 g_start = Counter();

// Microseconds since 1970 (UTC).
s64 NowMicroseconds() {
    FILETIME ft;
    GetSystemTimePreciseAsFileTime(&ft);
    const u64 t = (u64(ft.dwHighDateTime) << 32 | ft.dwLowDateTime) - 116444736000000000ULL;
    return s64(t / 10);
}

SYSV s32* __error() {
    return ErrnoLocation();
}

// The process's time in microseconds, and its counter.
SYSV u64 sceKernelGetProcessTime() {
    return (Counter() - g_start) * 1000000 / CounterFrequency();
}
SYSV u64 sceKernelGetProcessTimeCounter() {
    return Counter() - g_start;
}
SYSV u64 sceKernelGetProcessTimeCounterFrequency() {
    return CounterFrequency();
}
SYSV u64 sceKernelGetTscFrequency() {
    // The game reads rdtsc itself: measure this CPU's timestamp counter once.
    static const u64 frequency = [] {
        const u64 c0 = Counter();
        const u64 t0 = __rdtsc();
        Sleep(50);
        const u64 c1 = Counter();
        const u64 t1 = __rdtsc();
        return (t1 - t0) * CounterFrequency() / (c1 - c0);
    }();
    return frequency;
}

// clock ids (FreeBSD): REALTIME 0, MONOTONIC 4, and others treated as MONOTONIC.
s32 ClockGettime(s32 clock, Timespec* out) {
    if (clock == 0) {
        const s64 us = NowMicroseconds();
        out->sec = us / 1000000;
        out->nsec = (us % 1000000) * 1000;
    } else {
        const u64 c = Counter();
        out->sec = s64(c / CounterFrequency());
        out->nsec = s64((c % CounterFrequency()) * 1000000000 / CounterFrequency());
    }
    return 0;
}
SYSV s32 clock_gettime(s32 clock, Timespec* out) {
    return ClockGettime(clock, out);
}
SYSV s32 sceKernelClockGettime(s32 clock, Timespec* out) {
    return ClockGettime(clock, out);
}
SYSV s32 gettimeofday(Timeval* out, void* zone) {
    (void)zone;
    const s64 us = NowMicroseconds();
    out->sec = us / 1000000;
    out->usec = us % 1000000;
    return 0;
}
SYSV s32 sceKernelGettimeofday(Timeval* out) {
    return gettimeofday(out, nullptr);
}

void SleepMicroseconds(s64 us) {
    if (us <= 0) {
        SwitchToThread();
        return;
    }
    std::this_thread::sleep_for(std::chrono::microseconds(us));
}
SYSV s32 sceKernelUsleep(u32 us) {
    SleepMicroseconds(us);
    return 0;
}
SYSV s32 usleep(u32 us) {
    SleepMicroseconds(us);
    return 0;
}
SYSV s32 nanosleep(const Timespec* time, Timespec* remaining) {
    SleepMicroseconds(time->sec * 1000000 + time->nsec / 1000);
    if (remaining) *remaining = {0, 0};
    return 0;
}

}  // namespace

void RegisterTime() {
    RB4_REGISTER(libkernel, "9BcDykPmo1I", __error);
    RB4_REGISTER(libkernel, "4J2sUJmuHZQ", sceKernelGetProcessTime);
    RB4_REGISTER(libkernel, "fgxnMeTNUtY", sceKernelGetProcessTimeCounter);
    RB4_REGISTER(libkernel, "BNowx2l588E", sceKernelGetProcessTimeCounterFrequency);
    RB4_REGISTER(libkernel, "1j3S3n-tTW4", sceKernelGetTscFrequency);
    RB4_REGISTER(libkernel, "lLMT9vJAck0", clock_gettime);
    RegisterImport("libScePosix", "lLMT9vJAck0", "clock_gettime",
                   reinterpret_cast<void*>(&clock_gettime));
    RB4_REGISTER(libkernel, "QBi7HCK03hw", sceKernelClockGettime);
    RB4_REGISTER(libkernel, "n88vx3C5nW8", gettimeofday);
    RegisterImport("libScePosix", "n88vx3C5nW8", "gettimeofday",
                   reinterpret_cast<void*>(&gettimeofday));
    RB4_REGISTER(libkernel, "ejekcaNQNq0", sceKernelGettimeofday);
    RB4_REGISTER(libkernel, "1jfXLRVzisc", sceKernelUsleep);
    RB4_REGISTER(libScePosix, "QcteRwbsnV0", usleep);
    RB4_REGISTER(libkernel, "yS8U2TGCe1A", nanosleep);
    RegisterImport("libScePosix", "yS8U2TGCe1A", "nanosleep", reinterpret_cast<void*>(&nanosleep));
    RegisterImport("libkernel", "NhpspxdjEKU", "_nanosleep", reinterpret_cast<void*>(&nanosleep));
}

}  // namespace rb4
