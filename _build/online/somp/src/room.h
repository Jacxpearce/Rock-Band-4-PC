// One online band session: its connections, its members and what they agree on.
#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "PluginInterface2.h"
#include "RPC4Plugin.h"
#include "RakPeerInterface.h"
#include "band_state.h"
#include "messages.h"

namespace Somp {

inline const Guid kNobody = Filled<uint32_t, 4>(kUnset); // for what the server does by itself

// Prints one event for the API, as a line of JSON. `fields` is JSON without its braces.
void Emit(const std::string& event, const std::string& session, const std::string& fields = {});
// Its fields. All but the first start with a comma.
std::string PlayerField(RakNet::RakNetGUID peer);
std::string Number(const char* name, uint64_t value);
std::string TextField(const char* name, std::string_view value);

class Room {
public:
    explicit Room(std::string session);
    ~Room();
    Room(const Room&) = delete;
    Room& operator=(const Room&) = delete;

    bool Open(unsigned short first_port, unsigned short last_port, const char* address);
    void Poll();

private:
    using Clock = std::chrono::steady_clock;

    // Sees the first steps of a connection, which RakNet does not report. Called on its network
    // thread.
    class ConnectionWatch final : public RakNet::PluginInterface2 {
    public:
        bool UsesReliabilityLayer() const override {
            return true;
        }
        void OnDirectSocketReceive(const char* data, RakNet::BitSize_t bits,
                                   RakNet::SystemAddress) override;
        std::atomic_bool reached = false; // a player's first packet came
        std::atomic_bool agreed = false;  // and its half of the keys
    };

    struct MemberEntry {
        RakNet::RakNetGUID peer;
        uint16_t index = 0;
        JoinGreenRoom join;
        SongIds disc_songs; // named on joining only; readying up names the add-on songs
        ChangeSettings settings;
        Profile profile;
        TrackTextureUpdate track;
        bool with_band = true;
        bool confirmed = false; // the setlist
        Loaded loaded = Loaded::NotYet;
        bool difficulty_chosen = false; // the instrument and the difficulty are in the band state
    };

    // Someone who started the song, also after they left.
    struct Performer {
        RakNet::RakNetGUID peer;
        std::string name;
        uint32_t track = kNoTrack;
        bool here = true;
        bool ready = false;
        std::optional<Clock::time_point> starts_at;
        std::optional<PlayerReport> report; // the last one
        Clock::time_point reported_at{};
        bool menu_open = false;
        bool saved = false; // brought back by another player, and their own game does not know yet
        std::optional<Clock::time_point> finished_at;
        std::optional<StatsBlock> stats;
        std::unique_ptr<SongStateReplica> state; // the copy for this player's game
    };
    // How much of the song has come from the leader's game. The bytes are not kept.
    struct Upload {
        RakNet::RakNetGUID from = RakNet::UNASSIGNED_RAKNET_GUID;
        std::vector<uint64_t> missing; // of each file; kUnknown until its first piece
        uint64_t bytes = 0;
        bool complete = false;
        Clock::time_point told_at{}; // the others, who wait for it
    };
    enum class SongStep { Loading, Playing, Results };
    struct Song {
        uint32_t index = 0; // another one for every start
        size_t place = 0;   // in the setlist
        SongStep step = SongStep::Loading;
        Clock::time_point since{}; // of the step
        bool won = false;
        bool reminded = false;
        std::vector<Performer> performers;
        Upload upload;
    };

    void ReportConnecting();
    void ForgetConnecting();

    template <size_t... Ids>
    void RegisterMessages(std::index_sequence<Ids...>);
    template <size_t... Ids>
    void RegisterOwnMessages(std::index_sequence<Ids...>);
    template <size_t Id>
    static void OnOwnMessageSlot(RakNet::BitStream* data, RakNet::Packet* packet);
    template <size_t Id>
    static void OnMessageSlot(RakNet::BitStream* data, RakNet::Packet* packet);

    void OnPacket(const RakNet::Packet& packet);
    void OnMessage(std::string_view name, RakNet::BitStream& data, RakNet::RakNetGUID peer);
    void OnJoin(RakNet::BitStream& data, RakNet::RakNetGUID peer);
    bool OnMemberMessage(std::string_view name, RakNet::BitStream& data, MemberEntry& member);
    void OnReadyUp(const ReadyUp& request, MemberEntry& member);

