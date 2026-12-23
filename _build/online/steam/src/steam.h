// What the tunnel needs from Steam: who this is, who its friends are, and messages between two of them.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "steam_abi.h"

struct ConnectionEvent {
    uint32_t connection;
    uint64_t steam_id;
    ConnectionState state;
    bool incoming;
    std::string reason;
};

enum class SendResult { Sent, Full, Failed };

class Steam {
public:
    // Empty, with the reason, when Steam cannot be used.
    static std::unique_ptr<Steam> Start(std::string& why);
    ~Steam();

    uint64_t MyId() const;
    std::string NameOf(uint64_t id) const;
    std::vector<uint64_t> Friends() const;
    bool IsFriend(uint64_t id) const;

    // Friends in the same app can read what each other announces.
    bool Announce(const char* key, const char* value) const;
    std::string AnnouncedBy(uint64_t friend_id, const char* key) const;

    bool Listen();
    uint32_t Connect(uint64_t id);
    bool Accept(uint32_t connection);
    void Close(uint32_t connection, const char* reason);
    SendResult Send(uint32_t connection, const std::vector<uint8_t>& message, bool reliable);
    std::vector<std::vector<uint8_t>> Receive(uint32_t connection);
    std::vector<ConnectionEvent> Poll();

private:
    Steam() = default;
    struct Functions;
    std::unique_ptr<Functions> api;
    int pipe = 0;
    void* user = nullptr;
    void* friends = nullptr;
    void* sockets = nullptr;
    uint32_t listening = 0;
};
