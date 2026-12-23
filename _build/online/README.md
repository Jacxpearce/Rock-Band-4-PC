# Rock Band 4 PC online

A private replacement for the services Rock Band 4 needs to go online. One player hosts, and friends join over a
VPN or through Steam. It uses its own accounts and never contacts Sony, Harmonix or Epic. Written by the player who
made RB4PC Online, with Claude, and brought into this project on 2026-12-22.

**State:** two real games on two PCs met, chose songs and finished one together, with both scores (2026-12-22, in the
author's own version of the game). Leaderboards, crews and the feed are not built.

| | |
|---|---|
| `host-online-steam.cmd`, `host-online.cmd` | Host, through Steam or over a VPN. Needs Node.js 24 |
| `invite-friend-steam.cmd`, `invite-friend.cmd` | Make an invitation (a zip) for one friend, in `For a friend\`. For a VPN |
| `join-steam.cmd` | Join a Steam friend who hosts. No invitation: the account is made on the way |
| `join-friend.cmd` | Join with an invitation. Needs nothing else |
| `play-online.cmd [name]` | A game on this PC only: run it twice, with two names, to try it alone |
| `server/` | Accounts, sessions and the game's web service (Node.js, no packages) |
| `somp/` | The game server (C++, RakNet) |
| `steam/` | Carries a friend's connection through Steam (C++) |
| `docs/` | `DESIGN.md`, `PROTOCOL.md` (what the game sends and expects), `SERVICES.md` (security) |

The tests and research tools that the documents name are in the author's own package, not here.

The launcher's Online tab starts these. It hosts and joins without a window (`RB4_ONLINE_HIDDEN=1`): what they say is on the tab and in
`logs\online.log`, and everything ends with the game or its Stop button. Double-clicked, each has its own window. Accounts, players' folders and `server.log` are in `userdata\online\`.
Online play uses a copy of the saves, made the first time, so nothing of the normal game changes.

**Do not open the server to the internet.** The sign-in sends passwords unencrypted: use a VPN or Steam only.
Playing through Steam needs Valve's `steam_api64.dll`: it is taken from one of your own Steam games, or for hosting
from the Steamworks SDK (it says how). It borrows App ID 480
(Spacewar), which is for testing among friends.
