// Files: the PS4's paths (/app0 the game's files, /download0, /temp0, /data...) on folders of
// this PC, and the file functions of libkernel (sceKernelOpen...) and POSIX (open, read...).

#include <atomic>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <windows.h>

#include "errors.h"
#include "imports.h"
#include "log.h"

namespace fs = std::filesystem;

namespace rb4 {

// Set by main: the folder /app0 is (the installed game), and where the writable ones live.
fs::path g_app0;
fs::path g_data_root;

namespace {

constexpr s32 O_WRONLY = 1, O_RDWR = 2, O_ACCMODE = 3, O_APPEND = 8, O_CREAT = 0x200,
              O_TRUNC = 0x400, O_EXCL = 0x800, O_DIRECTORY = 0x20000;

struct File {
    HANDLE handle = INVALID_HANDLE_VALUE;
    s64 position = 0;
    bool append = false;
    bool directory = false;
    std::string guest_path;
    fs::path host_path;
    std::vector<u8> listing;  // a directory's entries as dirent records
    size_t listing_position = 0;
};

std::mutex g_mutex;
std::map<s32, std::shared_ptr<File>> g_files;
s32 g_next_fd = 3;  // 0-2 are the standard streams

// The host path of a guest path, or empty if the runtime does not know that place.
fs::path HostPath(const std::string& guest) {
    std::string path = guest;
    for (char& c : path) {
        if (c == '\\') c = '/';
    }
    auto under = [&](const char* prefix) -> const char* {
        const size_t n = std::strlen(prefix);
        if (path.compare(0, n, prefix) == 0 && (path.size() == n || path[n] == '/')) {
            return path.c_str() + n;
        }
        return nullptr;
    };
    auto join = [](const fs::path& root, const char* rest) {
        while (*rest == '/') ++rest;
        return root / fs::u8path(rest);
    };
    if (const char* rest = under("/app0")) return join(g_app0, rest);
    if (const char* rest = under("/hostapp")) return join(g_app0, rest);
    for (const char* mount : {"/download0", "/temp0", "/temp", "/data", "/savedata0", "/addcont"}) {
        if (const char* rest = under(mount)) return join(g_data_root / (mount + 1), rest);
    }
    return {};
}

std::shared_ptr<File> Get(s32 fd) {
    std::lock_guard lock(g_mutex);
    auto it = g_files.find(fd);
    return it == g_files.end() ? nullptr : it->second;
}

s32 ErrnoFromWin32(DWORD error) {
    switch (error) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
        return kENOENT;
    case ERROR_ACCESS_DENIED:
        return kEACCES;
    case ERROR_FILE_EXISTS:
    case ERROR_ALREADY_EXISTS:
        return kEEXIST;
    case ERROR_DIR_NOT_EMPTY:
        return kENOTEMPTY;
    case ERROR_DISK_FULL:
        return kENOSPC;
    default:
        return kEIO;
    }
}

// FreeBSD's dirent: fileno, record length, type, name length, name (records 4-byte aligned).
void AppendDirent(std::vector<u8>& out, const std::string& name, bool directory, u32 fileno) {
    const u16 length = u16((8 + name.size() + 1 + 3) & ~size_t(3));
    const size_t at = out.size();
    out.resize(at + length, 0);
    std::memcpy(&out[at], &fileno, 4);
    std::memcpy(&out[at + 4], &length, 2);
    out[at + 6] = directory ? 4 : 8;  // DT_DIR, DT_REG
    out[at + 7] = u8(name.size());
    std::memcpy(&out[at + 8], name.data(), name.size());
}

// Opens a file or directory; a file descriptor or a negative errno.
s32 Open(const char* guest_path, s32 flags, s32 mode) {
    (void)mode;
    const std::string guest = guest_path ? guest_path : "";
    const fs::path host = HostPath(guest);
    if (host.empty()) {
        Log("open %s: a place the runtime does not know", guest.c_str());
        return -kENOENT;
    }
    auto file = std::make_shared<File>();
    file->guest_path = guest;
    file->host_path = host;
    std::error_code ec;
    if (fs::is_directory(host, ec)) {
        file->directory = true;
        AppendDirent(file->listing, ".", true, 1);
        AppendDirent(file->listing, "..", true, 2);
        u32 fileno = 3;
        for (const auto& entry : fs::directory_iterator(host, ec)) {
            const std::u8string name = entry.path().filename().u8string();
            AppendDirent(file->listing, std::string(name.begin(), name.end()), entry.is_directory(),
                         fileno++);
        }
    } else {
        if (flags & O_DIRECTORY) return -kENOTDIR;
        const s32 access = flags & O_ACCMODE;
        const DWORD desired = access == O_WRONLY ? GENERIC_WRITE
                              : access == O_RDWR ? GENERIC_READ | GENERIC_WRITE
                                                 : GENERIC_READ;
        DWORD disposition = OPEN_EXISTING;
        if (flags & O_CREAT) {
            disposition = (flags & O_EXCL) ? CREATE_NEW : (flags & O_TRUNC) ? CREATE_ALWAYS : OPEN_ALWAYS;
            fs::create_directories(host.parent_path(), ec);
        } else if (flags & O_TRUNC) {
            disposition = TRUNCATE_EXISTING;
        }
        file->handle = CreateFileW(host.c_str(), desired,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                   disposition, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file->handle == INVALID_HANDLE_VALUE) return -ErrnoFromWin32(GetLastError());
        file->append = flags & O_APPEND;
    }
    std::lock_guard lock(g_mutex);
    const s32 fd = g_next_fd++;
    g_files[fd] = file;
    return fd;
}

s32 Close(s32 fd) {
    std::shared_ptr<File> file;
    {
        std::lock_guard lock(g_mutex);
        auto it = g_files.find(fd);
        if (it == g_files.end()) return -kEBADF;
        file = it->second;
        g_files.erase(it);
    }
    if (file->handle != INVALID_HANDLE_VALUE) CloseHandle(file->handle);
    return 0;
}

// Reads at `offset` (or the file's position when offset < 0, which then moves).
s64 Read(s32 fd, void* buffer, u64 size, s64 offset) {
    if (fd >= 0 && fd <= 2) return 0;
    auto file = Get(fd);
    if (!file) return -kEBADF;
    if (file->directory) return -kEISDIR;
    const s64 at = offset < 0 ? file->position : offset;
    OVERLAPPED overlapped{};
    overlapped.Offset = DWORD(at);
    overlapped.OffsetHigh = DWORD(u64(at) >> 32);
    DWORD done = 0;
    if (!ReadFile(file->handle, buffer, DWORD(size), &done, &overlapped) &&
        GetLastError() != ERROR_HANDLE_EOF) {
        return -ErrnoFromWin32(GetLastError());
    }
    if (offset < 0) file->position = at + done;
    return done;
}

s64 Write(s32 fd, const void* buffer, u64 size, s64 offset) {
    if (fd == 1 || fd == 2) {
        std::string text(static_cast<const char*>(buffer), size);
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
        Log("game: %s", text.c_str());
        return s64(size);
    }
    auto file = Get(fd);
    if (!file) return -kEBADF;
    s64 at = offset < 0 ? file->position : offset;
    if (file->append && offset < 0) {
        LARGE_INTEGER length;
        GetFileSizeEx(file->handle, &length);
        at = length.QuadPart;
    }
    OVERLAPPED overlapped{};
    overlapped.Offset = DWORD(at);
    overlapped.OffsetHigh = DWORD(u64(at) >> 32);
    DWORD done = 0;
    if (!WriteFile(file->handle, buffer, DWORD(size), &done, &overlapped)) {
        return -ErrnoFromWin32(GetLastError());
    }
    if (offset < 0) file->position = at + done;
    return done;
}

s64 Seek(s32 fd, s64 offset, s32 whence) {
    auto file = Get(fd);
    if (!file) return -kEBADF;
    s64 base = 0;
    if (whence == 1) {
        base = file->position;
    } else if (whence == 2) {
        LARGE_INTEGER length{};
        if (file->handle != INVALID_HANDLE_VALUE) GetFileSizeEx(file->handle, &length);
        base = length.QuadPart;
    } else if (whence != 0) {
        return -kEINVAL;
    }
    if (base + offset < 0) return -kEINVAL;
    file->position = base + offset;
    return file->position;
}

struct Timespec {
    s64 sec;
    s64 nsec;
};
struct Stat {
    u32 dev;
    u32 ino;
    u16 mode;
    u16 nlink;
    u32 uid;
    u32 gid;
    u32 rdev;
    Timespec atime;
    Timespec mtime;
    Timespec ctime;
    s64 size;
    s64 blocks;
    u32 blksize;
    u32 flags;
    u32 gen;
    s32 lspare;
    Timespec birthtime;
};
static_assert(sizeof(Stat) == 120);

s32 StatPath(const fs::path& host, Stat* out) {
    std::memset(out, 0, sizeof(*out));
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(host.c_str(), GetFileExInfoStandard, &data)) {
        return -ErrnoFromWin32(GetLastError());
    }
    const bool directory = data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
    out->mode = directory ? 0040777 : 0100666;
    out->nlink = 1;
    out->size = directory ? 0 : s64(u64(data.nFileSizeHigh) << 32 | data.nFileSizeLow);
    out->blksize = 0x10000;
    out->blocks = (out->size + 511) / 512;
    auto convert = [](const FILETIME& ft) {
        const u64 t = (u64(ft.dwHighDateTime) << 32 | ft.dwLowDateTime) - 116444736000000000ULL;
        return Timespec{s64(t / 10000000), s64(t % 10000000) * 100};
    };
    out->atime = convert(data.ftLastAccessTime);
    out->mtime = convert(data.ftLastWriteTime);
    out->ctime = out->mtime;
    out->birthtime = convert(data.ftCreationTime);
    return 0;
}

