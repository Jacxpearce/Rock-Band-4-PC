// Rock Band 4's game server ("SOMP" in the game). One room for each online band session, each on
// its own UDP port, because the game is only told an address, a port and a key.
//
// The API (server/) starts it and speaks to it over stdin and stdout:
//     open <session guid>     -> {"event":"opened","session":..,"port":..,"public_key":..}
//     close <session guid>    -> {"event":"closed","session":..}
//     quit, or stdin closing  -> exits
// Everything else it prints is an event of a room, one JSON object per line.
//
// What a room can do so far is in docs/DESIGN.md, "Stages". It never reports more than is true: a
// message it does not act on is logged as "handled": false and gets no invented success.

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <utility>

#include "SecureHandshake.h"
#include "common.h"
#include "room.h"

using Somp::Emit;
using Somp::JsonString;
using Somp::Room;

int main(int argc, char* argv[]) {
    const unsigned first_port = argc > 1 ? std::strtoul(argv[1], nullptr, 10) : 8500;
    const unsigned last_port = argc > 2 ? std::strtoul(argv[2], nullptr, 10) : first_port + 99;
    const char* address = argc > 3 ? argv[3] : "127.0.0.1";
    if (first_port == 0 || last_port > 65535 || first_port > last_port) {
        std::cerr << "usage: somp_server [first port] [last port] [address to listen on]\n";
        return 2;
    }
    if (!cat::EasyHandshake::Initialize()) {
        std::cerr << "The encryption library did not start.\n";
        return 1;
    }

    std::mutex lines_mutex;
    std::queue<std::string> lines;
    std::atomic_bool quit = false;
    std::thread reader{[&] {
        for (std::string line; std::getline(std::cin, line);) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            std::scoped_lock lock{lines_mutex};
            lines.push(std::move(line));
        }
        quit = true;
    }};
    reader.detach();

    std::map<std::string, std::unique_ptr<Room>> rooms;
    Emit("ready", "");
    while (!quit) {
        std::queue<std::string> pending;
        {
            std::scoped_lock lock{lines_mutex};
            pending.swap(lines);
        }
        for (; !pending.empty(); pending.pop()) {
            const std::string& line = pending.front();
            const size_t space = line.find(' ');
            const std::string command = line.substr(0, space);
            const std::string session =
                space == std::string::npos ? std::string{} : line.substr(space + 1);
            if (command == "quit") {
                quit = true;
            } else if (command == "open" && !session.empty()) {
                auto room = std::make_unique<Room>(session);
                if (rooms.contains(session)) {
                    Emit("open_failed", session, "\"reason\":\"already open\"");
                } else if (room->Open(static_cast<unsigned short>(first_port),
                                      static_cast<unsigned short>(last_port), address)) {
                    rooms.emplace(session, std::move(room));
                } else {
                    Emit("open_failed", session, "\"reason\":\"no free port or no key\"");
                }
            } else if (command == "close" && rooms.erase(session) != 0) {
                Emit("closed", session);
            } else {
                Emit("bad_command", session, "\"command\":" + JsonString(command));
            }
        }
        for (auto& [session, room] : rooms) {
            room->Poll();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    rooms.clear();
    // The reader may still be inside getline: leave without joining it.
    std::cout.flush();
    std::_Exit(0);
}
