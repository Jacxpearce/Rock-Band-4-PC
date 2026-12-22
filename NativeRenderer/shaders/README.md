# Native renderer shaders

RB4Recomp's own shader code for the native renderer. Nothing here comes from the game.

- `include/`: our versions of the 20 Forge shader headers that the game's generated material shaders include
  (`Common.hlsl`, `CameraUtl.hlsl`, `VsInput.hlsl`, `DeferredUtl.hlsl`, `TiledFwdLightingUtl.hlsl`...). They are
  written from what the material sources use. Anything marked `shortcut:` is provisional: its layout or behaviour
  is checked against the game's frame dumps before the runtime uses it (`../notes/forge_renderer.md`, M2 and M3).
- `include/engine/`: our versions of the engine's own programs (post-processing, shadows, tiled lighting, fog,
  antialiasing), and
  `map.txt`, which PS4 program each one stands for (`<hash> <vs|ps|cs> <source> [NAME=value]`).
- `include/pipelines.txt`: the pipelines RB4.exe builds while the game starts, so that a first song does not stutter
  (`../notes/render_backend.md`).
- `tools/extract_materials.py`: copies the generated material shaders (`*.sgraph_ps4ps4.hlsl`) out of the
  player's own archives. They stay on the player's PC.
- `tools/compile_materials.py`: compiles each material to SPIR-V with glslang, against `include/`, in every
  shading mode the material supports (static and skinned vertex programs, pixel programs), and reports what fails.
- `tools/inspect_materials.py`: reads the game's compiled materials (`*.sgraph_ps4ps4`) and writes, for every PS4
  program, its hash (the runtime's), material, shading mode, skinning and stage, where its resources come from (user
  SGPRs) and its reflection (constant buffers and their layouts, textures, samplers, inputs, outputs), as JSON.
- `tools/build_native_map.py`: builds `user\native_materials\` for RB4.exe: the chosen materials' pixel programs
  the game draws (each also as `.clip.spv`, for NVIDIA's emulated clip distances), and `map.txt` (where each
  program's resources come from). This tool builds pixel programs only; RB4.exe builds the vertex programs too. See M3 in `../notes/forge_renderer.md`.

## Checking that every material compiles

glslang needs HLSL input (runtime patch 0125 turns it on in the build). From the repository folder:

```
python NativeRenderer\shaders\tools\extract_materials.py "<RB4PC>\assets" _research\renderer\materials
python NativeRenderer\shaders\tools\compile_materials.py _build\build\externals\glslang\StandAlone\glslang.exe _research\renderer\materials _research\renderer\spirv
```

To map the game's programs (take the compiled materials out too, with `.sgraph_ps4ps4,.sgraph_ps4ps4.hlsl` as
extract_materials.py's third argument):

```
python NativeRenderer\shaders\tools\inspect_materials.py _research\renderer\materials _research\renderer\materials.json
```

Result on 2026-12-21: 484 materials, 10,041 programs, all compiled; 4,330 distinct PS4 programs mapped.

## In the game (M4)

RB4.exe does all of this itself: it reads the chosen materials from the player's archives and compiles their pixel
shaders with glslang, against `include/` (shipped as `native_shaders\include` beside RB4.exe), when the game first
draws them. `rb4_native_materials` in the launcher's options picks them: `track`, `all` (the engine's
own programs too) or `off` (the default).

## Drawing a material with its own shaders by hand (M3, a developer's override)

With `materials.json` from above and the program hashes in the runtime's shader cache (`used_hashes.txt`, one hex hash
a line), build the folder for the gems and copy it next to RB4.exe as `user\native_materials`:

```
python NativeRenderer\shaders\tools\build_native_map.py _build\build\externals\glslang\StandAlone\glslang.exe _research\renderer\materials.json _research\renderer\materials _research\renderer\used_hashes.txt _research\renderer\native_materials track/guitar/gem_unlit
```

Deleting `user\native_materials` puts the translated programs back.