    template <class Message>
    void Send(const char* name, const Message& message, RakNet::RakNetGUID to) {
        RakNet::BitStream data;
        Write(data, message);
        rpc.Signal(name, &data, HIGH_PRIORITY, RELIABLE_ORDERED, 0, to, false, false);
    }

    MemberEntry* FindMember(RakNet::RakNetGUID peer);
    bool IsLeader(const MemberEntry& member) const;
    Player* PlayerOf(const MemberEntry& member);
    uint32_t SlotFor(const MemberEntry& member, uint32_t asked); // kNoSlot if there is none
    void Leave(RakNet::RakNetGUID peer);
    void ApplyMembers();
    void ApplyMemberTo(Player& player, const MemberEntry& member);
    void ApplySharedSongs();

    // Songs, instruments and difficulties: song_choice.cpp.
    bool OnSongChoiceMessage(std::string_view name, RakNet::BitStream& data, MemberEntry& member);
    bool In(Stage stage) const;
    std::vector<MemberEntry*> Band(); // the members who are ready, and so go where the band goes
    template <class Message>
    void SendToBand(const char* name, const Message& message) {
        for (const MemberEntry* member : Band()) {
            Send(name, message, member->peer);
        }
    }
    void OnOpenLibrary(std::string_view request, MemberEntry& member);
    void OnReturnToGreenRoom(MemberEntry& member);
    void BackToGreenRoom(const Guid& who, GreenRoomReason reason);
    void Enter(Stage stage);
    void Proceed();
    void PlayerGone(const std::string& account);
    uint64_t PickedBy(const MemberEntry& member) const;
    void NewSetlist();
    void SendSetlist();
    void OnSongSelection(const LibrarySetSongSelection& message, MemberEntry& member);
    void OnConfirmed(bool confirmed, MemberEntry& member);
    void OnLoaded(uint64_t loaded_setlist, MemberEntry& member);
    void OnCannotLoad(uint32_t song, MemberEntry& member);
    std::vector<Part> PartsFor(const MemberEntry& member);
    void SendFreeParts(const MemberEntry& changed);
    void OnInstrument(uint32_t part, MemberEntry& member);
    void OnDifficulty(uint32_t difficulty, MemberEntry& member);

    // The song itself: song_play.cpp.
    bool OnSongMessage(std::string_view name, RakNet::BitStream& data, MemberEntry& member);
    bool OnPerformerMessage(std::string_view name, RakNet::BitStream& data, Performer& performer);
    bool OnResultsMessage(std::string_view name, RakNet::BitStream& data, MemberEntry& member);
    Performer* PerformerOf(const MemberEntry& member);
    Performer* PerformerOn(uint32_t track);
    template <class Test>
    bool AllHere(Test&& test); // of the performers who did not leave
    void PlaySetlist();
    void StartLoading();
    void Restart(bool from_results);
    void NextSong(const char* answer, MemberEntry& member);
    void OnReadyToPlay(MemberEntry& member, Performer& performer);
    bool OnSongFile(RakNet::BitStream& data, const MemberEntry& member);
    void TellUploadComplete();
    void OnReport(const PlayerReport& report, Performer& performer);
    void ApplySong();
    void PerformerGone();
    void PollSong();
    void ScheduleStart();
    void EnterStep(SongStep step);
    void Win();
    void Lose();

    // RPC4 calls back with neither the message's name nor the peer: each name gets its own
    // function, and Poll says which room is receiving.
    static Room* current;

    std::string session;
    RakNet::RakPeerInterface* peer = nullptr;
    RakNet::RPC4 rpc;
    ConnectionWatch watch;
    RakNet::NetworkIDManager objects;
    StateSender sender;
    BandStateReplica band; // after `sender`, which must outlive it

    std::vector<MemberEntry> members; // in the order they joined: the first one leads
    SongIds shared;                   // sorted: the songs that every ready player has
    std::vector<SetlistSong> setlist;
    uint64_t setlist_number = 0; // another one whenever its songs change
    Song song;
    std::map<std::pair<uint64_t, std::string_view>, uint64_t> received; // peer, message -> how many
    bool reached = false;
    Clock::time_point agreed_at{};
};

} // namespace Somp
