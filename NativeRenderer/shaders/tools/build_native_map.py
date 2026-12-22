#!/usr/bin/env python3
"""Builds user\\native_materials\\ for RB4.exe (src/rb4/native_materials.h, M3 in notes/forge_renderer.md): the
chosen materials' pixel programs that the game draws, compiled from their generated HLSL against include/, and
map.txt, which tells the runtime where each program's resources come from.

  build_native_map.py <glslang> <materials.json> <sources folder> <used_hashes.txt> <out folder> <material>...

<materials.json> is inspect_materials.py's output, <sources folder> holds the .sgraph_ps4ps4.hlsl files
(extract_materials.py), <used_hashes.txt> the program hashes in the runtime's shader cache, and each <material> a
substring of a material's path ("track/guitar/gem_unlit"). Only variant 0 with one render target slice is built:
the only permutations the game was seen to use.

Vertex programs stay translated: a native one draws positions a little off the translated one's, and the depth pass
(a vertex program shared by other materials) then hides most of the colour pass. A native pixel program reads the
translated vertex program's parameters (Common.hlsl's RB4_LOCATION). Each is built twice: <hash>.ps.spv, and
<hash>.ps.clip.spv for the emulator's clip distances (RB4_PS_CLIP_INPUT), which the runtime picks on NVIDIA."""
import json, os, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import compile_materials  # noqa: E402  (its MODES and prepare())

SHADERS = os.path.dirname(HERE)


def opaque_locals(path):
    """How many local (Function or Private) variables and pointers hold a texture or sampler: glslang leaves them in
    a function that takes one as an argument, and Vulkan does not allow them (a driver refuses the pipeline)."""
    data = open(path, 'rb').read()
    w = struct.unpack('<%dI' % (len(data) // 4), data)
    opaque, count, i = set(), 0, 5
    while i < len(w):
        op, n = w[i] & 0xFFFF, w[i] >> 16
        a = w[i + 1:i + n]
        if op in (25, 26, 27) or (op in (28, 29, 30) and any(m in opaque for m in a[1:])):
            opaque.add(a[0])  # OpTypeImage/Sampler/SampledImage, or an array or struct of one
        elif op == 32 and a[1] in (6, 7) and a[2] in opaque:  # OpTypePointer Private/Function
            count += 1
        i += n
    return count


def main():
    if len(sys.argv) < 7:
        sys.exit(__doc__)
    glslang, materials_json, sources, used_path, out = sys.argv[1:6]
    chosen = sys.argv[6:]
    programs = json.load(open(materials_json))['programs']
    used = {int(l.split()[0], 16) for l in open(used_path) if l.strip()}
    selected = {int(h, 16) for h, entries in programs.items() if int(h, 16) in used
                for e in entries if e['stage'] == 'ps' and e['variant'] == 0 and e['slices'] == 1
                and any(c in e['material'] for c in chosen)}
    if not selected:
        sys.exit('nothing to build')

    os.makedirs(out, exist_ok=True)
    lines = ['# RB4Recomp native materials: NativeRenderer/shaders/tools/build_native_map.py']
    for h in sorted(selected):
        e = next(x for x in programs['%#x' % h] if x['stage'] == 'ps' and x['variant'] == 0 and x['slices'] == 1)
        stage = e['stage']
        src = os.path.join(sources, e['material'] + '.hlsl')
        prepared = os.path.join(out, 'prepared', e['material'] + '.hlsl')
        os.makedirs(os.path.dirname(prepared), exist_ok=True)
        open(prepared, 'w', encoding='latin1').write(compile_materials.prepare(open(src, encoding='latin1').read()))
        spv = f'{h:#x}.{stage}.spv'
        for clip, name in ((0, spv), (1, spv[:-4] + '.clip.spv')):
            cmd = [glslang, '-D', '-V', '-S', 'frag',
                   # The pipeline's entry point is "main" (vk_graphics_pipeline.cpp), not the source's function.
                   '-e', 'main', '--source-entrypoint', 'pshader',
                   '--target-env', 'vulkan1.1', '--hlsl-dx-position-w', '-DHX_PROGRAM_TYPE=2',
                   f'-DHX_SHADING_MODE={compile_materials.MODES["HX_SHADING_MODE_" + e["mode"]]}',
                   f'-DRB4_VS_SKINNED={e["skinned"]}', f'-DRB4_PS_CLIP_INPUT={clip}',
                   '-I' + SHADERS, '-o', os.path.join(out, name), prepared]
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode != 0:
                sys.exit(f'{h:#x} ({e["material"]}, {e["mode"]}, {name}) failed:\n{r.stdout}{r.stderr}')
            if opaque_locals(os.path.join(out, name)):
                for f in (spv, spv[:-4] + '.clip.spv'):
                    if os.path.exists(os.path.join(out, f)):
                        os.remove(os.path.join(out, f))
                print(f'  left out {h:#x} ({e["material"]}): a texture or sampler in a local variable, which Vulkan '
                      'does not allow (a header function takes one as an argument: make it a macro, see Common.hlsl)')
                break
        else:
            lines.append(f'program {h:#x} {stage} {spv} {e["material"]} {e["mode"]}')
            lines += [f'slot {s["usage"]} {s["api_slot"]} {s["sgpr"]}' for s in e['slots']]
            print(f'  {h:#x} {stage} {e["material"]} ({e["mode"]})')

    open(os.path.join(out, 'map.txt'), 'w').write('\n'.join(lines) + '\n')
    print(f'{sum(l.startswith("program ") for l in lines)} of {len(selected)} programs in {out}')


if __name__ == '__main__':
    main()
