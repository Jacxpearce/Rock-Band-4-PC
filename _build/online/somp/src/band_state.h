// What every game in a session must agree on: the band state, and the state of the song it plays. The
// game keeps a copy of each that only the server changes, as objects of RakNet's ReplicaManager3
// (docs/PROTOCOL.md, "Shared objects"). Fields named after a number are not understood; the number
// is their place in the game's object.
#pragma once

#include <array>
#include <cfloat>
#include <cstdint>
#include <string>

#include "NetworkIDManager.h"
#include "ReplicaManager3.h"
#include "VariableDeltaSerializer.h"
#include "messages.h"

namespace Somp {

constexpr size_t kSlots = 4;       // the players of a song
constexpr size_t kMaxMembers = 6;  // the places the game has for members
constexpr uint64_t kNoPeer = ~uint64_t{0};

// A text of the band state. The game's copy of RakNet writes an empty one without padding it to a
// whole byte; RakNet's own source pads it, and the game then misreads everything after it.
struct Text {
    std::string value;
};
constexpr size_t kMaxTextBytes = 63; // the game reads each into 64 bytes, without checking

template <class T, size_t N>
constexpr std::array<T, N> Filled(T value) {
    std::array<T, N> all{};
    all.fill(value);
    return all;
}

enum class Stage : uint32_t { GreenRoom = 0, SongLibrary = 1, DifficultySelect = 2, InGame = 3 };

// What a player's own game says about their slot on screen: character, name plate and so on.
struct Profile {
    std::array<uint32_t, 4> numbers0{kUnset, 0, 6, kUnset};
    std::array<bool, 2> flags10{};
    uint64_t id18 = 0;
    std::array<uint32_t, 8> numbers20 = Filled<uint32_t, 8>(kUnset);
    std::array<Text, 16> texts40;
    uint64_t idc0 = ~uint64_t{0};
    std::array<Text, 7> textsc8;
};

struct OvershellStateUpdate {
    uint64_t overshell_slot = 0;
    Profile profile;
};

// The skin of a player's track, from their own game: on readying up, and when they change it.
struct TrackTextureUpdate {
    Guid user{};
    std::string texture; // empty: the plain track
    uint64_t color = ~uint64_t{0};
};

// Someone who has readied up, at the index of their slot.
struct Player {
    uint64_t peer = kNoPeer; // of the game, on the network
    Guid user{};
    uint32_t slot = kNoSlot;
    uint32_t track = kNoTrack; // the two numbers of one instrument
    uint32_t part = kNoPart;
    uint32_t difficulty = 0;
    uint32_t setting40 = 0;
    uint32_t setting44 = 0;
    Profile profile;
    bool ready_on_results = false;
    bool taunting = false;
    std::array<uint64_t, 2> ids160{};
    std::array<uint64_t, 5> ids170 = Filled<uint64_t, 5>(~uint64_t{0});
    std::array<uint64_t, 4> ids198{};
    std::array<Text, 3> texts1b8;
    std::array<uint32_t, 3> numbers1d0 = Filled<uint32_t, 3>(kUnset);
    std::array<bool, 4> flags1dc{};
    bool setting1e1 = true;
    bool setting1e2 = false;
    bool setting1e3 = false;
    bool present = false; // without it the player is not counted
    bool may_choose = false; // inferred: without it the menu of a failed song ignores them (40b50bd1)
    bool flag1e6 = true;
    Text name;
    Text account;
    std::array<bool, 6> flags1e7{false, false, false, true, false, false};
    Text track_texture;
    uint64_t track_color = ~uint64_t{0};
};

// Everyone in the session, ready or not.
struct Member {
    uint64_t peer = kNoPeer;
    Guid user{};
    Text name;
    Text account;
    bool leader = false;
    bool ready = false; // the game waits for it after its own ReadyUp, and shows the others only then
    bool with_band = true; // false: came after the band had left the green room
};

struct BandState {
    std::array<Player, kSlots> players;
    std::array<Member, kMaxMembers> members;
    uint64_t member_count = 0;
    uint32_t stage = 0;
    uint32_t session_status = 0; // worked out by the leader's game
    std::array<Text, 2> texts1d50;
    std::array<uint64_t, 2> ids1d60{};
    uint32_t number1d70 = 0;
    bool proceeding = false; // the server is about to move the band on
    uint32_t seconds_left = 0;
    SessionOptions options;
    bool flag1da4 = false;
    uint32_t shared_songs = 0; // how many songs every ready player has
    bool flag1dac = false;
};

// How one player is doing in the song.
struct Performance {
    uint32_t score = 0;
    uint32_t number4 = 0;
    uint32_t number8 = 0;
    uint32_t sustain_points = 0;
    float crowd_meter = 0;
    uint32_t multiplier = 1; // the game does not use it
    float number18 = 0;
    float energy = 0;
    float deployed_beat = -FLT_MAX;
    PlayerSongState state = PlayerSongState::Unknown;
    float number28 = 0;
    float failed_at = -FLT_MAX;
    bool valid = false; // without it the game ignores the rest
    bool idle = true;   // has their menu open
    float number34 = 0;
    bool left = false;
};

struct SongState {
    std::array<Performance, kTracks> tracks;
    float vocal_time = 0;
    std::array<uint32_t, kTracks> vocal_numbers{};
    uint32_t vocal_parts = 1;
    float time = 0; // the receiver's own, so that nobody's energy runs ahead
    uint32_t number18c = 0;
    float number190 = 0;
    float number194 = 0;
    uint32_t song = kUnset; // the game ignores all of it if this is not the song it plays
    std::array<bool, 2> flags19c{};
};

} // namespace Somp

