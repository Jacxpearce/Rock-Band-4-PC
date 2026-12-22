# The renderer's PS4 backend (phase 7)

Where our own renderer plugs in, so that the game no longer builds GPU command buffers. Forge's `Rnd` layer reaches the PS4 only through objects with virtual functions: a device, a context, a factory, and what the factory makes. Names are rb4-decomp's; addresses are eboot.bin's (update 2.21).

| Object | Vtable | Slots |
|---|---|---|
| Device | 0x195ED70 | 17 |
| Context (state and draws) | 0x195FDC0 | 34 |
| Factory | 0x195EE08 | 16 |
| Vertex, geometry, pixel, compute programs | 0x195F930, 0x195F8B0, 0x195F8F0, 0x195F870 | 6 each |
| Textures: 2D, 1D, 3D, arrays, cubes | 0x195EC80, 0x195F970 to 0x195FD08 | 21 each |
| Meshes, by vertex format | 0x195EE98 to 0x195F650 | 12 each |
| Constant, compute and particle buffers | 0x195F838, 0x195F7B8, 0x195F790 | 5, 14, 3 |
| Fence, occlusion query | 0x195F6E8, 0x195F750 | 2, 6 |

`Rnd::PlatformCreateDevice` (0x8D5DF0) makes the device; everything else comes from it.

## What the game uses (traced 2026-12-22, patch 0143, 0.9.3)

`rb4_gfxstats.txt` next to RB4.exe puts a counting thunk in every slot (`src/rb4/backend_trace.cpp`). `logs\rb4.log` gets the calls per frame every 300 frames, and `rb4_backend_frame.txt` every call of one frame: object, arguments and caller, in order.

| | Calls |
|---|---|
| Functions traced | 482, in 37 vtables |
| Used from start to a guitar song | 166 |
| Used in the song's last 5 seconds | 62 |
| Calls per frame there | about 3,100 |
| GPU commands those become | about 35,000 dwords: 195 draws, 14 dispatches |

The busiest per frame: samplers 649, 2D textures for pixel programs 506, constant buffers selected 393 and filled 135, programs 325, meshes drawn about 190. Never called in that session: hull and domain stages, `_DrawIndirectImpl`, `_CopyBufferCounter`, depth bias, thick lines, fill mode, GPU statistics.

One recorded frame has 27 render target changes: masks and prepass, G-buffer (21 and 28 meshes), decals, lighting (compute), transparents, the highway and interface (42 meshes), then eight full-screen passes. The order is `frame_map.md`'s.

It is shaped like Direct3D 11: select programs, constant buffers, textures and samplers into slots, set blend, depth and stencil modes, then draw a mesh. Barriers are explicit. The modes are small enums, so a Vulkan pipeline's key is small too.

## What was built (patch 0144)

`src/rb4/renderer/` in the runtime is the PS4 backend's replacement. With Settings > Graphics > Renderer: Native (`rb4_renderer`: anything but `"ps4_gpu"`), RB4.exe writes jumps over 143 of the backend's functions at start and our Vulkan code runs in their place. No PS4 GPU commands are built or parsed for drawing, no PS4 shader is translated, and shadPS4's rasterizer, texture cache, buffer cache and pipeline cache are not created. It is the default since 0.9.101; an AMD card is still to be tested.

| File | What it does |
|---|---|
| `backend.cpp` | The replaced functions: textures, meshes, buffers, programs, state, draws and dispatches, read from the engine's objects |
| `gpu.cpp` | Vulkan: memory, two frames in flight, pipelines, barriers, the pipelines kept between runs |
| `programs.cpp` | Which source stands for which PS4 program, compiled on the player's PC |

A frame's end raises the interrupt the game waits for (`GfxEop`), and the presenter takes the finished picture straight from our back buffer.

### Things that are not obvious

