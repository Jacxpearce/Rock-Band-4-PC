# Rock Band 4's online protocol

Read in the game's code and data (CUSA02084, 2.3.3; the game calls itself 2.3.7 here). Addresses are
the game's own. "Not traced" means exactly that. The tools that produced the data files are in
`tools/re/`.

## 1. Web service ("dingo")

From the game's `config/include/net.dta`: servers `dingo` and `metadata` are both
`rb-rivals-prod-p16.hmxservices.com`, port 443, TLS, user agent `HMX - PS4`.

    POST /1/<platform>/<endpoint>/
    Content-Type: application/x-www-form-urlencoded

    params=<URL-encoded JSON>

Every request has `hmx.sid` (the session ID from signing in), `project_major_version` 2,
`project_minor_version` 3 and `project_patch_version` 7. The platform is `psn`, as
seen from a running game. The timeout is 30 seconds.

    {"result": 1, "response": {...}, "version": 1, "env": "..."}

| `result` | Meaning to the game |
|---|---|
| 1 | Success |
| -3 | Sign in again and retry, up to three times |
| missing | Becomes -1000, a failure |
| other | A failure. Which value gives which message is not traced |

`version` must be 1 in the two `auth/` replies, or the game treats them as failed (403572c0, 40357ca0).
The other replies' handlers do not read it. `env` must be a string.

### Signing in

