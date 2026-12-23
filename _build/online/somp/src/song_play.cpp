// A song: loading, the common start, how everyone is doing, and the results. The server has no songs
// and counts nothing. Each game counts for its own player and reports it, and the server gives every
// game what the others reported (docs/PROTOCOL.md, "Playing a song"). It never makes up a score.
#include <algorithm>
#include <string_view>
#include <utility>

#include "common.h"
#include "room.h"

namespace Somp {

namespace {

using std::chrono::milliseconds;
using std::chrono::seconds;

// Ones that nobody has to own an expansion for.
constexpr std::array kVenues{"big_club_standard",   "small_club_roadhouse", "arena",
                             "big_club_industrial", "small_club_trashed",   "big_club_toys",
                             "small_club_industrial"};
constexpr auto kLoadRemind = seconds{10};   // of a game that still loads
constexpr auto kRemindAfter = seconds{30};  // of a game that reports nothing
constexpr auto kLoadLimit = seconds{180};   // then the band goes back
constexpr auto kResultsLimit = seconds{5};  // for a player's results, once their game has finished
constexpr auto kSilenceLimit = seconds{20}; // of a game, when all others have finished
constexpr int kMaxPing = 500;
constexpr uint64_t kMaxSongFiles = 16; // the game sends 3
constexpr uint64_t kMaxSongFileBytes = 256 << 20;
constexpr uint64_t kUnknown = ~uint64_t{0};
constexpr auto kTellAgainAfter = seconds{2};

// Of the band state and of the games' reports.
bool Failed(const std::optional<PlayerReport>& report) {
    return report && report->state == PlayerSongState::Failed;
}

} // namespace

// Performers.

Room::Performer* Room::PerformerOf(const MemberEntry& member) {
    const auto found =
        std::find_if(song.performers.begin(), song.performers.end(),
                     [&](const Performer& p) { return p.here && p.peer == member.peer; });
    return found == song.performers.end() ? nullptr : &*found;
}

Room::Performer* Room::PerformerOn(uint32_t track) {
    const auto found = std::find_if(song.performers.begin(), song.performers.end(),
                                    [&](const Performer& p) { return p.track == track; });
    return found == song.performers.end() ? nullptr : &*found;
}

template <class Test>
bool Room::AllHere(Test&& test) {
    return std::all_of(song.performers.begin(), song.performers.end(),
                       [&](const Performer& p) { return !p.here || test(p); });
}

// Someone left, and at least two are still here.
void Room::PerformerGone() {
    for (Performer& performer : song.performers) {
        const MemberEntry* member = FindMember(performer.peer);
        if (performer.here && !(member && PlayerOf(*member))) {
            performer.here = false;
            performer.state.reset();
            Emit("performer_left", session,
                 PlayerField(performer.peer) + TextField("name", performer.name));
        }
    }
    ApplySong(); // PollSong goes on without them
}

// Messages.

bool Room::OnSongMessage(std::string_view name, RakNet::BitStream& data, MemberEntry& member) {
    if (!In(Stage::InGame)) {
        return false;
    }
    if (name == "RequestSongRestart") {
        LeaveGreenRoom message; // the same single field
        if (!Read(data, message) || message.user != member.join.user || !IsLeader(member) ||
            song.step == SongStep::Loading) {
            return false;
        }
        Restart(song.won);
        return true;
    }
    if (name == "SkipToNextSong") {
        ResultsChoice message;
        if (!Read(data, message) || message.user != member.join.user) {
            return false;
        }
        NextSong("SkipToNextSong_Response", member);
        return true;
    }
    Performer* performer = PerformerOf(member);
    if (name == "SongFileChunk") {
        return OnSongFile(data, member);
    }
    if (performer && name == "ReadyToPlay") {
        OnReadyToPlay(member, *performer);
        return true;
    }
    if (performer && song.step == SongStep::Playing && OnPerformerMessage(name, data, *performer)) {
        return true;
    }
    if (song.step == SongStep::Results) {
        return OnResultsMessage(name, data, member);
    }
    if (Player* player = PlayerOf(member); player && name == "ChangeDifficultyInGame") {
        InSongNumber message;
        if (!Read(data, message) || message.value > 3) {
            return false;
        }
        player->difficulty = message.value;
        return true;
    }
    return false;
}

// What counts only while the song is played. The games say the same things again on the results
// screen, and what they say about an earlier song may still be on its way.
bool Room::OnPerformerMessage(std::string_view name, RakNet::BitStream& data,
                              Performer& performer) {
    const auto read = [&](auto& message) {
        return Read(data, message) && message.song == song.index;
    };
    const auto to_others = [&](auto&& send) {
        for (const Performer& other : song.performers) {
            if (other.here && &other != &performer) {
                send(other);
            }
        }
    };
    if (name == "RB4PC_PlayerState") {
        PlayerReport report;
        if (!read(report) || report.version != kReportVersion || report.track != performer.track) {
            return false;
        }
        OnReport(report, performer);
        return true;
    }
    if (name == "RB4PC_Save") {
        SaveReport message;
        if (!read(message)) {
            return false;
        }
        Performer* other = PerformerOn(message.track);
        if (other && other->here && other != &performer && Failed(other->report) && !other->saved) {
            other->saved = true;
            ApplySong();
            sender.SendNow();
            Emit("rescued", session,
                 PlayerField(performer.peer) + TextField("name", other->name));
        }
        return true;
    }
    if (name == "RB4PC_Phrase") {
        PhraseReport message;
        if (!read(message)) {
            return false;
        }
        to_others([&](const Performer& other) {
            const uint32_t gem_track = other.report ? other.report->gem_tracks[performer.track]
                                                    : kUnset;
            if (gem_track != kUnset) {
                Send(message.hit ? "CommonPhraseHitLastGem" : "CommonPhraseFail",
                     CommonPhrase{message.phrase, gem_track}, other.peer);
            }
        });
        return true;
    }
    if (name == "RB4PC_BigEnding") {
        BigEndingReport message;
        if (!read(message)) {
            return false;
        }
        to_others([&](const Performer& other) {
            Send("BreFinish", BreFinish{performer.track, message.hit}, other.peer);
        });
        return true;
    }
    if (name == "OvershellSetActivated") {
        InSongSwitch message;
        if (!Read(data, message)) {
            return false;
        }
        performer.menu_open = message.on;
        ApplySong();
        return true;
    }
    if (name == "UploadLocalStats") { // before GameFinished
        UploadLocalStats message;
        if (!Read(data, message) || performer.stats) {
            return false;
        }
        performer.stats = std::move(message.stats);
        return true;
    }
    if (name == "GameFinished") {
        GameFinished message;
        if (!Read(data, message)) {
            return false;
        }
        if (!performer.finished_at) {
            performer.finished_at = Clock::now();
            Emit("finished", session,
                 PlayerField(performer.peer) + TextField("name", performer.name) +
                     Number("score", performer.stats ? performer.stats->score : 0));
        }
        return true;
    }
    return false;
}

bool Room::OnResultsMessage(std::string_view name, RakNet::BitStream& data, MemberEntry& member) {
    if (name == "ReadyUpOnSongResults" || name == "TauntingUpdateOnSongResults") {
        ResultsSwitch message;
        Player* player = PlayerOf(member);
        if (!player || !Read(data, message) || message.user != member.join.user) {
            return false;
        }
        (name == "ReadyUpOnSongResults" ? player->ready_on_results : player->taunting) = message.on;
        return true;
    }
    if (name == "RestartSongFromSongResults" || name == "ContinueToNextSong") {
        ResultsChoice message;
        if (!Read(data, message) || message.user != member.join.user) {
            return false;
        }
        if (name == "ContinueToNextSong") {
            NextSong("ContinueToNextSong_Response", member);
        } else if (IsLeader(member)) {
            Restart(song.won);
        }
        return true;
    }
    return false;
}

// Loading and starting.

void Room::PlaySetlist() {
    Enter(Stage::InGame);
    song.place = 0;
    StartLoading();
    StartSongLoad message{.venue = kVenues[song.index % kVenues.size()], .song = song.index};
    for (const SetlistSong& each : setlist) {
        message.setlist.push_back(each.name);
    }
    SendToBand("StartSongLoad", message);
}

// Each game answers with ReadyToPlay.
void Room::StartLoading() {
    ++song.index;
    song.won = false;
    song.upload = {};
    song.performers.clear();
    std::string tracks;
    for (const MemberEntry* member : Band()) {
        Player* player = PlayerOf(*member);
        player->ready_on_results = false;
        player->taunting = false;
        Performer performer{.peer = member->peer, .name = member->join.name};
        performer.track = player->track;
        song.performers.push_back(std::move(performer));
        tracks += (tracks.empty() ? "" : ",") + std::to_string(player->track);
    }
    EnterStep(SongStep::Loading);
    sender.SendNow();
    Emit("song_load", session,
         "\"song\":" + JsonString(LogSafe(setlist[song.place].name)) +
             Number("index", song.index) + Number("place", song.place + 1) +
             Number("of", setlist.size()) + ",\"tracks\":[" + tracks + "]");
}

void Room::EnterStep(SongStep step) {
    song.step = step;
    song.since = Clock::now();
    song.reminded = false;
}

void Room::Restart(bool from_results) {
    Emit("song_restart", session, "\"song\":" + JsonString(LogSafe(setlist[song.place].name)));
    StartLoading();
    SendToBand("PrepareToRestart",
               PrepareToRestart{
                   .from_results = from_results, .songs_finished = song.place, .song = song.index});
}

// After the last song the leader's choice leads to the library: the answer to it alone would take
// the games to their main menus.
void Room::NextSong(const char* answer, MemberEntry& member) {
    const Guid user = member.join.user;
    if (!IsLeader(member) || song.step == SongStep::Loading) {
        Send(answer, NextSongResponse{.user = user}, member.peer);
        return;
    }
    if (song.place + 1 >= setlist.size()) {
        OnOpenLibrary("ReturnToLibrary", member);
        return;
    }
    ++song.place;
    StartLoading();
    SendToBand(answer, NextSongResponse{.user = user,
                                        .done = true,
                                        .songs_finished = song.place,
                                        .song = song.index});
}

// The leader's game sends the song's files, for Harmonix's server to count with. Everybody else's
// waits, without an end, until the server says that it has them all.
bool Room::OnSongFile(RakNet::BitStream& data, const MemberEntry& member) {
    SongFileChunk chunk;
    if (song.step != SongStep::Loading || !Read(data, chunk) || chunk.files > kMaxSongFiles ||
        chunk.file >= chunk.files || chunk.packed_size > kMaxSongFileBytes ||
        chunk.bytes > chunk.packed_size ||
        BYTES_TO_BITS(chunk.bytes) > data.GetNumberOfUnreadBits()) {
        return false;
    }
    data.IgnoreBits(static_cast<RakNet::BitSize_t>(BYTES_TO_BITS(chunk.bytes)));
    Upload& upload = song.upload;
    if (upload.from != member.peer || upload.missing.size() != chunk.files) {
        upload = {.from = member.peer, .missing = std::vector(chunk.files, kUnknown)};
    }
    uint64_t& missing = upload.missing[chunk.file];
    if (missing == kUnknown) {
        missing = chunk.packed_size;
    }
    missing -= std::min(missing, chunk.bytes);
    upload.bytes += chunk.bytes;
    if (!upload.complete && std::all_of(upload.missing.begin(), upload.missing.end(),
                                        [](uint64_t bytes) { return bytes == 0; })) {
        upload.complete = true;
        Emit("song_uploaded", session,
             PlayerField(member.peer) + TextField("name", member.join.name) +
                 TextField("song", chunk.song) + Number("files", chunk.files) +
                 Number("bytes", upload.bytes));
        TellUploadComplete();
    }
    return true;
}

// Told again until they have loaded the song: a game forgets it when it begins to load one, and that
// may be later than the upload.
void Room::TellUploadComplete() {
    song.upload.told_at = Clock::now();
    for (const Performer& performer : song.performers) {
        if (performer.here && !performer.ready && performer.peer != song.upload.from) {
            Send("SongUploadComplete", NoFields{}, performer.peer);
        }
    }
}

// The game has its copy of the song's state by now, and reads it from here on.
void Room::OnReadyToPlay(MemberEntry& member, Performer& performer) {
    if (song.step != SongStep::Loading || performer.ready) {
        return;
    }
    performer.ready = true;
    performer.state = std::make_unique<SongStateReplica>();
    performer.state->SetNetworkIDManager(&objects);
    performer.state->SetNetworkID(SongStateId(member.index));
    performer.state->only_for = member.peer;
    ApplySong();
    sender.Reference(performer.state.get());
    Emit("ready_to_play", session,
         PlayerField(member.peer) + TextField("name", performer.name) +
             Number("ms", std::chrono::duration_cast<milliseconds>(Clock::now() - song.since)
                              .count()));
}

// A game starts when it is told to. Whoever is reached soonest is told last, so that all start
// together; the way there takes half of a ping.
void Room::ScheduleStart() {
    const auto ping = [&](const Performer& p) {
        return std::clamp(peer->GetAveragePing(p.peer), 0, kMaxPing);
    };
    int longest = 0;
    for (const Performer& performer : song.performers) {
        longest = performer.here ? std::max(longest, ping(performer)) : longest;
    }
    std::string pings;
    for (Performer& performer : song.performers) {
        if (performer.here) {
            performer.starts_at = Clock::now() + milliseconds{(longest - ping(performer)) / 2};
            pings += (pings.empty() ? "" : ",") + std::to_string(ping(performer));
        }
    }
    EnterStep(SongStep::Playing);
    Emit("song_start", session, "\"pings\":[" + pings + "]");
}

// Playing.

void Room::OnReport(const PlayerReport& report, Performer& performer) {
    const bool had_failed = Failed(performer.report);
    const bool same_fail = had_failed && Failed(report) && performer.report->fails == report.fails;
    if (!same_fail) {
        performer.saved = false; // their own game knows
        if (Failed(report)) {
            Emit("failed", session,
                 PlayerField(performer.peer) + TextField("name", performer.name));
        } else if (had_failed && report.state == PlayerSongState::Saved) {
            Emit("saved", session,
                 PlayerField(performer.peer) + TextField("name", performer.name));
        }
    }
    performer.report = report;
    performer.reported_at = Clock::now();
    ApplySong();
}

void Room::ApplySong() {
    SongState all;
    all.song = song.index;
    for (const Performer& performer : song.performers) {
        if (performer.track >= all.tracks.size()) {
            continue;
        }
        Performance& to = all.tracks[performer.track];
        to.valid = performer.report || !performer.here;
        to.idle = performer.menu_open;
        to.left = !performer.here;
        if (!performer.report) {
            continue;
        }
        const PlayerReport& from = *performer.report;
        to.score = from.score;
        to.number4 = from.number4;
        to.number8 = from.number8;
        to.sustain_points = from.sustain_points;
        to.crowd_meter = from.crowd_meter;
        to.multiplier = from.multiplier;
        to.energy = from.energy;
        to.deployed_beat = from.deployed_beat;
        to.state = performer.saved ? PlayerSongState::Saved : from.state;
        to.number28 = from.number28;
        to.failed_at = from.failed_at;
        if (performer.track == kVocals) {
            all.vocal_time = from.vocal_time;
            // The game does not check how many it has places for.
            all.vocal_parts = std::min<uint32_t>(from.vocal_parts, 3);
            all.vocal_numbers = from.vocal_numbers;
        }
    }
    for (Performer& performer : song.performers) {
        if (performer.state) {
            performer.state->state = all;
            performer.state->state.time = performer.report ? performer.report->time : 0;
        }
    }
}

// What happens with time, and what everyone has to agree on.
void Room::PollSong() {
    if (!In(Stage::InGame)) {
        return;
    }
    const auto now = Clock::now();
    const auto remind = [&](const char* event, auto&& late) {
        if (song.reminded || now - song.since < (song.step == SongStep::Loading ? kLoadRemind : kRemindAfter)) {
            return;
        }
        song.reminded = true;
        for (const Performer& performer : song.performers) {
            if (performer.here && late(performer)) {
                Emit(event, session,
                     PlayerField(performer.peer) + TextField("name", performer.name));
            }
        }
    };
    if (song.step == SongStep::Loading) {
        if (AllHere([](const Performer& p) { return p.ready; })) {
            ScheduleStart();
        } else if (now - song.since > kLoadLimit) {
            BackToGreenRoom(kNobody, GreenRoomReason::Error);
            return;
        } else {
            remind("still_loading", [](const Performer& p) { return !p.ready; });
            if (song.upload.complete && now - song.upload.told_at > kTellAgainAfter) {
                TellUploadComplete();
            }
        }
    }
    if (song.step != SongStep::Playing) {
        return;
    }
    for (Performer& performer : song.performers) {
        if (performer.here && performer.starts_at && now >= *performer.starts_at) {
            performer.starts_at.reset();
            Send("StartSong", SongsFinished{song.place}, performer.peer);
        }
    }
    remind("no_scores", [](const Performer& p) { return !p.report; });

    const bool somebody_finished =
        std::any_of(song.performers.begin(), song.performers.end(),
                    [](const Performer& p) { return p.here && p.finished_at; });
    if (somebody_finished && AllHere([&](const Performer& p) {
            return p.finished_at ? p.stats || now - *p.finished_at > kResultsLimit
                                 : now - std::max(p.reported_at, song.since) > kSilenceLimit;
        })) {
        Win();
    } else if (!somebody_finished && AllHere([](const Performer& p) {
                   return p.report && p.report->band_failed;
               })) {
        Lose();
    }
}

// The end.

void Room::Win() {
    SongWin message{.songs_finished = song.place + 1};
    std::string scores;
    for (const Performer& performer : song.performers) {
        // The last score that is known, for whoever left or whose game sent no results.
        const uint32_t score = performer.stats    ? performer.stats->score
                               : performer.report ? performer.report->score
                                                  : 0;
        message.players.push_back(
            {performer.track, performer.stats ? *performer.stats : MakeStats(score)});
        scores += (scores.empty() ? "" : ",") + std::string{"{\"name\":"} +
                  JsonString(LogSafe(performer.name)) + Number("score", score) +
                  ",\"complete\":" + (performer.stats ? "true" : "false") + "}";
    }
    song.won = true;
    EnterStep(SongStep::Results);
    SendToBand("SongWin", message);
    Emit("song_won", session, "\"scores\":[" + scores + "]");
}

void Room::Lose() {
    EnterStep(SongStep::Results);
    SendToBand("SongLose", SongsFinished{song.place});
    Emit("song_lost", session);
}

} // namespace Somp