// ---- sceKernel* (SCE errors) ---------------------------------------------------------------

s32 Sce(s64 result) {
    return result < 0 ? SceError(s32(-result)) : s32(result);
}

SYSV s32 sceKernelOpen(const char* path, s32 flags, s32 mode) {
    const s32 fd = Open(path, flags, mode);
    if (fd < 0) Log("sceKernelOpen(%s): errno %d", path, -fd);
    return Sce(fd);
}
SYSV s32 sceKernelClose(s32 fd) {
    return Sce(Close(fd));
}
SYSV s64 sceKernelRead(s32 fd, void* buffer, u64 size) {
    const s64 r = Read(fd, buffer, size, -1);
    return r < 0 ? SceError(s32(-r)) : r;
}
SYSV s64 sceKernelPread(s32 fd, void* buffer, u64 size, s64 offset) {
    const s64 r = Read(fd, buffer, size, offset);
    return r < 0 ? SceError(s32(-r)) : r;
}
SYSV s64 sceKernelWrite(s32 fd, const void* buffer, u64 size) {
    const s64 r = Write(fd, buffer, size, -1);
    return r < 0 ? SceError(s32(-r)) : r;
}
SYSV s64 sceKernelPwrite(s32 fd, const void* buffer, u64 size, s64 offset) {
    const s64 r = Write(fd, buffer, size, offset);
    return r < 0 ? SceError(s32(-r)) : r;
}
SYSV s64 sceKernelLseek(s32 fd, s64 offset, s32 whence) {
    const s64 r = Seek(fd, offset, whence);
    return r < 0 ? SceError(s32(-r)) : r;
}
SYSV s32 sceKernelStat(const char* path, Stat* out) {
    const fs::path host = HostPath(path ? path : "");
    if (host.empty()) return SceError(kENOENT);
    return Sce(StatPath(host, out));
}
SYSV s32 sceKernelFstat(s32 fd, Stat* out) {
    auto file = Get(fd);
    if (!file) return SceError(kEBADF);
    return Sce(StatPath(file->host_path, out));
}
SYSV s32 sceKernelFsync(s32 fd) {
    auto file = Get(fd);
    if (!file) return SceError(kEBADF);
    if (file->handle != INVALID_HANDLE_VALUE) FlushFileBuffers(file->handle);
    return 0;
}
s32 TruncateHandle(HANDLE handle, s64 length) {
    LARGE_INTEGER at;
    at.QuadPart = length;
    if (!SetFilePointerEx(handle, at, nullptr, FILE_BEGIN) || !SetEndOfFile(handle)) {
        return -ErrnoFromWin32(GetLastError());
    }
    return 0;
}
SYSV s32 sceKernelFtruncate(s32 fd, s64 length) {
    auto file = Get(fd);
    if (!file || file->handle == INVALID_HANDLE_VALUE) return SceError(kEBADF);
    return Sce(TruncateHandle(file->handle, length));
}
SYSV s32 sceKernelTruncate(const char* path, s64 length) {
    const fs::path host = HostPath(path ? path : "");
    HANDLE handle = CreateFileW(host.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return SceError(ErrnoFromWin32(GetLastError()));
    const s32 result = TruncateHandle(handle, length);
    CloseHandle(handle);
    return Sce(result);
}
SYSV s32 sceKernelMkdir(const char* path, s32 mode) {
    (void)mode;
    const fs::path host = HostPath(path ? path : "");
    if (host.empty()) return SceError(kENOENT);
    std::error_code ec;
    if (fs::exists(host, ec)) return SceError(kEEXIST);
    return fs::create_directories(host, ec) ? 0 : SceError(kEIO);
}
SYSV s32 sceKernelRmdir(const char* path) {
    const fs::path host = HostPath(path ? path : "");
    return RemoveDirectoryW(host.c_str()) ? 0 : SceError(ErrnoFromWin32(GetLastError()));
}
SYSV s32 sceKernelUnlink(const char* path) {
    const fs::path host = HostPath(path ? path : "");
    return DeleteFileW(host.c_str()) ? 0 : SceError(ErrnoFromWin32(GetLastError()));
}
SYSV s32 sceKernelRename(const char* from, const char* to) {
    const fs::path a = HostPath(from ? from : ""), b = HostPath(to ? to : "");
    return MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING)
               ? 0
               : SceError(ErrnoFromWin32(GetLastError()));
}
// sceKernelGetdirentries(fd, buffer, size, base out): the next whole records that fit.
SYSV s32 sceKernelGetdirentries(s32 fd, u8* buffer, s32 size, s64* base) {
    auto file = Get(fd);
    if (!file || !file->directory) return SceError(kEBADF);
    if (base) *base = s64(file->listing_position);
    size_t written = 0;
    while (file->listing_position < file->listing.size()) {
        u16 length = 0;
        std::memcpy(&length, &file->listing[file->listing_position + 4], 2);
        if (written + length > size_t(size)) break;
        std::memcpy(buffer + written, &file->listing[file->listing_position], length);
        written += length;
        file->listing_position += length;
    }
    return s32(written);
}

