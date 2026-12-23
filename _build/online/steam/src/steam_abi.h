// The few types of Valve's flat API that the tunnel uses, written after the documentation at
// partner.steamgames.com and the BSD-3-Clause headers of GameNetworkingSockets.
#pragma once
#include <cstdint>

constexpr int kFriendsImmediate = 4; // k_EFriendFlagImmediate: friends, not requests or blocked people
constexpr int kResultOk = 1;
constexpr int kResultLimitExceeded = 25; // the connection's send buffer is full
constexpr int kSendReliableNoNagle = 9;
constexpr int kSendUnreliableNoNagle = 1;
constexpr int kConnectionStatusChanged = 1221; // SteamNetConnectionStatusChangedCallback_t

enum class ConnectionState : int {
    None = 0,
    Connecting = 1,
    FindingRoute = 2,
    Connected = 3,
    ClosedByPeer = 4,
    ProblemDetectedLocally = 5,
};

#pragma pack(push, 1)
struct SteamIdentity {
    int type; // 16: a SteamID
    int size;
    union {
        uint64_t steam_id;
        uint32_t reserved[32];
    };
};
struct SteamAddress {
    uint8_t ip[16];
    uint16_t port;
};
#pragma pack(pop)

#pragma pack(push, 8)
struct SteamConnectionInfo {
    SteamIdentity remote;
    int64_t user_data;
    uint32_t listen_socket;
    SteamAddress address;
    uint16_t pad;
    uint32_t remote_pop;
    uint32_t relay_pop;
    int state;
    int end_reason;
    char end_debug[128];
    char description[128];
    int flags;
    uint32_t reserved[63];
};
struct SteamConnectionChanged {
    uint32_t connection;
    SteamConnectionInfo info;
    int old_state;
};
struct SteamMessage {
    void* data;
    int size;
    uint32_t connection;
    SteamIdentity peer;
    int64_t connection_user_data;
    int64_t time_received;
    int64_t number;
    void (*free_data)(SteamMessage*);
    void (*release)(SteamMessage*);
    int channel;
    int flags;
    int64_t user_data;
    uint16_t lane;
    uint16_t pad;
};
struct SteamCallback {
    int user;
    int id;
    uint8_t* data;
    int size;
};
struct SteamFriendGame {
    uint64_t game; // the App ID is the low 24 bits
    uint32_t ip;
    uint16_t port;
    uint16_t query_port;
    uint64_t lobby;
};
#pragma pack(pop)

static_assert(sizeof(SteamIdentity) == 136 && sizeof(SteamAddress) == 18);
static_assert(sizeof(SteamConnectionInfo) == 696 && sizeof(SteamCallback) == 24);