- **A program we have no version of can wreck the whole picture.** The engine swaps its light accumulation buffers whether or not the draw happened, so a skipped fog or bloom step leaves an old or empty buffer in use: the stage goes blinding or black. The log names each one once: `rb4 renderer: no compute program for 0x...: its draws are left out`.
- **Two texture objects can share one memory.** The engine hands several buffers the same storage. The pointer at +464 is an array of memory pointers; the first entry is what says they are the same. Same shape: they get one image.
- **Meshes over 65,535 vertices** have 32-bit indices, and the engine leaves their index count at 0: it is the face count times 3 (the singers' clothes).
- Skin weights are UNORM16. The clear and read masks for stencil follow the engine's channel order, not Vulkan's.
- The venue is drawn at half the frame rate on PS4 and interpolated; both halves are ordinary frames to us.
- Some venues have volumetric fog and some do not, and the same song gets different ones: test more than one run.
- CMAA, the engine's antialiasing, gives neighbouring lines to threads that may write the same pixel. Which one wins is not defined on the PS4 either.

### The quality settings (patch 0146)

Settings > Graphics > Quality, `LauncherPicture()` in the runtime. Two are the engine's own (`RndConfig`, at +296 of the device that 0x1A712A0 points to), written each frame; the others are code in the game that returns at once, or our own.

| Row | How |
|---|---|
| Detail level | `RndConfig` +148: 0 low, 1 medium, 2 high. The log gives the game's own: `the game's quality level is` |
| Shadows | Off: `RndConfig` +154. The sizes: our image for "Spot Shadow Depth TexArray" is larger or smaller than the engine's 4096x4096, and so is its viewport. 8192 can take 1 GB |
| Fog, antialiasing off | `IsEnabled` of `RndVolumetricScatteringCom` (0x453E90) and `RndCMAACom` (0x44F420) returns false |
| Ambient occlusion off | `ssaogen.hlsl` with `NO_OCCLUSION` writes 1 everywhere. Not skipped: the skin's lighting multiplies by that buffer, and skin was black |
| Bloom off | `_DrawImpl` 0x6305A0 and `_UpdateDrawTarget` 0x631430 of its post-processing stage return: one draws, the other swaps the buffers, so both or none |
| Depth of field off | `_DrawImpl` 0x632BB0 returns; it swaps by itself |
| CMAA above 1920x1080 | The two size limits in `RndSceneDrawer::_DrawInterval1` (0x41FB8E, 0x41FB97) |
| FXAA | `cmaa.hlsl` with `FXAA` defined: the first of CMAA's passes copies, the last filters |
| Texture sharpness | The samplers' LOD bias |
| HDR | The back buffer is RGBA16F, so what the last pass writes above 1 is kept (up to about 1.8); the presenter's `post_process.frag` stretches it to the screen's peak, in Rec. 2020 and PQ, on an HDR10 swapchain. FSR 1 and sharpening are skipped |

### The delay to the screen (patch 0146)

Two things made pictures late (91 ms from the start of drawing to the screen at 75 Hz, about seven refreshes; the music was ahead of the highway).

First, the PS4's command buffers begin with a wait until the back buffer they draw to is off the screen (`WaitVoLabel` in the emulated renderer). Ours had no such wait, so the game ran ahead and its flips queued. `SubmitFrame` now waits for `OffScreen`, which the video-out driver calls when the next buffer is shown.

Second, with V-Sync the driver shows pictures in order, one a refresh. The game ran a hair faster than the screen (75 against 74.99 Hz), so finished pictures waited in line and the highway came late against the music and the strums. Now the present thread waits with VK_KHR_present_wait until a picture is on the screen before it tells the game of the flip, as on the PS4, and takes a new picture as soon as the game has it (`src/rb4/frame_pacing.h`, `PresentThreadLowLatency`). A PC that cannot draw within one refresh gets one picture in line. `rb4recomp.log` says how long a picture takes: `a picture is on the screen ... ms after the game begins to draw it`. `rb4_low_latency = "false"` in `rb4_options.toml` is the old way, to compare.

### Checking it

- `touch user\renderer_dump\go` next to RB4.exe while the game runs writes one frame's draws (`frame.txt`) and pictures there.
- The engine's programs are compared with the PS4's by running both on the same inputs (`_research/gcn_tools/dt.cpp`, `ecfg.py`, `erun.sh`). 156 programs are listed in `shaders/include/engine/map.txt`. The point shadow programs differ on purpose: ours reads the shadow map's first level explicitly.
- Not covered on purpose: VR and stereo, HDR10 output, debug views and the editor's own programs.
- `shaders/include/pipelines.txt` lists pipelines seen in play, built while the game starts. To refresh it, merge the `draw` and `dispatch` lines of `user\cache\native_pipelines.txt` into it, sorted and unique.

## What shadPS4 still does (phase 8)

- Loads the game's modules and gives them the PS4's system libraries: kernel, threads, files, pad, audio, save data, trophies, movies.
- Answers the network libraries with "offline".
- Video out, the window, the swapchain and the presenter.
- The few graphics driver calls the game makes outside the backend.
- The Emulated renderer itself, which stays in the build as the way back for a release or two.
