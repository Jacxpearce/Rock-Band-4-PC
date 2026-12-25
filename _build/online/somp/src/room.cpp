#include "room.h"

#include <algorithm>
#include <iostream>
#include <iterator>
#include <string_view>

#include "MessageIdentifiers.h"
#include "SecureHandshake.h"
#include "common.h"

namespace Somp {

namespace {

constexpr int kMaxConnections = 8; // more than can join, so that the others are told it is full
constexpr uint64_t kLogEach = 3;      // of a kind of message from one player,
constexpr uint64_t kLogEvery = 10000; // then one in so many

} // namespace

std::string PlayerField(RakNet::RakNetGUID peer) {
    return "\"player\":" + JsonString(peer.ToString());
}

std::string Number(const char* name, uint64_t value) {
    return ",\"" + std::string{name} + "\":" + std::to_string(value);
}

std::string TextField(const char* name, std::string_view value) {
    return ",\"" + std::string{name} + "\":" + JsonString(LogSafe(value));
}

void Emit(const std::string& event, const std::string& session, const std::string& fields) {
    std::cout << "{\"event\":" << JsonString(event) << ",\"session\":" << JsonString(session)
              << (fields.empty() ? "" : ",") << fields << "}" << std::endl;
}

Room* Room::current = nullptr;

void Room::ConnectionWatch::OnDirectSocketReceive(const char* data, const RakNet::BitSize_t bits,
                                                  RakNet::SystemAddress) {
    if (bits < 8) {
        return;
    }
    if (static_cast<unsigned char>(data[0]) == ID_OPEN_CONNECTION_REQUEST_1) {
        reached = true;
    } else if (static_cast<unsigned char>(data[0]) == ID_OPEN_CONNECTION_REQUEST_2) {
        agreed = true;
    }
}

Room::Room(std::string session_) : session{std::move(session_)} {
    sender.SetNetworkIDManager(&objects);
    band.SetNetworkIDManager(&objects);
    band.SetNetworkID(0); // the number the game gave its copy
}

Room::~Room() {
    if (peer) {
        peer->Shutdown(300);
        peer->DetachPlugin(&sender);
        peer->DetachPlugin(&rpc);
        peer->DetachPlugin(&watch);
        RakNet::RakPeerInterface::DestroyInstance(peer);
    }
}

bool Room::Open(unsigned short first_port, unsigned short last_port, const char* address) {
    cat::EasyHandshake handshake;
    char public_key[kPublicKeyBytes];
    char private_key[kPrivateKeyBytes];
    if (!handshake.GenerateServerKey(public_key, private_key)) {
        return false;
    }
    peer = RakNet::RakPeerInterface::GetInstance();
    const bool secure = peer->InitializeSecurity(public_key, private_key, false);
    std::fill(std::begin(private_key), std::end(private_key), '\0');
    if (!secure) {
        return false;
    }
    peer->AttachPlugin(&watch); // before it starts, as it looks below the messages
    for (unsigned port = first_port; port <= last_port; ++port) {
        RakNet::SocketDescriptor socket{static_cast<unsigned short>(port), address};
        if (peer->Startup(kMaxConnections, &socket, 1) == RakNet::RAKNET_STARTED) {
            peer->SetMaximumIncomingConnections(kMaxConnections);
            peer->SetOccasionalPing(true); // for a common start of the songs
            peer->AttachPlugin(&rpc);
            peer->AttachPlugin(&sender);
            sender.Reference(&band); // needs the peer
            RegisterMessages(std::make_index_sequence<std::size(kClientMessages)>{});
            RegisterOwnMessages(std::make_index_sequence<std::size(kOwnMessages)>{});
            Emit("opened", session,
                 "\"port\":" + std::to_string(port) + ",\"public_key\":" +
                     JsonString(Base64Encode(reinterpret_cast<const unsigned char*>(public_key),
                                             sizeof(public_key))));
            return true;
        }
    }
    return false;
}

void Room::Poll() {
    current = this;
    for (RakNet::Packet* packet = peer->Receive(); packet;
         peer->DeallocatePacket(packet), packet = peer->Receive()) {
        OnPacket(*packet);
    }
    current = nullptr;
    PollSong();
    ReportConnecting();
}

// What a log needs to tell "nothing arrived" from "it arrived and did not work".
void Room::ReportConnecting() {
    if (watch.reached.exchange(false) && !reached) {
        reached = true;
        Emit("reached", session);
    }
    if (watch.agreed.exchange(false) && agreed_at == Clock::time_point{}) {
        agreed_at = Clock::now();
    }
    if (agreed_at != Clock::time_point{} && Clock::now() - agreed_at > std::chrono::seconds{3}) {
        Emit("not_connected", session,
             "\"reason\":\"keys agreed, but nothing readable came after them\"");
        ForgetConnecting();
    }
}

void Room::ForgetConnecting() {
    reached = false;
    agreed_at = {};
}

template <size_t Id>
void Room::OnMessageSlot(RakNet::BitStream* data, RakNet::Packet* packet) {
    if (current && data && packet) {
        current->OnMessage(kClientMessages[Id], *data, packet->guid);
    }
}

template <size_t Id>
void Room::OnOwnMessageSlot(RakNet::BitStream* data, RakNet::Packet* packet) {
    if (current && data && packet) {
        current->OnMessage(kOwnMessages[Id], *data, packet->guid);
    }
}

template <size_t... Ids>
void Room::RegisterMessages(std::index_sequence<Ids...>) {
    (rpc.RegisterSlot(kClientMessages[Ids], &OnMessageSlot<Ids>, 0), ...);
}

template <size_t... Ids>
void Room::RegisterOwnMessages(std::index_sequence<Ids...>) {
    (rpc.RegisterSlot(kOwnMessages[Ids], &OnOwnMessageSlot<Ids>, 0), ...);
}

void Room::OnPacket(const RakNet::Packet& packet) {
    switch (packet.data[0]) {
    case ID_SND_RECEIPT_ACKED:
    case ID_SND_RECEIPT_LOSS:
        if (packet.length >= 5) {
            uint32_t receipt = 0;
            std::copy_n(packet.data + 1, sizeof(receipt), reinterpret_cast<uint8_t*>(&receipt));
            const bool arrived = packet.data[0] == ID_SND_RECEIPT_ACKED;
            band.OnReceipt(packet.guid, receipt, arrived);
            for (const Performer& performer : song.performers) {
                if (performer.state && performer.peer == packet.guid) {
                    performer.state->OnReceipt(packet.guid, receipt, arrived);
                }
            }
        }
        break;
    case ID_NEW_INCOMING_CONNECTION:
        ForgetConnecting();
        Emit("connected", session, PlayerField(packet.guid));
        break;
    case ID_DISCONNECTION_NOTIFICATION:
    case ID_CONNECTION_LOST:
        Leave(packet.guid);
        std::erase_if(received, [&](const auto& r) { return r.first.first == packet.guid.g; });
        Emit("disconnected", session,
             PlayerField(packet.guid) + (packet.data[0] == ID_CONNECTION_LOST
                                             ? ",\"reason\":\"lost\""
                                             : ",\"reason\":\"left\""));
        break;
    default:
        Emit("packet", session,
             PlayerField(packet.guid) + Number("id", packet.data[0]) +
                 Number("bytes", packet.length));
        break;
    }
}

void Room::OnMessage(std::string_view name, RakNet::BitStream& data, RakNet::RakNetGUID from) {
    const auto bits = data.GetNumberOfUnreadBits();
    if (name == "JoinGreenRoom") {
        OnJoin(data, from);
        return;
    }
    MemberEntry* member = FindMember(from);
    const bool handled = member && OnMemberMessage(name, data, *member);
    const uint64_t count = ++received[{from.g, name}];
    if (count <= kLogEach || count % kLogEvery == 0) {
        Emit("message", session,
             PlayerField(from) + ",\"message\":" + JsonString(name) + Number("bits", bits) +
                 Number("count", count) + ",\"handled\":" + (handled ? "true" : "false") +
                 (handled ? Number("unread_bits", data.GetNumberOfUnreadBits()) : ""));
    }
}

void Room::OnJoin(RakNet::BitStream& data, RakNet::RakNetGUID from) {
    JoinGreenRoom join;
    const auto bits = data.GetNumberOfUnreadBits();
    const bool read = Read(data, join) && join.name.size() <= kMaxTextBytes &&
                      join.account.size() <= kMaxTextBytes;
    std::string fields = PlayerField(from) + Number("bits", bits);
    if (read) {
        fields += ",\"version\":" +
                  JsonString(std::to_string(join.version[0]) + "." +
                             std::to_string(join.version[1]) + "." +
                             std::to_string(join.version[2])) +
                  Number("network_version", join.network_version) +
                  Number("protocol_hash", join.protocol_hash) +
                  Number("update", join.update_number) + TextField("name", join.name) +
                  TextField("account", join.account) + Number("unlocks", join.unlocks.size()) +
                  Number("songs", join.songs.size()) +
                  ",\"creates\":" + (join.creates_session ? "true" : "false") +
                  Number("setlist_type", join.options.setlist_type) +
                  Number("setlist_length", join.options.setlist_length) +
                  Number("unread_bits", data.GetNumberOfUnreadBits());
    }
    Emit(read ? "join" : "join_malformed", session, fields);

    JoinGreenRoomResponse answer;
    std::string reason;
    if (!read) {
        reason = "not readable";
    } else if (!std::equal(join.version.begin(), join.version.end(), kVersion) ||
               join.network_version != kNetworkVersion || join.protocol_hash != kProtocolHash) {
        reason = "another version of the game";
        answer.wrong_version = true;
        answer.expected_version = kNetworkVersion;
    } else if (FindMember(from) || std::any_of(members.begin(), members.end(), [&](const auto& m) {
                   return m.join.user == join.user;
               })) {
        reason = "already here";
    } else if (members.size() >= kSlots) {
        reason = "full";
        answer.full = true;
    }
    if (!reason.empty()) {
        Send("JoinGreenRoom_Response", answer, from);
        Emit("join_refused", session, PlayerField(from) + ",\"reason\":" + JsonString(reason));
        return;
    }

    MemberEntry member;
    member.peer = from;
    while (std::any_of(members.begin(), members.end(),
                       [&](const auto& m) { return m.index == member.index; })) {
        ++member.index;
    }
    member.with_band = band.state.stage == static_cast<uint32_t>(Stage::GreenRoom);
    if (members.empty() && join.creates_session) {
        band.state.options = join.options;
    }
    member.disc_songs = join.songs;
    member.join = std::move(join);
    members.push_back(std::move(member));
    ApplyMembers();
    // The state first: the game opens the green room on the answer, and shows what is in the state.
    sender.SendNow();
    answer.joined = true;
    answer.index = members.back().index;
    Send("JoinGreenRoom_Response", answer, from);
    Emit("joined", session,
         PlayerField(from) + TextField("name", members.back().join.name) +
             TextField("account", members.back().join.account) + Number("index", answer.index) +
             Number("members", members.size()));
}

// False for what the server does not act on yet.
bool Room::OnMemberMessage(std::string_view name, RakNet::BitStream& data, MemberEntry& member) {
    const auto peer_guid = member.peer;
    const Guid& user = member.join.user;

    if (name == "LeaveGreenRoom") {
        LeaveGreenRoom message;
        if (!Read(data, message) || message.user != user) {
            return false;
        }
        Leave(peer_guid);
        Send("LeaveGreenRoom_Response", LeaveGreenRoomResponse{.left = true}, peer_guid);
        return true;
    }
    if (name == "ChangeSettings") {
        ChangeSettings message;
        if (!Read(data, message) || message.user != user) {
            return false;
        }
        member.settings = message;
        if (Player* player = PlayerOf(member)) {
            ApplyMemberTo(*player, member);
        }
        return true;
    }
    if (name == "OvershellStateUpdate") {
        OvershellStateUpdate message;
        if (!Read(data, message)) {
            return false;
        }
        member.profile = message.profile;
        if (Player* player = PlayerOf(member)) {
            ApplyMemberTo(*player, member);
        }
        return true;
    }
    if (name == "TrackTextureUpdate") {
        TrackTextureUpdate message;
        if (!Read(data, message) || message.user != user || message.texture.size() > kMaxTextBytes) {
            return false;
        }
        member.track = message;
        if (Player* player = PlayerOf(member)) {
            ApplyMemberTo(*player, member);
        }
        return true;
    }
    if (name == "ReadyUp") {
        ReadyUp message;
        if (!Read(data, message) || message.user != user) {
            return false;
        }
        OnReadyUp(message, member);
        return true;
    }
    // A game that drops out goes to the green room by itself, and waits for no answer.
    if (name == "Unready" || name == "DropOutToGreenRoom") {
        LeaveGreenRoom message; // the same single field
        if (!Read(data, message) || message.user != user) {
            return false;
        }
        Player* player = PlayerOf(member);
        if (player) {
            *player = Player{};
            member.with_band = band.state.stage == static_cast<uint32_t>(Stage::GreenRoom);
            ApplyMembers();
            ApplySharedSongs();
            Emit("unready", session, PlayerField(peer_guid));
        }
        if (name == "Unready") {
            Send("Unready_Response", UserResult{user, player != nullptr}, peer_guid);
        }
        sender.SendNow();
        if (player) {
            PlayerGone(member.join.account);
        }
        return true;
    }
    if (name == "ChangeSessionOptions") {
        ChangeSessionOptions message;
        if (!Read(data, message) || message.user != user) {
            return false;
        }
        const bool allowed = IsLeader(member);
        if (allowed) {
            band.state.options = message.options;
        }
        Send("ChangeSessionOptions_Response", UserResult{user, allowed}, peer_guid);
        return true;
    }
    if (name == "ClientToServerSetSessionStatus") {
        uint32_t status = 0;
        if (!data.ReadCompressed(status) || status > 3 || !IsLeader(member)) {
            return false;
        }
        if (band.state.session_status != status) {
            band.state.session_status = status;
            Emit("session_status", session, PlayerField(peer_guid) + Number("status", status));
        }
        return true;
    }
    if (name == "UserEmoteRequest") {
        UserEmoteRequest message;
        if (!Read(data, message) || message.user != user || message.name.size() > kMaxTextBytes ||
            message.online_name.size() > kMaxTextBytes) {
            return false;
        }
        for (const MemberEntry& other : members) {
            if (&other != &member) {
                Send("UserEmoteNotification",
                     UserEmoteNotification{.name = message.name,
                                           .online_name = message.online_name,
                                           .slot = message.slot,
                                           .emote = message.emote},
                     other.peer);
            }
        }
        Send("UserEmoteResponse", UserEmoteResponse{.user = user, .sent = true}, peer_guid);
        Emit("emote", session, PlayerField(peer_guid) + Number("emote", message.emote));
        return true;
    }
    return OnSongChoiceMessage(name, data, member) || OnSongMessage(name, data, member);
}

void Room::OnReadyUp(const ReadyUp& request, MemberEntry& member) {
    ReadyUpResponse answer;
    answer.user = member.join.user;
    Player* player = PlayerOf(member);
    if (!player && band.state.stage == static_cast<uint32_t>(Stage::GreenRoom)) {
        const uint32_t slot = SlotFor(member, request.slot);
        if (slot != kNoSlot) {
            player = &band.state.players[slot];
            player->slot = slot;
        }
    }
    if (player) {
        // The game names its songs in two parts (40f31930, 40f30f50): those of the disc and Rivals on joining,
        // its add-ons here.
        member.join.songs = request.songs;
        member.join.songs.insert(member.join.songs.end(), member.disc_songs.begin(), member.disc_songs.end());
        ApplyMemberTo(*player, member);
        ApplyMembers();
        ApplySharedSongs();
        answer.ready = true;
        answer.slot = player->slot;
    }
    // The answer first: it moves the player to their slot on screen, which the state then confirms.
    Send("ReadyUp_Response", answer, member.peer);
    sender.SendNow();
    Emit(answer.ready ? "ready" : "ready_refused", session,
         PlayerField(member.peer) + Number("asked_slot", request.slot) +
             Number("slot", answer.slot) + Number("stage", band.state.stage) +
             TextField("controller", request.controller) +
             Number("songs", request.songs.size()) +
             Number("shared_songs", band.state.shared_songs) +
             ",\"leader_ready\":" + (PlayerOf(members.front()) ? "true" : "false"));
}

Room::MemberEntry* Room::FindMember(RakNet::RakNetGUID from) {
    const auto found = std::find_if(members.begin(), members.end(),
                                    [&](const auto& m) { return m.peer == from; });
    return found == members.end() ? nullptr : &*found;
}

bool Room::IsLeader(const MemberEntry& member) const {
    return &member == members.data();
}

// The slot asked for, or a free one for the same instrument. A game that is given a slot for another
// instrument takes its player off the screen, finds no place for them, and leaves the session.
// Every guitarist's game asks for the first slot. It is the leader's, and kept for them until they
// are ready, as nobody knows their instrument before that.
uint32_t Room::SlotFor(const MemberEntry& member, uint32_t asked) {
    enum : uint32_t { LeftGuitar, Drums, Vocals, RightGuitar }; // 40bf33d0
    const auto free = [&](uint32_t slot) { return band.state.players[slot].slot == kNoSlot; };
    if (asked >= kSlots) {
        return kNoSlot;
    }
    if (asked == Drums || asked == Vocals) {
        return free(asked) ? asked : kNoSlot;
    }
    if (IsLeader(member)) {
        return free(LeftGuitar) ? LeftGuitar : free(RightGuitar) ? RightGuitar : kNoSlot;
    }
    const bool kept = !PlayerOf(members.front());
    const uint32_t other = asked == LeftGuitar ? RightGuitar : LeftGuitar;
    for (const uint32_t slot : {asked, other}) {
        if (free(slot) && !(kept && slot == LeftGuitar)) {
            return slot;
        }
    }
    return kNoSlot;
}

Player* Room::PlayerOf(const MemberEntry& member) {
    const auto found =
        std::find_if(band.state.players.begin(), band.state.players.end(), [&](const Player& p) {
            return p.slot != kNoSlot && p.user == member.join.user;
        });
    return found == band.state.players.end() ? nullptr : &*found;
}

void Room::Leave(RakNet::RakNetGUID from) {
    MemberEntry* member = FindMember(from);
    if (!member) {
        return;
    }
    Player* player = PlayerOf(*member);
    if (player) {
        *player = Player{};
    }
    const std::string account = member->join.account;
    members.erase(members.begin() + (member - members.data()));
    ApplyMembers();
    ApplySharedSongs();
    if (members.empty()) {
        band.state = BandState{}; // whoever comes next starts afresh
    }
    Emit("left", session, PlayerField(from) + Number("members", members.size()));
    if (player) {
        PlayerGone(account);
    }
}

void Room::ApplyMembers() {
    BandState& state = band.state;
    for (size_t i = 0; i < state.members.size(); ++i) {
        state.members[i] = Member{};
        if (i < members.size()) {
            const MemberEntry& from = members[i];
            Member& to = state.members[i];
            to.peer = from.peer.g;
            to.user = from.join.user;
            to.name.value = from.join.name;
            to.account.value = from.join.account;
            to.leader = i == 0;
            to.ready = PlayerOf(from) != nullptr;
            if (Player* player = PlayerOf(from)) {
                player->may_choose = to.leader;
            }
            to.with_band = from.with_band;
        }
    }
    state.member_count = members.size();
}

void Room::ApplyMemberTo(Player& player, const MemberEntry& member) {
    player.peer = member.peer.g;
    player.user = member.join.user;
    player.name.value = member.join.name;
    player.account.value = member.join.account;
    player.present = true;
    player.setting40 = member.settings.setting40;
    player.setting44 = member.settings.setting44;
    player.setting1e1 = member.settings.setting1e1;
    player.setting1e2 = member.settings.setting1e2;
    player.setting1e3 = member.settings.setting1e3;
    player.profile = member.profile;
    player.track_texture.value = member.track.texture;
    player.track_color = member.track.color;
}

// The songs that every ready player can play: the only ones the band may choose from.
void Room::ApplySharedSongs() {
    shared.clear();
    bool first = true;
    for (const MemberEntry& member : members) {
        if (!PlayerOf(member)) {
            continue;
        }
        SongIds songs = member.join.songs;
        std::sort(songs.begin(), songs.end());
        songs.erase(std::unique(songs.begin(), songs.end()), songs.end());
        if (first) {
            shared = std::move(songs);
            first = false;
        } else {
            SongIds both;
            std::set_intersection(shared.begin(), shared.end(), songs.begin(), songs.end(),
                                  std::back_inserter(both));
            shared = std::move(both);
        }
    }
    band.state.shared_songs = static_cast<uint32_t>(shared.size());
}

} // namespace Somp
