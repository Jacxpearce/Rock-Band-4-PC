#include "messages.h"

#include <cmath>

#include "RakString.h"
#include "band_state.h"

namespace Somp {

namespace {

constexpr uint64_t kMaxListed = 20000; // more songs than exist
constexpr uint32_t kStatsVersion = 3;  // 412e3fc4

template <class F>
bool StatsFields(F& f, uint32_t& score);

class In {
public:
    explicit In(RakNet::BitStream& data_) : data{data_} {}

    bool operator()(uint16_t& value) {
        return data.ReadCompressed(value);
    }
    bool operator()(uint32_t& value) {
        return data.ReadCompressed(value);
    }
    bool operator()(uint64_t& value) {
        return data.ReadCompressed(value);
    }
    bool operator()(bool& value) {
        return data.Read(value);
    }
    bool operator()(float& value) {
        const bool read = data.Read(value);
        value = std::isfinite(value) ? value : 0; // others would be sent on and on, as changed
        return read;
    }
    bool operator()(StatsBlock& stats) {
        const auto start = data.GetReadOffset();
        if (!StatsFields(*this, stats.score)) {
            return false;
        }
        stats.bits = data.GetReadOffset() - start;
        stats.data.resize(BITS_TO_BYTES(stats.bits));
        data.SetReadOffset(start);
        return data.ReadBits(stats.data.data(), stats.bits, false);
    }
    bool operator()(std::string& value) {
        RakNet::RakString text;
        if (!text.DeserializeCompressed(&data, false)) {
            return false;
        }
        value = text.C_String();
        return true;
    }
    bool operator()(Text& text) {
        return (*this)(text.value) && text.value.size() <= kMaxTextBytes;
    }
    template <class T>
        requires std::is_enum_v<T>
    bool operator()(T& value) {
        std::underlying_type_t<T> number{};
        const bool read = (*this)(number);
        value = static_cast<T>(number);
        return read;
    }
    template <class T>
        requires std::is_class_v<T>
    bool operator()(T& value) {
        return Fields(*this, value);
    }
    template <class T, size_t N>
    bool operator()(std::array<T, N>& values) {
        for (T& value : values) {
            if (!(*this)(value)) {
                return false;
            }
        }
        return true;
    }
    template <class T>
    bool operator()(std::vector<T>& values) {
        uint64_t count = 0;
        if (!(*this)(count) || count > kMaxListed) {
            return false;
        }
        values.clear();
        for (uint64_t i = 0; i < count; ++i) {
            T value{};
            if (!(*this)(value)) {
                return false;
            }
            values.push_back(std::move(value));
        }
        return true;
    }

private:
    RakNet::BitStream& data;
};

class Out {
public:
    explicit Out(RakNet::BitStream& data_) : data{data_} {}

