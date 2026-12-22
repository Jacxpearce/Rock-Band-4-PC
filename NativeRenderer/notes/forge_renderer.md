# Forge's renderer and its shaders (investigation, 2026-12-21)

PLAN.md said there was no API boundary above the raw GPU packets. There is one: Rock Band 4's engine (Harmonix's Forge) has its own renderer layer, and the player's game files carry the HLSL source of every material shader. This note gathers what was found and what it means for the native renderer. It holds names, counts and formats only, no game code or data.

## The renderer layer: Rnd

The executable names Forge's renderer classes. There are 168 `Rnd*` names: resources (`RndMeshResource`, `RndTexture2DResource`, `RndShaderGraphResource`, `RndSceneResource`), components (`RndMaterialCom`, `RndMeshCom`, `RndLightCom`, `RndCameraCom`, `RndPostProcStageCom`, `RndParticleEmitterCom`), and one class per built-in shader, each tied to its HLSL source name:

| Class | Source |
|---|---|
| `RndTonemapShader`, `RndCShaderTonemap` | `TonemapPS.hlsl`, `TonemapCS.hlsl` |
| `RndLight{Directional,Point,Spot}DeferredShader`, `RndLightProbeDeferred(Accum)Shader` | `Light*Deferred.hlsl` |
| `RndShaderLight{Directional,Point,Spot}ShadowGen` | `Light*ShadowGen.hlsl` |
| `RndShaderFogDeferred`, `RndCShaderVScat*` | `FogDeferred.hlsl`, `VScat*.hlsl` (volumetric scattering) |
| `RndCShaderTiledLights{Cull,Application,Interpolation,StereoToMono}` | tiled lighting (compute) |
| `RndCShaderCMAA*`, `RndShaderFXAA` | anti-aliasing |
| `RndShaderBloom`, `RndShaderBlur`, `RndShaderDownsample`, `RndCShaderDOFDiscBlur`, `RndShaderDOFSprite` | post-processing |
| `RndCShaderSSAOGen`, `RndCShaderLinearizeDepth`, `RndCShaderCalcDepthRange` | ambient occlusion, depth |
| `RndShaderStencilSceneMask`, `RndShaderRefineSceneMask` | the scene mask (the 60x34 tile passes in frame_map.md) |
| `RndShaderBinkConvert`, `RndShaderOutputConversion` | video, output color space |

The renderer is deferred, with tiled forward lighting for transparents. The executable has G-buffer debug views (base color, pixel and vertex normals, smoothness, metallicity), so the G-buffer layout of frame_map.md's pass 003 can be confirmed from them.

Materials are shader graphs (`RndShaderGraph`, about 100 `RndShaderNode*` node types). The executable still contains the graph-to-HLSL code generator's text fragments.

Sony's Gnmx (`gfxcontext.cpp`) is linked into the executable but almost all inlined: only two functions refer to its source file. It is not a usable hook layer. Forge's Rnd layer is.

## Shaders in the player's files

From the archive's file list (`main_ps4.hdr`):

- **484 materials**, each as `*.sgraph_ps4ps4` (binary: the graph and its compiled PS4 shaders) plus **`*.sgraph_ps4ps4.hlsl`, the generated HLSL source** as plain text ("Shader code generated automatically"), 24 MB in all.
- **54 built-in shaders** (`ps4/system/data/shaders/*.hlsl_ps4ps4`, the table above). These are compiled binaries only: no source.

### What the material sources need

