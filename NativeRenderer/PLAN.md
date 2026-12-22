# Rock Band 4 native renderer

The goal is to draw Rock Band 4 with our own PC renderer instead of translating the PS4's GPU work command by command. The end goal is a copy of Rock Band 4 that does not rely on emulation at all: no PS4 GPU commands read, no PS4 shaders translated, and no part of shadPS4 needed to play. It is the PS4 equivalent of what NativeXRenderer is for the Xbox 360 recomps.

Nothing in this folder is game data or game code. The tools here read the player's own files on their PC and write notes. Like everything else in RB4Recomp, the renderer must be built from the player's copy at first-time setup.

## Where things stand (December 2026)

| Layer | Today | Native? |
|---|---|---|
| Game code (eboot.bin, libc, Fios2, NpToolkit2, FMOD) | Built into `RB4Game.dll` at setup (runtime patch 0019). Windows maps it at fixed addresses, and the x86-64 code runs directly on the CPU. 5 functions are replaced by C++. | Yes |
| PS4 system libraries (kernel, pad, audio, save data, trophies, NP...) | Reimplemented by the runtime (shadPS4's HLE libraries). This is the same role as ReXGlue's kernel in the 360 recomps. | Reimplemented, which is normal for a recomp |
| GPU, Renderer: Native (the default) | The game's renderer calls our Vulkan backend directly (patch 0144). No GPU commands, no translated shaders. | **Yes** |
| GPU, Renderer: Emulated (the way back) | The game builds PM4 command buffers with `libSceGnmDriver` and submits them. The runtime parses every packet (Liverpool), keeps the GPU's register state, and translates each GCN shader to SPIR-V when first seen. | **No** |
| Video out / flip | `sceVideoOut*` reimplemented and presented with Vulkan | Reimplemented |

The black boxes, the GPU-side stalls and most visual bugs live in the Emulated row. That is what this project replaces.

## How the game drives the GPU

From `tools/eboot_imports.tsv` (720 imports; 97 from libSceGnmDriver, 9 from libSceVideoOut), see `notes/gpu_imports.md`:

- Draws go through the driver's packet builders (`sceGnmDrawIndex`, `sceGnmDrawIndexAuto`, `sceGnmDrawIndexIndirect`, `...CountMulti`, `sceGnmDrawIndexMultiInstanced`, `sceGnmDrawOpaqueAuto`).
- Compute goes through `sceGnmDispatchDirect` / `...Indirect` / `...IndirectOnMec`, with compute queues mapped through `sceGnmMapComputeQueue*`.
- Shaders are bound through `sceGnmSetVsShader`, `sceGnmSetPsShader350`, `sceGnmSetCsShaderWithModifier`, `sceGnmSetEs/Gs/Hs/LsShader` and the `Update*` variants.
- Frames are submitted with `sceGnmSubmitAndFlipCommandBuffers(ForWorkload)` and `sceGnmSubmitCommandBuffers(ForWorkload)`.
- Render state (render targets, blend, depth, viewports, resource descriptors) is written by the game's own statically linked Gnm/Gnmx code as raw register packets. That code is inside `RB4Game.dll` and is not an import.

At the driver level there is no high-level API boundary: every draw arrives as register state plus a GCN shader. Above it, though, the engine has its own renderer (Forge's `Rnd` classes, one per built-in shader), and the player's files carry the generated HLSL source of all 484 material shaders. See `notes/forge_renderer.md` (2026-12-21): it changes how the materials are replaced.

## The frame

A frame dump (F12 with `rb4_gfxstats.txt`, runtime patch 0034) of a song in progress at 1920x1080 is written up in `notes/frame_map.md`. In short, it is a deferred renderer. The roles in brackets are educated guesses from formats and sizes, not confirmed yet:

1. 60x34 R8 passes and computes. These are per-32x32-tile masks (1920/32 by 1080/32). [tile classification]
2. Pass 002: 1920x1080 A2B10G10R10, about 20 draws. [depth and normals prepass]
3. Pass 003: RGBA8 sRGB + A2B10G10R10 at 1920x1080, about 170-195 draws, about 20 pixel shaders. [G-buffer: the venue, the band, the crowd]
4. Pass 004: three targets, reading D32S8 depth and BC textures. [decals or lighting into the B10G11R11 HDR target]
5. Dispatches 004-007: depth to R16 at 1920x1080, then 60x34 R16G16 min/max per tile, then a 1x1 dispatch, then the 60x34 R8 mask. [the depth-tile chain; it converts the depth correctly, and the black box is already in the depth before it]
6. Pass 005: 960x540. [half resolution, likely ambient occlusion]
7. Pass 006-008: B10G11R11 HDR, 15-60 draws. [transparents, the highway, the notes]
8. Dispatches 009-014: HDR post-processing at full and half resolution, then a large composite reading depth, the tile mask, a 256x256 lookup texture, normals and an R32F target. [bloom, depth of field, lighting composite]
9. Pass 009: one draw, HDR to R8G8B8A8 sRGB (shader 0x5fb82ea80b9). [tonemap to the screen]

The pixel shader hashes were the same in two dumps taken from separate runs (for example 0x5fb82ea80b9 for the tonemap and 0x6581851eb86 for pass 004). Only the newer dump lists compute dispatches, and in it the same compute shaders come back several times per frame (0x25c892f8, 0x4c12453d). So a pass can be recognised by its shaders. Compute hashes still need checking across runs.

## Approach: replace the frame pass by pass

Rewriting the whole renderer at once would leave the game black for weeks. Instead:

1. **Recognise.** The runtime identifies each pass and dispatch by its shader hashes and render-target formats (the same signatures `notes/frame_map.md` lists).
2. **Replace.** For a recognised pass, the runtime runs our own implementation: our own GLSL or HLSL, compiled when RB4Recomp is built. It is our code, so it ships. The implementation reads the game's inputs (its textures, buffers and constants) and writes the same outputs.
3. **Fall back.** Anything not replaced keeps going through today's translation path. Each replacement has a switch in `rb4_options.toml` so it can be turned off if it misbehaves.
4. **Verify.** For each replaced pass, compare its outputs with the translated path's output in a frame dump (same frame, pixel diff), before turning it on by default.

As passes move over, the translated path does less each frame. The end state is a renderer where the game's GCN shaders are no longer translated at all for its known passes, and the PM4 parser only collects state for our code.

This is the same pattern the HD remaster community uses on other consoles. It also lets us fix bugs (the black boxes) in our own code instead of chasing GPU emulation corner cases.

## Phases

**Phase 0: inventory (started)**
- [x] GPU imports of the executable (`tools/list_imports.py`, `notes/gpu_imports.md`)
- [x] Frame structure from existing dumps (`notes/frame_map.md`)
- [x] Dumps of the title screen, main menu, song list, a song and the results screen with the black box (`notes/captures_2026-12-06.md`)
- [ ] Dumps of a vocals song, the band screens and a dropout from the pause menu
- [x] Dump support for R16Unorm, Uint and depth formats (runtime patch 0039)
- [x] Dump of the stencil aspect and each pass's depth/stencil state (runtime patch 0040)
- [ ] Each pass's role confirmed from its images

**Phase 1: replacement framework**
- The runtime recognises passes and dispatches by signature and calls a registered native implementation instead
- Per-replacement switches in `rb4_options.toml`, plus a log line when a signature is seen but has no replacement
- A dump-diff tool: the same frame through both paths, with a per-target difference image

**Phase 2: the black box (done, without a replacement)**
- The captures traced it to the runtime, not to the game's shaders. The game clears depth and stencil each frame by clearing the depth buffer's HTILE. The runtime cleared only the depth, so a stencil bit that marks tiles to skip stayed set and the G-buffer pass skipped those tiles. Runtime patch 0041 clears the stencil too. See `notes/captures_2026-12-06.md`.
- So the first native replacement is still to be chosen. Phase 1 (the framework) comes first either way.

**Phase 3: post-processing and tonemap** (dispatches 009-014 and pass 009). Full-screen work with no geometry: low risk, and visible gains (resolution, quality options).

**Phase 4: lighting and composite** (pass 004, dispatch 014).

**Phase 5: geometry passes** (pre-pass, G-buffer, transparents, highway). These use the material shaders. Instead of a native equivalent per shader, each material's own generated HLSL (in the player's archives) is compiled at setup with DXC against our own versions of Forge's 20 shader headers; see `notes/forge_renderer.md`, steps M1 to M3 (M1, every material compiling against our headers, and M2, the game's compiled shaders mapped to materials, modes and resource slots, are done: `shaders/`). Each is checked by diffing.

