# RB4PC Online: analysis and design

How Rock Band 4 (CUSA02084, 2.3.3) goes online, what replaces each dead service, and the order the
work happens in. The wire formats are in [PROTOCOL.md](PROTOCOL.md).

Each finding is marked with how it is known:

- **read**: read in the game's code or data files.
- **upstream**: read in the source of shadPS4, shadNet, PS4Recomp or RakNet.
- **docs**: stated by Valve's public documentation.
- **inferred**: follows from the above, not confirmed by running it.

Written before the game had been run against the service. What has been confirmed since is in
SERVICES.md.

## The short version

Rock Band 4's online band mode is **client to server, not peer to peer**. Harmonix ran a dedicated
server for each session. Each console logged in over HTTPS, asked the web service for a session, got
back an address and a public key, and opened one encrypted RakNet connection to that server. The
server owned the band's state.

1. Connecting PSN features to Steam cannot restore multiplayer. The missing piece is Harmonix's
   game server, and nobody else's software contains it. We have to write it.
2. Players only make outgoing connections. They need no port forwarding, NAT punching or relay as
   long as the server has a public address. Steam's relay network is therefore optional.
3. Until there is such an address, a friend reaches the host's PC over a VPN or, since 2026-12-22,
   through Steam (section 4). Both only carry the traffic. The server is the same.

## 1. Original online dependencies

| # | Dependency | How the game uses it | Known by |
|---|---|---|---|
| 1 | PSN sign-in state, Online ID, account ID | `sceNpGetState`, `sceNpGetOnlineId`, `sceNpGetAccountIdA`, `sceNpCheckNpAvailabilityA` | read |
| 2 | PlayStation Plus check | `sceNpCheckPlus`, `sceNpNotifyPlusFeature` | read |
| 3 | PSN authorization code | `sceNpAuthGetAuthorizationCodeA`, scope `psn:s2s`, client `3523519d-7473-44d3-a42f-8f2c69c809fe` (SCEA) or `1a50c4c3-d495-490b-9faa-63a4eaad8b2a` (SCEE) | read |
| 4 | PSN sessions and invitations | NpToolkit2 `Session::create / join / leave / sendInvitation / consumeInvitation`, which call the `sessionInvitation` Web API | read |
| 5 | PSN profiles, presence, activity feed, store | NpToolkit2 `UserProfile::getNpProfiles`, `Presence::setPresence`, `ActivityFeed::postInGameStory`, `Commerce::getProducts`; `sceNpCommerceDialog*` | read |
| 6 | Harmonix web service ("dingo") | HTTPS POST to `rb-rivals-prod-p16.hmxservices.com:443` | read |
| 7 | Harmonix game server ("SOMP") | RakNet 4.081 over UDP, secure mode, address supplied by #6 | read |
| 8 | Harmonix metadata and telemetry | Same host as #6, server name `metadata`; `datapoint/record/single/` | read |
| 9 | Activity feed art | `https://rb4-activityfeed.s3.amazonaws.com` | read |
| 10 | Trophies | `sceNpTrophy*`. Local, already works | read |
| 11 | Voice | `sceVoiceInit`, `sceVoiceSetMuteFlagAll` only; the voice path is not traced | read |

The executable does **not** import `libSceNpMatching2`, `libSceNpScore`, `libSceNpTus` or
`libSceNpSignaling`. `libSceNpToolkit2.prx` does, but the game's 53 toolkit imports include no
Matching, Ranking or TUS call among the nine identified so far. The other 44 are mostly request
constructors and are not all named.

No Epic service was found. Leaderboards, crews, challenges and taunts are all endpoints of #6.

## 2. PSN and Harmonix dependency map

| Feature | PSN part | Harmonix part | Replacement |
|---|---|---|---|
| Sign in | 1, 2, 3 | `auth/authenticate_by_auth_code/`, `auth/refresh_auth/` | Identity service, API |
| Create a band session | 4 (`Session::create` gives `platform_session_guid`) | `somp/create_session/`, then 7 | Web API, API, game server |
| Find a session | none | `somp/browse_sessions/`, `somp/quick_join/` | API |
| Join from an invitation | 4 | `somp/join_by_session/`, then 7 | Web API, API, game server |
| Invite | 4 (`sendInvitation`) | `somp/find_players_to_invite/`, `somp/invite_players/` | Web API, API |
| Green room, song choice, difficulty, play, results | none | 7 | Game server |
| Leaderboards | none | `leaderboards/*` | API |
| Rivals crews and challenges | none | `wars/*`, `events/*`, `bandwars/*` | API |
| Messages and taunts | 5 (activity feed) | `feed/*`, `client_alerts/*`, emotes over 7 | API, game server |
| Store | 5 | `store/*`, `client_entitlements/get/` | None. The store stays closed |

