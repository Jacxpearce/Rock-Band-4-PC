#include "steam.h"
#include <windows.h>

namespace {

// Spacewar, the example of Valve's SDK. Anyone may run it, so it does for trying things out among
// friends. It is not ours: Steam shows "Spacewar", and it can stop working at any time.
constexpr const char* kAppId = "480";
constexpr uint32_t kAppIdNumber = 480;
constexpr int kVirtualPort = 4; // any number, the same on both sides

} // namespace

struct Steam::Functions {
    HMODULE dll = nullptr;
    std::string missing;

    int (*InitFlat)(char*) = nullptr;
    bool (*Init)() = nullptr; // SDKs before 1.59
    void (*Shutdown)();
    int (*GetPipe)();
    void (*DispatchInit)();
    void (*DispatchRun)(int);
    bool (*DispatchNext)(int, SteamCallback*);
    void (*DispatchFree)(int);
    uint64_t (*GetSteamID)(void*);
    bool (*LoggedOn)(void*);
    int (*FriendCount)(void*, int);
    uint64_t (*FriendByIndex)(void*, int, int);
    bool (*HasFriend)(void*, uint64_t, int);
    const char* (*FriendName)(void*, uint64_t);
    bool (*FriendGame)(void*, uint64_t, SteamFriendGame*);
    bool (*SetPresence)(void*, const char*, const char*);
    void (*ClearPresence)(void*);
    const char* (*FriendPresence)(void*, uint64_t, const char*);
    void (*RequestPresence)(void*, uint64_t);
    void (*InitRelay)(void*);
    uint32_t (*ListenP2P)(void*, int, int, const void*);
    uint32_t (*ConnectP2P)(void*, const SteamIdentity&, int, int, const void*);
    int (*Accept)(void*, uint32_t);
    bool (*Close)(void*, uint32_t, int, const char*, bool);
    int (*Send)(void*, uint32_t, const void*, uint32_t, int, int64_t*);
    int (*Receive)(void*, uint32_t, SteamMessage**, int);
    void (*Release)(SteamMessage*);

    template <class F>
    void Find(F& function, const char* name, bool needed = true) {
        function = reinterpret_cast<F>(GetProcAddress(dll, name));
        if (!function && needed && missing.empty()) {
            missing = name;
        }
    }

    // The interfaces' versions are part of these names, and each SDK has its own.
    void* Interface(const std::string& name) {
        for (int version = 40; version > 0; --version) {
            char full[96];
            snprintf(full, sizeof(full), "%s_v%03d", name.c_str(), version);
            if (const auto get = reinterpret_cast<void* (*)()>(GetProcAddress(dll, full))) {
                return get();
            }
        }
        if (missing.empty()) {
            missing = name;
        }
        return nullptr;
    }
};

std::unique_ptr<Steam> Steam::Start(std::string& why) {
    std::unique_ptr<Steam> steam{new Steam};
    steam->api = std::make_unique<Functions>();
    Functions& api = *steam->api;
    // Next to this program only, never whichever one happens to be in the PATH.
    api.dll = LoadLibraryExW(L"steam_api64.dll", nullptr,
                             LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!api.dll) {
        why = "steam_api64.dll is not next to this program, or Windows did not let it load (error " +
              std::to_string(GetLastError()) + ").";
        return nullptr;
    }
    api.Find(api.InitFlat, "SteamAPI_InitFlat", false);
    api.Find(api.Init, "SteamAPI_Init", false);
    api.Find(api.Shutdown, "SteamAPI_Shutdown");
    api.Find(api.GetPipe, "SteamAPI_GetHSteamPipe");
    api.Find(api.DispatchInit, "SteamAPI_ManualDispatch_Init");
    api.Find(api.DispatchRun, "SteamAPI_ManualDispatch_RunFrame");
    api.Find(api.DispatchNext, "SteamAPI_ManualDispatch_GetNextCallback");
    api.Find(api.DispatchFree, "SteamAPI_ManualDispatch_FreeLastCallback");
    api.Find(api.GetSteamID, "SteamAPI_ISteamUser_GetSteamID");
    api.Find(api.LoggedOn, "SteamAPI_ISteamUser_BLoggedOn");
    api.Find(api.FriendCount, "SteamAPI_ISteamFriends_GetFriendCount");
    api.Find(api.FriendByIndex, "SteamAPI_ISteamFriends_GetFriendByIndex");
    api.Find(api.HasFriend, "SteamAPI_ISteamFriends_HasFriend");
    api.Find(api.FriendName, "SteamAPI_ISteamFriends_GetFriendPersonaName");
    api.Find(api.FriendGame, "SteamAPI_ISteamFriends_GetFriendGamePlayed");
    api.Find(api.SetPresence, "SteamAPI_ISteamFriends_SetRichPresence");
    api.Find(api.ClearPresence, "SteamAPI_ISteamFriends_ClearRichPresence");
    api.Find(api.FriendPresence, "SteamAPI_ISteamFriends_GetFriendRichPresence");
    api.Find(api.RequestPresence, "SteamAPI_ISteamFriends_RequestFriendRichPresence");
    api.Find(api.InitRelay, "SteamAPI_ISteamNetworkingUtils_InitRelayNetworkAccess");
    api.Find(api.ListenP2P, "SteamAPI_ISteamNetworkingSockets_CreateListenSocketP2P");
    api.Find(api.ConnectP2P, "SteamAPI_ISteamNetworkingSockets_ConnectP2P");
    api.Find(api.Accept, "SteamAPI_ISteamNetworkingSockets_AcceptConnection");
    api.Find(api.Close, "SteamAPI_ISteamNetworkingSockets_CloseConnection");
    api.Find(api.Send, "SteamAPI_ISteamNetworkingSockets_SendMessageToConnection");
    api.Find(api.Receive, "SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnConnection");
    api.Find(api.Release, "SteamAPI_SteamNetworkingMessage_t_Release");
    if (!api.missing.empty() || (!api.InitFlat && !api.Init)) {
        why = "This steam_api64.dll is too old: it has no " +
              (api.missing.empty() ? "SteamAPI_Init" : api.missing) + ".";
        return nullptr;
    }

    // Instead of a steam_appid.txt next to the program.
    SetEnvironmentVariableA("SteamAppId", kAppId);
    SetEnvironmentVariableA("SteamGameId", kAppId);
    char error[1024] = {};
    if (api.InitFlat ? api.InitFlat(error) != 0 : !api.Init()) {
        why = "Steam did not answer. Start Steam, sign in, and try again. " + std::string{error};
        return nullptr;
    }
    api.DispatchInit();
    steam->pipe = api.GetPipe();
    steam->user = api.Interface("SteamAPI_SteamUser");
    steam->friends = api.Interface("SteamAPI_SteamFriends");
    steam->sockets = api.Interface("SteamAPI_SteamNetworkingSockets_SteamAPI");
    void* const utils = api.Interface("SteamAPI_SteamNetworkingUtils_SteamAPI");
    if (!steam->user || !steam->friends || !steam->sockets || !utils) {
        why = "This steam_api64.dll and this Steam do not go together (" + api.missing + ").";
        return nullptr;
    }
    if (!api.LoggedOn(steam->user)) {
        why = "Steam is offline. Sign in to it and try again.";
        return nullptr;
    }
    api.InitRelay(utils);
    return steam;
}

