// The system services a game asks about at startup: the user (one, signed in as "Player"), the
// system settings, the PlayGo state (everything installed), the app's parameters, system modules
// (always loaded), the clock, and the controller (none connected yet).

#include <cstring>
#include <ctime>

#include <windows.h>

#include "errors.h"
#include "imports.h"
#include "log.h"

namespace rb4 {
namespace {

constexpr s32 kUser = 1;

// ---- libSceUserService

SYSV s32 sceUserServiceInitialize(const void* params) {
    (void)params;
    return 0;
}
SYSV s32 sceUserServiceGetInitialUser(s32* user) {
    *user = kUser;
    return 0;
}
SYSV s32 sceUserServiceGetLoginUserIdList(s32* list) {
    list[0] = kUser;
    list[1] = list[2] = list[3] = -1;  // SCE_USER_SERVICE_USER_ID_INVALID
    return 0;
}
SYSV s32 sceUserServiceGetUserName(s32 user, char* name, u64 size) {
    (void)user;
    strncpy_s(name, size, "Player", _TRUNCATE);
    return 0;
}
SYSV s32 sceUserServiceGetEvent(void* event) {
    (void)event;
    return s32(0x80960007);  // SCE_USER_SERVICE_ERROR_NO_EVENT
}

// ---- libSceSystemService

// Parameter ids: 1 language, 2 date format, 3 time format, 4 time zone (minutes), 5 summer
// time, 6 system name, 7 game parental level, 1000 the enter button (1 = cross).
SYSV s32 sceSystemServiceParamGetInt(s32 id, s32* value) {
    switch (id) {
    case 1: *value = 1; break;  // English (United States)
    case 1000: *value = 1; break;
    default: *value = 0; break;
    }
    return 0;
}
struct SystemServiceStatus {
    s32 event_count;
    bool system_ui_overlaid;
    bool in_background;
    bool cpu_mode7_normal;
    bool live_streaming;
    bool out_of_vr_area;
    u8 reserved[125];
};
SYSV s32 sceSystemServiceGetStatus(SystemServiceStatus* status) {
    std::memset(status, 0, sizeof(*status));
    status->cpu_mode7_normal = true;
    return 0;
}
SYSV s32 sceSystemServiceHideSplashScreen() {
    return 0;
}
SYSV s32 sceSystemServiceReceiveEvent(void* event) {
    (void)event;
    return s32(0x80A10003);  // SCE_SYSTEM_SERVICE_ERROR_NO_EVENT
}

// ---- libScePlayGo: the whole game is installed and on the fastest storage.

SYSV s32 scePlayGoInitialize(const void* params) {
    (void)params;
    return 0;
}
SYSV s32 scePlayGoOpen(s32* handle, const void* params) {
    (void)params;
    *handle = 1;
    return 0;
}
SYSV s32 scePlayGoClose(s32 handle) {
    (void)handle;
    return 0;
}
// scePlayGoGetChunkId(handle, ids out, capacity, count out): one chunk, id 0.
SYSV s32 scePlayGoGetChunkId(s32 handle, u16* ids, u32 capacity, u32* count) {
    (void)handle;
    if (ids && capacity > 0) ids[0] = 0;
    if (count) *count = 1;
    return 0;
}
// scePlayGoGetLocus(handle, ids, count, loci out): 3 = SCE_PLAYGO_LOCUS_LOCAL_FAST.
SYSV s32 scePlayGoGetLocus(s32 handle, const u16* ids, u32 count, s8* loci) {
    (void)handle;
    (void)ids;
    for (u32 i = 0; i < count; ++i) loci[i] = 3;
    return 0;
}
SYSV s32 scePlayGoGetToDoList(s32 handle, void* list, u32 capacity, u32* count) {
    (void)handle;
    (void)list;
    (void)capacity;
    *count = 0;
    return 0;
}

// ---- libSceAppContent

struct AppContentBootParam {
    u8 reserved1[4];
    u32 attr;
    u8 reserved2[32];
};
SYSV s32 sceAppContentInitialize(const void* params, AppContentBootParam* boot) {
    (void)params;
    if (boot) std::memset(boot, 0, sizeof(*boot));
    return 0;
}
SYSV s32 sceAppContentAppParamGetInt(s32 id, s32* value) {
    (void)id;
    *value = 0;
    return 0;
}
SYSV s32 sceAppContentGetAddcontInfoList(u32 label, void* list, u32 capacity, u32* count) {
    (void)label;
    (void)list;
    (void)capacity;
    if (count) *count = 0;
    return 0;
}

// ---- libSceSysmodule: every module counts as loaded.

SYSV s32 sceSysmoduleLoadModule(u16 id) {
    (void)id;
    return 0;
}
SYSV s32 sceSysmoduleIsLoaded(u16 id) {
    (void)id;
    return 0;
}

// ---- libSceRtc

struct RtcDateTime {
    u16 year, month, day, hour, minute, second;
    u32 microsecond;
};
SYSV s32 sceRtcGetCurrentClockLocalTime(RtcDateTime* out) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    out->year = t.wYear;
    out->month = t.wMonth;
    out->day = t.wDay;
    out->hour = t.wHour;
    out->minute = t.wMinute;
    out->second = t.wSecond;
    out->microsecond = u32(t.wMilliseconds) * 1000;
    return 0;
}

// ---- libScePad: one controller slot, not connected yet (the input comes later).

struct PadData {
    u32 buttons;
    u8 left_x, left_y, right_x, right_y;
    u8 l2, r2;
    u8 padding[2];
    float orientation[4];
    float acceleration[3];
    float angular_velocity[3];
    u8 touch[24];
    bool connected;
    u8 padding2[3];
    u64 timestamp;
    u8 extension[16];
    u8 connected_count;
    u8 reserved[2];
    u8 device_unique_length;
    u8 device_unique[12];
};
static_assert(sizeof(PadData) == 120);

SYSV s32 scePadInit() {
    return 0;
}
SYSV s32 scePadOpen(s32 user, s32 type, s32 index, const void* params) {
    (void)user;
    (void)type;
    (void)params;
    return index == 0 ? 1 : s32(0x80920004);  // SCE_PAD_ERROR_ALREADY_OPENED for the others
}
SYSV s32 scePadClose(s32 handle) {
    (void)handle;
    return 0;
}
SYSV s32 scePadReadState(s32 handle, PadData* data) {
    (void)handle;
    std::memset(data, 0, sizeof(*data));
    data->left_x = data->left_y = data->right_x = data->right_y = 0x80;
    data->orientation[3] = 1.0f;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    data->timestamp = u64(now.QuadPart);
    return 0;
}
SYSV s32 scePadRead(s32 handle, PadData* data, s32 count) {
    if (count < 1) return 0;
    scePadReadState(handle, data);
    return 1;
}
struct PadControllerInformation {
    float pixel_density;
    u16 resolution_x, resolution_y;
    u8 dead_zone_left, dead_zone_right;
    u8 connection_type;
    u8 connected_count;
    bool connected;
    u8 padding[3];
    s32 device_class;
    u8 reserved[8];
};
SYSV s32 scePadGetControllerInformation(s32 handle, PadControllerInformation* info) {
    (void)handle;
    std::memset(info, 0, sizeof(*info));
    info->pixel_density = 44.86f;
    info->resolution_x = 1920;
    info->resolution_y = 943;
    info->dead_zone_left = info->dead_zone_right = 13;
    return 0;
}
SYSV s32 scePadSetLightBar(s32 handle, const void* color) {
    (void)handle;
    (void)color;
    return 0;
}
SYSV s32 scePadSetVibration(s32 handle, const void* vibration) {
    (void)handle;
    (void)vibration;
    return 0;
}

}  // namespace