// ---- POSIX (-1 and errno) ------------------------------------------------------------------

template <typename T>
T Posix(T result) {
    if (result < 0) {
        SetErrno(s32(-result));
        return T(-1);
    }
    return result;
}
SYSV s32 posix_open(const char* path, s32 flags, s32 mode) {
    return Posix(Open(path, flags, mode));
}
SYSV s32 posix_close(s32 fd) {
    return Posix(Close(fd));
}
SYSV s64 posix_read(s32 fd, void* buffer, u64 size) {
    return Posix(Read(fd, buffer, size, -1));
}
SYSV s64 posix_write(s32 fd, const void* buffer, u64 size) {
    return Posix(Write(fd, buffer, size, -1));
}
SYSV s32 fcntl(s32 fd, s32 command, s64 argument) {
    (void)argument;
    if (!Get(fd) && fd > 2) return Posix<s32>(-kEBADF);
    return command == 3 ? 2 : 0;  // F_GETFL: O_RDWR
}

}  // namespace

void RegisterFiles() {
    RB4_REGISTER(libkernel, "1G3lF1Gg1k8", sceKernelOpen);
    RB4_REGISTER(libkernel, "UK2Tl2DWUns", sceKernelClose);
    RB4_REGISTER(libkernel, "Cg4srZ6TKbU", sceKernelRead);
    RB4_REGISTER(libkernel, "+r3rMFwItV4", sceKernelPread);
    RB4_REGISTER(libkernel, "4wSze92BhLI", sceKernelWrite);
    RB4_REGISTER(libkernel, "nKWi-N2HBV4", sceKernelPwrite);
    RB4_REGISTER(libkernel, "oib76F-12fk", sceKernelLseek);
    RB4_REGISTER(libkernel, "eV9wAD2riIA", sceKernelStat);
    RB4_REGISTER(libkernel, "kBwCPsYX-m4", sceKernelFstat);
    RB4_REGISTER(libkernel, "fTx66l5iWIA", sceKernelFsync);
    RB4_REGISTER(libkernel, "VW3TVZiM4-E", sceKernelFtruncate);
    RB4_REGISTER(libkernel, "WlyEA-sLDf0", sceKernelTruncate);
    RB4_REGISTER(libkernel, "1-LFLmRFxxM", sceKernelMkdir);
    RB4_REGISTER(libkernel, "naInUjYt3so", sceKernelRmdir);
    RB4_REGISTER(libkernel, "AUXVxWeJU-A", sceKernelUnlink);
    RB4_REGISTER(libkernel, "52NcYU9+lEo", sceKernelRename);
    RB4_REGISTER(libkernel, "taRWhTJFTgE", sceKernelGetdirentries);
    RegisterImport("libScePosix", "wuCroIGjt2g", "open", reinterpret_cast<void*>(&posix_open));
    RegisterImport("libScePosix", "bY-PO6JhzhQ", "close", reinterpret_cast<void*>(&posix_close));
    RegisterImport("libScePosix", "AqBioC2vF3I", "read", reinterpret_cast<void*>(&posix_read));
    RegisterImport("libkernel", "DRuBt2pvICk", "_read", reinterpret_cast<void*>(&posix_read));
    RegisterImport("libkernel", "FxVZqBAA7ks", "_write", reinterpret_cast<void*>(&posix_write));
    RB4_REGISTER(libScePosix, "8nY19bKoiZk", fcntl);
}

}  // namespace rb4