template <>
void RakNet::BitStream::Write(const Somp::Text& text);
template <>
bool RakNet::BitStream::Read(Somp::Text& text);

namespace Somp {

// The channel is where the game looks for it.
template <class State, int kChannel>
class SharedObject : public RakNet::Replica3 {
public:
    State state;
    RakNet::RakNetGUID only_for = RakNet::UNASSIGNED_RAKNET_GUID; // or for everyone

    // A send of the state arrived, or did not and is repeated with what is true by then.
    void OnReceipt(RakNet::RakNetGUID peer, uint32_t receipt, bool arrived);

    void WriteAllocationID(RakNet::Connection_RM3*, RakNet::BitStream*) const override {}
    RakNet::RM3ConstructionState QueryConstruction(RakNet::Connection_RM3* to,
                                                   RakNet::ReplicaManager3*) override {
        return only_for == RakNet::UNASSIGNED_RAKNET_GUID || only_for == to->GetRakNetGUID()
                   ? RakNet::RM3CS_ALREADY_EXISTS_REMOTELY // each game made its own
                   : RakNet::RM3CS_NEVER_CONSTRUCT;
    }
    bool QueryRemoteConstruction(RakNet::Connection_RM3*) override {
        return false;
    }
    void SerializeConstruction(RakNet::BitStream*, RakNet::Connection_RM3*) override {}
    bool DeserializeConstruction(RakNet::BitStream*, RakNet::Connection_RM3*) override {
        return false;
    }
    void SerializeConstructionExisting(RakNet::BitStream*, RakNet::Connection_RM3* to) override;
    void SerializeDestruction(RakNet::BitStream*, RakNet::Connection_RM3*) override {}
    bool DeserializeDestruction(RakNet::BitStream*, RakNet::Connection_RM3*) override {
        return false;
    }
    RakNet::RM3ActionOnPopConnection
    QueryActionOnPopConnection(RakNet::Connection_RM3*) const override {
        return RakNet::RM3AOPC_DO_NOTHING;
    }
    void OnPoppedConnection(RakNet::Connection_RM3* from) override;
    void DeallocReplica(RakNet::Connection_RM3*) override {}
    RakNet::RM3QuerySerializationResult QuerySerialization(RakNet::Connection_RM3*) override {
        return RakNet::RM3QSR_CALL_SERIALIZE;
    }
    RakNet::RM3SerializationResult Serialize(RakNet::SerializeParameters* to) override;
    void Deserialize(RakNet::DeserializeParameters*) override {} // only the server changes it

private:
    RakNet::VariableDeltaSerializer changes;
};

using BandStateReplica = SharedObject<BandState, 1>;
using SongStateReplica = SharedObject<SongState, 2>;
// The game's number for its copy of the song's state. It makes a new one for every song.
constexpr RakNet::NetworkID SongStateId(uint16_t member_index) {
    return member_index + RakNet::NetworkID{2};
}

// Reads what Serialize wrote. The server never does: it is for the test client.
template <class State>
void ReadChanges(RakNet::BitStream& data, State& state);

// Sends the shared objects. An object that a client tries to create is not accepted.
class StateSender final : public RakNet::ReplicaManager3 {
public:
    RakNet::Connection_RM3* AllocConnection(const RakNet::SystemAddress& address,
                                            RakNet::RakNetGUID guid) const override;
    void DeallocConnection(RakNet::Connection_RM3* connection) const override;
    void SendNow(); // instead of within 30 ms
};

} // namespace Somp