| Endpoint | Request | Response |
|---|---|---|
| `auth/authenticate_by_auth_code` | `auth_code`, `env_id` (the code's issuer), `locale`, `language` | `session_id`; `seconds_until_expiration`, where missing means the session is over at once; optional `timed_events: [{type, expires}]` |
| `auth/refresh_auth` | `session_id`, and a new `auth_code` | `seconds_until_expiration`, required. The game keeps its session ID |

A failed sign-in is tried four times in a row, then again when the player does something online.

### Band sessions

| Endpoint | Request | Response |
|---|---|---|
| `somp/create_session` | `platform_session_guid`, `desired_version`, `session_privacy`, `objective`, `setlist_type`, `setlist_order`, `song_picks`, `min_skill`, `min_shared_dlc` | `session_guid`, `instance_ip`, `instance_port`, `instance_public_key` |
| `somp/join_by_session` | `platform_session_guid` | The same |
| `somp/quick_join` | The settings above | `platform_session_guid`: the game joins that PSN session, then calls `join_by_session`. Without it, the game makes a session of its own (40f00d00) |
| `somp/browse_sessions` | `session_privacy` (0 or 1: the page of public sessions or the other one), `page`, `available_slot` | `num_pages`, `total_entries`, `page_size`, `private_session_count`, `sessions` (as in the online menu) |
| `somp/update_session` (sent by the leader's game, 40f02010) | `session_guid`, the settings, `band_state`, `current_song_name`, `current_song_artist`, `players: [{platform_uid, is_leader, slot}]` | Not looked at beyond success |
| `somp/somp_hub` (online menu) | | `instrument_skill: {"0".."3": number}`, `sessions: [...]` (below; empty is a normal answer) |
| `somp/get_eligible_invitee_count` | | `online_cnt`, `total_cnt` (40d30530) |
| `somp/find_players_to_invite` (40efa310) | `player_type`: `all`, `friends` or `clan_members` (it has only been seen to ask for `all`), `search`, `page` from 1, `pagesize` | `current_page`, `num_pages`, `total_entries`, `players: [{player_name, platform_uid, source, online, num_songs, songs_in_common, skill, favorite_instrument, already_invited}]`. `source` is `friend`, `crew` or `existing`; for any other text the game shows none |
| `somp/invite_players`, `somp/cancel_invites` | `players`: a list of `platform_uid` | Not looked at beyond success. After an invitation the game also sends one through PSN |
| `somp/get_invite_status` | | **A list**, not an object: a listed session (below) for each invited player, of which `invitee_username` and `has_accepted` matter (40d3c730) |
| `somp/get_settings_info` | | `settings: [{setting_name, title, description, has_threshold, values: [{title, description, long_title, value, threshold}]}]` |
| `somp/get_emote_info` | | `categories` and `messages`, both `[{id, parent_id, text, long_text, action_id}]`. A category's `parent_id` is -1, a message's is its category. The game shows `text` as it is |

`platform_session_guid` is the ID of a PSN session, which the game creates first: always
`"sessionPrivacy": "private"` and `owner-migration`, for a public lobby too (40372240), and it has never been seen to
change that when the lobby's options change. So `session_privacy` of the band session says who may
join the PSN session. A refusal there shows as "the console was having problems". The PSN library
reads a session's `sessionCreator` and `members` as `{onlineId, accountId}` (libSceNpToolkit2, 0x60430).
The public key is
base64 of exactly 64 bytes; any other length is ignored, and the connection then fails.

A listed session (40d8d240, 40d8e200): `platform_session_guid`, `leader_name`, `invitor_username`,
`invitee_username`, `in_progress`, `has_invite`, `has_friends`, `has_clanmates`,
`current_shared_dlc`, `band_state`, `current_song_name`, `current_song_artist`, `has_accepted`,
`status_icon_url`, `objective_icon_url`, the settings, `duration` in seconds, and `players: [{name,
platform_uid, slot, is_leader, is_friend, is_clanmate}]`. The game stops if a value has another type
than it expects, so names are always texts and the others numbers or booleans. `slot` is -1 for a member
who is not ready.

**The game leaves a session out of its lists, without a word, if anything it needs is missing.** That
includes `gameplay_mods`, a list that may be empty, and `duration`. Two pairs share one place in the
game, and the last one present wins: `leader_name`, `invitor_username` and `invitee_username` are all the
name on screen, and an empty name leaves the session out too; `has_accepted` replaces `in_progress`. Until
2026-12-22 this server sent no `gameplay_mods` and an empty `invitee_username`, so no session was ever
shown. `test/game-code/answers.mjs` gives our answers to the game's own code and prints what it shows.

An answer that is a failure to `find_players_to_invite` shows as "You have lost connection to PlayStation
Network".

Settings and their values, from the game's own name tables:

| Setting | Values from 0 |
|---|---|
| `session_privacy` | Public, FriendsOnly, CrewOnly, FriendsAndCrew, InviteOnly |
| `setlist_type` | XPerPlayer, LeaderPicksAll, VocalistPicksAll, FreeForAll, PlayAShow |
| `setlist_order` | RoundRobin, InOrder, Shuffle |
| `setlist_length` | Short, Long, Epic |
| `gameplay_mods` | NoFail, BrutalMode, SuperMode |
| `objective`, `song_picks` | Numbers, not traced. The menu has a row for every setting here, also the first of `gameplay_mods`, and shows it without a text if `get_settings_info` does not name it |
| `min_skill`, `min_shared_dlc` | A `value` from `get_settings_info`. When the player picks a listed session, the game looks both up there (40d734b0, 40d323b0) and **does nothing, silently, if one is missing**. Then it compares the value's `threshold` with the player's skill and `current_shared_dlc` (40d3cf80), and joins the PSN session (`POST /v1/sessions/<id>/members?index=`), then `join_by_session`. From the list, unlike quick join, it first checks that the player is online and has PS Plus (40370e30, 40375870): two `sceNpPollAsync` lines in the emulator's log mean that the join began |

### Endpoints seen, replies not traced

- `somp/`: check_name_for_profanity, player_kicked, session_ended
- `leaderboards/`: scores/submit, scores/campaign/submit, player/update, player/update_songs,
  song/player, song/friends, rb4/player, rb4/friends, player, friends, rb4/campaign,
  rb4/campaign/friends, player/featured_icon/get, player/featured_icon/set
- `wars/`: clan management and leaderboards, invites, requests, tags, player profiles and badges
- `events/`: latest_results, recent, leaderboards, division_standings, active, loyalty_bonus,
  song_leaderboard, song_details
- `bandwars/*`, `feed/` (inbox, recent, sms/create, taunt/clear), `client_alerts/` (get, mark_read),
  `client_entitlements/get`, `store/*`, `datapoint/record/single`

## 2. Game server ("SOMP")

RakNet 4.081 (protocol 6) with `LIBCAT_SECURITY=1`. The client connects with `PKM_USE_KNOWN_PUBLIC_KEY`,
no password, 12 attempts 500 ms apart. Messages are RPC4 `Signal`s: the name, then the fields in a
BitStream. Field order for all of them is in `data/message-layouts.txt`.

### Encryption

The key agreement is libcat's (256 bits), as in a stock RakNet. What follows is not: a stock RakNet
completes the handshake with the game, then cannot read its first message, and neither side reports
it. From the game's code (`411fc820` keys, `411fd830` encrypt, `411fd300` decrypt):

- A packet is `AES-128-CBC(message, HMAC-SHA256, PKCS#7 padding)`, then 3 bytes of IV.
- Keys come from libcat's key derivation with libcat's names. MAC keys are 32 bytes, one for each
  side ("dsound.dll" the client's, "opengl32.dll" the server's). One 16-byte cipher key
  ("OpenProcessToken") serves both directions.
- The IV is a 64-bit counter for each side, as in libcat. The cipher's IV is 8 zero bytes, then the
  counter. The MAC is over the counter, then the message.
- The last 3 bytes are the counter's low 24 bits, XORed with the 3 bytes found 32 bytes before the end
  of the ciphertext, and with 0x7DCA7D.
- The game allows 35 bytes for this when it divides messages into datagrams, so with the padding its
  largest datagrams are up to 16 bytes over the MTU.

In the tables below, `c32` is `WriteCompressed` of 32 bits, `b32` is 32 raw bits, and `str` is
`RakString::SerializeCompressed` without a language. A GUID is c32 x 4. A set is a c64 count, then
each value.

### Members and players

Joining makes a **member** of the band. Only readying up gives one of the four **player** slots; the
game calls a player ready when a present entry with their GUID is in a slot. On screen, slot 0 is the
left guitar, 1 the drums, 2 the vocals, 3 the right guitar.

**The slot given must suit the player's instrument.** Each place on screen takes one instrument only
(40bf33d0: guitar, drums, vocals, guitar), and the game seats its players by that (40bec4d0). If
`ReadyUp_Response` gives a slot other than the one asked for, the game moves its player there (40d79e70).
A guitarist sent to the drums finds no place and is taken off the screen. The check made on every frame
(40d2e080) then finds no signed-in user for the online player and returns to the main menu with
"critical_user_drop_out". So a game asks for the slot it is in, and gets that one, the other guitar, or a
refusal, which puts it back to "not ready" (40bf03b0). Read from the code; it matches what the host's game
did on 2026-12-22, 124 ms after it was given the drums. Not repeated in the whole game yet.

**The first slot is the leader's.** Every guitarist's game asks for slot 0, so our server used to give it to
whoever was ready first. Now a guest gets slot 3 until the leader is ready, and a second guest with a guitar is
refused until then. Once the leader is ready on something else, slot 0 is anybody's. Two guitarists are therefore
always the first and the fourth place on screen: the two between are the drums and the vocals.

**A member's ready mark** (member +0x31 of the band state, the game's player +0x92) is what the game goes by
after `ReadyUp`, not the response. It waits for the mark (40bf0bc0): after 11 seconds without it, the
player is no longer ready on screen, and a second later the game sends `Unready`. **Other players are on
screen only while the player's own mark is set** (40bed950, 40bedcb0), `OvershellStateUpdate` is only sent
then (40d2e8a0), and the ready button sends `Unready` only then (40d7b531). Until 2026-12-22 this server
never set it: every player who readied up was not ready again 12 seconds later, and nobody ever saw anyone.

The green room, in order: `JoinGreenRoom` and its response, `ChangeSettings` from every member, `ReadyUp`
and its response, `OvershellStateUpdate` from everyone who is ready, `ClientToServerSetSessionStatus`
from the leader's game, then `ContinueToLibrary` from the leader.

What sends `ReadyUp` is the game's "PageDown" action (green room handler 40d7adc0, action 11), which its
`joypad.dta` puts on a different button for each controller:

| Controller | Ready up and back |
|---|---|
| Guitar | Orange fret (L1) |
| Drums | Kick pedal (L1) |
| Normal controller | R1 (RB) |

Green (Confirm) only does "continue", for a leader who is ready. Anyone else's is ignored without a word.
A second player may ready up before the first: nothing in the game waits for the leader
(`test/game-code/greenroom.cpp`, 2026-12-22).

`JoinGreenRoom`, client to server:

| Field | Type |
|---|---|
| Version 2, 3, 7 | c32 x 3 |
| Network version (40aab6d0), 1299228 | c32 |
| Protocol hash, made from every message's layout (40aa6940), 71977103 | c32 |
| Update, 18 | c32 |
| The options below are for a new session | bool |
| User GUID | c32 x 4 |
| Name, account ID as text, online name, featured icon | str x 4 |
| Unlocks (names; not traced further) | set of str |
| IDs of the disc's and Rivals' songs this player has (40f31930). The add-on songs come with `ReadyUp` | set of c32 |
| Session options (40a84260): privacy, setlist type, order, length; 8 flags, the first is no-fail; objective, song picks, skill, shared songs | c32 x 4, bool x 8, c32 x 4 |

`JoinGreenRoom_Response`, server to client (handled at 4098da10):

| Field | Type | Effect |
|---|---|---|
| Client's number in the room | c16 | Kept, 0xffff is none. It is not the slot |
| Joined | bool | The green room opens |
| Wrong version | bool | Version message, with the next field |
| Expected version | c32 | |
| Full | bool | Its own message |
| Can play alone | bool | One player may go on without a second. Normally false |
| Featured icons for two places (40aa53b0) | c64 count, then str and a value each | As `FeaturedIconsUpdate`. Empty is fine |

With every flag off, the client reports a failed join.

| Message | Fields |
|---|---|
| `LeaveGreenRoom`, and response | GUID; bool left, c32 reason |
| `ReadyUp` | GUID, c32 slot wanted, str controller type (40a4a100), set of the add-on songs' IDs (40f30f50) |
| `ReadyUp_Response` (4098db90) | GUID, c32 slot given, bool ok, c32 error, bool catch up. When catching up: c32 stage, the common songs, the setlist, and more for a song that is loading |
| `Unready`, and response | GUID; GUID, bool ok |
| `ChangeSessionOptions`, and response | GUID, session options; GUID, bool ok |
| `ClientToServerSetSessionStatus` | c32: 3 when every member is ready and there is more than one, 2 for more than one member, else 0 or 1 (40d2f670) |
| `OvershellStateUpdate` | c64 slot on that player's screen, then the profile block below |
| `TrackTextureUpdate` | GUID, text, c64: the skin of the player's track and its color. Sent on readying up and when it changes. The other games read them from the band state (player +0x1f0, +0x1f8; 40d324c0), and show them unless "show other players' track textures" is off (+0x8960 of the session, on at first) |
| `ContinueToLibrary`, and response | See "Choosing songs" |
| `DropOutToGreenRoom` | GUID. No response: that game has gone to the green room by itself. The others are told, as after `Unready` |

Error 2 in `ReadyUp_Response` shows "the setlist contains songs you do not own". Others only unlock the
player's screen.

### Choosing songs

Read from the game's code, and checked by running its network code against our server
(`test/game-code/greenroom.cpp`, 2026-12-22). Two whole games went through it that day: each player picked a
song, both loaded and confirmed them, and picked instruments and difficulties.

**Which songs a player sees.** The client keeps the common songs the server names (4098f960). While it has a member
number, the library makes its list from them (40c6fe80, 40f31200), but then uses that list only if the player has
ticked "Hide Unavailable Songs" among the filters (`somp_hide_unavailable_songs`, profile +0x260, 40c75902). It is off
in a new profile: in the run of 2026-12-22 one player saw their 2152 songs and the other all 6874 of theirs. The
emulator now ticks it when the player first joins a session after starting the game
(`src/rb4/replacements/online_song.cpp`), and the player can still untick it. The order of the list and the place
in it are each player's own.

**The server decides when the band goes on.** The game never sends `ContinueToGame`, nor anything that asks
for the instruments. A game changes its screen on a message, and the stage in the band state must say the
same: when the two differ for 3 seconds, or the player is not ready or not with the band, the game sends
`DropOutToGreenRoom` and leaves the screen (40d2e1c0). After the setlist is agreed on, it plays an animation
of 2 seconds (`seconds_for_somp_confirmed_setlist_anim`) before the next screen, so 1 second is to spare.

The order: `ContinueToLibrary` from the leader, and the response to every ready player. `SetlistChanged`
after every pick. `ReportMountedSetlist` and `SetUserSongChoicesConfirmed` from each. When all have both,
`ContinueToDifficultySelect_Response`. Then each game sends `DifficultySelectClearSelection` and
`DifficultySelectQuery`, and the player picks an instrument and a difficulty.

| Client to server | Fields |
|---|---|
| `ContinueToLibrary`, `ReturnToLibrary`, `ReturnToGreenRoom` | GUID. Only the leader's game sends them |
| `LibrarySetSongSelection` | GUID, str name, c32 song ID. An empty name takes the player's last pick back |
| `SetUserSongChoicesConfirmed` | GUID, bool |
| `ReportMountedSetlist` | GUID, c32 slot, c64 number of the setlist |
| `ReportMountingProgress` | GUID, c32 slot, c64 number of the setlist, the names loaded, the names waiting or failed |
| `ReportUnmountableSong` | GUID, c32 slot, c32 song ID, str name |
| `DifficultySelectQuery` | GUID, c32 slot |
| `DifficultySelectSetInstrument`, `DifficultySelectSetDifficulty` | GUID, c32 slot, c32 value |
| `DifficultySelectClearSelection` | GUID, c32 slot, bool instrument, bool difficulty |
| `UploadSetlistLengths` | GUID, how many songs a short, long and epic setlist has (4, 8, 24). Not used |

| Server to client | Fields | Effect |
|---|---|---|
| `ContinueToLibrary_Response` (4098dfa0), `ReturnToLibrary_Response` (4098e070) | GUID of who asked, bool ok, the common songs, bools: some were removed, by a join, by a leave | Empties the setlist and opens the library. Ignored if not ok |
| `UpdateLibrarySongs` (4098d774) | The common songs, bools: a song failed to load, removed, by a join, by a leave | A message on screen. Only in the library |
| `SetlistChanged` (40d307c0) | c64 number; the songs: str name, c32 song ID, str account that picked it; for each of the 4 slots: c32 loaded (1 is yes), bool confirmed, c64 picked, c64 allowed, bool shows a line to pick for; c32 x 3, no reader found; c64 songs wanted in all | Each game loads the songs. It reports again only when the number is another one |
| `LibraryUnreadyNotification` | bool x 4, by slot | "Your confirmation was withdrawn" |
| `SetUserSongChoicesConfirmed_Response` | GUID, bool, bool | Read and ignored. We do not send it |
| `ContinueToDifficultySelect_Response` (4098f310) | GUID, bool ok, the names in the setlist | The animation, then the instruments |
| `ReturnToGreenRoom_Response` (4098e180) | GUID of who asked, bool ok, c32 reason | The green room. Reason 2: "required parts dropped out", 3 and 4: "an error occurred, and you have been returned to the Green Room" |
| `DifficultySelectQuery_Response` (4098e290) | GUID, bool ok, c32 slot, parts: c32 part, bool free; the difficulties: c32 | What the player may pick from |
| `DifficultySelect_AllowedPartsUpdate` | GUID of who changed, c32 slot, parts, difficulties | What the receiver may now pick from. Whoever changed ignores it |
| `DifficultySelectSetInstrument_Response`, `DifficultySelectSetDifficulty_Response` | GUID, bool ok, c32 value | |
| `DifficultySelect_ResetDifficultySelect` (4098e3e0) | GUID, c32 slot | The player it names picks again, or drops out of the band with an error; which one hangs on something not traced (user +0x38). We do not send it |

Difficulties: 0 easy to 3 expert. For instruments the game has two numbers, and the player's entry in the band
state has both:

| | Guitar | Bass | Drums | Pro drums | Vocals | Harmonies | None | Used in |
|---|---|---|---|---|---|---|---|---|
| Part | 0 | 1 | 2 | 3 | 4 | 5 | 6 | `DifficultySelect*`, player +0x38 |
| Track | 1 | 2 | 0 | 0 | 3 | 3 | 6 | Player +0x34, and everything during a song |

What our server decides, where the game leaves it open:

- Each player picks one song, whatever setlist type the session has. There must be two ready players.
- A song that any ready player lacks is refused, and so is one in the setlist already. The setlist is then sent
  again, unchanged. A song that a game cannot load leaves the setlist for everyone and cannot be picked again.
- Nobody plays the part of another. The server does not know whether a song has pro drums or harmonies,
  because only the games have the songs. It offers both parts of the player's instrument.
- When fewer than two ready players are left, the band goes back to the green room. Anyone who comes while the
  band chooses waits there.
- After the last difficulty, the song loads.

### Playing a song

Read from the game's code, and checked by running two copies of it against our server
(`test/game-code/song.h`, 2026-12-22). In the first run with two whole games, that day at 23:13 UTC, everything up
to the venue worked, and the song did not start: see "The upload" below. With that, two whole games finished a song together at 23:44 UTC.

**Who counts.** In a session the game counts nothing. It sent each fret, strum and sung note with its time
(`BeatMatcher*`, `SingerPitchData`) to Harmonix's server, which had every song's notes, counted for everybody,
and sent back how everybody was doing. Our server has no songs. So the emulator lets each game count for its
own player, with the code that does it offline, and report the result in messages of our own (`RB4PC_*`). The
server passes that on in the game's own in-song object, and every game shows the others with its own code. The
server never makes up a score. A game without these replacements (an older `RB4Native-online.exe`) reports
nothing, and the server's window says so.

| Step | Client to server | Server to client |
|---|---|---|
| Load | | `StartSongLoad` (4098f4b0): the names in the setlist, str venue, c32 number of this song. The number goes up with every start, so that nothing from the last song counts |
| Upload | `SongFileChunk` (4098ac10), many, from the leader's game only | `SongUploadComplete`, no fields, when all of it has arrived, to everybody else |
| Ready | `ReadyToPlay` (40988230), no fields. By then the game has made its in-song object | Our server sends its state from here on |
| Start | | `StartSong` (409ae210), c64, not read. The game starts at once. The server tells the player who is reached sooner later, by half the difference of the pings |
| Playing | `RB4PC_PlayerState`, 20 a second | The in-song object |
| Finished | `UploadLocalStats`: GUID, c32 slot, the results. Then `GameFinished` (40988b20): float time, c32 slot | When all have: `SongWin` (409ae0c0), for each player c32 track and the results, then c64 |
| Failed | | `SongLose` (409ae1f0), c64, when every game says that the band's meter is empty |
| Again | `RequestSongRestart` from the menu, `RestartSongFromSongResults` from the results. The leader only | `PrepareToRestart` (4098e700): bool, whether to take the last run off the count of played songs, c64, c32 number of the song. Then as after a load |
| On | `ContinueToNextSong`, `SkipToNextSong` | The same with `_Response`: GUID, bool ok, c64, c32 number of the song. After the last song our server sends `ReturnToLibrary_Response` instead, because the game would go to its main menu |

**The upload.** Harmonix's server got the song itself from the band. Once the song is there (408f7730), the
leader's game sends its files and goes on by itself. **Every other game waits, with no time limit**, for
`SongUploadComplete` (408f3220, step 6; the message sets session +0x888a). Until 2026-12-22 our server ignored the
files and never said so: the host was ready after 9 seconds and the guest's game never. Our server checks that every
byte of every file has arrived, and says it then. It keeps none of it. It repeats the message every 2 seconds to
whoever is still loading, because a game forgets it when it begins to load a song (408f5f00).

`SongFileChunk` (writer 40a9a960): str name of the song, str kind of file (`RBSongResource` for the first), bool
(false for the first file only), c64 number of the file from 0, c64 how many files (3), c64 its packed size, c64 its
size unpacked, c64 bytes in this piece (8192 at most), then those bytes.

The venue is a name from `config/rb_venues.dta`. The server picks one of the seven that need no expansion.

**The c64** of `StartSong`, `SongWin`, `SongLose`, `PrepareToRestart` and the answers to `ContinueToNextSong` and
`SkipToNextSong` is how many songs of the setlist are finished (40d323a0 keeps it). "Song 2 of 3" is made from it.

**Another difficulty during a song.** The game sends `ChangeDifficultyInGame`, and `DifficultySelectSetDifficulty` as
before a song. In a session it also takes the player out of the song, notes and score (40a5f1b0, when the song's +0x54
is set), and waited for the server to bring them back. The emulator leaves that out, so it goes as it does offline.

**The messages of the pause menu.** `UserEmoteRequest`: GUID, str online name, str name, c32 slot, c32 number of the
message. `UserEmoteResponse` to the sender: GUID, bool sent, c32 reason (1 too many, 3 none).
`UserEmoteNotification` to the others (40bf2670): str name, str online name, c32 slot, c32 number.

Messages of our own, during the song. All begin with the c32 number of the song (`RB4PC_PlayerState` with its
version first, 1).

| | Then | Effect |
|---|---|---|
| `RB4PC_PlayerState` | c32 track; c32 x 6, this game's own number of the notes on each track (player +0x518), -1 for nobody; float time; bool the band has failed; c32 fails; then the fields of the in-song object | The other games show it |
| `RB4PC_Save` | c32 track | This player's overdrive brought that one back. It counts until their own game says so itself |
| `RB4PC_Phrase` | c32 phrase, bool hit | `CommonPhraseHitLastGem` or `CommonPhraseFail` for the others: c32 phrase, c32 the receiver's own number of those notes |
| `RB4PC_BigEnding` | bool hit | `BreFinish` for the others: c32 track, bool |

The emulator replaces ten functions for playing, only while online play is switched on, and each does what the game
does when there is no session (`src/rb4/replacements/online_song.cpp`):

| | |
|---|---|
| 12381b0 | Whether this game counts for a player: also in a session, for its own |
| 1237800 | Applying the in-song object: not to the own player, except when somebody brought them back. For the others it also turns on the autoplay of their track, so that the game hits their notes on the strike line, and tells it by +0x14 which to miss |
| 9aea30 | Each frame of a song: reports |
| 1237130 | The player finished: the full results first |
| a3c960 | Overdrive brings others back: says whom |
| a42730, a42c50, a5ef70, a5ece0 | A shared phrase or the big ending, finished or missed: says so |

What our server decides:

- A song starts when every game has loaded it. After 180 seconds the band goes back, with reason 3.
- It ends when every game has finished. One that finished gets 5 seconds to send its results, and one that is
  silent for 20 seconds is not waited for. Then the last score it reported counts.
- When somebody leaves and two are left, those play on. With one left, the band goes back to the green room.

**Results** (4098acb0, writer 40a74b60, reader 40a764b0): some 5000 bits, version 3. The server reads only the
score, at +0x368, and passes the rest on unchanged.

### Shared objects

The server owns two ReplicaManager3 objects, and one more for each player during a song. Every client makes the
first two when it starts, under network IDs 0 and 1, and its own third one when it loads a song (409adc60). It only
receives them (its `QueryConstruction` returns `ALREADY_EXISTS_DO_NOT_CONSTRUCT`).

| ID | Size | Serializer | Contents |
|---|---|---|---|
| 0 | 0x1dc8 | 40a84de0 | The band state: 4 players, 6 members, and the session's stage, status, options and number of shared songs |
| 1 | 0x9048 | 40a8f2b0 | Eight outfits of 0xf90 bytes. Not sent by our server yet: the clients keep their defaults |
| 2 + the member's number | 0x1580 | 40a91580 | The in-song state, on channel 2. Six tracks of 0x3c bytes, then the vocals, the time and the number of the song. The game ignores all of it if the number is not its own |

The band state is sent as changes, through `VariableDeltaSerializer`, on channel 1 as
`UNRELIABLE_WITH_ACK_RECEIPT`. It has 445 variables; `somp/src/band_state.h` and `.cpp` have them in
order, with their defaults. Two things about its texts:

- A text is a u16 length, then the bytes aligned to a whole byte. **The game does not align an empty
  text** (writer 411cf580, reader 411cf830). RakNet's public source does, and the game then misreads
  everything after the first empty text and crashes.
- The game reads each text into 64 bytes without checking. Never send more than 63.

| Stage | Meaning |
|---|---|
| 0, 1, 2, 3 | Green room, song library, difficulty select, in game |

Each track of the in-song state, at +0x13d0 in the object. Applied by 41237800, to every player but the own one:

| | | |
|---|---|---|
| +0x00, +0x04, +0x08 | c32 | Score (player +0x524), a second number like it (+0x528), +0x1ec |
| +0x0c | c32 | Points of held notes (+0x644). Not for vocals |
| +0x10 | float | The player's meter, 0 to 1 |
| +0x14 | c32 | No code of the game reads it. Ours carries how the player did on their latest notes: the number of the last one hit or missed, plus 1, in the upper 16 bits, and in the lower 16 a bit for each of the last 16 notes, set if it was hit, bit 0 for the last. 1 from a game without this |
| +0x18 | float | Goes to a function nobody calls (412381c0). Probably how much of their notes a player hits |
| +0x1c, +0x20 | float | Overdrive, and the beat from which it is used up, or -FLT_MAX. The game lets it run out by itself |
| +0x24 | c32 | 0 playing, 1 failed, 2 brought back |
| +0x28, +0x2c | float | +0x4a8, and when they failed (+0x544) |
| +0x30, +0x31 | bool | Valid, or the game ignores the track; and has their menu open |
| +0x34, +0x38 | float, bool | A number not traced; has left, which mutes the track |

After the tracks: +0x168 the time up to which vocals are judged, +0x16c two numbers for each of three vocal
parts, +0x184 how many parts (**not checked by the game: never more than the receiver has**), +0x188 the
receiver's own time, +0x198 the number of the song.

The profile block (player +0x50 to +0x157) is what `OvershellStateUpdate` carries: character, name plate
and the like. Three of its texts (+0x138, +0x140, +0x148) name a preset character (40aaee50).

Player +0x1e5: the menu of a failed song ignores every choice but leaving, sound aside, from a player without it
(40b50bd1). Our server sets it for the leader, whose restart and next song are the only ones it accepts.

### Messages from client to server

0 SyncOffset, 1 ChangeSettingsInGame, 2 ChangeDifficultyInGame, 3 OvershellSetActivated, 4 BeatMatcherSwing, 5 BeatMatcherReleaseSwing, 6 BeatMatcherNonStrumSwing, 7 BeatMatcherMercurySwitch, 8 BeatMatcherForceMercurySwitch, 9 BeatMatcherFretButtonDown, 10 BeatMatcherFretButtonUp, 11 BeatMatcherWhammy, 12 BeatMatcherPoll, 13 SingerPitchData, 14 VocalButtonPress, 15 GameFinished, 16 GameCheat, 17 RequestSongRestart, 18 ReadyToPlay, 19 JoinGreenRoom, 20 LeaveGreenRoom, 21 RequestStandins_Response, 22 ChangeSettings, 23 ChangeSessionOptions, 24 ReadyUp, 25 Unready, 26 KickUser, 27 ContinueToLibrary, 28 ContinueToDifficultySelect_DEPRECATED, 29 SetUserSongChoicesConfirmed, 30 ContinueToGame, 31 ReturnToLibrary, 32 ReturnToGreenRoom, 33 ReportUnmountableSong, 34 ReportMountedSetlist, 35 ReportMountingProgress, 36 DropOutToGreenRoom, 37 OvershellStateUpdate, 38 CharOutfitUpdate, 39 TrackTextureUpdate, 40 ControllerConnectionUpdate, 41 LibrarySetSongSelection, 42 DifficultySelectQuery, 43 DifficultySelectSetInstrument, 44 DifficultySelectSetDifficulty, 45 DifficultySelectClearSelection, 46 StatsPanelUpdate, 47 StatsPanelWeeklyContributionUpdate, 48 StatsPanelFocusUpdate, 49 ReadyUpOnSongResults, 50 TauntingUpdateOnSongResults, 51 RestartSongFromSongResults, 52 ContinueToNextSong, 53 SkipToNextSong, 54 ClientToServerHeartbeat, 55 SongFileChunk, 56 Cheat, 57 ClientToServerSetSessionStatus, 58 ClientActivity, 59 AddNotification, 60 UpdateGreenRoomUserGuid, 61 UploadLocalStats, 62 UserEmoteRequest, 63 UploadSetlistLengths, 64 LateDropInSync, 65 LateDropInStartSong.

0 to 16 are gameplay messages. They start with a b32 and a c32 from a shared base.

### Messages from server to client

0 JoinGreenRoom_Response, 1 LeaveGreenRoom_Response, 2 RequestStandins, 3 ReadyUp_Response, 4 Unready_Response, 5 KickUser_Response, 6 YouWereKicked, 7 UserStatusChanged, 8 FeaturedIconsUpdate, 9 SetlistChanged, 10 ContinueToLibrary_Response, 11 ContinueToDifficultySelect_Response, 12 ReturnToLibrary_Response, 13 ReturnToGreenRoom_Response, 14 SetUserSongChoicesConfirmed_Response, 15 DifficultySelectQuery_Response, 16 DifficultySelect_AllowedPartsUpdate, 17 DifficultySelect_ResetDifficultySelect, 18 DifficultySelectSetInstrument_Response, 19 DifficultySelectSetDifficulty_Response, 20 StartSongLoad, 21 PrepareToRestart, 22 StartSong, 23 CommonPhraseHitLastGem, 24 CommonPhraseFail, 25 BreFillHit, 26 BreFinish, 27 SongWin, 28 SongLose, 29 EventHighwayNotification, 30 ContinueToNextSong_Response, 31 SkipToNextSong_Response, 32 StatsPanelWeeklyContributionUpdate_Response, 33 ServerToClientHeartbeat, 34 Cheat_Response, 35 GoToLayout, 36 DisconnectWarning, 37 ForceDisconnect, 38 SongUploadComplete, 39 ResendMountStateRequest, 40 ChangeSessionOptions_Response, 41 PlayerDroppedIn, 42 LibraryUnreadyNotification, 43 UserEmoteResponse, 44 UserEmoteNotification, 45 LateDropInSync_Response, 46 LateDropInStartSong_Response. The client also registers `UpdateLibrarySongs`.
