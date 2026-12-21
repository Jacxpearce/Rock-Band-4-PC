#!/usr/bin/env python3
"""Builds user\\native_materials\\ for RB4.exe (src/rb4/native_materials.h, M3 in notes/forge_renderer.md): the
chosen materials' programs that the game draws, compiled from their generated HLSL against include/, and map.txt,
which tells the runtime where each program's resources and vertex inputs come from.

  build_native_map.py <glslang> <materials.json> <sources folder> <used_hashes.txt> <out folder> [--depth] <material>...

<materials.json> is inspect_materials.py's output, <sources folder> holds the .sgraph_ps4ps4.hlsl files
(extract_materials.py), <used_hashes.txt> the program hashes in the runtime's shader cache, and each <material> a
substring of a material's path ("track/guitar/gem_unlit"). Only variant 0 with one render target slice is built:
the only permutations the game was seen to use. A vertex program drawn alone (depth only) is left out unless --depth
is given: one is often shared by many materials, whose later passes would then meet another program's depth.

A vertex program and a pixel program are only built together: every pixel program a chosen vertex program is drawn
with (in any material) must be chosen too, and the other way round, as the two native programs share their own
interface, not the translated one. Each pair's interface is checked (a varying's location by its name)."""
import json, os, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import compile_materials  # noqa: E402  (its MODES and prepare())

SHADERS = os.path.dirname(HERE)


def spv_interface(path):
    """A module's Input and Output variables with a Location: {name: location} for each."""
    data = open(path, 'rb').read()
    w = struct.unpack('<%dI' % (len(data) // 4), data)
    names, locations, storage = {}, {}, {}
    i = 5
    while i < len(w):
        op, n = w[i] & 0xFFFF, w[i] >> 16
        a = w[i + 1:i + n]
        if op == 5:  # OpName
            names[a[0]] = struct.pack('<%dI' % (n - 2), *a[1:]).split(b'\0')[0].decode()
        elif op == 71 and a[1] == 30:  # OpDecorate Location
            locations[a[0]] = a[2]
        elif op == 59:  # OpVariable
            storage[a[1]] = a[2]
        i += n
    out = {1: {}, 3: {}}
    for vid, loc in locations.items():
        if storage.get(vid) in out:
            out[storage[vid]][names.get(vid, str(vid)).split('.')[-1]] = loc
    return out[1], out[3]


def main():
    if len(sys.argv) < 7:
        sys.exit(__doc__)
    glslang, materials_json, sources, used_path, out = sys.argv[1:6]
    chosen = [c for c in sys.argv[6:] if c != '--depth']
    depth = '--depth' in sys.argv[6:]
    programs = json.load(open(materials_json))['programs']
    used = {int(l.split()[0], 16) for l in open(used_path) if l.strip()}

    # Every drawn pair: (vertex hash, pixel hash) of each material's permutation.
    pairs = {}
    for h, entries in programs.items():
        for e in entries:
            if e['variant'] == 0 and e['slices'] == 1:
                pairs.setdefault((e['material'], e['key'], e['skinned']), {})[e['stage']] = int(h, 16)
    # The pairs the game was seen to draw (both programs in its shader cache, or a vertex program alone).
    drawn = [(p['vs'], p.get('ps'), m) for (m, _, _), p in pairs.items()
             if 'vs' in p and p['vs'] in used and p.get('ps', p['vs']) in used]
    selected = {h for vs, ps, m in drawn if any(c in m for c in chosen) and (ps is not None or depth)
                for h in (vs, ps) if h is not None}
    # Keep only programs whose every drawn partner is selected too.
    changed = True
    while changed:
        changed = False
        for vs, ps, m in drawn:
            if ps is not None and (vs in selected) != (ps in selected):
                h = vs if vs in selected else ps
                print(f'  left out {h:#x}: drawn with {(ps if h == vs else vs):#x} ({m}), which is not chosen')
                selected.discard(h)
                changed = True
    drawn = [(vs, ps) for vs, ps, m in drawn]
    if not selected:
        sys.exit('nothing to build')

    os.makedirs(out, exist_ok=True)
    lines = ['# RB4Recomp native materials: NativeRenderer/shaders/tools/build_native_map.py']
    interfaces = {}
    for h in sorted(selected):
        e = next(x for x in programs['%#x' % h] if x['variant'] == 0 and x['slices'] == 1)
        stage = e['stage']
        src = os.path.join(sources, e['material'] + '.hlsl')
        prepared = os.path.join(out, 'prepared', e['material'] + '.hlsl')
        os.makedirs(os.path.dirname(prepared), exist_ok=True)
        open(prepared, 'w', encoding='latin1').write(compile_materials.prepare(open(src, encoding='latin1').read()))
        mask = sum(1 << v['semantic'] for v in e.get('vertex_inputs') or [])
        spv = f'{h:#x}.{stage}.spv'
        cmd = [glslang, '-D', '-V', '-S', 'vert' if stage == 'vs' else 'frag',
               '-e', 'vshader' if stage == 'vs' else 'pshader', '--target-env', 'vulkan1.1', '--hlsl-dx-position-w',
               f'-DHX_PROGRAM_TYPE={1 if stage == "vs" else 2}',
               f'-DHX_SHADING_MODE={compile_materials.MODES["HX_SHADING_MODE_" + e["mode"]]}',
               f'-DRB4_VS_SKINNED={e["skinned"]}', f'-DRB4_VS_INPUTS={mask:#x}', '-DRB4_NO_CLIP_DISTANCE=1',
               '-I' + SHADERS, '-o', os.path.join(out, spv), prepared]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            sys.exit(f'{h:#x} ({e["material"]}, {e["mode"]}, {stage}) failed:\n{r.stdout}{r.stderr}')
        interfaces[h] = spv_interface(os.path.join(out, spv))
        lines.append(f'program {h:#x} {stage} {spv} {e["material"]} {e["mode"]}')
        lines += [f'slot {s["usage"]} {s["api_slot"]} {s["sgpr"]}' for s in e['slots']]
        lines += [f'input {v["semantic"]} {v["vgpr"]}' for v in e.get('vertex_inputs') or []]
        print(f'  {h:#x} {stage} {e["material"]} ({e["mode"]}, inputs {mask:#x})')

    # Each drawn pair: the pixel program's inputs where the vertex program writes them.
    bad = 0
    for vs, ps in set(drawn):
        if vs in selected and ps in selected:
            outputs = interfaces[vs][1]
            for name, loc in interfaces[ps][0].items():
                if outputs.get(name) != loc:
                    print(f'  interface: {ps:#x} reads {name} at {loc}, {vs:#x} writes it at {outputs.get(name)}')
                    bad += 1
    if bad:
        sys.exit('interfaces do not match')
    open(os.path.join(out, 'map.txt'), 'w').write('\n'.join(lines) + '\n')
    print(f'{len(selected)} programs in {out}')


if __name__ == '__main__':
    main()
