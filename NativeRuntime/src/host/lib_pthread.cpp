// Threads and their synchronisation: libkernel's scePthread* and libScePosix's pthread_* / sem_*,
// on Windows threads, mutexes and condition variables. A PS4 handle (ScePthreadMutex, ScePthread,
// ...) is a pointer the game keeps; here it points at the runtime's own object. A null handle
// (the static initializers) is created on first use.

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

#include <windows.h>

#include "errors.h"
#include "imports.h"
#include "log.h"

namespace rb4 {
namespace {

constexpr int kMutexErrorcheck = 1, kMutexRecursive = 2, kMutexNormal = 3, kMutexAdaptive = 4;
constexpr size_t kKeys = 256;

// ---- Threads ---------------------------------------------------------------------------------

struct ThreadAttr {
    u64 stack_size = 0x100000;
    void* stack_address = nullptr;
    s32 detach_state = 0;  // PTHREAD_CREATE_JOINABLE 0, DETACHED 1
    s32 priority = 700;    // SCE_KERNEL_PRIO_FIFO_DEFAULT
    s32 policy = 1;
    s32 inherit = 0;
    u64 affinity = 0x7F;
};

using ThreadEntry = SYSV void* (*)(void*);
using KeyDestructor = SYSV void (*)(void*);

struct Thread {
    HANDLE handle = nullptr;
    DWORD id = 0;
    ThreadEntry entry = nullptr;
    void* argument = nullptr;
    void* result = nullptr;
    std::string name;
    ThreadAttr attr;
    std::atomic<bool> detached{false};
    std::array<void*, kKeys> specific{};
};

struct Key {
    std::atomic<bool> used{false};
    std::atomic<KeyDestructor> destructor{nullptr};
};
std::array<Key, kKeys> g_keys;

thread_local Thread* t_self = nullptr;
SYSV void (*g_thread_dtors)() = nullptr;  // libc's, set by _sceKernelSetThreadDtors

Thread* Self() {
    if (!t_self) {
        // A thread the runtime did not start (the main thread): its object on first use.
        t_self = new Thread;
        t_self->id = GetCurrentThreadId();
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(),
                        &t_self->handle, 0, FALSE, DUPLICATE_SAME_ACCESS);
        t_self->name = "main";
    }
    return t_self;
}

void RunKeyDestructors(Thread* self) {
    for (int round = 0; round < 4; ++round) {
        bool any = false;
        for (size_t k = 0; k < kKeys; ++k) {
            void* value = self->specific[k];
            const KeyDestructor dtor = g_keys[k].destructor.load();
            if (value && dtor && g_keys[k].used) {
                self->specific[k] = nullptr;
                dtor(value);
                any = true;
            }
        }
        if (!any) break;
    }
}

void FinishThread(Thread* self, void* result) {
    self->result = result;
    if (g_thread_dtors) g_thread_dtors();
    RunKeyDestructors(self);
}

DWORD WINAPI ThreadStart(void* parameter) {
    Thread* self = static_cast<Thread*>(parameter);
    t_self = self;
    void* result = self->entry(self->argument);
    FinishThread(self, result);
    return 0;
}

SYSV s32 scePthreadAttrInit(ThreadAttr** attr) {
    *attr = new ThreadAttr;
    return 0;
}
SYSV s32 scePthreadAttrDestroy(ThreadAttr** attr) {
    delete *attr;
    *attr = nullptr;
    return 0;
}
SYSV s32 scePthreadAttrSetstacksize(ThreadAttr** attr, u64 size) {
    (*attr)->stack_size = size;
    return 0;
}
SYSV s32 scePthreadAttrGetstack(ThreadAttr** attr, void** address, u64* size) {
    *address = (*attr)->stack_address;
    *size = (*attr)->stack_size;
    return 0;
}
SYSV s32 scePthreadAttrSetdetachstate(ThreadAttr** attr, s32 state) {
    (*attr)->detach_state = state;
    return 0;
}
SYSV s32 scePthreadAttrGetdetachstate(ThreadAttr** attr, s32* state) {
    *state = (*attr)->detach_state;
    return 0;
}
SYSV s32 scePthreadAttrSetschedparam(ThreadAttr** attr, const s32* param) {
    if (param) (*attr)->priority = *param;
    return 0;
}
SYSV s32 scePthreadAttrSetschedpolicy(ThreadAttr** attr, s32 policy) {
    (*attr)->policy = policy;
    return 0;
}
SYSV s32 scePthreadAttrSetinheritsched(ThreadAttr** attr, s32 inherit) {
    (*attr)->inherit = inherit;
    return 0;
}
SYSV s32 scePthreadAttrSetaffinity(ThreadAttr** attr, u64 mask) {
    (*attr)->affinity = mask;
    return 0;
}
SYSV s32 scePthreadAttrGetaffinity(ThreadAttr** attr, u64* mask) {
    *mask = (*attr)->affinity;
    return 0;
}
// scePthreadAttrGet(thread, attr): a thread's attributes into an initialised attribute object.
SYSV s32 scePthreadAttrGet(Thread* thread, ThreadAttr** attr) {
    **attr = thread->attr;
    return 0;
}

SYSV s32 scePthreadCreate(Thread** out, ThreadAttr** attr, ThreadEntry entry, void* argument,
                          const char* name) {
    Thread* thread = new Thread;
    if (attr && *attr) thread->attr = **attr;
    thread->entry = entry;
    thread->argument = argument;
    thread->name = name ? name : "";
    thread->detached = thread->attr.detach_state == 1;
    // At least 1 MiB: Windows' own code (the runtime's functions) runs on the game's threads.
    const u64 stack = thread->attr.stack_size < 0x100000 ? 0x100000 : thread->attr.stack_size;
    thread->handle = CreateThread(nullptr, SIZE_T(stack), ThreadStart, thread,
                                  STACK_SIZE_PARAM_IS_A_RESERVATION | CREATE_SUSPENDED,
                                  &thread->id);
    if (!thread->handle) {
        delete thread;
        return SceError(kEAGAIN);
    }
    if (!thread->name.empty()) {
        std::wstring wide(thread->name.begin(), thread->name.end());
        SetThreadDescription(thread->handle, wide.c_str());
    }
    *out = thread;
    Log("thread \"%s\" created (%llu KiB stack)", thread->name.c_str(),
        (unsigned long long)(stack / 1024));
    ResumeThread(thread->handle);
    return 0;
}
SYSV s32 pthread_create(Thread** out, ThreadAttr** attr, ThreadEntry entry, void* argument) {
    const s32 result = scePthreadCreate(out, attr, entry, argument, nullptr);
    return result ? kEAGAIN : 0;
}

SYSV Thread* scePthreadSelf() {
    return Self();
}
SYSV s32 scePthreadEqual(Thread* a, Thread* b) {
    return a == b;
}
SYSV s32 scePthreadJoin(Thread* thread, void** result) {
    if (!thread) return SceError(kESRCH);
    WaitForSingleObject(thread->handle, INFINITE);
    if (result) *result = thread->result;
    return 0;
}
SYSV s32 pthread_join(Thread* thread, void** result) {
    return scePthreadJoin(thread, result) ? kESRCH : 0;
}
SYSV s32 scePthreadDetach(Thread* thread) {
    thread->detached = true;
    return 0;
}
SYSV void scePthreadExit(void* result) {
    FinishThread(Self(), result);
    ExitThread(0);
}
SYSV s32 scePthreadCancel(Thread* thread) {
    Log("scePthreadCancel(\"%s\"): not supported, ignored", thread ? thread->name.c_str() : "?");
    return 0;
}
SYSV s32 pthread_cancel(Thread* thread) {
    return scePthreadCancel(thread);
}
SYSV s32 scePthreadYield() {
    SwitchToThread();
    return 0;
}
SYSV s32 sched_yield() {
    SwitchToThread();
    return 0;
}
SYSV s32 scePthreadGetname(Thread* thread, char* name) {
    std::strncpy(name, thread->name.c_str(), 31);
    name[31] = 0;
    return 0;
}
SYSV s32 scePthreadRename(Thread* thread, const char* name) {
    thread->name = name ? name : "";
    return 0;
}
SYSV s32 scePthreadGetprio(Thread* thread, s32* priority) {
    *priority = thread->attr.priority;
    return 0;
}
SYSV s32 scePthreadSetprio(Thread* thread, s32 priority) {
    thread->attr.priority = priority;
    return 0;
}
SYSV s32 scePthreadGetschedparam(Thread* thread, s32* policy, s32* param) {
    if (policy) *policy = thread->attr.policy;
    if (param) *param = thread->attr.priority;
    return 0;
}
SYSV s32 scePthreadSetschedparam(Thread* thread, s32 policy, const s32* param) {
    thread->attr.policy = policy;
    if (param) thread->attr.priority = *param;
    return 0;
}
SYSV s32 pthread_setschedparam(Thread* thread, s32 policy, const s32* param) {
    return scePthreadSetschedparam(thread, policy, param);
}
SYSV s32 scePthreadGetaffinity(Thread* thread, u64* mask) {
    *mask = thread->attr.affinity;
    return 0;
}
SYSV s32 scePthreadSetaffinity(Thread* thread, u64 mask) {
    thread->attr.affinity = mask;
    return 0;
}

// POSIX attributes share the scePthreadAttr objects; they return errno values.
SYSV s32 pthread_attr_init(ThreadAttr** attr) {
    return scePthreadAttrInit(attr);
}
SYSV s32 pthread_attr_setdetachstate(ThreadAttr** attr, s32 state) {
    return scePthreadAttrSetdetachstate(attr, state);
}
SYSV s32 pthread_attr_setschedparam(ThreadAttr** attr, const s32* param) {
    return scePthreadAttrSetschedparam(attr, param);
}
SYSV s32 pthread_attr_setstacksize(ThreadAttr** attr, u64 size) {
    return scePthreadAttrSetstacksize(attr, size);
}

// ---- Thread-specific data ------------------------------------------------------------------

SYSV s32 scePthreadKeyCreate(u32* key, KeyDestructor destructor) {
    for (size_t k = 0; k < kKeys; ++k) {
        bool expected = false;
        if (g_keys[k].used.compare_exchange_strong(expected, true)) {
            g_keys[k].destructor = destructor;
            *key = u32(k);
            return 0;
        }
    }
    return SceError(kEAGAIN);
}
SYSV s32 scePthreadKeyDelete(u32 key) {
    if (key >= kKeys) return SceError(kEINVAL);
    g_keys[key].used = false;
    g_keys[key].destructor = nullptr;
    return 0;
}
SYSV void* scePthreadGetspecific(u32 key) {
    return key < kKeys ? Self()->specific[key] : nullptr;
}
SYSV s32 scePthreadSetspecific(u32 key, void* value) {
    if (key >= kKeys) return SceError(kEINVAL);
    Self()->specific[key] = value;
    return 0;
}

// ---- Once ------------------------------------------------------------------------------------

struct Once {
    std::atomic<s32> state;  // 0 not run, 2 running, 1 done (the FreeBSD values)
    s32 padding;
    void* mutex;
};
SYSV s32 scePthreadOnce(Once* once, SYSV void (*routine)()) {
    if (once->state.load(std::memory_order_acquire) == 1) return 0;
    s32 expected = 0;
    if (once->state.compare_exchange_strong(expected, 2)) {
        routine();
        once->state.store(1, std::memory_order_release);
        return 0;
    }
    while (once->state.load(std::memory_order_acquire) != 1) SwitchToThread();
    return 0;
}

// ---- Mutexes -----------------------------------------------------------------------------------

struct MutexAttr {
    s32 type = kMutexErrorcheck;
    s32 protocol = 0;
    s32 pshared = 0;
};

struct Mutex {
    s32 type = kMutexErrorcheck;
    std::recursive_timed_mutex lock;
    std::atomic<DWORD> owner{0};
    s32 count = 0;
    std::string name;
};

SYSV s32 scePthreadMutexattrInit(MutexAttr** attr) {
    *attr = new MutexAttr;
    return 0;
}
SYSV s32 scePthreadMutexattrDestroy(MutexAttr** attr) {
    delete *attr;
    *attr = nullptr;
    return 0;
}
SYSV s32 scePthreadMutexattrSettype(MutexAttr** attr, s32 type) {
    (*attr)->type = type;
    return 0;
}
SYSV s32 scePthreadMutexattrSetprotocol(MutexAttr** attr, s32 protocol) {
    (*attr)->protocol = protocol;
    return 0;
}
SYSV s32 pthread_mutexattr_init(MutexAttr** attr) {
    return scePthreadMutexattrInit(attr);
}
SYSV s32 pthread_mutexattr_destroy(MutexAttr** attr) {
    return scePthreadMutexattrDestroy(attr);
}
SYSV s32 pthread_mutexattr_settype(MutexAttr** attr, s32 type) {
    return scePthreadMutexattrSettype(attr, type);
}
SYSV s32 pthread_mutexattr_setpshared(MutexAttr** attr, s32 pshared) {
    (*attr)->pshared = pshared;
    return 0;
}

SYSV s32 scePthreadMutexInit(Mutex** out, MutexAttr** attr, const char* name) {
    Mutex* m = new Mutex;
    if (attr && *attr) m->type = (*attr)->type;
    if (name) m->name = name;
    *out = m;
    return 0;
}
SYSV s32 pthread_mutex_init(Mutex** out, MutexAttr** attr) {
    return scePthreadMutexInit(out, attr, nullptr);
}

// The mutex behind a handle; null (PTHREAD_MUTEX_INITIALIZER) or 1 (the adaptive initializer) is
// replaced by a new mutex the first time it is used.
Mutex* GetMutex(Mutex** handle) {
    Mutex* m = *handle;
    if (reinterpret_cast<u64>(m) > 1) return m;
    Mutex* created = new Mutex;
    created->type = m ? kMutexAdaptive : kMutexErrorcheck;
    Mutex* expected = m;
    if (std::atomic_ref<Mutex*>(*handle).compare_exchange_strong(expected, created)) {
        return created;
    }
    delete created;
    return expected;
}

// Locks: timeout_us < 0 waits as long as it takes; 0 with `try_only` does not wait.
s32 LockMutex(Mutex* m, s64 timeout_us, bool try_only) {
    const DWORD self = GetCurrentThreadId();
    if (m->owner.load() == self) {
        if (m->type == kMutexRecursive) {
            ++m->count;
            return 0;
        }
        return try_only ? kEBUSY : kEDEADLK;
    }
    if (try_only) {
        if (!m->lock.try_lock()) return kEBUSY;
    } else if (timeout_us >= 0) {
        if (!m->lock.try_lock_for(std::chrono::microseconds(timeout_us))) return kETIMEDOUT;
    } else {
        m->lock.lock();
    }
    m->owner = self;
    m->count = 1;
    return 0;
}
// The underlying lock is held once while the mutex is owned; `count` counts a recursive
// mutex's levels.
s32 UnlockMutex(Mutex* m) {
    if (m->owner.load() != GetCurrentThreadId()) return kEPERM;
    if (--m->count == 0) {
        m->owner = 0;
        m->lock.unlock();
    }
    return 0;
}

const bool g_trace_mutex = std::getenv("RB4NATIVE_TRACE_MUTEX") != nullptr;

SYSV s32 scePthreadMutexLock(Mutex** handle) {
    Mutex* m = GetMutex(handle);
    if (g_trace_mutex) {
        Log("lock %p -> %p (%s, type %d, owner %lu, count %d)", (void*)handle, (void*)m,
            m->name.c_str(), m->type, m->owner.load(), m->count);
    }
    return SceError(LockMutex(m, -1, false));
}
SYSV s32 scePthreadMutexTrylock(Mutex** handle) {
    return SceError(LockMutex(GetMutex(handle), 0, true));
}
SYSV s32 scePthreadMutexTimedlock(Mutex** handle, u32 usec) {
    return SceError(LockMutex(GetMutex(handle), usec, false));
}
SYSV s32 scePthreadMutexUnlock(Mutex** handle) {
    Mutex* m = GetMutex(handle);
    const s32 result = UnlockMutex(m);
    if (g_trace_mutex) {
        Log("unlock %p -> %p (%s): %d", (void*)handle, (void*)m, m->name.c_str(), result);
    }
    return SceError(result);
}
SYSV s32 scePthreadMutexDestroy(Mutex** handle) {
    if (reinterpret_cast<u64>(*handle) > 1) delete *handle;
    *handle = nullptr;
    return 0;
}
SYSV s32 pthread_mutex_lock(Mutex** handle) {
    return LockMutex(GetMutex(handle), -1, false);
}
SYSV s32 pthread_mutex_unlock(Mutex** handle) {
    return UnlockMutex(GetMutex(handle));
}
SYSV s32 pthread_mutex_destroy(Mutex** handle) {
    return scePthreadMutexDestroy(handle);
}

// ---- Condition variables -------------------------------------------------------------------

struct Cond {
    std::condition_variable_any cv;
};

// Waiting releases the mutex completely (a recursive one too) and takes it back as it was.
struct MutexAdapter {
    Mutex* m;
    s32 saved = 0;
    void unlock() {
        saved = m->count;
        m->count = 0;
        m->owner = 0;
        m->lock.unlock();
    }
    void lock() {
        m->lock.lock();
        m->owner = GetCurrentThreadId();
        m->count = saved;
    }
};

Cond* GetCond(Cond** handle) {
    Cond* c = *handle;
    if (c) return c;
    Cond* created = new Cond;
    Cond* expected = nullptr;
    if (std::atomic_ref<Cond*>(*handle).compare_exchange_strong(expected, created)) return created;
    delete created;
    return expected;
}

s32 WaitCond(Cond* c, Mutex* m, s64 timeout_us) {
    if (m->owner.load() != GetCurrentThreadId()) return kEPERM;
    MutexAdapter adapter{m};
    // condition_variable_any calls unlock() first, then lock() when it wakes.
    struct Lock {
        MutexAdapter& a;
        void lock() { a.lock(); }
        void unlock() { a.unlock(); }
    } lock{adapter};
    if (timeout_us < 0) {
        c->cv.wait(lock);
        return 0;
    }
    return c->cv.wait_for(lock, std::chrono::microseconds(timeout_us)) == std::cv_status::timeout
               ? kETIMEDOUT
               : 0;
}

SYSV s32 scePthreadCondattrInit(void** attr) {
    *attr = nullptr;
    return 0;
}
SYSV s32 scePthreadCondInit(Cond** out, void** attr, const char* name) {
    (void)attr;
    (void)name;
    *out = new Cond;
    return 0;
}
SYSV s32 scePthreadCondDestroy(Cond** handle) {
    delete *handle;
    *handle = nullptr;
    return 0;
}
SYSV s32 scePthreadCondSignal(Cond** handle) {
    GetCond(handle)->cv.notify_one();
    return 0;
}
SYSV s32 scePthreadCondBroadcast(Cond** handle) {
    GetCond(handle)->cv.notify_all();
    return 0;
}
SYSV s32 scePthreadCondWait(Cond** handle, Mutex** mutex) {
    return SceError(WaitCond(GetCond(handle), GetMutex(mutex), -1));
}
SYSV s32 scePthreadCondTimedwait(Cond** handle, Mutex** mutex, u32 usec) {
    return SceError(WaitCond(GetCond(handle), GetMutex(mutex), usec));
}

struct Timespec {
    s64 sec;
    s64 nsec;
};
// POSIX timed waits take an absolute CLOCK_REALTIME time.
s64 MicrosecondsUntil(const Timespec* at) {
    FILETIME ft;
    GetSystemTimePreciseAsFileTime(&ft);
    const u64 now_100ns = (u64(ft.dwHighDateTime) << 32 | ft.dwLowDateTime) - 116444736000000000ULL;
    const s64 now_us = s64(now_100ns / 10);
    const s64 target_us = at->sec * 1000000 + at->nsec / 1000;
    return target_us > now_us ? target_us - now_us : 0;
}

SYSV s32 pthread_condattr_init(void** attr) {
    *attr = nullptr;
    return 0;
}
SYSV s32 pthread_condattr_destroy(void** attr) {
    *attr = nullptr;
    return 0;
}
SYSV s32 pthread_cond_init(Cond** out, void** attr) {
    return scePthreadCondInit(out, attr, nullptr);
}
SYSV s32 pthread_cond_destroy(Cond** handle) {
    return scePthreadCondDestroy(handle);
}
SYSV s32 pthread_cond_signal(Cond** handle) {
    return scePthreadCondSignal(handle);
}
SYSV s32 pthread_cond_broadcast(Cond** handle) {
    return scePthreadCondBroadcast(handle);
}
SYSV s32 pthread_cond_wait(Cond** handle, Mutex** mutex) {
    return WaitCond(GetCond(handle), GetMutex(mutex), -1);
}
SYSV s32 pthread_cond_timedwait(Cond** handle, Mutex** mutex, const Timespec* at) {
    return WaitCond(GetCond(handle), GetMutex(mutex), MicrosecondsUntil(at));
}

// ---- Read/write locks ------------------------------------------------------------------------

struct RwLock {
    SRWLOCK lock = SRWLOCK_INIT;
    std::atomic<DWORD> writer{0};
};
RwLock* GetRwLock(RwLock** handle) {
    RwLock* r = *handle;
    if (r) return r;
    RwLock* created = new RwLock;
    RwLock* expected = nullptr;
    if (std::atomic_ref<RwLock*>(*handle).compare_exchange_strong(expected, created)) return created;
    delete created;
    return expected;
}
SYSV s32 scePthreadRwlockInit(RwLock** out, void** attr, const char* name) {
    (void)attr;
    (void)name;
    *out = new RwLock;
    return 0;
}
SYSV s32 scePthreadRwlockDestroy(RwLock** handle) {
    delete *handle;
    *handle = nullptr;
    return 0;
}
SYSV s32 scePthreadRwlockRdlock(RwLock** handle) {
    AcquireSRWLockShared(&GetRwLock(handle)->lock);
    return 0;
}
SYSV s32 scePthreadRwlockTryrdlock(RwLock** handle) {
    return TryAcquireSRWLockShared(&GetRwLock(handle)->lock) ? 0 : SceError(kEBUSY);
}
SYSV s32 scePthreadRwlockWrlock(RwLock** handle) {
    RwLock* r = GetRwLock(handle);
    AcquireSRWLockExclusive(&r->lock);
    r->writer = GetCurrentThreadId();
    return 0;
}
SYSV s32 scePthreadRwlockTrywrlock(RwLock** handle) {
    RwLock* r = GetRwLock(handle);
    if (!TryAcquireSRWLockExclusive(&r->lock)) return SceError(kEBUSY);
    r->writer = GetCurrentThreadId();
    return 0;
}
SYSV s32 scePthreadRwlockUnlock(RwLock** handle) {
    RwLock* r = GetRwLock(handle);
    if (r->writer.load() == GetCurrentThreadId()) {
        r->writer = 0;
        ReleaseSRWLockExclusive(&r->lock);
    } else {
        ReleaseSRWLockShared(&r->lock);
    }
    return 0;
}

// ---- Semaphores ------------------------------------------------------------------------------

struct Semaphore {
    HANDLE handle = nullptr;
    std::string name;
};

// sceKernelCreateSema(SceKernelSema*, name, attr, initial count, maximum count, options)
SYSV s32 sceKernelCreateSema(Semaphore** out, const char* name, u32 attr, s32 initial, s32 maximum,
                             const void* options) {
    (void)attr;
    (void)options;
    Semaphore* s = new Semaphore;
    s->handle = CreateSemaphoreW(nullptr, initial, maximum, nullptr);
    if (name) s->name = name;
    *out = s;
    return 0;
}
SYSV s32 sceKernelDeleteSema(Semaphore* s) {
    if (!s) return SceError(kESRCH);
    CloseHandle(s->handle);
    delete s;
    return 0;
}
SYSV s32 sceKernelSignalSema(Semaphore* s, s32 count) {
    if (!s) return SceError(kESRCH);
    return ReleaseSemaphore(s->handle, count, nullptr) ? 0 : SceError(kEINVAL);
}
// Waits for `need` counts; `timeout_us` (may be null) is the time left, updated on return.
SYSV s32 sceKernelWaitSema(Semaphore* s, s32 need, u32* timeout_us) {
    if (!s) return SceError(kESRCH);
    const auto start = std::chrono::steady_clock::now();
    for (s32 i = 0; i < need; ++i) {
        DWORD wait = INFINITE;
        if (timeout_us) {
            const s64 spent = std::chrono::duration_cast<std::chrono::microseconds>(
                                  std::chrono::steady_clock::now() - start)
                                  .count();
            const s64 left = s64(*timeout_us) - spent;
            if (left <= 0) {
                *timeout_us = 0;
                return SceError(kETIMEDOUT);
            }
            wait = DWORD((left + 999) / 1000);
        }
        if (WaitForSingleObject(s->handle, wait) == WAIT_TIMEOUT) {
            if (timeout_us) *timeout_us = 0;
            return SceError(kETIMEDOUT);
        }
    }
    return 0;
}

// POSIX unnamed semaphores: the game's sem_t holds the runtime's handle.
SYSV s32 sem_init(HANDLE* sem, s32 pshared, u32 value) {
    (void)pshared;
    *sem = CreateSemaphoreW(nullptr, LONG(value), 0x7FFFFFFF, nullptr);
    return *sem ? 0 : -1;
}
SYSV s32 sem_destroy(HANDLE* sem) {
    CloseHandle(*sem);
    *sem = nullptr;
    return 0;
}
SYSV s32 sem_post(HANDLE* sem) {
    return ReleaseSemaphore(*sem, 1, nullptr) ? 0 : -1;
}
SYSV s32 sem_wait(HANDLE* sem) {
    return WaitForSingleObject(*sem, INFINITE) == WAIT_OBJECT_0 ? 0 : -1;
}
SYSV s32 sem_trywait(HANDLE* sem) {
    if (WaitForSingleObject(*sem, 0) == WAIT_OBJECT_0) return 0;
    SetErrno(kEAGAIN);
    return -1;
}
SYSV s32 sem_timedwait(HANDLE* sem, const Timespec* at) {
    const s64 us = MicrosecondsUntil(at);
    if (WaitForSingleObject(*sem, DWORD((us + 999) / 1000)) == WAIT_OBJECT_0) return 0;
    SetErrno(kETIMEDOUT);
    return -1;
}

// ---- libc's hooks into the thread library ------------------------------------------------------

SYSV s32 _sceKernelSetThreadDtors(SYSV void (*dtors)()) {
    g_thread_dtors = dtors;
    return 0;
}

}  // namespace

