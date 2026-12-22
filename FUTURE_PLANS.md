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

## Native renderer (the default since 0.9.101)

Settings > Graphics > Renderer: Native. The game draws with our own Vulkan renderer: no PS4 GPU commands, no translated shaders, no shadPS4 rasterizer (`NativeRenderer/PLAN.md`, `NativeRenderer/notes/render_backend.md`). Every material and every engine program the game uses has a version of ours.

Left, in order:

1. An AMD card (Steam Deck), once with Native and once with Emulated.
2. A release or two with Emulated as the way back.
3. Take the emulated renderer and the shader translator out of the build.
4. Replace shadPS4's system libraries one by one: pad, audio, save data, trophies, video out, then the kernel parts.

Graphics settings still to add, for the native renderer only:

- **DLSS and FSR 3** (upscaling, perhaps frame generation). Both need how far each pixel moved since the last frame, and a small shift of the camera each frame.
- **Ray tracing** (shadows, reflections). Needs the scene's meshes in acceleration structures, skinned characters rebuilt each frame.

## Done since the last revision

- Bot on bass: the log confirms bass is track type 2.
- Saves from installs 0.1.4–0.1.8 move from `%APPDATA%\RB4Recomp` into `user\` when the launcher first opens.
- README's Known issues updated (drums untested, the save move).