    template <class T>
        requires std::is_integral_v<T>
    bool operator()(const T& value) {
        data.WriteCompressed(value);
        return true;
    }
    bool operator()(const bool& value) {
        value ? data.Write1() : data.Write0();
        return true;
    }
    bool operator()(const float& value) {
        data.Write(value);
        return true;
    }
    bool operator()(const StatsBlock& stats) {
        data.WriteBits(stats.data.data(), stats.bits, false);
        return true;
    }
    bool operator()(const std::string& value) {
        RakNet::RakString::SerializeCompressed(value.c_str(), &data, 0, false);
        return true;
    }
    bool operator()(const Text& text) {
        return (*this)(text.value);
    }
    template <class T>
        requires std::is_enum_v<T>
    bool operator()(const T& value) {
        return (*this)(static_cast<std::underlying_type_t<T>>(value));
    }
    template <class T>
        requires std::is_class_v<T>
    bool operator()(const T& value) {
        return Fields(*this, value);
    }
    template <class T, size_t N>
    bool operator()(const std::array<T, N>& values) {
        for (const T& value : values) {
            (*this)(value);
        }
        return true;
    }
    template <class T>
    bool operator()(const std::vector<T>& values) {
        (*this)(uint64_t{values.size()});
        for (const T& value : values) {
            (*this)(value);
        }
        return true;
    }

private:
    RakNet::BitStream& data;
};

// The fields of each message, in their order. `m` is const when writing.

template <class F, class... Field>
bool All(F& f, Field&... fields) {
    return (f(fields) && ...);
}

template <class F>
bool Options(F& f, auto& o) {
    return All(f, o.privacy, o.setlist_type, o.setlist_order, o.setlist_length, o.flags,
               o.objective, o.song_preference, o.unknown20, o.unknown24);
}

template <class M, class T>
concept Is = std::is_same_v<std::remove_const_t<M>, T>;

template <class F>
bool Fields(F& f, Is<JoinGreenRoom> auto& m) {
    return All(f, m.version, m.network_version, m.protocol_hash, m.update_number, m.creates_session,
               m.user, m.name, m.account, m.online_name, m.featured_icon, m.unlocks, m.songs) &&
           Options(f, m.options);
}
template <class F>
bool Fields(F& f, Is<JoinGreenRoomResponse> auto& m) {
    return All(f, m.index, m.joined, m.wrong_version, m.expected_version, m.full, m.can_play_alone,
               m.featured_icons[0], m.featured_icons[1]);
}
template <class F>
bool Fields(F& f, Is<LeaveGreenRoom> auto& m) {
    return f(m.user);
}
template <class F>
bool Fields(F& f, Is<LeaveGreenRoomResponse> auto& m) {
    return All(f, m.left, m.reason);
}
template <class F>
bool Fields(F& f, Is<ChangeSettings> auto& m) {
    return All(f, m.user, m.setting44, m.setting40, m.no_fail, m.setting1e2, m.setting1e3,
               m.setting1e1, m.unknown28, m.unknown29);
}
template <class F>
bool Fields(F& f, Is<ChangeSessionOptions> auto& m) {
    return f(m.user) && Options(f, m.options);
}
template <class F>
bool Fields(F& f, Is<ReadyUp> auto& m) {
    return All(f, m.user, m.slot, m.controller, m.songs);
}
template <class F>
bool Fields(F& f, Is<ReadyUpResponse> auto& m) {
    return All(f, m.user, m.slot, m.ready, m.error, m.catch_up, m.stage, m.common_songs, m.setlist,
               m.unknown88, m.venue, m.unknown98);
}
template <class F>
bool Fields(F& f, Is<UserResult> auto& m) {
    return All(f, m.user, m.done);
}
template <class F>
bool Fields(F& f, Is<ContinueToLibraryResponse> auto& m) {
    return All(f, m.user, m.done, m.common_songs, m.flags);
}
template <class F>
bool Fields(F& f, Is<UpdateLibrarySongs> auto& m) {
    return All(f, m.common_songs, m.failed_to_load, m.removed, m.by_join, m.by_leaving);
}
template <class F>
bool Fields(F& f, Is<LibrarySetSongSelection> auto& m) {
    return All(f, m.user, m.name, m.song);
}
template <class F>
bool Fields(F& f, Is<SetlistSong> auto& m) {
    return All(f, m.name, m.song, m.account);
}
template <class F>
bool Fields(F& f, Is<SlotSongs> auto& m) {
    return All(f, m.loaded, m.confirmed, m.picked, m.allowed, m.can_pick);
}
template <class F>
bool Fields(F& f, Is<SetlistChanged> auto& m) {
    return All(f, m.setlist, m.songs, m.slots, m.unknownb8, m.wanted);
}
template <class F>
bool Fields(F& f, Is<ReportMountedSetlist> auto& m) {
    return All(f, m.user, m.slot, m.setlist);
}
template <class F>
bool Fields(F& f, Is<ReportUnmountableSong> auto& m) {
    return All(f, m.user, m.slot, m.song, m.name);
}
template <class F>
bool Fields(F& f, Is<ReportMountingProgress> auto& m) {
    return All(f, m.user, m.slot, m.setlist, m.loaded, m.waiting);
}
template <class F>
bool Fields(F& f, Is<LibraryUnreadyNotification> auto& m) {
    return f(m.slots);
}
template <class F>
bool Fields(F& f, Is<ContinueToDifficultySelectResponse> auto& m) {
    return All(f, m.user, m.done, m.setlist);
}
template <class F>
bool Fields(F& f, Is<ReturnToGreenRoomResponse> auto& m) {
    return All(f, m.user, m.done, m.reason);
}
template <class F>
bool Fields(F& f, Is<Part> auto& m) {
    return All(f, m.part, m.free);
}
template <class F>
bool Fields(F& f, Is<DifficultySelectQuery> auto& m) {
    return All(f, m.user, m.slot);
}
template <class F>
bool Fields(F& f, Is<DifficultySelectQueryResponse> auto& m) {
    return All(f, m.user, m.done, m.slot, m.parts, m.difficulties);
}
template <class F>
bool Fields(F& f, Is<AllowedPartsUpdate> auto& m) {
    return All(f, m.user, m.slot, m.parts, m.difficulties);
}
template <class F>
bool Fields(F& f, Is<DifficultySelectSet> auto& m) {
    return All(f, m.user, m.slot, m.value);
}
template <class F>
bool Fields(F& f, Is<DifficultySelectSetResponse> auto& m) {
    return All(f, m.user, m.done, m.value);
}
template <class F>
bool Fields(F& f, Is<DifficultySelectClearSelection> auto& m) {
    return All(f, m.user, m.slot, m.instrument, m.difficulty);
}
template <class F>
bool Fields(F& f, Is<StartSongLoad> auto& m) {
    return All(f, m.setlist, m.venue, m.song);
}
template <class F>
bool Fields(F& f, Is<PrepareToRestart> auto& m) {
    return All(f, m.from_results, m.songs_finished, m.song);
}
template <class F>
bool Fields(F& f, Is<NextSongResponse> auto& m) {
    return All(f, m.user, m.done, m.songs_finished, m.song);
}
template <class F>
bool Fields(F& f, Is<SongsFinished> auto& m) {
    return f(m.songs_finished);
}
template <class F>
bool Fields(F& f, Is<SongFileChunk> auto& m) {
    return All(f, m.song, m.type, m.flag, m.file, m.files, m.packed_size, m.size, m.bytes);
}
template <class F>
bool Fields(F&, Is<NoFields> auto&) {
    return true;
}
template <class F>
bool Fields(F& f, Is<GameFinished> auto& m) {
    return All(f, m.time, m.slot);
}
template <class F>
bool Fields(F& f, Is<InSongSwitch> auto& m) {
    return All(f, m.time, m.slot, m.on);
}
template <class F>
bool Fields(F& f, Is<InSongNumber> auto& m) {
    return All(f, m.time, m.slot, m.value);
}
template <class F>
bool Fields(F& f, Is<CommonPhrase> auto& m) {
    return All(f, m.phrase, m.gem_track);
}
template <class F>
bool Fields(F& f, Is<BreFinish> auto& m) {
    return All(f, m.track, m.hit);
}
template <class F>
bool Fields(F& f, Is<UploadLocalStats> auto& m) {
    return All(f, m.user, m.slot, m.stats);
}
template <class F>
bool Fields(F& f, Is<SongWinPlayer> auto& m) {
    return All(f, m.track, m.stats);
}
template <class F>
bool Fields(F& f, Is<SongWin> auto& m) {
    return All(f, m.players, m.songs_finished);
}
template <class F>
bool Fields(F& f, Is<ResultsSwitch> auto& m) {
    return All(f, m.user, m.slot, m.on);
}
template <class F>
bool Fields(F& f, Is<ResultsChoice> auto& m) {
    return All(f, m.user, m.number);
}
template <class F>
bool Fields(F& f, Is<UserEmoteRequest> auto& m) {
    return All(f, m.user, m.online_name, m.name, m.slot, m.emote);
}
template <class F>
bool Fields(F& f, Is<UserEmoteResponse> auto& m) {
    return All(f, m.user, m.sent, m.reason);
}
template <class F>
bool Fields(F& f, Is<UserEmoteNotification> auto& m) {
    return All(f, m.name, m.online_name, m.slot, m.emote);
}
template <class F>
bool Fields(F& f, Is<PlayerReport> auto& m) {
    return All(f, m.version, m.song, m.track, m.gem_tracks, m.time, m.band_failed, m.fails, m.score,
               m.number4, m.number8, m.sustain_points, m.crowd_meter, m.multiplier, m.energy,
               m.deployed_beat, m.state, m.number28, m.failed_at, m.vocal_time, m.vocal_parts,
               m.vocal_numbers);
}
template <class F>
bool Fields(F& f, Is<SaveReport> auto& m) {
    return All(f, m.song, m.track);
}
template <class F>
bool Fields(F& f, Is<PhraseReport> auto& m) {
    return All(f, m.song, m.phrase, m.hit);
}
template <class F>
bool Fields(F& f, Is<BigEndingReport> auto& m) {
    return All(f, m.song, m.hit);
}

// The layout of a player's results (40a74b60, and 40a764b0 to read them). When reading, every number
// but the score is skipped. When writing, it is 0.
template <class F>
bool StatsFields(F& f, uint32_t& score) {
    const auto times = [](int count, auto&& read) {
        while (count > 0 && read()) {
            --count;
        }
        return count == 0;
    };
    const auto one = [&]<class T>(T value) { return f(value); };
    const auto ints = [&](int count) { return times(count, [&] { return one(uint32_t{}); }); };
    const auto floats = [&](int count) { return times(count, [&] { return one(0.0f); }); };
    const auto bools = [&](int count) { return times(count, [&] { return one(false); }); };
    const auto text = [&] { return one(std::string{}); };
    const auto a = [&] { return bools(1) && ints(1) && floats(1) && ints(2) && bools(1); };
    const auto b = [&] { return floats(2) && ints(2) && floats(1); };
    const auto c = [&] { return text() && ints(2) && bools(2); };
    uint32_t version = kStatsVersion;
    return f(version) && version == kStatsVersion && ints(30) && times(10, a) && ints(12) &&
           one(std::vector<std::string>{}) && ints(2) && floats(7) && ints(1) && floats(1) &&
           ints(1) && floats(1) && bools(4) && floats(3) && one(uint64_t{}) && floats(3) &&
           times(4, b) && floats(2) && ints(4) && floats(3) && ints(7) && floats(2) && times(4, b) &&
           floats(1) && times(4, b) && floats(1) && ints(2) && f(score) && floats(2) && bools(2) &&
           text() && times(4, c) && ints(5) && floats(2) && ints(1);
}

template <class F>
bool Fields(F& f, Is<OvershellStateUpdate> auto& m) {
    auto& p = m.profile;
    return All(f, m.overshell_slot, p.numbers0, p.flags10, p.id18, p.numbers20, p.texts40, p.idc0,
               p.textsc8);
}

template <class F>
bool Fields(F& f, Is<TrackTextureUpdate> auto& m) {
    return All(f, m.user, m.texture, m.color);
}

} // namespace

template <class Message>
bool Read(RakNet::BitStream& data, Message& message) {
    In in{data};
    return Fields(in, message);
}

template <class Message>
void Write(RakNet::BitStream& data, const Message& message) {
    Out out{data};
    Fields(out, message);
}

StatsBlock MakeStats(uint32_t score) {
    RakNet::BitStream data;
    Out out{data};
    StatsFields(out, score);
    return {score, data.GetNumberOfBitsUsed(), {data.GetData(), data.GetData() + data.GetNumberOfBytesUsed()}};
}

#define SOMP_MESSAGE(Name)                                                                         \
    template bool Read(RakNet::BitStream&, Name&);                                                 \
    template void Write(RakNet::BitStream&, const Name&);
SOMP_MESSAGE(JoinGreenRoom)
SOMP_MESSAGE(JoinGreenRoomResponse)
SOMP_MESSAGE(LeaveGreenRoom)
SOMP_MESSAGE(LeaveGreenRoomResponse)
SOMP_MESSAGE(ChangeSettings)
SOMP_MESSAGE(ChangeSessionOptions)
SOMP_MESSAGE(ReadyUp)
SOMP_MESSAGE(ReadyUpResponse)
SOMP_MESSAGE(UserResult)
SOMP_MESSAGE(ContinueToLibraryResponse)
SOMP_MESSAGE(UpdateLibrarySongs)
SOMP_MESSAGE(LibrarySetSongSelection)
SOMP_MESSAGE(SetlistChanged)
SOMP_MESSAGE(ReportMountedSetlist)
SOMP_MESSAGE(ReportUnmountableSong)
SOMP_MESSAGE(ReportMountingProgress)
SOMP_MESSAGE(LibraryUnreadyNotification)
SOMP_MESSAGE(ContinueToDifficultySelectResponse)
SOMP_MESSAGE(ReturnToGreenRoomResponse)
SOMP_MESSAGE(DifficultySelectQuery)
SOMP_MESSAGE(DifficultySelectQueryResponse)
SOMP_MESSAGE(AllowedPartsUpdate)
SOMP_MESSAGE(DifficultySelectSet)
SOMP_MESSAGE(DifficultySelectSetResponse)
SOMP_MESSAGE(DifficultySelectClearSelection)
SOMP_MESSAGE(OvershellStateUpdate)
SOMP_MESSAGE(TrackTextureUpdate)
SOMP_MESSAGE(StartSongLoad)
SOMP_MESSAGE(PrepareToRestart)
SOMP_MESSAGE(NextSongResponse)
SOMP_MESSAGE(SongsFinished)
SOMP_MESSAGE(SongFileChunk)
SOMP_MESSAGE(NoFields)
SOMP_MESSAGE(GameFinished)
SOMP_MESSAGE(InSongSwitch)
SOMP_MESSAGE(InSongNumber)
SOMP_MESSAGE(CommonPhrase)
SOMP_MESSAGE(BreFinish)
SOMP_MESSAGE(UploadLocalStats)
SOMP_MESSAGE(SongWin)
SOMP_MESSAGE(ResultsSwitch)
SOMP_MESSAGE(ResultsChoice)
SOMP_MESSAGE(UserEmoteRequest)
SOMP_MESSAGE(UserEmoteResponse)
SOMP_MESSAGE(UserEmoteNotification)
SOMP_MESSAGE(PlayerReport)
SOMP_MESSAGE(SaveReport)
SOMP_MESSAGE(PhraseReport)
SOMP_MESSAGE(BigEndingReport)
#undef SOMP_MESSAGE

} // namespace Somp