**Phase 6: drop translation for known passes (done, the default since 0.9.101).** Unknown shaders go through translation until every shader the game, its DLC and mods use has a native one.

**Phase 7: no GPU commands (done, the default since 0.9.101).** The game's own renderer (Forge's `Rnd` classes) calls ours directly, so for drawing it no longer builds PM4 command buffers and nothing parses them. Settings > Graphics > Renderer: Native; the shaders have no switch of their own since 0.9.102. Not yet run on an AMD card. See `notes/render_backend.md`.

**Phase 8: no emulator (started).** With Renderer: Native, shadPS4's rasterizer and its caches are never created. Still to do: once Native has been the default for a release or two and has run on AMD, take the translator and the PM4 parser out of the build, then replace the PS4 system libraries still taken from shadPS4 (kernel, pad, audio, save data, trophies, video out...) with our own PC versions.

## Rules

- No game code or data in this folder, in the repository or in releases. Notes may contain hashes, sizes, formats and API names.
- Native shaders are our own code. To write them, the PS4's compiled shaders may be read, instruction by instruction, for the math and the constants they use, as well as their inputs, outputs and dumps. Decompiler output and the game's own source are never pasted in. The game's material sources are only compiled on the player's PC, from their copy.
- Every replacement can be turned off, and is checked against the PS4's before it is on by default: the same inputs through both programs (`_research/gcn_tools/dt.cpp`), or a dump diff.