void RegisterPthread() {
    RB4_REGISTER(libkernel, "nsYoNRywwNg", scePthreadAttrInit);
    RB4_REGISTER(libkernel, "62KCwEMmzcM", scePthreadAttrDestroy);
    RB4_REGISTER(libkernel, "UTXzJbWhhTE", scePthreadAttrSetstacksize);
    RB4_REGISTER(libkernel, "-quPa4SEJUw", scePthreadAttrGetstack);
    RB4_REGISTER(libkernel, "-Wreprtu0Qs", scePthreadAttrSetdetachstate);
    RB4_REGISTER(libkernel, "JaRMy+QcpeU", scePthreadAttrGetdetachstate);
    RB4_REGISTER(libkernel, "DzES9hQF4f4", scePthreadAttrSetschedparam);
    RB4_REGISTER(libkernel, "4+h9EzwKF4I", scePthreadAttrSetschedpolicy);
    RB4_REGISTER(libkernel, "eXbUSpEaTsA", scePthreadAttrSetinheritsched);
    RB4_REGISTER(libkernel, "3qxgM4ezETA", scePthreadAttrSetaffinity);
    RB4_REGISTER(libkernel, "8+s5BzZjxSg", scePthreadAttrGetaffinity);
    RB4_REGISTER(libkernel, "x1X76arYMxU", scePthreadAttrGet);
    RB4_REGISTER(libkernel, "6UgtwV+0zb4", scePthreadCreate);
    RB4_REGISTER(libScePosix, "OxhIB8LB-PQ", pthread_create);
    RB4_REGISTER(libkernel, "aI+OeCz8xrQ", scePthreadSelf);
    RB4_REGISTER(libkernel, "3PtV6p3QNX4", scePthreadEqual);
    RB4_REGISTER(libkernel, "onNY9Byn-W8", scePthreadJoin);
    RB4_REGISTER(libScePosix, "h9CcP3J0oVM", pthread_join);
    RB4_REGISTER(libkernel, "4qGrR6eoP9Y", scePthreadDetach);
    RB4_REGISTER(libkernel, "3kg7rT0NQIs", scePthreadExit);
    RB4_REGISTER(libkernel, "qBDmpCyGssE", scePthreadCancel);
    RB4_REGISTER(libScePosix, "0D4-FVvEikw", pthread_cancel);
    RB4_REGISTER(libkernel, "T72hz6ffq08", scePthreadYield);
    RB4_REGISTER(libkernel, "6XG4B33N09g", sched_yield);
    RB4_REGISTER(libkernel, "How7B8Oet6k", scePthreadGetname);
    RB4_REGISTER(libkernel, "GBUY7ywdULE", scePthreadRename);
    RB4_REGISTER(libkernel, "1tKyG7RlMJo", scePthreadGetprio);
    RB4_REGISTER(libkernel, "W0Hpm2X0uPE", scePthreadSetprio);
    RB4_REGISTER(libkernel, "P41kTWUS3EI", scePthreadGetschedparam);
    RB4_REGISTER(libkernel, "oIRFTjoILbg", scePthreadSetschedparam);
    RB4_REGISTER(libScePosix, "Xs9hdiD7sAA", pthread_setschedparam);
    RB4_REGISTER(libkernel, "rcrVFJsQWRY", scePthreadGetaffinity);
    RB4_REGISTER(libkernel, "bt3CTBKmGyI", scePthreadSetaffinity);
    RB4_REGISTER(libScePosix, "wtkt-teR1so", pthread_attr_init);
    RB4_REGISTER(libScePosix, "E+tyo3lp5Lw", pthread_attr_setdetachstate);
    RB4_REGISTER(libScePosix, "euKRgm0Vn2M", pthread_attr_setschedparam);
    RB4_REGISTER(libScePosix, "2Q0z6rnBrTE", pthread_attr_setstacksize);
    RB4_REGISTER(libkernel, "geDaqgH9lTg", scePthreadKeyCreate);
    RB4_REGISTER(libkernel, "PrdHuuDekhY", scePthreadKeyDelete);
    RB4_REGISTER(libkernel, "eoht7mQOCmo", scePthreadGetspecific);
    RB4_REGISTER(libkernel, "+BzXYkqYeLE", scePthreadSetspecific);
    RB4_REGISTER(libkernel, "14bOACANTBo", scePthreadOnce);
    RB4_REGISTER(libkernel, "F8bUHwAG284", scePthreadMutexattrInit);
    RB4_REGISTER(libkernel, "smWEktiyyG0", scePthreadMutexattrDestroy);
    RB4_REGISTER(libkernel, "iMp8QpE+XO4", scePthreadMutexattrSettype);
    RB4_REGISTER(libkernel, "1FGvU0i9saQ", scePthreadMutexattrSetprotocol);
    RB4_REGISTER(libScePosix, "dQHWEsJtoE4", pthread_mutexattr_init);
    RB4_REGISTER(libScePosix, "HF7lK46xzjY", pthread_mutexattr_destroy);
    RB4_REGISTER(libScePosix, "mDmgMOGVUqg", pthread_mutexattr_settype);
    RB4_REGISTER(libScePosix, "EXv3ztGqtDM", pthread_mutexattr_setpshared);
    RB4_REGISTER(libkernel, "cmo1RIYva9o", scePthreadMutexInit);
    RB4_REGISTER(libScePosix, "ttHNfU+qDBU", pthread_mutex_init);
    RB4_REGISTER(libkernel, "9UK1vLZQft4", scePthreadMutexLock);
    RB4_REGISTER(libkernel, "upoVrzMHFeE", scePthreadMutexTrylock);
    RB4_REGISTER(libkernel, "IafI2PxcPnQ", scePthreadMutexTimedlock);
    RB4_REGISTER(libkernel, "tn3VlD0hG60", scePthreadMutexUnlock);
    RB4_REGISTER(libkernel, "2Of0f+3mhhE", scePthreadMutexDestroy);
    RB4_REGISTER(libScePosix, "7H0iTOciTLo", pthread_mutex_lock);
    RB4_REGISTER(libScePosix, "2Z+PpY6CaJg", pthread_mutex_unlock);
    RB4_REGISTER(libScePosix, "ltCfaGr2JGE", pthread_mutex_destroy);
    RB4_REGISTER(libkernel, "m5-2bsNfv7s", scePthreadCondattrInit);
    RB4_REGISTER(libkernel, "2Tb92quprl0", scePthreadCondInit);
    RB4_REGISTER(libkernel, "g+PZd2hiacg", scePthreadCondDestroy);
    RB4_REGISTER(libkernel, "kDh-NfxgMtE", scePthreadCondSignal);
    RB4_REGISTER(libkernel, "JGgj7Uvrl+A", scePthreadCondBroadcast);
    RB4_REGISTER(libkernel, "WKAXJ4XBPQ4", scePthreadCondWait);
    RB4_REGISTER(libkernel, "BmMjYxmew1w", scePthreadCondTimedwait);
    RB4_REGISTER(libScePosix, "mKoTx03HRWA", pthread_condattr_init);
    RB4_REGISTER(libScePosix, "dJcuQVn6-Iw", pthread_condattr_destroy);
    RB4_REGISTER(libScePosix, "0TyVk4MSLt0", pthread_cond_init);
    RB4_REGISTER(libScePosix, "RXXqi4CtF8w", pthread_cond_destroy);
    RB4_REGISTER(libScePosix, "2MOy+rUfuhQ", pthread_cond_signal);
    RB4_REGISTER(libScePosix, "mkx2fVhNMsg", pthread_cond_broadcast);
    RB4_REGISTER(libScePosix, "Op8TBGY5KHg", pthread_cond_wait);
    RB4_REGISTER(libScePosix, "27bAgiJmOh0", pthread_cond_timedwait);
    RB4_REGISTER(libkernel, "6ULAa0fq4jA", scePthreadRwlockInit);
    RB4_REGISTER(libkernel, "BB+kb08Tl9A", scePthreadRwlockDestroy);
    RB4_REGISTER(libkernel, "Ox9i0c7L5w0", scePthreadRwlockRdlock);
    RB4_REGISTER(libkernel, "XD3mDeybCnk", scePthreadRwlockTryrdlock);
    RB4_REGISTER(libkernel, "mqdNorrB+gI", scePthreadRwlockWrlock);
    RB4_REGISTER(libkernel, "bIHoZCTomsI", scePthreadRwlockTrywrlock);
    RB4_REGISTER(libkernel, "+L98PIbGttk", scePthreadRwlockUnlock);
    RB4_REGISTER(libkernel, "188x57JYp0g", sceKernelCreateSema);
    RB4_REGISTER(libkernel, "R1Jvn8bSCW8", sceKernelDeleteSema);
    RB4_REGISTER(libkernel, "4czppHBiriw", sceKernelSignalSema);
    RB4_REGISTER(libkernel, "Zxa0VhQVTsk", sceKernelWaitSema);
    RB4_REGISTER(libScePosix, "pDuPEf3m4fI", sem_init);
    RB4_REGISTER(libScePosix, "cDW233RAwWo", sem_destroy);
    RB4_REGISTER(libScePosix, "IKP8typ0QUk", sem_post);
    RB4_REGISTER(libScePosix, "YCV5dGGBcCo", sem_wait);
    RB4_REGISTER(libScePosix, "WBWzsRifCEA", sem_trywait);
    RB4_REGISTER(libScePosix, "w5IHyvahg-o", sem_timedwait);
    RB4_REGISTER(libkernel, "rNhWz+lvOMU", _sceKernelSetThreadDtors);
}

}  // namespace rb4