## 3. What shadPS4, shadNet and PS4Recomp provide

**Already in our emulator** (it is a shadPS4 fork):

- The shadNet client: login, friends, presence, authorization codes, Web API with a bearer token.
- `sceNpAuth*`, `sceNpManager*` and `sceNpWebApi*` that use that client, and return the real
  signed-out errors without it.
- `host_overrides.json`, which redirects the Harmonix host to ours without changing the game.
- BSD sockets, which RakNet uses directly.

**shadNet's server** (C++/Qt6, SQLite, GPL-2.0-or-later) provides accounts, friends and blocks,
presence, authorization codes with an OAuth exchange for a game's backend, the `sessionInvitation`
Web API, scores, TUS/TSS and Matching2 signalling. Rock Band 4 needs the first five. It can be
self-hosted.

**PS4Recomp** differs from us in ways that matter:

| | RB4PC | PS4Recomp |
|---|---|---|
| Host code | C++, shadPS4's own libraries | Go recompiler with a C runtime, macOS on ARM64 |
| Game code | Original x86-64, run natively | Translated ahead of time |
| shadNet client | The original | A C port of the same client |
| Accounts | One per local player | One per run, from one `shadnet.json` |
| Host redirects | `host_overrides.json` | The same mechanism, ported |
| After a dropped connection | Stays signed out | Reconnects |

There is no code to take from it: ours is the original it was ported from. Its reconnect behaviour
is worth copying later.

**Nobody provides** the Harmonix web service or the Harmonix game server.

## 4. Steamworks

| API | Use here | Requirement | Verdict |
|---|---|---|---|
| `ISteamUser::GetAuthTicketForWebApi`, with `ISteamUserAuth/AuthenticateUserTicket` on our server | Link a Steam account to a player | Publisher Web API key, so our own App ID | Optional module |
| `ISteamFriends`, rich presence, `ISteamMatchmaking` | Friend list, "Join game", lobby before the band session | Own App ID. 480 (Spacewar) works for trying it out only | Optional module |
| `ISteamNetworkingSockets` with Steam Datagram Relay | Connect a friend's PC to the host's without a VPN | Valve: only for games distributed on Steam. With 480, for trying it out among friends | **Built as an option**: `steam/` |
| Steam leaderboards and stats | Mirror of ours | Own App ID | Later, if wanted |
| GameNetworkingSockets (BSD-3-Clause) | Same API without Steam. No relay, sign-in or signalling service | None | Only for a future player-hosted mode |

Getting an App ID costs $100, and publishing needs the rights to the game being published. A
recompilation of Rock Band 4 does not have those rights, so **Steam cannot be a requirement**. The
account system is our own, and a Steam ID is one optional identity linked to it (`identity` table,
`provider = 'steam'`).

### Playing through Steam (`steam/`)