Steam::~Steam() {
    if (sockets) { // so it did start
        if (friends) {
            api->ClearPresence(friends);
        }
        api->Shutdown();
    }
}

uint64_t Steam::MyId() const {
    return api->GetSteamID(user);
}

std::string Steam::NameOf(uint64_t id) const {
    std::string name = api->FriendName(friends, id);
    for (char& c : name) { // it goes to a console
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) {
            c = '?';
        }
    }
    return name.empty() ? std::to_string(id) : name;
}

std::vector<uint64_t> Steam::Friends() const {
    std::vector<uint64_t> ids;
    const int count = api->FriendCount(friends, kFriendsImmediate);
    for (int i = 0; i < count; ++i) {
        ids.push_back(api->FriendByIndex(friends, i, kFriendsImmediate));
    }
    return ids;
}

bool Steam::IsFriend(uint64_t id) const {
    return api->HasFriend(friends, id, kFriendsImmediate);
}

bool Steam::Announce(const char* key, const char* value) const {
    return api->SetPresence(friends, key, value);
}

std::string Steam::AnnouncedBy(uint64_t friend_id, const char* key) const {
    SteamFriendGame game{};
    if (!api->FriendGame(friends, friend_id, &game) || (game.game & 0xffffff) != kAppIdNumber) {
        return {};
    }
    const char* const value = api->FriendPresence(friends, friend_id, key);
    if (!value || !*value) {
        api->RequestPresence(friends, friend_id);
        return {};
    }
    return value;
}

bool Steam::Listen() {
    listening = api->ListenP2P(sockets, kVirtualPort, 0, nullptr);
    return listening != 0;
}

uint32_t Steam::Connect(uint64_t id) {
    SteamIdentity identity{};
    identity.type = 16;
    identity.size = sizeof(id);
    identity.steam_id = id;
    return api->ConnectP2P(sockets, identity, kVirtualPort, 0, nullptr);
}

bool Steam::Accept(uint32_t connection) {
    return api->Accept(sockets, connection) == kResultOk;
}

void Steam::Close(uint32_t connection, const char* reason) {
    api->Close(sockets, connection, 1000, reason, true); // 1000: the app's own reason
}

SendResult Steam::Send(uint32_t connection, const std::vector<uint8_t>& message, bool reliable) {
    const int result = api->Send(sockets, connection, message.data(), static_cast<uint32_t>(message.size()),
                                 reliable ? kSendReliableNoNagle : kSendUnreliableNoNagle, nullptr);
    return result == kResultOk              ? SendResult::Sent
           : result == kResultLimitExceeded ? SendResult::Full
                                            : SendResult::Failed;
}

std::vector<std::vector<uint8_t>> Steam::Receive(uint32_t connection) {
    std::vector<std::vector<uint8_t>> all;
    SteamMessage* messages[64];
    const int count = api->Receive(sockets, connection, messages, 64);
    for (int i = 0; i < count; ++i) {
        const auto* data = static_cast<const uint8_t*>(messages[i]->data);
        all.emplace_back(data, data + messages[i]->size);
        api->Release(messages[i]);
    }
    return all;
}

std::vector<ConnectionEvent> Steam::Poll() {
    std::vector<ConnectionEvent> events;
    api->DispatchRun(pipe);
    for (SteamCallback callback{}; api->DispatchNext(pipe, &callback); api->DispatchFree(pipe)) {
        if (callback.id != kConnectionStatusChanged ||
            callback.size < static_cast<int>(sizeof(SteamConnectionChanged))) {
            continue;
        }
        const auto& change = *reinterpret_cast<const SteamConnectionChanged*>(callback.data);
        events.push_back({change.connection, change.info.remote.steam_id,
                          static_cast<ConnectionState>(change.info.state),
                          change.info.listen_socket != 0,
                          std::string{change.info.end_debug, strnlen(change.info.end_debug, 128)}});
    }
    return events;
}
