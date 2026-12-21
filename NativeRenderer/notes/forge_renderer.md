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

## M3: one material in the game (2026-12-21, first build, not yet tested)

The pieces are in place to draw one material with its own shaders. The test material is the highway's gems, `track/guitar/gem_unlit`: unlit (none of the lighting shortcuts matter), seen on every guitar song, and its vertex program `0x6de98ded` and pixel program `0xf96ad059` belong to no other material.

**Building it** (`shaders/tools/build_native_map.py`). For the chosen materials, the tool takes the programs the game was seen to draw (in its shader cache), compiles each from the material's generated HLSL, and writes `map.txt` with each program's PS4 resource slots and vertex inputs.
- Each program is compiled with its own vertex inputs (`RB4_VS_INPUTS`, a mask of Forge's semantics in `include/VsInput.hlsl`). A pipeline must give every input its shader declares, and the PS4 program fetches only what its source uses.
- Clip distances become a plain varying (`RB4_NO_CLIP_DISTANCE`). They clip whether or not a draw enables them, so the runtime keeps the translation of a draw that does.
- A vertex program and its pixel programs are only built together, since the two share their own interface. Each pair's interface is checked by varying name.
- A vertex program drawn alone (depth only) is left out unless `--depth` is given. One is often shared by many materials, whose later passes would then meet another program's depth.

**Running it** (`src/rb4/native_materials.cpp`, patch 0128). With `user\native_materials\` next to RB4.exe, a translated program whose hash is in `map.txt` is drawn with ours. Ours is bound as the translated program is:
- **Resources.** Each HLSL register is found where the PS4 header says it comes from: its own user SGPR, or its entry in a table whose pointer is in one (`resource_table`: 8 dwords an entry, `sampler_table` and `const_buffer_table`: 4). The shader recompiler's flattening pass now records where each flattened dword came from (`Info::flat_sources`). The register then takes the binding of the translated program's buffer, image or sampler read from that dword.
- **Constant buffers** become storage buffers, which the pipeline binds.
- **Vertex inputs.** Each input (location = Forge's semantic) takes the location of the fetch shader attribute that fills the same VGPR, and its number class (float, signed, unsigned) must match.
- **Not swapped.** A program keeps its translation, logged once in `rb4recomp.log` (`native materials: ...`), when a resource or input has no match, when the draw enables clip distances, uses clip_disable or dual source blending, or when a render target is converted or swizzled on export or isn't float.
- **Pipeline cache.** Its preload skips these programs, so they are built at run time.
- **Buffer alignment.** The native programs read their constants from the start of the binding. A buffer bound past the device's alignment is logged (`... bytes past its binding's alignment`); on a 16-byte alignment that should not happen.

Removing the folder turns it off. This first build is made by hand from the player's own archives. M4 moves the compile to first-time setup.

**What to look for** in a guitar song:
- Gems look the same: M3 works.
- Gems missing, black or misplaced: check `rb4recomp.log` for `native materials`. "native" lines with wrong gems point at the headers (the camera matrices, `shortcut:` items). "kept" lines name what did not fit.
- Gems flicker against the highway: their depth pass still uses the translated vertex program. Rebuild with `--depth`.