The user chose App ID 480 (Spacewar, the example in Valve's SDK) for this on 2026-12-22.

```
 friend's PC                                          host's PC
 game ─► 127.0.0.1, the server's ports                the server on 127.0.0.1 ◄─ game
              steam_join.exe ◄──── Steam, encrypted ────► steam_host.exe
```

- The game, the emulator and the server know nothing of it, and nothing of it is needed for the VPN way.
- `steam_host` lets in the host's Steam friends only, and only to the server's own ports. It announces
  itself with rich presence, which is how `steam_join` finds it: nobody types an address.
- Friends reach the server from 127.0.0.4, so it can tell them from its own PC. Only from there it makes an account
  for a name it does not know (`POST /rb4pc/join`, `client/join-steam.ps1`): nobody has to be invited.
- They are programs of their own, not part of the GPL-licensed emulator, and load Valve's
  `steam_api64.dll` when they start. The file is not in this repository. The host gets it from Valve,
  after reading and accepting Valve's agreement themselves (`steam/valve.mjs`).
- 480 is not ours: Steam shows "Spacewar", and Valve can end this use at any time. It is for testing
  among friends, not for handing out to the public.
- `test/steam.test.mjs` runs both programs with a stand-in for Valve's file (`steam/double`). Valve's own
  file (SDK 1.65) agrees with `steam_abi.h`, and hosting starts over the real Steam (2026-12-22). Two PCs
  met in one green room over it the same day. Steam does not connect an account to itself, so one PC cannot show it.
  `steam_host --check` says whether Steam can be used at all.
## 5. Server architecture

```
 RB4Native.exe ──TCP 31313──► identity   accounts, friends, authorization codes
   (shadNet client)           (shadNet protocol subset, or a self-hosted shadNet)
               ──HTTP 31315─► webapi     PSN sessions, invitations, profiles
               ──HTTP 8460──► api        "dingo": login, sessions, scores, crews
                                │ redeems codes over HTTP, so either identity server works
                                ├── SQLite (node:sqlite)
                                └── control channel (local)
               ──UDP────────► somp       one process, one room and port per session
                                         RakNet 4.081, secure mode
```

- `server/`: Node.js, no packages. Identity, Web API and API are separate modules.
- `somp/`: C++, RakNet 4.081 built with `LIBCAT_SECURITY=1`.
- The client side stays in `shadPS4-rb4`: configuration, and later a patch for logging. No server
  code goes into the emulator and no emulator code goes into the server.

Accounts are ours. Passwords are stored as scrypt hashes. The service never contacts Sony, Harmonix,
Epic or Valve, and an unknown account is refused, never created on the fly.

Tables so far: `account`, `identity`, `friendship`, `token` (hashes only), `somp_session`. Scores,
crews, challenges and seasons get theirs in stage 6, when their replies are traced. PSN sessions and
invitations live in memory, and end with the server.

## 6. Multiplayer communication

- **Control** (create, browse, join, invite) goes over HTTP.
- **Everything during a session** goes over the player's one RakNet connection, as named RPC4
  messages: 66 from client to server, 47 from server to client and one more the client registers.
- **Shared state** is two ReplicaManager3 objects the server owns and every client mirrors: network
  ID 0 is the session (players, settings, setlist; 0x1dc8 bytes) and network ID 1 is the band's
  appearance (eight outfits). A third one, for each player, has how everybody is doing in a song.
- **Song start**: each client reports its mounted setlist, the server sends `StartSongLoad`, clients
  answer `ReadyToPlay`, and the server sends `StartSong`. Each game starts when it gets that, so the
  server sends it to the nearest player last.
- **During the song** clients send their inputs (`BeatMatcher*`, `SingerPitchData`) each with a song
  time, not finished scores. Harmonix's server had the songs' notes and counted. **Decided
  2026-12-22: ours does not.** It would need everybody's songs and all of the game's scoring, a second
  time. Instead each game counts for its own player, with the code that does it offline, and reports
  the result. That needs nine of the game's functions replaced in the emulator, and it trusts the
  players: whoever changes their game can claim any score. Among friends that is no problem. Public
  leaderboards (stage 6) must not take these scores for proven.
- **Songs**: clients send their song list in `JoinGreenRoom`. The server keeps the intersection and
  refuses a song that someone lacks. `ReportUnmountableSong` covers a song that fails to load.
- **Loss and delay**: heartbeats both ways, `DisconnectWarning`, `ForceDisconnect`, and the
  `LateDropIn*` messages for joining during a song.

## 7. Missing or unavailable

- The game server's logic. Only the client's half is in the files we have, so the server's
  behaviour must be worked out from how the client reacts.
- The replies of most `wars/*`, `events/*`, `feed/*` and `bandwars/*` endpoints.
- Original player data. Accounts, crews and scores start empty.
- Season content that Harmonix served and never shipped on disc.
- The PlayStation Store. It stays closed, and no purchase is ever reported as successful.
- Player voice chat.

An endpoint we do not implement answers with an error result. The game then shows its own failure
message. It never gets an invented success.

## 8. Stages and tests

| Stage | Work | Passes when |
|---|---|---|
| 1 | Accounts, authorization codes, API login, PSN sessions, secure connection to our game server, logs without secrets | Simulated clients complete the sequence; then one real game signs in and reaches the game server. **Passed 2026-12-14** |
| 2 | Join the green room, session replica | Two real games see each other in one green room. **Passed 2026-12-22**, on two PCs through Steam |
| 3 | Instruments, difficulty, shared library, setlist, missing songs | Two real games agree on a song both have, and a song one lacks is refused. Built 2026-12-22 and checked with the game's own network code; not yet in two real games |
| 4 | Load, common start, inputs, score, results, dropouts | **Acceptance: two real games finish the same song together.** Built 2026-12-22 and checked with the game's own network and score code, run by itself; not yet in two real games |
| 5 | Three and four players, quick join, reconnecting, late drop-in | The same with four |
| 6 | Leaderboards, crews, challenges, taunts | Each screen works against our data |
| 7 | Steam module, public hosting with TLS | Friends on different networks play |

Two instances run on one PC from two working folders, each with its own `user` folder. Simulated
clients test the servers. They do not count for stages 2 to 5.
