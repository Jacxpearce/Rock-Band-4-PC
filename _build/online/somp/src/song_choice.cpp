// From the green room to a setlist, instruments and difficulties that every player agreed on. The
// band's stage is in the band state; what each game must do about it is told by a message.
#include <algorithm>
#include <iterator>
#include <string_view>

#include "common.h"
#include "room.h"

namespace Somp {

namespace {

constexpr size_t kMinPlayers = 2;   // the game has no session for one player alone
constexpr uint64_t kSongsEach = 1;  // that a player picks for the setlist
constexpr size_t kMaxSongName = 255;
const std::vector<uint32_t> kDifficulties{0, 1, 2, 3};

void SetPart(Player& player, uint32_t part) {
    player.part = part;
    player.track = TrackOf(part);
}

} // namespace

bool Room::In(Stage stage) const {
    return band.state.stage == static_cast<uint32_t>(stage);
}

std::vector<Room::MemberEntry*> Room::Band() {
    std::vector<MemberEntry*> band_members;
    for (MemberEntry& member : members) {
        if (PlayerOf(member)) {
            band_members.push_back(&member);
        }
    }
    return band_members;
}

bool Room::OnSongChoiceMessage(std::string_view name, RakNet::BitStream& data,
                               MemberEntry& member) {
    const auto read = [&](auto& message) {
        return Read(data, message) && message.user == member.join.user;
    };
    if (name == "ContinueToLibrary" || name == "ReturnToLibrary" || name == "ReturnToGreenRoom") {
        LeaveGreenRoom message; // the same single field
        if (!read(message)) {
            return false;
        }
        name == "ReturnToGreenRoom" ? OnReturnToGreenRoom(member) : OnOpenLibrary(name, member);
        return true;
    }
    if (!PlayerOf(member)) {
        return false;
    }
    if (name == "LibrarySetSongSelection") {
        LibrarySetSongSelection message;
        if (!read(message)) {
            return false;
        }
        OnSongSelection(message, member);
        return true;
    }
    if (name == "SetUserSongChoicesConfirmed") {
        UserResult message;
        if (!read(message)) {
            return false;
        }
        OnConfirmed(message.done, member);
        return true;
    }
    if (name == "ReportMountedSetlist") {
        ReportMountedSetlist message;
        if (!read(message)) {
            return false;
        }
        OnLoaded(message.setlist, member);
        return true;
    }
    if (name == "ReportUnmountableSong") {
        ReportUnmountableSong message;
        if (!read(message)) {
            return false;
        }
        OnCannotLoad(message.song, member);
        return true;
    }
    if (name == "ReportMountingProgress") {
        ReportMountingProgress message;
        if (!read(message)) {
            return false;
        }
        Emit("loading", session,
             PlayerField(member.peer) + Number("setlist", message.setlist) +
                 Number("loaded", message.loaded.size()) +
                 Number("waiting", message.waiting.size()));
        return true;
    }
    if (name == "DifficultySelectQuery") {
        DifficultySelectQuery message;
        if (!read(message)) {
            return false;
        }
        DifficultySelectQueryResponse answer{.user = message.user, .slot = message.slot};
        if (In(Stage::DifficultySelect)) {
            answer.done = true;
            answer.parts = PartsFor(member);
            answer.difficulties = kDifficulties;
        }
        Send("DifficultySelectQuery_Response", answer, member.peer);
        return true;
    }
    if (name == "DifficultySelectSetInstrument" || name == "DifficultySelectSetDifficulty") {
        DifficultySelectSet message;
        if (!read(message)) {
            return false;
        }
        name == "DifficultySelectSetInstrument" ? OnInstrument(message.value, member)
                                                : OnDifficulty(message.value, member);
        return true;
    }
    if (name == "DifficultySelectClearSelection") {
        DifficultySelectClearSelection message;
        if (!read(message)) {
            return false;
        }
        if (message.difficulty) {
            member.difficulty_chosen = false;
        }
        if (message.instrument && PlayerOf(member)->part != kNoPart) {
            SetPart(*PlayerOf(member), kNoPart);
            SendFreeParts(member);
        }
        return true;
    }
    return false;
}

// Stages.

void Room::OnOpenLibrary(std::string_view request, MemberEntry& member) {
    const bool first = request == "ContinueToLibrary";
    const char* answer = first ? "ContinueToLibrary_Response" : "ReturnToLibrary_Response";
    const char* refusal = !IsLeader(member)                       ? "not the leader"
                          : first != In(Stage::GreenRoom)         ? "the band is somewhere else"
                          : !PlayerOf(member)                     ? "the leader is not ready"
                          : Band().size() < kMinPlayers           ? "fewer than two are ready"
                          : shared.empty()                        ? "no song that all have"
                                                                  : nullptr;
    if (refusal) {
        Send(answer, ContinueToLibraryResponse{.user = member.join.user}, member.peer);
        Emit("continue_refused", session,
             PlayerField(member.peer) + ",\"reason\":" + JsonString(refusal));
        return;
    }
    Enter(Stage::SongLibrary);
    SendToBand(answer, ContinueToLibraryResponse{
                           .user = member.join.user, .done = true, .common_songs = shared});
    SendSetlist(); // after the answer, on which each game empties its setlist
    Emit("library", session,
         PlayerField(member.peer) + Number("players", Band().size()) +
             Number("shared_songs", shared.size()));
}

void Room::OnReturnToGreenRoom(MemberEntry& member) {
    if (!IsLeader(member) || In(Stage::GreenRoom)) {
        Send("ReturnToGreenRoom_Response", ReturnToGreenRoomResponse{.user = member.join.user},
             member.peer);
        return;
    }
    BackToGreenRoom(member.join.user, GreenRoomReason::None);
}

void Room::BackToGreenRoom(const Guid& who, GreenRoomReason reason) {
    Enter(Stage::GreenRoom);
    SendToBand("ReturnToGreenRoom_Response",
               ReturnToGreenRoomResponse{.user = who, .done = true, .reason = reason});
    Emit("green_room", session, "\"reason\":" + std::to_string(static_cast<uint32_t>(reason)));
}

// What was agreed on in the stages after this one is forgotten.
void Room::Enter(Stage stage) {
    band.state.stage = static_cast<uint32_t>(stage);
    const bool plays = stage == Stage::InGame;
    if (!plays) {
        song.performers.clear();
    }
    if (!plays && stage != Stage::DifficultySelect) {
        setlist.clear();
        ++setlist_number;
    }
    for (MemberEntry& member : members) {
        Player* player = PlayerOf(member);
        member.with_band = stage == Stage::GreenRoom || player;
        member.confirmed = false;
        member.loaded = Loaded::NotYet;
        member.difficulty_chosen = false;
        if (player && !plays) {
            SetPart(*player, kNoPart);
            player->difficulty = 0;
        }
    }
    ApplyMembers();
    sender.SendNow();
}

// Goes to the next stage as soon as every player agrees.
void Room::Proceed() {
    const auto players = Band();
    if (In(Stage::SongLibrary)) {
        if (setlist.empty() || !std::all_of(players.begin(), players.end(), [](const auto* p) {
                return p->confirmed && p->loaded == Loaded::Yes;
            })) {
            return;
        }
        ContinueToDifficultySelectResponse message{.done = true};
        std::string ids;
        for (const SetlistSong& song : setlist) {
            message.setlist.push_back(song.name);
            ids += (ids.empty() ? "" : ",") + std::to_string(song.song);
        }
        Enter(Stage::DifficultySelect);
        for (const MemberEntry* player : Band()) {
            message.user = player->join.user;
            Send("ContinueToDifficultySelect_Response", message, player->peer);
        }
        Emit("setlist", session, "\"songs\":[" + ids + "]");
    } else if (In(Stage::DifficultySelect)) {
        if (!std::all_of(players.begin(), players.end(), [&](const auto* p) {
                return p->difficulty_chosen && PlayerOf(*p)->part != kNoPart;
            })) {
            return;
        }
        PlaySetlist();
    }
}

// A player is no longer ready, or no longer here.
void Room::PlayerGone(const std::string& account) {
    if (In(Stage::GreenRoom)) {
        return;
    }
    if (Band().size() < kMinPlayers) {
        BackToGreenRoom(kNobody, GreenRoomReason::PlayerLeft);
        return;
    }
    if (In(Stage::InGame)) {
        PerformerGone();
        return;
    }
    if (In(Stage::SongLibrary)) {
        const bool removed =
            std::erase_if(setlist, [&](const auto& song) { return song.account == account; }) > 0;
        SendToBand("UpdateLibrarySongs", UpdateLibrarySongs{.common_songs = shared,
                                                            .removed = removed,
                                                            .by_leaving = removed});
        removed ? NewSetlist() : SendSetlist();
    } else {
        for (const MemberEntry* member : Band()) {
            SendFreeParts(*member);
        }
    }
    Proceed();
}

// The setlist.

uint64_t Room::PickedBy(const MemberEntry& member) const {
    return static_cast<uint64_t>(std::count_if(setlist.begin(), setlist.end(), [&](const auto& s) {
        return s.account == member.join.account;
    }));
}

// Each game loads the songs of a setlist, and reports when that is done, or cannot be done.
void Room::NewSetlist() {
    ++setlist_number;
    for (MemberEntry& member : members) {
        member.loaded = Loaded::NotYet;
    }
    SendSetlist();
}

void Room::SendSetlist() {
    const auto players = Band();
    SetlistChanged message{.setlist = setlist_number,
                           .songs = setlist,
                           .wanted = players.size() * kSongsEach};
    for (const MemberEntry* player : players) {
        const uint64_t picked = PickedBy(*player);
        message.slots[PlayerOf(*player)->slot] = {
            .loaded = player->loaded,
            .confirmed = player->confirmed,
            .picked = picked,
            .allowed = kSongsEach,
            .can_pick = !player->confirmed && picked < kSongsEach,
        };
    }
    SendToBand("SetlistChanged", message);
}

void Room::OnSongSelection(const LibrarySetSongSelection& message, MemberEntry& member) {
    const auto mine = [&](const SetlistSong& song) { return song.account == member.join.account; };
    const auto same = [&](const SetlistSong& song) { return song.song == message.song; };
    const bool removes = message.name.empty();
    const auto last = std::find_if(setlist.rbegin(), setlist.rend(), mine);
    const char* refusal =
        !In(Stage::SongLibrary)                      ? "the band is not choosing songs"
        : member.confirmed                           ? "this player has confirmed"
        : removes                                    ? (last == setlist.rend() ? "nothing to remove"
                                                                               : nullptr)
        : message.name.size() > kMaxSongName         ? "not a name"
        : !std::binary_search(shared.begin(), shared.end(), message.song)
            ? "not every player has it"
        : std::any_of(setlist.begin(), setlist.end(), same) ? "it is in the setlist"
        : PickedBy(member) >= kSongsEach             ? "this player has picked enough"
                                                     : nullptr;
    const std::string fields = PlayerField(member.peer) + TextField("song", message.name) +
                               Number("id", message.song);
    if (refusal) {
        Emit("song_refused", session, fields + ",\"reason\":" + JsonString(refusal));
        if (In(Stage::SongLibrary)) {
            SendSetlist(); // the player's own screen waits for it
        }
        return;
    }
    if (removes) {
        Emit("song_removed", session,
             PlayerField(member.peer) + TextField("song", last->name) +
                 ",\"reason\":\"taken back\"");
        setlist.erase(std::next(last).base());
    } else {
        setlist.push_back({message.name, message.song, member.join.account});
        Emit("song_picked", session, fields);
    }
    NewSetlist();
}

void Room::OnConfirmed(bool confirmed, MemberEntry& member) {
    if (!In(Stage::SongLibrary) || member.confirmed == confirmed) {
        return;
    }
    member.confirmed = confirmed;
    Emit("confirmed", session,
         PlayerField(member.peer) + ",\"confirmed\":" + (confirmed ? "true" : "false"));
    SendSetlist();
    Proceed();
}

void Room::OnLoaded(uint64_t loaded_setlist, MemberEntry& member) {
    if (!In(Stage::SongLibrary) || loaded_setlist != setlist_number) {
        return; // it has changed since
    }
    member.loaded = Loaded::Yes;
    Emit("loaded", session, PlayerField(member.peer) + Number("setlist", loaded_setlist));
    SendSetlist();
    Proceed();
}

// The song leaves the setlist, and nobody can pick it again.
void Room::OnCannotLoad(uint32_t song, MemberEntry& member) {
    std::erase(member.join.songs, song);
    ApplySharedSongs();
    const auto at = std::find_if(setlist.begin(), setlist.end(),
                                 [&](const SetlistSong& s) { return s.song == song; });
    if (!In(Stage::SongLibrary) || at == setlist.end()) {
        return;
    }
    Emit("song_removed", session,
         PlayerField(member.peer) + TextField("song", at->name) + Number("id", song) +
             ",\"reason\":\"this player's game cannot load it\"");
    const std::string account = at->account;
    setlist.erase(at);
    SendToBand("UpdateLibrarySongs",
               UpdateLibrarySongs{.common_songs = shared, .failed_to_load = true});
    LibraryUnreadyNotification unready;
    for (MemberEntry* player : Band()) {
        if (player->confirmed && player->join.account == account) {
            player->confirmed = false;
            unready.slots[PlayerOf(*player)->slot] = true;
        }
    }
    NewSetlist();
    if (unready.slots != std::array<bool, 4>{}) {
        SendToBand("LibraryUnreadyNotification", unready);
    }
}

// Instruments and difficulties.

// The two parts of the player's instrument. No part is played twice. Whether the song has
// both is not known here: only the games have the songs.
std::vector<Part> Room::PartsFor(const MemberEntry& member) {
    constexpr std::array<uint32_t, kSlots> kFirstPart{0, 2, 4, 0}; // guitar, drums, vocals, guitar
    const Player* me = PlayerOf(member);
    std::vector<Part> parts;
    for (uint32_t part = kFirstPart[me->slot]; parts.size() < 2; ++part) {
        // Drums and pro drums are one track, and so are vocals and harmonies.
        const auto& players = band.state.players;
        parts.push_back({part, std::none_of(players.begin(), players.end(), [&](const Player& p) {
                             return &p != me && p.slot != kNoSlot && p.track == TrackOf(part);
                         })});
    }
    return parts;
}

void Room::SendFreeParts(const MemberEntry& changed) {
    for (const MemberEntry* other : Band()) {
        if (other != &changed) {
            Send("DifficultySelect_AllowedPartsUpdate",
                 AllowedPartsUpdate{.user = changed.join.user,
                                    .slot = PlayerOf(changed)->slot,
                                    .parts = PartsFor(*other),
                                    .difficulties = kDifficulties},
                 other->peer);
        }
    }
}

void Room::OnInstrument(uint32_t part, MemberEntry& member) {
    const auto parts = PartsFor(member);
    const bool allowed =
        In(Stage::DifficultySelect) &&
        std::any_of(parts.begin(), parts.end(),
                    [&](const Part& p) { return p.part == part && p.free; });
    if (allowed) {
        SetPart(*PlayerOf(member), part);
    }
    Send("DifficultySelectSetInstrument_Response",
         DifficultySelectSetResponse{member.join.user, allowed, part}, member.peer);
    Emit(allowed ? "instrument" : "instrument_refused", session,
         PlayerField(member.peer) + Number("part", part));
    if (allowed) {
        SendFreeParts(member);
    }
}

void Room::OnDifficulty(uint32_t difficulty, MemberEntry& member) {
    Player* player = PlayerOf(member);
    // During a song too: the game asks there as well, and has changed it already.
    const bool allowed = (In(Stage::DifficultySelect) || In(Stage::InGame)) &&
                         player->part != kNoPart && difficulty < kDifficulties.size();
    if (allowed) {
        player->difficulty = difficulty;
        member.difficulty_chosen = true;
    }
    Send("DifficultySelectSetDifficulty_Response",
         DifficultySelectSetResponse{member.join.user, allowed, difficulty}, member.peer);
    Emit(allowed ? "difficulty" : "difficulty_refused", session,
         PlayerField(member.peer) + Number("difficulty", difficulty));
    Proceed();
}

} // namespace Somp