A scan of all 484 sources (`_research/renderer/sgscan.py`, run on the player's archives):

- Every source has the same three structs (`VsInput`/`VsOutput`, `PsInput`, `PsOutput`) and entry points for vertex, geometry and pixel programs (`HX_PROGRAM_TYPE_*`).
- Each is compiled once per shading mode: about 20 `HX_SHADING_MODE_*` (depth only, deferred lit, deferred lit and Z fill, deferred emissive, deferred decal, forward lit opaque, standard with fog, scene mask, wireframe...).
- Resources are declared through macros (`HX_TEXTURE_DEF`, `HX_SAMPLER_DEF`, `HX_BUFFER_DEF`) with explicit `register(...)` slots and `packoffset(...)` constant layouts, so the binding layout and constant layout are spelled out in the source.
- The sources also carry an `HX_METAL` path: Forge's code generator targets several APIs, so the HLSL is written to compile for PC-style APIs as well as the PS4.
- They include **20 headers that are not shipped**: `Common`, `CameraUtl`, `BillboardUtl`, `VsInput` (all 484), `PlaneUtl`, `NormalMapUtl`, `AtmosphereUtl`, `MaterialParams`, `Debug` (465), `ShaderGraphUtl` (291), `DeferredUtl` (157), `TiledFwdLightingUtl` (155), `LightingModelStandard` (152), and `ColorUtl`, `AngleUtl`, `OcclusionQueryUtl`, `Utl`, `TextureUtl`, `LightingModelSkin`, `LightingModelHair` (under 12 each).
- From those headers they call about 100 functions and macros. Most are small: `MakeFloat2/3/4`, `OneMinus`, `Rotate`, `RotateUV`, `RemapRange`, `HsvToRgb`, sampling wrappers (`SampleTexture2DBias`, `SampleTextureArray1D`, `SampleNormalMapBias`...). The substantial ones:
  - vertex input and transforms: `ExtractVsInputLocal`, `ApplyVsInputWorldXfm`, `CalcVsInputBillboarding`, `GetViewProjection`, `GetCameraPos`, `GetCameraXfmInverse`, `EvaluateClipPlanes`
  - the G-buffer: `DeferredWriteToGBuffer`, `DeferredWriteGBufferNormal`, `EncodeNormalMap`, `AdjustSmoothness`, `ApplyFacing`
  - lighting and atmosphere: `CalcTiledFwdLightingOpaque/Transparent`, `CalcFogFwdShaded`, `ApplyVolumetricScatteringFwdShaded`, `CalcApproxFresnel`
  - output: `TransformBT709ToTargetColorspace`, `GetDefaultMaterialParams`

## What this changes

The plan's pass-by-pass replacement still holds for the **54 built-in shaders**. They now have names, so each pass in frame_map.md can be labelled from its class instead of guessed.

For the **materials**, there is a better route than writing a native shader per material: compile the game's own generated HLSL on the player's PC.

1. At first-time setup, take each material's `.hlsl` from the player's archives (as the launcher already builds everything else from the player's copy).
2. Compile it with glslang (already part of the runtime) to SPIR-V, once per shading mode it uses, against **our own** versions of the 20 headers. The headers are ours: written from what the sources call and from what the compiled PS4 shaders do (checked by frame dump diffs). They ship; the game's sources never do.
3. At run time, when the GPU path meets a shader that belongs to a material, use our SPIR-V instead of translating its GCN code. Anything unknown (mods, add-ons with their own graphs) keeps the translation path.

So the GCN translation for materials goes away without hand-writing 484 shaders, and DLC materials compile the same way, from their own `.hlsl` files.

## Open questions, in order

1. **Which compiled shader is which material and mode.** The `.sgraph_ps4ps4` binary holds the compiled PS4 shaders. Find them inside it, so the runtime can map the shader hash it sees to (material, shading mode).
2. **Bindings.** Match the PS4 shader's resource slots (what the game writes into user data and descriptor tables) to the `register(...)` slots of the source. The compiled shader's resource table should give this.
3. **Vertex input.** The PS4 fetches vertices through a fetch shader. Our `VsInput.hlsl` has to read the same buffers in the same formats.
4. **Geometry stage.** Every source has a geometry program (`RestartStrip`, `HX_NUM_RT_SLICES`): check whether RB4 uses it, likely only for layered render targets.
5. **The headers' exact behaviour.** Write them first as declarations so all 484 sources compile, then fill them in, checking each against frame dumps.

## Steps

- **M1. Compile check: done (2026-12-21).** `NativeRenderer/shaders`: our 20 headers in `include/`, and the tools to take the sources out of the player's archives and compile them with glslang. All 484 materials compile in every shading mode they support (6,694 vertex and pixel programs; the debug-only modes are left out). One change is made to a source before compiling: its local `TiledLightingBuffers` (a struct of buffers, which SPIR-V cannot hold) is dropped, and the lighting reads the material's own buffer globals. The headers' layouts and lighting are still provisional (`shortcut:` in the code) until M2 and M3.
- **M2. Map shaders to materials: done (2026-12-21).** See below.
- **M3. Native pixel shaders in the game: done (2026-12-21).** The highway's materials draw with their own pixel shaders, the vertex shaders staying translated. See below.
- **M4. Compile on the player's PC: done (2026-12-21).** RB4.exe reads the materials from the game's archives and compiles their pixel shaders itself. See below.

## M2: the game's compiled shaders, mapped (2026-12-21)

`shaders/tools/inspect_materials.py` reads every compiled material (`*.sgraph_ps4ps4`) and writes a JSON map of its PS4 programs. On the player's archives: 484 materials, 30,676 permutations, 4,330 distinct programs.

**The container.** Each permutation is a full PS4 shader file ("Shdr" header, GCN code, "OrbShdr" footer, reflection), after a small record:

- a key, `(mode << 4) | (render target slices << 1) | variant`, shared by a permutation's vertex and pixel programs;
- a skinning flag (vertex programs come static and skinned, each listed twice);
- the stage (0 vertex, 1 pixel, 3 geometry);
- the program's hash: the `shader_hash` of its footer, which is the runtime's `pgm_hash`.

Forge's shading mode numbers, worked out from each material's source order with no conflict across all 484: 0 Standard, 1 StandardFog, 2 StandardVScat, 3 DepthOnly, 4 SolidColor, 5 DeferredNormalsAndZFill, 6 DeferredUnlit, 7 DeferredUnlitAndZFill, 8 DeferredLit, 9 DeferredLitAndZFill, 10 DeferredLitEmissive, 11 DeferredLitEmissiveAndZFill, 12 DeferredDecalTransparent, 13 FwdLitOpaque, 14 SceneMask, 15 ImpostorMaps, 16 FastCheap, 17 Wireframe, 18 DebugMisc. A material without alpha cut has no depth-only pixel program.

The variant bit only changes pixel programs that call `TransformBT709ToTargetColorspace` (the output colour space). Six render target slices (the geometry program path) are for cube maps and shadow cascades.

**What the game used.** The runtime's shader cache on the player's PC holds 284 program hashes. 283 of them are in these files: 232 material programs, the rest built-in shaders. All are variant 0 with one render target slice, so only those permutations are needed.

**Where resources come from.** The PS4 header's input usage slots give each resource's API slot and its user SGPRs. For example, a vertex program has the fetch shader at s0–1, the vertex buffer table at s2–3, Camera (b2) at s4–7 and ClipPlanes (b3) at s8–11. A pixel program has t0 at s0–7 and s0 at s8–11. These add up to the user SGPR count in the program's RSRC2 register. The vertex inputs give each attribute's semantic and VGPR.

**The reflection** gives every constant buffer's slot, size and members (offset, size, array count), every texture, buffer and sampler with its API slot, and the inputs and outputs:

| Slot | Buffer | Bytes | Members |
|---|---|---|---|
| b0 | Scene | 360 | gTime, gSmoothnessDecay, gSGraphTransInfos[4] (3x4), gSceneGlobalFloats[1], gSceneGlobalColors[4], gTiledLightingParams, gFogParams, gVolumetricParams0/1 |
| b1 | RenderTarget | 8 | gTargetDimensions |
| b2 | Camera | 1056 | gCameraNearFarParams, gCameraMiscParams, gCameraViewExtents[4], gCameraRTSlicedData[60] |
| b3 | ClipPlanes | 64 | gClipPlanes[4] |
| b4 | Skeleton | 12288 | gSkeletonBoneXfms[256] (3x4) |
| b5 | MiscDrawState | 32 | gEnvironIndex, gSolidColor |
| b6 | OcclusionQuery | 8 | gOcclusionQueryCoverageParams |
| b7 | Debug | 52 | gDebugModes, gDebugColor, gBatchInfo, gPreviewNodeIndex |
| b8 | Material | per material | from its source |

- **Camera slices.** Each holds 10 float4 rows. The GCN code of the vertex programs reads them in this order: view-projection (4), the camera's transform (3), its inverse (3). Matrices are stored by rows with the translation in `.w`, so the transforms are column-vector style.
- **Vertex attributes.** 0 position, 1 normal, 2 tangent, 3 bitangent, 4 color, 5 uv01, 6 bone weights, 7 bone indices. Per instance: 8–10 the world transform, 11–13 its inverse transpose, 14 billboard type, 15–16 extra data. Every object's transform comes as instance data, not a constant.
- **Light records.** Point 208 bytes, spot 352, directional 112, probe 96, id range 32, each with all its fields.

**Checks.**
- Every texture, buffer and sampler's PS4 API slot equals the `register()` slot in the material's source: 44,286 of 44,286. So the runtime can bind our SPIR-V from the game's own descriptors by slot.
- The headers now use the real slots and layouts. glslang's reflection of our SPIR-V gives the same offsets (Camera 1056 bytes with the slices at 96, bone stride 48).
- All 484 materials compile in every mode, static and skinned: 10,041 programs.

**Left for M3** (marked `shortcut:` in the headers):
- billboarding;
- which of `gCameraViewExtents[4]` holds the extents;
- the lighting, fog, scattering and G-buffer packing math;
- a check of the matrix convention against a frame dump.

## M3: the highway drawn with its own pixel shaders (2026-12-21, done)

**Result (seventh test, 0.8.9):** the gems look as the translated ones do (checked side by side on the same song, the folder removed for the second run). Then all 38 track pixel programs the game draws (`ps4/track/`: gems, tails, smashers, frets, rails, surface, gutter, multiplier, energy meter, vocals bars) were built: 18 were drawn in a guitar song, all native but one, and the highway looked right. The one kept was the rails' SCENE_MASK program, which declares a parameter its PS4 program leaves unused; patch 0131 accepts that. Eighth test (0.9.0): 19 native, `whammy_tail` too (`GetTexture2DDimensions`, below); the rails' SCENE_MASK program is still kept, now because ours reads a texture (t2) its PS4 program does not, so one of our SCENE_MASK header functions does more than the game's.

Testing with the keyboard: `rb4_player2_instrument = "guitar"` and `rb4_bot_part = "guitar"` in `rb4_options.toml` let the keyboard player join on guitar and the bot play it.

The first test material is the highway's gems, `track/guitar/gem_unlit`: unlit (none of the lighting shortcuts matter), seen on every guitar song, and its pixel program `0xf96ad059` belongs to no other material.

**Vertex programs stay translated** (seventh build). The sixth test drew the gems in their lane colours, but hollow: only ragged strips of each gem showed. Their depth pass uses another vertex program (`0x36a5e24d`, shared with the drum gems, the kick, the whammy tail and the guitar roll), still translated, and our vertex program's positions differ from it by rounding, so the colour pass's depth test failed on most pixels. A native pixel program now reads the translated vertex program's parameters, at their PS4 indices: `TEXCOORDn` is parameter n (`RB4_LOCATION` in `Common.hlsl`), and the screen position is passed as the PS4 programs pass it (times w, with w, divided in the pixel program). The native vertex work (inputs, billboarding) stays for a later milestone that swaps a material's depth pass too.

**Building it** (`shaders/tools/build_native_map.py`). For the chosen materials, the tool takes the pixel programs the game was seen to draw (in its shader cache), compiles each from the material's generated HLSL, and writes `map.txt` with each program's PS4 resource slots.
- Each is built twice: `<hash>.ps.spv`, and `<hash>.ps.clip.spv` (`RB4_PS_CLIP_INPUT`). On NVIDIA the emulator moves a draw's clip distances to the pixel program (`inject_clip_distance_attributes.cpp`): they arrive at location 0, the parameters one later, and a pixel behind any plane is discarded. The gems' draw has clip distances. The runtime picks the variant the draw needs.
- No texture or sampler may sit in a local variable. glslang puts one there when a function takes it as an argument, Vulkan does not allow it, and the NVIDIA driver refused the gems' pipeline for it (second test: `ErrorUnknown`, the gems vanished). The headers' sampling helpers are macros now. `GetTexture2DDimensions(t)` is `Rb4TextureDimensions_t()`, one function a texture that `compile_materials.py`'s `prepare()` writes before each program. The tool leaves out (and names) a program that still has one, such as the tiled lighting's struct of textures, until there is a legalization pass.
- The entry point is `main` (`-e main --source-entrypoint pshader`): the pipeline names its stages' entry `main`, and with the source's names the driver refused the pipeline (third test). Both programs, patched as the runtime patches them, pass `spirv-val --target-env vulkan1.1`.
- 1D textures are declared as 2D (`HxTextureArray1D` is `Texture2DArray`, sampled at `(u, 0, slice)`). The emulator makes every 1D image a 2D one of height 1 and binds a 2D view, so a 1D declaration read nothing (fourth test: the gems were black and see-through, as their colours and their blend with the scene come from the waveform tables). It turns cubes into 2D arrays too; no material samples one yet.
- Header functions checked against the gems' disassembled PS4 programs (fifth test: the gems drew, flat and without their lane colours):
  - `CalcVsInputBillboarding` turns billboards to the camera (types 1 to 3), as the vertex program does. It was empty, so the gems lay flat on the highway.
  - `CalcSphereMapUV` is a latitude-longitude map (angle around z over 2 pi, angle from +z over pi), not a sphere map.
  - `DecodeNormalMap` flips green (y down).
  - `RotateUV` turns clockwise.
  - Checked and matching: `Narrow`, `UVGradientRadialCheap`, the HSV pair, `CalcApproxFresnel`, `ProjToScreenUV`, the material constants' offsets, every texture's and sampler's slot.
  - The missing lane colour is not explained yet. It comes from `instanceExtra0` times `lerp(1, frac(gTime.z), gExposed_Float13)` and the second texture's blue and alpha. A debug pixel program draws them in bands across each gem (`_research/renderer/native_materials_debug`): instanceExtra0; that lerp, blue, alpha; the waveform fade, the alpha, the star flag; then the normal output.
- The sixth test's debug bands (`_research/renderer/native_materials_debug`, sixth build) showed `instanceExtra0` in the lane colour and the alpha at 0 mid-highway, as the source computes it.

**Running it** (`src/rb4/native_materials.cpp`, patches 0128 to 0130). With `user\native_materials\` next to RB4.exe, a translated program whose hash is in `map.txt` is drawn with ours. Ours is bound as the translated program is:
- **Resources.** Each HLSL register is found where the PS4 header says it comes from: its own user SGPR, or its entry in a table whose pointer is in one (`resource_table`: 8 dwords an entry, `sampler_table` and `const_buffer_table`: 4). The shader recompiler's flattening pass now records where each flattened dword came from (`Info::flat_sources`). The register then takes the binding of the translated program's buffer, image or sampler read from that dword.
- **Constant buffers** become storage buffers, which the pipeline binds.
- **Parameters.** Each parameter the PS4 pixel program reads (`fs.inputs[i].param_index`) must be one of our inputs, else the program is kept. Ours may declare more: ones the source leaves unused, which the PS4 compiler dropped.
- **Vertex inputs** (a native vertex program, which the tool no longer builds). Each input (location = Forge's semantic) takes the location of the fetch shader attribute that fills the same VGPR, and its number class (float, signed, unsigned) must match. One is kept when its draw has clip distances.
- **Render targets** get the translation's export swizzle (component `swizzle.Map(i)` written to component `i`): a shuffle before each store. The gems' target is swizzled (first test).
- **Swapping.** Each native program is compiled beside its translation. A pipeline uses a native pixel program alone, and a native vertex program only with a native pixel program (`PipelineCache::UseNativeModules`, logged once a pair: `vs ... (translated) with fs ... (native) drawn`).
- **Not swapped.** A program keeps its translation, logged once in `rb4recomp.log` (`native materials: ...`), when a resource, input or parameter has no match, when its clip distances are emulated and there is no `.clip.spv`, when it uses clip_disable or dual source blending, or when a render target is converted on export or isn't float.
- **Pipeline cache.** Its preload skips these programs, so they are built at run time.
- **Buffer alignment.** The native programs read their constants from the start of the binding. A buffer bound past the device's alignment is logged (`... bytes past its binding's alignment`); on a 16-byte alignment that should not happen.

Removing the folder turns it off. These builds were made by hand from the player's own archives; since M4, RB4.exe makes them itself, and the folder is only a developer's override.

**What to look for** in a guitar song:
- Gems look the same: M3 works.
- Gems missing, black or misplaced: check `rb4recomp.log` for `native materials`. "native" lines with wrong gems point at the headers (the camera matrices, `shortcut:` items). "kept" lines name what did not fit.
- Gems hollow or flickering: a depth mismatch, which a translated vertex program should not have.

## M4: compiled on the player's PC (2026-12-21, done)

**Result (0.9.1):** with no `user\native_materials\`, RB4.exe indexed the 511 track programs from the archives at start and compiled them as they were drawn. Guitar: the same 19 programs native as with the hand-made folder, and the same picture. Pro drums: 22 native, with the cymbals, kick gems, kick bar glow, kick particles and kick smasher, all looking right. Next: the rails' SCENE_MASK program (our header reads t2), then more materials than the highway's, which need the lighting headers checked (M2's shortcuts) before `all` is worth trying.

RB4.exe does what the Python tools did, without them (patch 0132, `src/rb4/native_materials_source.cpp`):
- **The archives.** `assets\main_ps4.hdr` (decrypted as `extract_materials.py` does) gives each file's place in the `.ark` files. The compiled materials (`.sgraph_ps4ps4`) and their sources (`.sgraph_ps4ps4.hlsl`) are read from there, nothing is written out.
- **The index.** For the chosen materials, each compiled pixel program's record (variant 0, one slice) gives its hash, shading mode (the source's mode order) and PS4 resource slots, as `inspect_materials.py` does. Checked against `materials.json`: the same 511 track programs (2,318 for all materials), read in under half a second (2 s for all).
- **The compile.** When the game first draws with one of them, its source is prepared (`prepare()`'s two changes) and compiled in-process by glslang (now linked into RB4.exe, HLSL on) against our headers, which ship in `native_shaders\include` beside RB4.exe (`build_all.ps1` copies them). Only the variant the draw needs (`.clip` or not) is compiled, in about 40 ms. The SPIR-V is byte for byte the standalone tool's (checked on `gem_unlit` and `whammy_tail`). One that does not compile, or keeps a texture in a local variable, keeps its translation (logged).
- **The choice.** `rb4_native_materials` in the launcher's options: `track` (the default, the tested highway set), `all` or `off`. RB4.exe started without the launcher uses none. A developer's `user\native_materials\` (from `build_native_map.py`) still wins when it is there.

The pipeline cache's preload skips these programs, so each is compiled once a run, when first drawn.

## What the PS4 compiler folds (2026-12-21, patch 0133)

A native program may only read the resources its PS4 program binds (the game binds nothing else). glslang, used without SPIRV-Tools, keeps code the PS4 compiler dropped, so 187 of the 2183 compiling pixel programs read something extra: the rails' SCENE_MASK program sampled t2 for a value its mode drops, the ui materials read `gTime` for a pan of speed 0 (`float2(0, 0) * gTime.x`), the highway surface sampled two textures its graph multiplies by 0 (`_Float = 0`, `MakeFloat4(_Float)`). Before a program is used, Build now runs two passes on its SPIR-V (native_materials_source.cpp):

- `FoldZeros`: x * 0 is 0, x + 0, x - 0 and lerp(x, y, 0) are x (fast math, as the PS4 compiler does), through local variables written once with a constant and through functions that return 0 for 0 and do nothing else (`MakeFloat4`). A folded result becomes an `OpCopyObject` of what it equals.
- `EliminateDeadCode`: removes pure instructions nothing live uses, stores to local variables nothing reads, calls to functions without effects whose result is unused, and arguments a callee never reads.

Also: matrix swizzles of more than one element (`_TransInfo._12_22_32`) are split before compiling, as glslang compiles them to a constant 1 (the energy meter, multiplier and kick smasher had invalid SPIR-V). A program passing a buffer to a function is refused (it needs variable pointers; 20 programs, none on the highway).

**Offline check (all 2318 PS programs):** 2163 compile, every one valid for spirv-val (35 were not). 2147 read only what their PS4 program binds (1976 before). The 16 left: ui_blur_scenemask (b2), some DEFERRED_LIT(_EMISSIVE/UNLIT) programs (b8), moto_bloodstone_emis (t1/s1). None is a track program. 135 programs (29 track, the lit multiplier and endcap particles among them) still fail on their local `BRDFTextures`, which keeps them translated until the lighting headers are checked.

**Result (0.9.2, pro drums):** all 21 track programs drawn were native, none kept: the rails' SCENE_MASK program is native now, and the multiplier and kick smasher (the matrix swizzle) too. The highway looked right. The guitar highway surface (`guitar_track_surface_unlit`) passes offline but was not drawn in this test.

## Everything native but lighting: `all` (2026-12-21, 0.9.3 and 0.9.4)

The launcher has the option now (Settings > Developer Settings > Native shaders: Highway, Everything, Off), so it keeps `rb4_native_materials`.

First `all` test (0.9.3): the deferred materials (crowd, venue, instruments) went native and the title screen's crowd and stage came out lighter and purple. The G-buffer packing in `DeferredUtl.hlsl` was a guess. Read from the PS4 programs (default, default_pbr, monkey_head, hair_config; the GCN decoder now prints CLAMP and output modifiers, which it missed before):

- A normal is stored as x and z (`* 0.5 + 0.5`) with the sign of y in the 2-bit alpha. The pixel normals' blue is the smoothness, the vertex normals' blue is 0, in every deferred mode (emissive too).
- The colour target is the colour and the metallicity. The default smoothness is 0.25, not 0.5.
- `AdjustSmoothness` is `max(saturate(s), 1e-4) * exp(-decay * 0.25 * (length(ddx) + length(ddy)))`.
- `ApplyNormalMapStrength` scales all three components, then normalizes. `DecodeNormalMap`'s saturate before the square root is right (the CLAMP bit).

With those fixed, the title screen matches the translated one (mean difference 6.4 before, 2.4 after, most of it the crowd moving), and the song select screen too. Then (patch 0134): `DeferredWriteToGBuffer` is a macro and the dead-code pass tracks a local struct's members, so a field the G-buffer leaves out (`alphaThreshold`) no longer reads its constant; `CalcOcclusionQueryCoverage` is a macro (the flares passed a buffer to a function). Offline, all 2183 compiling pixel programs now read only what their PS4 program binds.

**Result (0.9.4, guitar, `all`):** 88 programs native, the flares and default_alpha_pbr among them; the only ones kept are those with the local `BRDFTextures` (forward lighting: skin, hair, default_alpha, default_emis, dust motes). Venue, crowd and highway looked right. Next: the forward lighting headers (`TiledFwdLightingUtl.hlsl`, the lighting models), then drop the `BRDFTextures` local the way the light lists' is dropped.

## Forward lighting, fog and scattering (2026-12-21, patches 0135 and 0136, 0.9.5)

Read from the PS4 programs with the tools in `_research/gcn_tools` (an SSA listing with resource and member names): default_alpha's Standard program (transparent, smoothness and metallicity from constants), gem's FwdLitOpaque program (opaque), emissive's Standard program, unlit's StandardFog and StandardVScat programs. Written in `TiledFwdLightingImpl.hlsl` and `TiledFwdLightingBody.hlsl` (included before the pixel program's function, after the material's lighting globals) and `AtmosphereUtl.hlsl`:

- The tile: 32x32 pixels, 8 depth slices over the camera's range (`gCameraNearFarParams`); light and probe ids are 16 bits each in `gLightIds`, in the order probes, point, spot, multiplying point, multiplying spot (`numLights` x, z, y, w). Directional lights are all of them, not by tile. A light counts where `environBits` has the bit of `gEnvironIndex`.
- Probes: diffuse and specular cube arrays (world space, y and z swapped), each lerped between `indexA` and `indexB`, weighted by a function table row (distance in the probe's space) and normalized by `max(1, sum of weights)`. Specular LOD `5 - 5 * smoothness`, scaled by Schlick at `lerp(0.251 * N.V + 0.25, N.V, smoothness)` times `lerp(0.25, N.V, smoothness)`.
- Lights: GGX with alpha `(1 - 0.94 s)^2`, Schlick, Smith-Schlick visibility with `k = (2 - s)^2 / 8` on the wrapped N.L (`saturate(wrap.x * N.L + wrap.y)`), Lambert / pi; `illumType` 1 drops the specular, 2 the diffuse. Point and spot lights are spheres (`bulbRadius`): the representative point on the reflected ray, energy `(alpha / alpha')^2`. Falloffs are function table rows; spots add an angle row, a front test and a 2D cookie (`cookieIndex >> 11` picks the rendered set); points a cube cookie; every light a clip plane. Opaque only: a screen-space shadow mask per light (`gShadowMaps` at the pixel, layer `shadowMapIndex`) and ambient occlusion on the sum (at the pixel + half a texel). Then the emissive is added, the multiplying lights scale the sum (`1 + (color - 1) * attenuation * N.L`), and it is clamped at 0.
- Cube maps are 2D arrays in shadPS4 (6 faces a cube): the headers do the AMD cube math (`Rb4CubeArrayCoord`).
- Fog: `lerp(fog texture at the pixel, color, function table row by depth)`. Scattering: `t = volume.a * exp(-density * max(0, depth - start))`, `lerp(color * t + volume.rgb, color * t + blend.rgb * (1 - t), blend.w)`, the volume at (x, 1 - y, depth slice), when `gVolumetricParams0.x` is on.

Skin and hair lighting (skin_config, skin_config_makeup, hair_config's FwdLitOpaque and DebugMisc) is not written: those modes are refused (`UsesUnwrittenLighting`). Offline: 2312 of 2318 pixel programs compile, all valid; 26 read a resource their PS4 program dropped (a probe term a constant metallicity of 1 kills, which `FoldZeros` cannot see through the struct copy), so they stay translated.

**Result (0.9.5, guitar, `all`; 0.9.6 with patch 0136, pro drums, `track`: 22 native, none kept):** 89 programs native, default_alpha's Standard and StandardVScat and the main menu's dust motes (forward lit) among them; only skin and hair kept. Nothing looked wrong, but no side-by-side comparison was made for the lit ones. Next: a side-by-side of a lit scene, then skin and hair.

## Every program checked against the PS4's, skin and hair (2026-12-22, patch 0137, 0.9.7)

`_research/gcn_tools/dt.cpp` runs each PS4 pixel program in a GCN interpreter (a quad of 4 lanes) and ours in a SPIR-V interpreter, on the same made-up inputs, constants, lights and textures, and compares what they export (tolerance 0.006). `run.sh [trials]` recompiles everything and prints the materials that differ; its paths are those of the container it was written in. It replaced comparing screenshots, as the game picks the venue and the band at random.

What it found, all in our headers and all fixed: a decal was projected at twice its size with v upside down, and its camera-space position ignored 3 of the 4 view corners; the movie material sampled the PC's RGB texture instead of the PS4's Y and CbCr pair (`HX_PC` is no longer defined); `smoothstep` with equal edges; `EncodeNormalMap`, `Checkerboard`, `UVGradientAngle`, `UVGradientPolygon`, `UVGradientSquare`, the pincushion and barrel distortions, `CalcApproxFresnel`, `ColorDodge`, `RgbToHsv` and the luminance weights (0.3, 0.59, 0.11).

- min, max and clamp take the PS4's NaN rule (the other operand; a saturated 0/0 is 0): `FMin`, `FMax` and `FClamp` become `NMin`, `NMax` and `NClamp` (`UseNumberMinMax`).
- A sample of a texture the PS4 program does not have counts as 0 in `FoldZeros` (the diffuse probes under a constant metallicity of 1: gem_cymbal, planet_water...).
- `DEBUG_MISC` and `WIREFRAME`, the developer views, are refused: never drawn in play and not checked.

**Skin** (`Rb4SkinLight`): the standard specular (reflectance 0.028) on the sharp normal, plus a diffuse from `gSkinDiffusionTex`: for each channel, u is `0.5 * sign(x) * |x|^0.4 + 0.5` of the wrapped N.L of that channel's own normal (red's the most blurred mip, green and blue between it and the sharp one), v is `sqrt(saturate((curvature - 0.001) / 0.079))`, times `saturate(1 + x)` of red.

**Hair** (`Rb4HairLight`): Marschner's model, a strand of index 1.55 along `cross(normalize(cross(n, bitangent)), n)`. The surface reflection is computed (Fresnel, the refracted angles by the cubic fit); the inner paths' amounts and angles come from `gHairReflectanceTex0` and `gHairReflectanceTex1` at (theta difference, phi). Three lobes at +12, -12 and -18 degrees with the smoothness as is, + 0.15 and - 0.15. How the cuticle tilt, opacity and diffuse multiplier scale the constants is inferred: hair_config is the one hair material.

**Offline:** 1880 of 2318 programs compile (the other 438 are developer views), all valid for spirv-val, all reading only what their PS4 program binds. 1868 give the PS4's result in every one of 60 trials. The 12 left are 4 materials, in few trials each: outfit_beatlevels (a power of a negative number: the PS4 takes |x| for a constant whole exponent), and season_progress_bar, ui_panel_unlit and bodysuit_lightsuit (a division by 0, or an edge exactly on a step). With 250 trials about ten more show one or two such cases.

**Result (0.9.7, `all`, bass and pro drums):** 90 programs native, none kept, skin and hair close-ups and Overdrive looking right. The default is still `track`.

## Vertex programs, preloading (2026-12-22, patches 0139 to 0141, 0.8.7)

The build numbers went back: 0.8.6 is 0.9.9's code, 0.8.7 follows it.

**Preloading (0139).** Native programs are built with the pipelines the emulator preloads at the start, and their SPIR-V is kept in `user\cache\native_materials`. Before, native mode skipped the preload and mixed two numberings of the shader permutations in the cache ("stale", "conflicts with index"). The pipeline cache has a new version, so the first start after the update compiles everything once more.

**Vertex programs (0140).** Every material's vertex program is native too, static and skinned. `dt.cpp` runs them as it does the pixel programs (a lane is a vertex; `vcfg.py`, `vrun.sh`): all 208 that are not a developer view's give the PS4's position, clip distances and parameters (tolerance 0.0005, billboards and vertex textures included). Nothing in our headers had to change.

- Positions: a depth pass and the colour pass after it are two programs. Their arithmetic is `NoContraction` and the position `Invariant`, so both get the same bits, as long as both are native. This is why vertex programs were left translated in M3.
- Clip distances: `RB4_VS_CLIP_OUTPUT` puts them in the clip distances, at the emulator's location 0 (NVIDIA), or nowhere, as the draw takes them.
- Inputs: the V#'s component order is applied after the read, as the translation does. Nothing is read from the game's memory: a preloaded pipeline is built before the game runs.
- 0141: a program a developer view shares is taken from the mode that draws it (sprite_crowd's 0x2f1d3b93 was refused in 0.8.7's test).

**Result (0.8.7, `all`, pro drums):** 133 programs native (vertex and pixel), one kept (fixed by 0141); venue, crowd, band, hair and highway looked right. First start: 1.5 s getting all 133, spread over the menus and the song. Second start: 252 pipelines preloaded, none stale, no conflicts, 43 ms getting the programs, 2 compiles at run time instead of 571.

Not native yet: programs with several render target slices (geometry programs). The engine's own shaders are the next section.

## The engine's own shaders (2026-12-22, patch 0142, 0.9.0 and 0.9.1)

The game's `system/data/shaders` programs (not made from materials) have versions of ours in `shaders/include/engine`: movies, bloom, blur, downsampling, tonemapping, output conversion, scene masks, occlusion queries, spot shadows, buffer clears and copies, linear depth, tile depth ranges, ambient occlusion, depth of field and the tiled deferred lighting. `map.txt` says which PS4 program each file and set of defines stands for: 28 programs, compute included. They follow `rb4_native_materials = "all"`.

- Where a program's resources come from is read from its own header in the player's files: slots at sb+0x4c for pixel programs, sb+0x38 for vertex programs, before the code for compute programs. 0.8.9 read the pixel ones in the wrong place and drew a black screen; checked since against 4,298 programs.
- UAVs are bound as `register(u100 + n)` so they cannot collide with the textures. Storage images are declared `RWTexture2D<float4>`; the runtime gives them the format unknown. 1D textures are 2D arrays, as the emulator's views are.
- `dt.cpp` runs compute groups too (shared memory, barriers, writes compared); `ecfg.py`, `erun.sh [trials] [hash]`. All 28 give the PS4's result in 60 trials, the integer lists of `tiledlightscull` bit for bit.

**Tiled lighting.** `tiledlightscull`: a group does 4x2 tiles; 8 threads share out the lights against the tile's frustum (4 sides, then an axis from each edge to a sphere's center; cones also against the axes square to their slant), sort the list, then each takes one depth slice. `tiledlightsapplication`: 32x32 pixels sorted by slice; a flat 2x2 (same environment, inverse depth within 0.0005, normals within 0.8) is lit once and left for `tiledlightsinterpolation`. The light model is the forward materials' one, except that the specular probes are sampled along the normal and not the reflection: the PS4's program does so.

**Result (`all`, pro drums, menus and a song):** 163 programs native, none kept; two venues, band, crowd, shadows and highway looked right. The shader cache of 20 hours of play holds 163 vertex, pixel and compute programs of the game's: 135 from materials and 28 of the engine's, all covered.

**Guitar and vocals (0.9.1, `all`, one song each, partly played):** guitar 169 programs native, harmony vocals 196, none kept in either; sustains, Overdrive notes, the solo highway, lyrics and the three parts' notes looked right. A whole guitar song on Expert, results screen included: 205 native, none kept; Overdrive, solo and tremolo lanes looked right, and the title and part screens match the translated picture by eye. At 2560x1080 with the frame rate limit at 240, in the song: 234 to 240 frames a second native, 239 to 240 translated. Not seen: a sung pitch arrow (no singer), an AMD card.

Without a version of ours, and in no cache seen so far: volumetric scattering (`vscat*`), deferred fog, sprite depth of field, FXAA and CMAA, `compresstexture`, light probe filtering, the per-light deferred programs and the engine's debug displays. The emulator translates these if they are ever drawn.
