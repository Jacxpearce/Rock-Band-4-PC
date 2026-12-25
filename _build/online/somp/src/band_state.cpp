#include "band_state.h"

#include <algorithm>

#include "GetTime.h"
#include "RakPeerInterface.h"

template <>
void RakNet::BitStream::Write(const Somp::Text& text) {
    const auto size = static_cast<uint16_t>(std::min<size_t>(text.value.size(), Somp::kMaxTextBytes));
    Write(size);
    if (size != 0) {
        WriteAlignedBytes(reinterpret_cast<const unsigned char*>(text.value.data()), size);
    }
}

template <>
bool RakNet::BitStream::Read(Somp::Text& text) {
    uint16_t size = 0;
    if (!Read(size) || size > Somp::kMaxTextBytes) {
        return false;
    }
    text.value.resize(size);
    return size == 0 ||
           ReadAlignedBytes(reinterpret_cast<unsigned char*>(text.value.data()), size);
}

namespace Somp {

namespace {

constexpr RakNet::Time kSendInterval = 30;

// Every field in the order the game sends and reads them. `f` is called with one value at a time.
template <class F, class T>
void Field(F& f, T& value) {
    if constexpr (requires { value.begin(); value.size(); }) {
        for (auto& part : value) {
            Field(f, part);
        }
    } else {
        f(value);
    }
}

template <class F, class... T>
void Each(F& f, T&... values) {
    (Field(f, values), ...);
}

template <class F>
void PlayerFields(F& f, auto& p) {
    auto& c = p.profile;
    Each(f, p.peer, p.user, p.slot, p.track, p.part, p.difficulty, p.setting40,
         p.setting44, c.numbers0, c.flags10, c.id18, c.numbers20, c.texts40, c.idc0, c.textsc8,
         p.ready_on_results, p.taunting, p.ids160, p.ids170, p.ids198, p.texts1b8, p.numbers1d0, p.flags1dc,
         p.setting1e1, p.setting1e2, p.setting1e3, p.present, p.may_choose, p.flag1e6, p.name,
         p.account, p.flags1e7, p.track_texture, p.track_color);
}

template <class M, class T>
concept Is = std::is_same_v<std::remove_const_t<M>, T>;

template <class F>
void StateFields(F& f, Is<BandState> auto& s) {
    for (auto& player : s.players) {
        PlayerFields(f, player);
    }
    for (auto& m : s.members) {
        Each(f, m.peer, m.user, m.name, m.account, m.leader, m.ready, m.with_band);
    }
    auto& o = s.options;
    Each(f, s.member_count, s.stage, s.session_status, s.texts1d50, s.ids1d60, s.number1d70,
         s.proceeding, s.seconds_left, o.privacy, o.setlist_type, o.setlist_order, o.setlist_length,
         o.objective, o.song_preference, o.unknown20, o.unknown24, o.flags, s.flag1da4,
         s.shared_songs, s.flag1dac);
}

template <class F>
void StateFields(F& f, Is<SongState> auto& s) {
    for (auto& t : s.tracks) {
        Each(f, t.score, t.number4, t.number8, t.sustain_points, t.crowd_meter, t.multiplier,
             t.number18, t.energy, t.deployed_beat, t.state, t.number28, t.failed_at, t.valid,
             t.idle, t.number34, t.left);
    }
    Each(f, s.vocal_time, s.vocal_numbers, s.vocal_parts, s.time, s.number18c, s.number190,
         s.number194, s.song, s.flags19c);
}

class Connection final : public RakNet::Connection_RM3 {
public:
    using RakNet::Connection_RM3::Connection_RM3;
    RakNet::Replica3* AllocReplica(RakNet::BitStream*, RakNet::ReplicaManager3*) override {
        return nullptr;
    }
};

} // namespace

template <class State, int kChannel>
void SharedObject<State, kChannel>::OnReceipt(RakNet::RakNetGUID peer, uint32_t receipt,
                                              bool arrived) {
    changes.OnMessageReceipt(peer, receipt, arrived);
}

template <class State, int kChannel>
void SharedObject<State, kChannel>::SerializeConstructionExisting(RakNet::BitStream*,
                                                                  RakNet::Connection_RM3* to) {
    changes.AddRemoteSystemVariableHistory(to->GetRakNetGUID());
}

template <class State, int kChannel>
void SharedObject<State, kChannel>::OnPoppedConnection(RakNet::Connection_RM3* from) {
    changes.RemoveRemoteSystemVariableHistory(from->GetRakNetGUID());
}

template <class State, int kChannel>
RakNet::RM3SerializationResult
SharedObject<State, kChannel>::Serialize(RakNet::SerializeParameters* to) {
    auto& how = to->pro[kChannel];
    how.reliability = UNRELIABLE_WITH_ACK_RECEIPT;
    how.sendReceipt = this->replicaManager->GetRakPeerInterface()->IncrementNextSendReceipt();
    to->messageTimestamp = RakNet::GetTime();

    RakNet::VariableDeltaSerializer::SerializationContext context;
    changes.BeginUnreliableAckedSerialize(&context, to->destinationConnection->GetRakNetGUID(),
                                          &to->outputBitstream[kChannel], how.sendReceipt);
    auto write = [&](const auto& value) { changes.SerializeVariable(&context, value); };
    StateFields(write, state);
    changes.EndSerialize(&context);
    return RakNet::RM3SR_SERIALIZED_ALWAYS;
}

template <class State>
void ReadChanges(RakNet::BitStream& data, State& state) {
    auto read = [&](auto& value) {
        RakNet::VariableListDeltaTracker::ReadVarFromBitstream(value, &data);
    };
    StateFields(read, state);
}

template class SharedObject<BandState, 1>;
template class SharedObject<SongState, 2>;
template void ReadChanges(RakNet::BitStream&, BandState&);
template void ReadChanges(RakNet::BitStream&, SongState&);

RakNet::Connection_RM3* StateSender::AllocConnection(const RakNet::SystemAddress& address,
                                                     RakNet::RakNetGUID guid) const {
    return new Connection{address, guid};
}

void StateSender::DeallocConnection(RakNet::Connection_RM3* connection) const {
    delete connection;
}

void StateSender::SendNow() {
    SetAutoSerializeInterval(0);
    Update();
    SetAutoSerializeInterval(kSendInterval);
}

} // namespace Somp
