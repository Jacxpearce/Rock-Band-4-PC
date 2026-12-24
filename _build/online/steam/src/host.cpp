// The host's side of playing through Steam: lets Steam friends reach the RB4PC Online server on this PC,
// and nothing else on it.
//     steam_host [--check | --yield] [--until-input-closes]
// --check only says whether Steam can be used. --yield: ends when a friend hosts too and is the one to join.
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string_view>
#include "tunnel.h"
#include <tlhelp32.h>

namespace {

// The server sees friends at this address. It is this PC, but not the address its own games use, so the
// server can tell them apart (isThisPc in server/network.mjs).
constexpr const char* kFriendsAddress = "127.0.0.4";
constexpr const char* kServerAddress = "127.0.0.1";
constexpr auto kIdle = std::chrono::minutes{2};

SOCKET ToServer(int type, uint16_t port) {
    const SOCKET socket = OpenSocket(type);
    const sockaddr_in from = Address(kFriendsAddress, 0);
    const sockaddr_in to = Address(kServerAddress, port);
    bind(socket, reinterpret_cast<const sockaddr*>(&from), sizeof(from));
    connect(socket, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
    return socket;
}

class HostTunnel final : public Tunnel {
public:
    using Tunnel::Tunnel;
    ~HostTunnel() override {
        for (auto& [flow, game] : games) {
            closesocket(game.socket);
        }
    }

    void AddTo(Poller& poller) const override {
        Tunnel::AddTo(poller);
        for (const auto& [flow, game] : games) {
            poller.Add(game.socket, true, false);
        }
    }

    void Work(const Poller& poller) override {
        Tunnel::Work(poller);
        const auto now = Clock::now();
        std::erase_if(games, [&](auto& entry) {
            auto& [flow, game] = entry;
            uint8_t data[2048];
            for (int size; poller.Readable(game.socket) &&
                           (size = recv(game.socket, reinterpret_cast<char*>(data), sizeof(data), 0)) >= 0;) {
                game.used = now;
                Send(Kind::Datagram, flow, game.port, data, size);
            }
            if (now - game.used < kIdle) {
                return false;
            }
            closesocket(game.socket);
            return true;
        });
    }

private:
    struct Game {
        SOCKET socket;
        uint16_t port;
        Clock::time_point used;
    };
    std::map<uint32_t, Game> games;

    void OnOpen(uint32_t flow, uint16_t port) override {
        if (IsServerPort(SOCK_STREAM, port)) {
            AddStream(flow, ToServer(SOCK_STREAM, port), false);
        } else {
            Send(Kind::Reset, flow, 0);
        }
    }

    void OnDatagram(uint32_t flow, uint16_t port, const uint8_t* data, size_t size) override {
        auto at = games.find(flow);
        if (at == games.end()) {
            if (!IsServerPort(SOCK_DGRAM, port) || games.size() >= 32) {
                return;
            }
            at = games.emplace(flow, Game{ToServer(SOCK_DGRAM, port), port, {}}).first;
        }
        at->second.used = Clock::now();
        send(at->second.socket, reinterpret_cast<const char*>(data), static_cast<int>(size), 0);
    }
};

bool GameRuns() {
    PROCESSENTRY32 program{};
    program.dwSize = sizeof(program);
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    bool runs = false;
    for (BOOL more = Process32First(all, &program); more && !runs; more = Process32Next(all, &program)) {
        runs = _stricmp(program.szExeFile, "RB4.exe") == 0;
    }
    CloseHandle(all);
    return runs;
}

// The friend to join instead, for a host without guests: one with guests, else the one whose SteamID is lower. The
// same rule on both PCs, so one of two hosts stays.
uint64_t BetterHost(const Steam& steam) {
    for (const uint64_t id : steam.Friends()) {
        if (!steam.AnnouncedBy(id, kPresenceKey).empty() && (id < steam.MyId() || !steam.AnnouncedBy(id, kGuestsKey).empty())) {
            return id;
        }
    }
    return 0;
}

} // namespace

int main(int count, char** args) {
    PrepareProgram();
    const auto given = [&](std::string_view option) { return std::find(args + 1, args + count, option) != args + count; };
    if (given("--until-input-closes")) {
        QuitWithInput();
    }
    std::string why;
    const auto steam = Steam::Start(why);
    const bool check = given("--check");
    const bool yield = given("--yield");
    if (check) {
        Say(steam ? "Steam works: signed in as " + steam->NameOf(steam->MyId()) + "." : why);
        return steam ? 0 : 1;
    }
    if (!steam) {
        return Fail(why);
    }
    CreateMutexA(nullptr, FALSE, ("Local\\rb4pc_steam_host_" + std::to_string(steam->MyId())).c_str());
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        return Fail("This PC is hosting through Steam already.");
    }
    if (!steam->Listen() || !steam->Announce(kPresenceKey, kTunnelVersion)) {
        return Fail("Steam did not let this PC host.");
    }
    Say("Hosting through Steam as " + steam->NameOf(steam->MyId()) +
        ". Your Steam friends can join, and nobody else." + (Hidden() ? "" : " Keep this window open."));

    std::map<uint32_t, std::unique_ptr<HostTunnel>> players;
    Poller poller;
    Clock::time_point look_at{};
    bool guests = false;
    uint64_t told = 0;
    while (!g_quit) {
        if (guests == players.empty()) {
            guests = !guests;
            steam->Announce(kGuestsKey, guests ? "1" : "");
        }
        if (yield && !guests && Clock::now() >= look_at) {
            look_at = Clock::now() + std::chrono::seconds{1};
            if (const uint64_t better = BetterHost(*steam)) {
                if (!GameRuns()) {
                    Say(steam->NameOf(better) + " is online too. Joining them.");
                    return kGoOn;
                }
                if (told != better) {
                    told = better;
                    Say(steam->NameOf(better) + " is online too, but not with you yet. Close Rock Band 4, wait for \"You are online with\" here, then press Play again.");
                }
            }
        }
        for (const ConnectionEvent& event : steam->Poll()) {
            const std::string name = steam->NameOf(event.steam_id);
            if (event.state == ConnectionState::Connecting && event.incoming) {
                if (!steam->IsFriend(event.steam_id)) {
                    Say(name + " is not your Steam friend, so they were not let in.");
                    steam->Close(event.connection, "The host is not your Steam friend.");
                } else if (!steam->Accept(event.connection)) {
                    steam->Close(event.connection, "The connection could not be accepted.");
                }
            } else if (event.state == ConnectionState::Connected) {
                players.emplace(event.connection, std::make_unique<HostTunnel>(*steam, event.connection));
                Say(name + " is connected through Steam.");
            } else if (event.state == ConnectionState::ClosedByPeer ||
                       event.state == ConnectionState::ProblemDetectedLocally) {
                if (players.erase(event.connection)) {
                    Say(name + " is no longer connected. " + event.reason);
                }
                steam->Close(event.connection, "");
            }
        }
        poller.Clear();
        for (const auto& [connection, player] : players) {
            player->AddTo(poller);
        }
        poller.Wait(players.empty() ? 50 : 1);
        std::erase_if(players, [&](const auto& entry) {
            entry.second->Work(poller);
            if (!entry.second->Broken()) {
                return false;
            }
            Say("A friend's connection was closed: their package may be of another version.");
            steam->Close(entry.first, "The two sides do not understand each other. Get a new package from your friend.");
            return true;
        });
    }
    for (const auto& [connection, player] : players) {
        steam->Close(connection, "The host stopped hosting.");
    }
    return 0;
}
