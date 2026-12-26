// The game's own connections, carried over one Steam connection between two PCs. host.cpp has the
// server's end and join.cpp the player's. Neither side looks into what it carries.
#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "steam.h"

// Both sides must have the same. The host announces it to friends in Steam.
constexpr const char* kPresenceKey = "rb4pc_online";
constexpr const char* kTunnelVersion = "1";
constexpr const char* kGuestsKey = "rb4pc_guests"; // announced while friends are connected to the host

// Exit codes that client/online.mjs reads.
constexpr int kGoOn = 3;    // join: nobody hosts, or not any more. host: join the friend who does
constexpr int kNotThem = 4; // join: no host was chosen, or theirs is another version

// The server's ports on the host (server/config.mjs). A player's PC has the same ones.
constexpr uint16_t kTcpPorts[] = {31313, 31315, 8460};
constexpr uint16_t kFirstUdpPort = 8500;
constexpr uint16_t kLastUdpPort = 8599;

using Clock = std::chrono::steady_clock;

extern std::atomic<bool> g_quit; // set when the window is closed

void PrepareProgram(); // console, sockets, timer
void Say(const std::string& text);
void QuitWithInput(); // the program that started this one holds its input open
std::wstring Wide(const std::string& text);
void Notice(const std::string& text); // in the corner of the screen, when there is no window
int Fail(const std::string& why); // says it, and returns main's result
bool Hidden(); // run without a window by the launcher (RB4_ONLINE_HIDDEN)
sockaddr_in Address(const char* ip, uint16_t port);
SOCKET OpenSocket(int type); // does not block
bool IsServerPort(int type, uint16_t port);

// Which sockets have something to do. Filled anew for every round.
class Poller {
public:
    void Clear();
    void Add(SOCKET socket, bool read, bool write);
    void Wait(int milliseconds);
    bool Readable(SOCKET socket) const;
    bool Writable(SOCKET socket) const;

private:
    std::vector<WSAPOLLFD> sockets;
    std::unordered_map<SOCKET, short> found;
};

class Tunnel {
public:
    Tunnel(Steam& steam, uint32_t connection);
    virtual ~Tunnel();
    Tunnel(const Tunnel&) = delete;
    Tunnel& operator=(const Tunnel&) = delete;

    virtual void AddTo(Poller& poller) const;
    virtual void Work(const Poller& poller);
    bool Greeted() const { return greeted; }
    bool Broken() const { return broken; } // the other side says things this one does not know

protected:
    enum class Kind : uint8_t { Hello = 1, Open, Data, End, Reset, Datagram };

    // A TCP connection of this PC, and its other half on the other one.
    struct Stream {
        SOCKET socket;
        bool connected;
        std::vector<uint8_t> out{};
        bool read_all = false;  // this PC's program sends no more
        bool other_ended = false; // nor does the other's, after what is in `out`
        bool told = false;      // and this PC's program knows
    };

    void AddStream(uint32_t flow, SOCKET socket, bool connected);
    void Send(Kind kind, uint32_t flow, uint16_t port, const uint8_t* data = nullptr, size_t size = 0);

    virtual void OnOpen(uint32_t flow, uint16_t port) = 0;
    virtual void OnDatagram(uint32_t flow, uint16_t port, const uint8_t* data, size_t size) = 0;

private:
    void OnMessage(const std::vector<uint8_t>& message);
    bool WorkOn(uint32_t flow, Stream& stream, const Poller& poller); // false when it is over

    Steam& steam;
    const uint32_t connection;
    std::map<uint32_t, Stream> streams;
    std::deque<std::vector<uint8_t>> waiting; // for room in Steam's send buffer
    bool greeted = false;
    bool broken = false;
};