void RegisterServices() {
    RB4_REGISTER(libSceUserService, "j3YMu1MVNNo", sceUserServiceInitialize);
    RB4_REGISTER(libSceUserService, "CdWp0oHWGr0", sceUserServiceGetInitialUser);
    RB4_REGISTER(libSceUserService, "fPhymKNvK-A", sceUserServiceGetLoginUserIdList);
    RB4_REGISTER(libSceUserService, "1xxcMiGu2fo", sceUserServiceGetUserName);
    RB4_REGISTER(libSceUserService, "yH17Q6NWtVg", sceUserServiceGetEvent);
    RB4_REGISTER(libSceSystemService, "fZo48un7LK4", sceSystemServiceParamGetInt);
    RB4_REGISTER(libSceSystemService, "rPo6tV8D9bM", sceSystemServiceGetStatus);
    RB4_REGISTER(libSceSystemService, "Vo5V8KAwCmk", sceSystemServiceHideSplashScreen);
    RB4_REGISTER(libSceSystemService, "656LMQSrg6U", sceSystemServiceReceiveEvent);
    RB4_REGISTER(libScePlayGo, "ts6GlZOKRrE", scePlayGoInitialize);
    RB4_REGISTER(libScePlayGo, "M1Gma1ocrGE", scePlayGoOpen);
    RB4_REGISTER(libScePlayGo, "Uco1I0dlDi8", scePlayGoClose);
    RB4_REGISTER(libScePlayGo, "73fF1MFU8hA", scePlayGoGetChunkId);
    RB4_REGISTER(libScePlayGo, "uWIYLFkkwqk", scePlayGoGetLocus);
    RB4_REGISTER(libScePlayGo, "Nn7zKwnA5q0", scePlayGoGetToDoList);
    RB4_REGISTER(libSceAppContent, "R9lA82OraNs", sceAppContentInitialize);
    RB4_REGISTER(libSceAppContent, "99b82IKXpH4", sceAppContentAppParamGetInt);
    RB4_REGISTER(libSceAppContent, "xnd8BJzAxmk", sceAppContentGetAddcontInfoList);
    RB4_REGISTER(libSceSysmodule, "g8cM39EUZ6o", sceSysmoduleLoadModule);
    RB4_REGISTER(libSceSysmodule, "fMP5NHUOaMk", sceSysmoduleIsLoaded);
    RB4_REGISTER(libSceRtc, "ZPD1YOKI+Kw", sceRtcGetCurrentClockLocalTime);
    RB4_REGISTER(libScePad, "hv1luiJrqQM", scePadInit);
    RB4_REGISTER(libScePad, "xk0AcarP3V4", scePadOpen);
    RB4_REGISTER(libScePad, "6ncge5+l5Qs", scePadClose);
    RB4_REGISTER(libScePad, "YndgXqQVV7c", scePadReadState);
    RB4_REGISTER(libScePad, "q1cHNfGycLI", scePadRead);
    RB4_REGISTER(libScePad, "gjP9-KQzoUk", scePadGetControllerInformation);
    RB4_REGISTER(libScePad, "RR4novUEENY", scePadSetLightBar);
    RB4_REGISTER(libScePad, "yFVnOdGxvZY", scePadSetVibration);
}

}  // namespace rb4
