// The player's side of playing through Steam: finds the friend who hosts, and gives this PC the server's
// ports, as if the server ran here. Only this PC can reach them.
//     steam_join [the host's SteamID64] [--listen=<another address of this PC>]
//         [--find=<seconds>] [--until-input-closes]
// With --find it ends when nobody hosts for that long, and when the connection does.
#include <algorithm>
#include <iostream>
#include <memory>
#include <optional>
#include "tunnel.h"

namespace {

const char* g_listen = "127.0.0.1";
bool g_none_chosen = false;
constexpr const char* kQuitEvent = "Local\\rb4pc_steam_join_quit"; // client/play.ps1 sets it after the game

class JoinTunnel final : public Tunnel {
public:
    using Tunnel::Tunnel;
    ~JoinTunnel() override {
        for (const auto& [socket, port] : listeners) {
            closesocket(socket);
        }
        for (const auto& [socket, port] : games) {
            closesocket(socket);
        }
    }

    // The port that another program has, or nothing when all are open.
    std::optional<uint16_t> OpenPorts() {
        const auto open = [](int type, uint16_t port, auto& to) {
            const SOCKET socket = OpenSocket(type);
            const sockaddr_in at = Address(g_listen, port);
            const BOOL alone = TRUE;
            setsockopt(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&alone), sizeof(alone));
            if (bind(socket, reinterpret_cast<const sockaddr*>(&at), sizeof(at)) ||
                (type == SOCK_STREAM && listen(socket, SOMAXCONN))) {
                closesocket(socket);
                return false;
            }
            to.emplace(socket, port);
            return true;
        };
        for (const uint16_t port : kTcpPorts) {
            if (!open(SOCK_STREAM, port, listeners)) {
                return port;
            }
        }
        for (uint16_t port = kFirstUdpPort; port <= kLastUdpPort; ++port) {
            if (!open(SOCK_DGRAM, port, games)) {
                return port;
            }
        }
        return std::nullopt;
    }

    void AddTo(Poller& poller) const override {
        Tunnel::AddTo(poller);
        for (const auto& [socket, port] : listeners) {
            poller.Add(socket, true, false);
        }
        for (const auto& [socket, port] : games) {
            poller.Add(socket, true, false);
        }
    }

    void Work(const Poller& poller) override {
        Tunnel::Work(poller);
        for (const auto& [socket, port] : listeners) {
            if (!poller.Readable(socket)) {
                continue;
            }
            for (SOCKET client; (client = accept(socket, nullptr, nullptr)) != INVALID_SOCKET;) {
                AddStream(++last_flow, client, true); // not blocking either, like its listener
                Send(Kind::Open, last_flow, port);
            }
        }
        for (const auto& [socket, port] : games) {
            uint8_t data[2048];
            sockaddr_in from{};
            int from_size = sizeof(from);
            for (int size; poller.Readable(socket) &&
                           (size = recvfrom(socket, reinterpret_cast<char*>(data), sizeof(data), 0,
                                            reinterpret_cast<sockaddr*>(&from), &from_size)) >= 0;) {
                Send(Kind::Datagram, FlowOf(socket, from), port, data, size);
            }
        }
    }

private:
    struct Game {
        SOCKET socket;
        sockaddr_in from;
    };
    std::map<SOCKET, uint16_t> listeners;
    std::map<SOCKET, uint16_t> games;
    std::map<std::tuple<SOCKET, ULONG, USHORT>, uint32_t> flows;
    std::map<uint32_t, Game> answers;
    uint32_t last_flow = 0;

    uint32_t FlowOf(SOCKET socket, const sockaddr_in& from) {
        const auto [at, added] = flows.try_emplace({socket, from.sin_addr.s_addr, from.sin_port}, last_flow + 1);
        if (added) {
            answers.emplace(++last_flow, Game{socket, from});
        }
        return at->second;
    }

    void OnOpen(uint32_t flow, uint16_t) override {
        Send(Kind::Reset, flow, 0); // the host has nothing to open here
    }

    void OnDatagram(uint32_t flow, uint16_t, const uint8_t* data, size_t size) override {
        if (const auto at = answers.find(flow); at != answers.end()) {
            sendto(at->second.socket, reinterpret_cast<const char*>(data), static_cast<int>(size), 0,
                   reinterpret_cast<const sockaddr*>(&at->second.from), sizeof(at->second.from));
        }
    }
};

// The friends who host now. Steam needs a moment to know after it is asked the first time.
std::vector<uint64_t> Hosts(const Steam& steam) {
    std::vector<uint64_t> hosts = steam.Friends();
    std::erase_if(hosts, [&](uint64_t id) { return steam.AnnouncedBy(id, kPresenceKey).empty(); });
    return hosts;
}

