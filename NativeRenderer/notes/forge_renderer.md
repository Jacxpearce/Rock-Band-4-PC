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
- **M2. Map shaders to materials.** Parse `.sgraph_ps4ps4` for its compiled shaders and resource tables (questions 1 and 2).
- **M3. One material.** Fill in the headers one material needs (the guitar pick, say) and swap its shaders at run time behind a switch in `rb4_options.toml`, with a dump diff against the translated path.
