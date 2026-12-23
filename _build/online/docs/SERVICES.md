# What replaces each PS4 and Harmonix service

| Original | Replacement | State |
|---|---|---|
| PSN sign-in, Online ID, account ID | `server/identity.mjs`, reached by the emulator's shadNet client | Works in Rock Band 4 |
| PSN authorization code | `identity.mjs` issues it, `webapi.mjs` exchanges it | Works in Rock Band 4 |
| PSN friends | `identity.mjs` | Simulated clients |
| PSN sessions (`/v1/sessions`) | `webapi.mjs` | Created by Rock Band 4. Joining is allowed as the band session's privacy says; works in Rock Band 4 since 2026-12-22 |
| PSN invitations | `webapi.mjs`. Stored and listed; not pushed to a running game. The invited player finds the invitation in the online menu instead (Harmonix invitations, below) | Not tested |
| PSN profiles, presence, activity feed, store | None. Answers "not found" | Missing |
| Harmonix sign-in | `api.mjs`, `auth/*` | Works in Rock Band 4 |
| Harmonix online menu, session settings | `api.mjs`. Lists the sessions the player may join, that have a member and a free place | The menu works in Rock Band 4. Sessions are in it since 2026-12-22, and a second PC's game joined one from there the same day |
| Harmonix sessions | `api.mjs`: create, join, quick join, browse, update | Rock Band 4 creates, browses and finds one by quick play. A second game joined through quick play on 2026-12-22 |
| Harmonix invitations | `api.mjs`: whom one can invite (friends, and whoever is signed in), invite, cancel, who came. They last as long as the session. The number of songs a player has is not known, and shows as 0 | The game's own code, run by itself, reads all of the answers; not yet seen in the whole game |
| Sockets (`libScePosix`) | shadPS4's, connected by `src/rb4native/host/lib_network.cpp` | Works in Rock Band 4 |
| Harmonix leaderboards, crews, events, feed, alerts, telemetry | None. Answers with a failure and logs the parameter names | Missing |
| (none: how friends reach the host) | A VPN, or `steam/` through Steam | Both work between two PCs, as far as the green room (2026-12-22) |
| Harmonix game server | `somp/`. Encrypted connection and the green room: joining, leaving, slots, ready, shared songs, the leader. Then the shared song library, the setlist, instruments and difficulties. Then the song: loading, the common start, everyone's scores, failing and being brought back, the results, once more, the next song. Each game counts for its own player, and the server passes it on | Stage 2 of 7 passed; stages 3 and 4, choosing and playing songs, are built and were only checked with the game's own code, run by itself. Rock Band 4 joins its green room and leaves it (one player, 2026-12-20). The game's own network code, run by itself, goes through all of it with a second player; two whole games were in one room on 2026-12-22, and both stayed ready |

"Works in Rock Band 4" means seen in a run of the real game.

## Rules

- Accounts are this service's own. It never contacts Sony, Harmonix, Epic or Valve. The optional programs
  in `steam/` use the player's own running Steam to carry the traffic, and never to sign in here.
- A missing feature answers with a failure. It never claims a success that did not happen.
- The log never has passwords, tokens, codes or session IDs. `test/online.test.mjs` checks this.

## Security

- The server listens on this PC only (`bind` in `config.json`), or with `host-online.cmd` on this PC's VPN
  address only. The firewall rule it offers opens the server's own ports, on that address.
- Through Steam (`host-online-steam.cmd`) the server listens on this PC only. `steam_host` lets the host's Steam
  friends reach its ports and nothing else, and Steam encrypts what goes between the two PCs.
- **Do not open it to the internet as it is.** The shadNet protocol sends the password unencrypted,
  and the web services use plain HTTP. Across networks, use a VPN (for example WireGuard or
  Tailscale) until stage 7 adds TLS.
- The emulator keeps the account's password as plain text in `user\users.json`, and a player's folder has
  it in `player.json` too. The passwords made here are random. Never share those files, and give a
  friend's package to that friend only.
- The server keeps scrypt hashes of passwords and SHA-256 hashes of tokens.
- The game server's key pair is new for each room, and the private half never leaves the process.

## Using a self-hosted shadNet instead

The API exchanges codes over HTTP the way shadNet's server does, so `identity.mjs` and `webapi.mjs`
can be replaced by it: set `oauthUrl` in `config.json` to its Web API and point the players'
`shadnet_server` there. Accounts must then exist in both. This has not been tried.

## Changes to RakNet

`third_party/raknet` is 4.081 (facebookarchive/RakNet, 1a169895, BSD licence and patent grant
included) with these changes. The first is what lets the game connect; the others do not affect what
goes over the network:

- `AuthenticatedEncryption.hpp`, `.cpp` (libcat): packets are encrypted as Rock Band 4 2.21 does it,
  which is not as RakNet does (PROTOCOL.md, section 2). AES and SHA-256 are Windows' (bcrypt), so the
  game server only builds for Windows until another system's are added. `somp_crypto_test` compares
  the result with packets made by the game's own code (`test/game-packets.txt`).
- `cat/threads/Atomic.hpp`: `_InterlockedExchangeAdd` in place of an intrinsic clang-cl lacks.
- `cat/src/math/BigRTL.cpp`: the build links `big_x64.lib`, not a pragma with a relative path.
- `gettimeofday.h`: an include with spaces in its name.
- `CCRakNetSlidingWindow.cpp`, `CCRakNetUDT.cpp`: `(CCTimeType) -1` in place of converting the double
  -1, which is undefined and stopped clang builds.
