# Future plans

Last revised 2026-12-21. Items are numbered for discussion; the numbers can change between revisions.

## Check in a song

1. **Bot deploys Overdrive on drums.** 0124 hit the fill's crash gem but Overdrive still did not deploy. 0126 fills in the fill's hit count when it falls short and logs each fill end (`bot: green at tick …`). Needs a drums song with a fill while Overdrive is ready, and its `RB4Native.log`.
2. **Drum pad rows and gamepad cymbals** (R1 + a pad), from 0123 and the launcher's drum rows. No drum kit has been tested yet; guitars other than the CRKD have been, and work.
3. **Controller tilt unbind** (0127 and the launcher): on the Controls page, X on a controller's tilt says Unbind while the tilt is automatic. That controller then never tilts, not even with D-pad Left. X again puts it back to automatic.

## Known bugs

4. The game can crash when moving between some song previews (*Beetlebum* to *Lithium*).
5. The `/addcont130` add-on's files fail to open. This comes from an old log note and is unverified; it is possibly the song *Juice*.
6. Custom characters' hair doesn't swing.
7. Character mods without a `.ske.xen` (Guitar Hero skeleton) can't be added.
8. **MIDI drum kits** (patch 0138, Controls > MIDI drums): tested only with simulated MIDI. Needs a real kit: `rb4recomp.log` lists the MIDI inputs and the first 200 hits (`MIDI note 38 velocity 92: red pad`).
9. The "In a song" rows of a controller playing guitar on the Controls page write `gamepad_song_binds`, which RB4.exe never reads; the game only uses the menu buttons' layout. Show them like the drum rows, or remove them.
10. Real drum kits may still show guitar fret names on the Controls page.
11. On the keyboard, tilt is the same key as D-pad Left, so it can't be unbound without losing menu Left. A key of its own would fix it.

## Ideas

12. A bot for vocals; it covers guitar, bass and drums now.

## Online (researched 2026-12-21, not started)

Harmonix's official servers can't be used: their sign-in takes a PlayStation Network authorization code, and online features also need the PSN account linked to an Epic account. shadNet is not needed and would not help: it replaces PSN's matchmaking and presence, not a game's own servers, and Rock Band 4's online is Harmonix's own servers.

What the game does (from the executable):

- **The server ("Dingo")**: its address is in the game's config, `net` → `dingo` → `servers` (`hostname`, `port`, `use_ssl`), with `default_server`, `default_environment` and the Sony client IDs. The value is inside the encrypted archives and was not read.
- **About 150 calls**: sign-in (`auth/authenticate_by_auth_code/`, `auth/refresh_auth/`), leaderboards (`leaderboards/*`, `events/leaderboards/*`), Rivals crews (`wars/clan/*`, `wars/invites/*`, `wars/requests/*`), events and challenges (`events/*`), messages (`client_alerts/get/`, `feed/*`), the store wishlist (`store/wishlist/*`), entitlements (`client_entitlements/get/`) and online sessions (`somp/*`).
- **Format**: form posts (`application/x-www-form-urlencoded`) answered in JSON (JsonCpp).
- **Sign-in**: `sceNpAuthGetAuthorizationCodeA`, then a post of `auth_code`, `env_id` and the issuer (`psn`).
- **Online Quickplay (SOMP)**: the `somp/*` calls plus RakNet over plain sockets (`libScePosix` socket, bind, sendto, recv), with session heartbeats (`ClientToServerHeartbeat`, `ClientToServerSetSessionStatus`).
- **Our build today**: `sceNpGetState` reports signed out unless shadNet is on, so the game stays offline. `libSceHttp` already makes real requests.

What it takes:

1. **Local sign-in** in RB4.exe: signed in, the launcher's player name as the online ID, a made-up authorization code. Small.
2. **Our own Dingo server**: point the game at it and answer the calls. Each call's reply has to be worked out from the game's JSON reading code. This is most of the work.
3. **Online Quickplay**: the `somp/*` calls plus a server for the RakNet sessions. Hardest.

Easy first steps, in order:

1. Log every request (address, form fields) and every RakNet connection to `RB4Native.log`. No risk; it maps what the game asks for.
2. An `online_server` option in `rb4_options.toml`: RB4.exe sends `*.hmxservices.com` requests there instead.
3. A sign-in switch in Developer Settings, off by default, no shadNet. Until a server exists, the game will show connection errors.
4. A first small server: sign-in, an empty message list, and score submit and read, for personal leaderboards.

Then Rivals crews, then Online Quickplay.

Not checked: the official server address (encrypted archives), whether Harmonix's servers are up now, and how the RakNet sessions connect.

## Native renderer (in progress)

See `NativeRenderer/PLAN.md` and `NativeRenderer/notes/forge_renderer.md`. M1 (all 484 material sources compile) and M2 (programs mapped to materials, modes and bindings) are done. M3 is done (patches 0128 to 0131, tested in 0.9.0): the highway's materials (`ps4/track/`) draw with their own pixel shaders when `user\native_materials\` is next to RB4.exe, the vertex shaders staying translated. M4 is done too (patch 0132, tested in 0.9.1): RB4.exe reads those materials from the game's archives and compiles them itself with glslang when first drawn (`rb4_native_materials`: `track` by default, `all`, `off`); our headers ship in `native_shaders\include`. Patch 0133 makes each program read no more than its PS4 program (the PS4 compiler's x * 0 folding and dead code removal, which glslang does not do): offline, 2147 of 2163 compiling pixel programs now read only what the PS4 program binds (1976 before), the rails' SCENE_MASK and the highway surface among them. Tested in 0.9.2 on pro drums: all 21 track programs drawn were native. 0.9.4: the G-buffer packing read from the PS4 programs, and `all` (Settings > Developer Settings > Native shaders: Everything) draws 88 programs native in a guitar song, venue and crowd looking right. 0.9.5/0.9.6: the forward lighting, fog and scattering read from the PS4 programs (`TiledFwdLightingImpl.hlsl`); forward-lit materials draw native too. 0.9.7 (patch 0137): every pixel program compared with the PS4's in two interpreters on the same inputs, which found and fixed a dozen wrong helpers (decals and movies among them), and skin and hair lighting written; with `all`, 90 programs draw native in a song and none is kept translated. Next: decide whether `all` becomes the default (its compile time at the first draws is not measured), then the vertex shaders, which are still translated. The shader stutter after updates belongs here too.

## Done since the last revision

- Bot on bass: the log confirms bass is track type 2.
- Saves from installs 0.1.4–0.1.8 move from `%APPDATA%\RB4Recomp` into `user\` when the launcher first opens.
- README's Known issues updated (drums untested, the save move).
