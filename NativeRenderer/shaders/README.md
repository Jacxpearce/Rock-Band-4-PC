# Native renderer shaders

RB4Recomp's own shader code for the native renderer. Nothing here comes from the game.

- `include/`: our versions of the 20 Forge shader headers that the game's generated material shaders include
  (`Common.hlsl`, `CameraUtl.hlsl`, `VsInput.hlsl`, `DeferredUtl.hlsl`, `TiledFwdLightingUtl.hlsl`...). They are
  written from what the material sources use. Anything marked `shortcut:` is provisional: its layout or behaviour
  is checked against the game's frame dumps before the runtime uses it (`../notes/forge_renderer.md`, M2 and M3).
- `tools/extract_materials.py`: copies the generated material shaders (`*.sgraph_ps4ps4.hlsl`) out of the
  player's own archives. They stay on the player's PC.
- `tools/compile_materials.py`: compiles each material to SPIR-V with glslang, against `include/`, in every
  shading mode the material supports (vertex and pixel programs), and reports what fails.

## Checking that every material compiles

glslang needs HLSL input (runtime patch 0125 turns it on in the build). From the repository folder:

```
python NativeRenderer\shaders\tools\extract_materials.py "<RB4PC>\assets" _research\renderer\materials
python NativeRenderer\shaders\tools\compile_materials.py _build\build\externals\glslang\StandAlone\glslang.exe _research\renderer\materials _research\renderer\spirv
```

Result on 2026-12-21: 484 materials, 6,694 programs, all compiled.