uint64_t Choose(const Steam& steam, const std::vector<uint64_t>& hosts) {
    if (hosts.size() == 1) {
        return hosts.front();
    }
    if (Hidden()) { // no window to type in: a box for each of them
        for (const uint64_t host : hosts) {
            const std::string question = "More than one friend is hosting. Join " + steam.NameOf(host) + "?";
            wchar_t text[512]{};
            MultiByteToWideChar(CP_UTF8, 0, question.c_str(), -1, text, 511);
            if (MessageBoxW(nullptr, text, L"Rock Band 4 online", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST) == IDYES) {
                return host;
            }
        }
        Say("No friend was chosen.");
        g_none_chosen = true;
        g_quit = true;
        return 0;
    }
    std::cout << "\nMore than one friend is hosting:\n";
    for (size_t i = 0; i < hosts.size(); ++i) {
        std::cout << "  " << i + 1 << "  " << steam.NameOf(hosts[i]) << "\n";
    }
    std::cout << "Type a number and press Enter: " << std::flush;
    size_t number = 0;
    std::cin >> number;
    std::cin.clear();
    std::cin.ignore(1000, '\n');
    return number >= 1 && number <= hosts.size() ? hosts[number - 1] : 0;
}

} // namespace

int main(int count, char** args) {
    PrepareProgram();
    uint64_t wanted = 0;
    int find = 0;
    for (int i = 1; i < count; ++i) {
        if (std::string_view{args[i]}.starts_with("--listen=")) {
            g_listen = args[i] + 9;
        } else if (std::string_view{args[i]}.starts_with("--find=")) {
            find = std::atoi(args[i] + 7);
        } else if (std::string_view{args[i]} == "--until-input-closes") {
            QuitWithInput();
        } else {
            wanted = std::strtoull(args[i], nullptr, 10);
        }
    }
    std::string why;
    const auto steam = Steam::Start(why);
    if (!steam) {
        return Fail(why);
    }
    const HANDLE quit = CreateEventA(nullptr, TRUE, FALSE, kQuitEvent);
    ResetEvent(quit);

    std::unique_ptr<JoinTunnel> tunnel;
    uint32_t connection = 0;
    uint64_t host = 0;
    bool open = false;
    bool lost = false;
    Clock::time_point look_at{};
    Clock::time_point hint_at{};
    Poller poller;
    const auto drop = [&](const std::string& reason) {
        Say(reason);
        tunnel.reset();
        connection = 0;
        open = false;
        look_at = hint_at = Clock::now() + std::chrono::seconds{3};
        lost = true;
    };
    Say("Looking for a Steam friend who is hosting...");
    hint_at = Clock::now() + std::chrono::seconds{20};
    const Clock::time_point give_up = Clock::now() + std::chrono::seconds{find};
    while (!g_quit && WaitForSingleObject(quit, 0) != WAIT_OBJECT_0) {
        const auto now = Clock::now();
        if (find && !connection && (lost || now >= give_up)) {
            return kGoOn;
        }
        if (!connection && now >= look_at) {
            look_at = now + std::chrono::seconds{1};
            const std::vector<uint64_t> hosts = wanted ? std::vector{wanted} : Hosts(*steam);
            if (!hosts.empty() && (host = Choose(*steam, hosts))) {
                Say("Connecting to " + steam->NameOf(host) + "...");
                connection = steam->Connect(host);
                if (!connection) {
                    Say("Steam did not start the connection. Trying again in 10 seconds.");
                    look_at = now + std::chrono::seconds{10};
                }
            } else if (now >= hint_at) {
                hint_at = now + std::chrono::seconds{30};
                Say("Nobody found yet. You and the host must be friends in Steam, both signed in to it, and "
                    "they must be hosting through Steam.");
            }
        }
        for (const ConnectionEvent& event : steam->Poll()) {
            if (event.connection != connection) {
                continue;
            }
            if (event.state == ConnectionState::Connected) {
                tunnel = std::make_unique<JoinTunnel>(*steam, connection);
            } else if (event.state == ConnectionState::ClosedByPeer ||
                       event.state == ConnectionState::ProblemDetectedLocally) {
                steam->Close(event.connection, "");
                drop("The connection to " + steam->NameOf(host) + " ended. " + event.reason);
            }
        }
        poller.Clear();
        if (tunnel) {
            tunnel->AddTo(poller);
        }
        poller.Wait(tunnel ? 1 : 50);
        if (!tunnel) {
            continue;
        }
        tunnel->Work(poller);
        if (tunnel->Broken()) {
            steam->Close(connection, "The two sides do not understand each other.");
            drop(find ? "They have another version of Rock Band 4 PC. Everyone needs the same one."
                      : "The host's version is another one. Get a new package from them.");
            if (find) {
                return kNotThem;
            }
        } else if (!open && tunnel->Greeted()) {
            if (const auto taken = tunnel->OpenPorts()) {
                steam->Close(connection, "They could not open the ports on their PC.");
                return Fail("Another program on this PC uses port " + std::to_string(*taken) +
                            ". If it is an RB4PC Online server, close its window and start this again.");
            }
            open = true;
            Notice("You are online with " + steam->NameOf(host) + ".");
            Say("Connected to " + steam->NameOf(host) + " through Steam." + (Hidden() ? "" : " Keep this window open while you play."));
        }
    }
    if (connection) {
        steam->Close(connection, "They left.");
    }
    return g_none_chosen ? kNotThem : 0;
}
