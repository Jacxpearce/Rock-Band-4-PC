// The messages of the game's network protocol that the server reads or sends (docs/PROTOCOL.md).
// A message has one list of fields, used for reading and for writing it.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "BitStream.h"

namespace Somp {

#include "messages.inc"

// The build this server speaks with: Rock Band 4, title update 2.21. `kProtocolHash` is the game's
// own hash of its message layouts, so another value means that the messages would be misread.
constexpr uint32_t kVersion[3] = {2, 3, 7};
constexpr uint32_t kNetworkVersion = 1299228;
constexpr uint32_t kProtocolHash = 71977103;

constexpr uint32_t kNoSlot = 4;
constexpr uint32_t kUnset = 0xffffffff;

using Guid = std::array<uint32_t, 4>; // one player of one game, made by that game
using SongIds = std::vector<uint32_t>;

// What the leader chose for the session.
struct SessionOptions {
    uint32_t privacy = kUnset;
    uint32_t setlist_type = kUnset;
    uint32_t setlist_order = kUnset;
    uint32_t setlist_length = kUnset;
    std::array<bool, 8> flags{}; // [0] is no-fail, the others are not traced
    uint32_t objective = kUnset;
    uint32_t song_preference = kUnset;
    uint32_t unknown20 = kUnset;
    uint32_t unknown24 = kUnset;
};

// The first message of every client. Joining makes a member of the band, without a slot to play in.
struct JoinGreenRoom {
    std::array<uint32_t, 3> version{};
    uint32_t network_version = 0;
    uint32_t protocol_hash = 0;
    uint32_t update_number = 0;
    bool creates_session = false; // the options are the ones chosen for a new session
    Guid user{};
    std::string name;
    std::string account; // the account ID as text
    std::string online_name;
    std::string featured_icon;
    std::vector<std::string> unlocks; // names, not of songs; not traced further
    SongIds songs;                    // the songs this player can play
    SessionOptions options;
};

struct JoinGreenRoomResponse {
    uint16_t index = 0xffff; // this client's number in the room
    bool joined = false;
    bool wrong_version = false;
    uint32_t expected_version = 0;
    bool full = false;
    bool can_play_alone = false; // lets one player go on without a second one
    std::vector<std::string> featured_icons[2]; // always empty here
};

struct LeaveGreenRoom {
    Guid user{};
};
struct LeaveGreenRoomResponse {
    bool left = false;
    uint32_t reason = 0;
};

struct ChangeSettings {
    Guid user{};
    uint32_t setting44 = 0;
    uint32_t setting40 = 0;
    bool no_fail = false;
    bool setting1e2 = false;
    bool setting1e3 = false;
    bool setting1e1 = false;
    bool unknown28 = false;
    bool unknown29 = false;
};

struct ChangeSessionOptions {
    Guid user{};
    SessionOptions options;
};

// Takes one of the four slots.
struct ReadyUp {
    Guid user{};
    uint32_t slot = kNoSlot; // the one the player is in on their own screen
    std::string controller;
    SongIds songs;
};
struct ReadyUpResponse {
    Guid user{};
    uint32_t slot = kNoSlot;
    bool ready = false;
    uint32_t error = kUnset; // 2: "the setlist contains songs you do not own"
    bool catch_up = false;   // the band has moved on: what follows tells where to
    uint32_t stage = 0;
    SongIds common_songs;
    std::vector<std::string> setlist; // this and the rest: for catching up with a song that loads
    uint64_t unknown88 = 0;
    std::string venue;
    uint32_t unknown98 = 0;
};

// The answer to Unready and to ChangeSessionOptions. SetUserSongChoicesConfirmed is the same.
struct UserResult {
    Guid user{};
    bool done = false;
};

// Opens the song library. ReturnToLibrary_Response has the same fields.
struct ContinueToLibraryResponse {
    Guid user{};
    bool done = false;
    SongIds common_songs;        // the only ones the game lets a player pick
    std::array<bool, 3> flags{}; // as the last three of UpdateLibrarySongs
};

// To the players who are in the library already. The flags choose a message on screen.
struct UpdateLibrarySongs {
    SongIds common_songs;
    bool failed_to_load = false; // songs left the setlist, as somebody's game could not load one
    bool removed = false;        // songs left the setlist: the next two say why
    bool by_join = false;
    bool by_leaving = false;
};

// Adds a song to the setlist. Without a name: removes the last one that this player added.
struct LibrarySetSongSelection {
    Guid user{};
    std::string name;
    uint32_t song = 0;
};

struct SetlistSong {
    std::string name;
    uint32_t song = 0;
    std::string account; // of the player who picked it, as in JoinGreenRoom
};
enum class Loaded : uint32_t { NotYet = 0, Yes = 1, No = 2 };
// How far the player in a slot is.
struct SlotSongs {
    Loaded loaded = Loaded::NotYet;
    bool confirmed = false;
    uint64_t picked = 0;
    uint64_t allowed = 0;
    bool can_pick = false; // shows an empty line in the setlist for this player's next song
};
struct SetlistChanged {
    uint64_t setlist = 0; // a new number makes each game report again, once it has loaded the songs
    std::vector<SetlistSong> songs;
    std::array<SlotSongs, 4> slots;
    std::array<uint32_t, 3> unknownb8{}; // the game keeps them. Nothing was found that reads them
    uint64_t wanted = 0;                 // how many songs the finished setlist has
};

struct ReportMountedSetlist {
    Guid user{};
    uint32_t slot = kNoSlot;
    uint64_t setlist = 0;
};
struct ReportUnmountableSong {
    Guid user{};
    uint32_t slot = kNoSlot;
    uint32_t song = 0;
    std::string name;
};
struct ReportMountingProgress {
    Guid user{};
    uint32_t slot = kNoSlot;
    uint64_t setlist = 0;
    std::vector<std::string> loaded;
    std::vector<std::string> waiting; // or failed
};

// Tells the players in these slots that they have to confirm again.
struct LibraryUnreadyNotification {
    std::array<bool, 4> slots{};
};

struct ContinueToDifficultySelectResponse {
    Guid user{};
    bool done = false;
    std::vector<std::string> setlist;
};

enum class GreenRoomReason : uint32_t { None = 0, PlayerLeft = 2, Error = 3 }; // the game says why
struct ReturnToGreenRoomResponse {
    Guid user{};
    bool done = false;
    GreenRoomReason reason = GreenRoomReason::None;
};

// Difficulty select. The game numbers instruments in two ways. A part is 0 guitar, 1 bass, 2 drums,
// 3 pro drums, 4 vocals or 5 harmonies: what a player chooses. A track is 0 drums, 1 guitar, 2 bass
// or 3 vocals: what the song has. 6 is none, of both. A difficulty is 0 (easy) to 3 (expert).
constexpr uint32_t kNoPart = 6;
constexpr uint32_t kNoTrack = 6;
constexpr uint32_t kVocals = 3; // the track
constexpr size_t kTracks = 6;   // the places the game has for them
constexpr uint32_t TrackOf(uint32_t part) { // 409abc70
    constexpr std::array<uint32_t, kNoPart> kTrackOf{1, 2, 0, 0, kVocals, kVocals};
    return part < kTrackOf.size() ? kTrackOf[part] : kNoTrack;
}
struct Part {
    uint32_t part = kNoPart;
    bool free = false; // if not, it is shown, but cannot be chosen
};
struct DifficultySelectQuery {
    Guid user{};
    uint32_t slot = kNoSlot;
};
struct DifficultySelectQueryResponse {
    Guid user{};
    bool done = false;
    uint32_t slot = kNoSlot;
    std::vector<Part> parts;
    std::vector<uint32_t> difficulties;
};
// What the receiver can still choose, after `user` chose or changed their mind.
struct AllowedPartsUpdate {
    Guid user{};
    uint32_t slot = kNoSlot;
    std::vector<Part> parts;
    std::vector<uint32_t> difficulties;
};
// Of an instrument, and of a difficulty.
struct DifficultySelectSet {
    Guid user{};
    uint32_t slot = kNoSlot;
    uint32_t value = 0;
};
struct DifficultySelectSetResponse {
    Guid user{};
    bool done = false;
    uint32_t value = 0;
};
struct DifficultySelectClearSelection {
    Guid user{};
    uint32_t slot = kNoSlot;
    bool instrument = false;
    bool difficulty = false;
};

// A song. Its index is another one for every start, also of the same song: what a game says about an
// earlier one does not count.
struct StartSongLoad {
    std::vector<std::string> setlist;
    std::string venue;
    uint32_t song = 0;
};
// `songs_finished`, here and below: of this setlist. The games show it as "Song 2 of 3".
struct PrepareToRestart {
    bool from_results = false; // the games have counted the song as played, and take that back
    uint64_t songs_finished = 0;
    uint32_t song = 0;
};
// The answer to ContinueToNextSong and to SkipToNextSong.
struct NextSongResponse {
    Guid user{};
    bool done = false;
    uint64_t songs_finished = 0;
    uint32_t song = 0;
};
struct SongsFinished { // StartSong and SongLose
    uint64_t songs_finished = 0;
};

// During a song. `time` is the song's, in seconds.
// A piece of the song that the leader's game sends to the server while it loads: 8 KB of one of the
// song's files, packed. The bytes follow.
struct SongFileChunk {
    std::string song;
    std::string type;
    bool flag = false;
    uint64_t file = 0; // of `files`
    uint64_t files = 0;
    uint64_t packed_size = 0; // of the whole file
    uint64_t size = 0;        // unpacked
    uint64_t bytes = 0;       // here
};
struct NoFields {}; // SongUploadComplete

struct GameFinished {
    float time = 0;
    uint32_t slot = kNoSlot;
};
struct InSongSwitch { // OvershellSetActivated
    float time = 0;
    uint32_t slot = kNoSlot;
    bool on = false;
};
struct InSongNumber { // ChangeDifficultyInGame
    float time = 0;
    uint32_t slot = kNoSlot;
    uint32_t value = 0;
};
struct CommonPhrase { // CommonPhraseHitLastGem and CommonPhraseFail
    uint32_t phrase = 0;
    uint32_t gem_track = 0; // in the receiver's own order
};
struct BreFinish {
    uint32_t track = kNoTrack;
    bool hit = false;
};

// What a player did in a song, counted by their own game: some 250 numbers, which every game shows on
// the results screen. The server only needs to know where they end, and passes them on as they are.
struct StatsBlock {
    uint32_t score = 0;
    uint32_t bits = 0;
    std::vector<uint8_t> data;
};
StatsBlock MakeStats(uint32_t score); // of a player whose game cannot send them any more
struct UploadLocalStats {
    Guid user{};
    uint32_t slot = kNoSlot;
    StatsBlock stats;
};
struct SongWinPlayer {
    uint32_t track = kNoTrack;
    StatsBlock stats;
};
struct SongWin {
    std::vector<SongWinPlayer> players; // everyone who started it, or the games wait for the others
    uint64_t songs_finished = 0; // with this one
};

// On the results screen: ReadyUpOnSongResults and TauntingUpdateOnSongResults.
struct ResultsSwitch {
    Guid user{};
    uint32_t slot = kNoSlot;
    bool on = false;
};
struct ResultsChoice { // RestartSongFromSongResults, ContinueToNextSong and SkipToNextSong
    Guid user{};
    uint32_t number = 0;
};

// A player picked one of the messages of the pause menu. The game got them from `somp/get_emote_info`.
struct UserEmoteRequest {
    Guid user{};
    std::string online_name;
    std::string name;
    uint32_t slot = kNoSlot;
    uint32_t emote = 0;
};
struct UserEmoteResponse {
    Guid user{};
    bool sent = false;
    uint32_t reason = 3; // of a refusal. 1: too many messages, 3: none
};
struct UserEmoteNotification { // to the others
    std::string name;
    std::string online_name;
    uint32_t slot = kNoSlot;
    uint32_t emote = 0;
};

// RB4PC's own messages. Rock Band 4 sends what a player pressed, and Harmonix' server had the songs
// to count the score with. We have no songs on the server: each game counts for its own player, as it
// does offline, and tells the others. The emulator adds that (src/rb4/replacements/online_song.cpp).
constexpr uint32_t kReportVersion = 1;
enum class PlayerSongState : uint32_t { Playing = 0, Failed = 1, Saved = 2, Unknown = 5 };
struct PlayerReport { // some 20 a second
    uint32_t version = kReportVersion;
    uint32_t song = 0;
    uint32_t track = kNoTrack;
    std::array<uint32_t, kTracks> gem_tracks{}; // by track: this game's own number of its notes
    float time = 0;
    bool band_failed = false;
    uint32_t fails = 0;
    uint32_t score = 0;
    uint32_t number4 = 0;
    uint32_t number8 = 0;
    uint32_t sustain_points = 0;
    float crowd_meter = 0;
    uint32_t multiplier = 1;
    float energy = 0;        // of overdrive, at `deployed_beat` if it is on
    float deployed_beat = 0; // -FLT_MAX if not
    PlayerSongState state = PlayerSongState::Unknown;
    float number28 = 0;
    float failed_at = 0;
    float vocal_time = 0;
    uint32_t vocal_parts = 1;
    std::array<uint32_t, kTracks> vocal_numbers{}; // two of each part
};
// This player's overdrive brought back the one on `track`.
struct SaveReport {
    uint32_t song = 0;
    uint32_t track = kNoTrack;
};
// This player finished their part of a phrase that is shared with others, or missed it.
struct PhraseReport {
    uint32_t song = 0;
    uint32_t phrase = 0;
    bool hit = false;
};
// And the big rock ending.
struct BigEndingReport {
    uint32_t song = 0;
    bool hit = false;
};
inline constexpr const char* kOwnMessages[] = {
    "RB4PC_PlayerState",
    "RB4PC_Save",
    "RB4PC_Phrase",
    "RB4PC_BigEnding",
};

// Reading and writing. Read is false when the message is not one.
template <class Message>
bool Read(RakNet::BitStream& data, Message& message);
template <class Message>
void Write(RakNet::BitStream& data, const Message& message);

} // namespace Somp
