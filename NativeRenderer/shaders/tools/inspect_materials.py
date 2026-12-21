#!/usr/bin/env python3
"""Reads the compiled materials (*.sgraph_ps4ps4, taken out of the player's archives with extract_materials.py) and
writes what the native renderer needs to stand in for their PS4 shaders, as JSON: for every compiled program its
hash (the runtime's pgm_hash), material, shading mode, render target slices, colour-space variant, skinning and stage,
where its resources come from (the PS4 header's input usage slots: user SGPRs) and its reflection (constant buffers
with their members' offsets, textures, samplers, inputs, outputs).

  inspect_materials.py <folder with the .sgraph_ps4ps4 and their .sgraph_ps4ps4.hlsl> <out.json> [used_hashes.txt]

A permutation's record, before its PS4 shader file ("Shdr"), holds a key: (mode << 4) | (slices << 1) | variant.
Forge's mode numbers are worked out from each material's source (the order of its modes) and checked across all of
them."""
import json, os, re, struct, sys

STAGES = {0: 'vs', 1: 'ps', 3: 'gs'}
USAGE = {0x00: 'resource', 0x01: 'sampler', 0x02: 'const_buffer', 0x03: 'vertex_buffer', 0x04: 'rw_resource',
         0x12: 'fetch_shader', 0x13: 'resource_table', 0x15: 'sampler_table', 0x16: 'const_buffer_table',
         0x17: 'vertex_buffer_table', 0x1b: 'extended_user_data'}


def records(d):
    """Each permutation: its key, skinning flag, stage, hash, and where its PS4 shader file starts."""
    out = []
    for m in re.finditer(b'Shdr', d):
        h = m.start()
        if h < 0x34 or d[h - 0x24:h - 0x20] != b'\x00\x04\x03\x8d':
            continue  # 'Shdr' in a footer ("OrbShdr") or elsewhere
        key, = struct.unpack_from('<I', d, h - 0x30)
        skinned, = struct.unpack_from('<I', d, h - 0x34)
        hsh, = struct.unpack_from('<I', d, h - 0x20)
        stage = d[h - 0x18]
        out.append(dict(key=key, skinned=skinned, stage=stage, hash=hsh, sb=h))
    return out


def sb_header(d, h):
    """The PS4 shader file: its type, user SGPR count, input usage slots and (vertex programs) vertex inputs."""
    typ, hdr_dw = d[h + 8], d[h + 9]
    common, = struct.unpack_from('<I', d, h + 0x10)
    n_slots = common >> 24
    info = dict(sb_type=typ)
    if typ == 1:    # vertex: 3 common + 6 register dwords, then the input/export counts
        rsrc2, = struct.unpack_from('<I', d, h + 0x24)
        n_in = d[h + 0x34]
        slots_at = h + 0x38
    elif typ == 2:  # pixel: 3 common + 11 register dwords + the input count
        rsrc2, = struct.unpack_from('<I', d, h + 0x24)
        n_in = 0
        slots_at = h + 0x4c
    else:
        return info
    info['user_sgprs'] = (rsrc2 >> 1) & 0x1f
    slots = []
    for i in range(n_slots):
        u, api, start, flags = d[slots_at + 4 * i:slots_at + 4 * i + 4]
        slots.append(dict(usage=USAGE.get(u, hex(u)), api_slot=api, sgpr=start, flags=flags))
    info['slots'] = slots
    if typ == 1:
        at = slots_at + 4 * n_slots
        info['vertex_inputs'] = [dict(semantic=d[at + 4 * i], vgpr=d[at + 4 * i + 1], components=d[at + 4 * i + 2])
                                 for i in range(n_in)]
    return info


def reflection(d, h, end):
    """The reflection after the code: constant buffers and textures (with API slots), their members, samplers,
    inputs and outputs. Names are self-relative offsets into the string table at its end."""
    if d[h + 8] not in (1, 2):
        return {}  # shortcut: geometry programs (two shaders in one file) are not read; only VR and cube maps use them
    common, embedded = struct.unpack_from('<2I', d, h + 0x10)
    code = h + 0x10 + d[h + 9] * 4
    m = d[code + (common & 0x7fffff) + (embedded & 0xffff) * 16:end]  # after the code and its embedded constants
    if len(m) < 0x1c:
        return {}
    n_buf, _, n_elem, n_samp, io, _, _ = struct.unpack_from('<7I', m, 0)
    n_in, n_out = io & 0xff, (io >> 8) & 0xff
    name = lambda at: m[at + struct.unpack_from('<I', m, at)[0]:].split(b'\0', 1)[0].decode('latin1')
    at, r = 0x1c, dict(buffers=[], members=[], samplers=[], inputs=[], outputs=[])
    for _ in range(n_buf):
        slot, size, kind, count, first = struct.unpack_from('<5I', m, at)
        r['buffers'].append(dict(name=name(at + 20), api_slot=slot, size=size, kind=kind, members=[first, count]))
        at += 24
    for _ in range(n_elem):
        kind, offset, size, count = struct.unpack_from('<4I', m, at)
        r['members'].append(dict(name=name(at + 28), offset=offset, size=size, count=count, kind=kind))
        at += 36
    for _ in range(n_samp):
        slot, = struct.unpack_from('<I', m, at + 8)
        r['samplers'].append(dict(name=name(at + 12), api_slot=slot))
        at += 16
    for key, n in (('inputs', n_in), ('outputs', n_out)):
        for _ in range(n):
            packed, = struct.unpack_from('<I', m, at)
            r[key].append(dict(name=name(at + 8), semantic=name(at + 12), type=packed & 0xff,
                               semantic_kind=(packed >> 8) & 0xff, semantic_index=(packed >> 16) & 0xff,
                               location=packed >> 24))
            at += 16
    return r


def source_modes(text):
    """The shading modes a material's source supports, in its order (that of its compiled permutations)."""
    vs = text[text.find('struct VsOutput'):text.find('struct PsInput')]
    order = []
    for mode in re.findall(r'#(?:el)?if \(HX_SHADING_MODE == HX_SHADING_MODE_(\w+)\)', vs):
        if mode not in order: order.append(mode)
    return order


def main():
    folder, out = sys.argv[1], sys.argv[2]
    used = set(int(x, 16) for x in open(sys.argv[3]).read().split()) if len(sys.argv) > 3 else set()
    mode_ids, conflicts, programs = {}, [], {}
    files = sorted(os.path.join(dp, f) for dp, _, fs in os.walk(folder) for f in fs if f.endswith('.sgraph_ps4ps4'))
    for f in files:
        d = open(f, 'rb').read()
        rel = os.path.relpath(f, folder).replace(os.sep, '/')
        src = f + '.hlsl'
        recs = records(d)
        if os.path.exists(src):
            names = source_modes(open(src, encoding='latin1').read())
            ids = []
            for r in recs:
                if r['key'] >> 4 not in ids: ids.append(r['key'] >> 4)
            ids.sort()
            if len(ids) == len(names):
                for i, n in zip(ids, names):
                    if mode_ids.setdefault(i, n) != n: conflicts.append((rel, i, n, mode_ids[i]))
            else:
                conflicts.append((rel, 'count', ids, names))
        for k, r in enumerate(recs):
            end = recs[k + 1]['sb'] - 0x34 if k + 1 < len(recs) else len(d)
            p = dict(material=rel, key=r['key'], mode=r['key'] >> 4, slices=(r['key'] >> 1) & 7,
                     variant=r['key'] & 1, skinned=r['skinned'], stage=STAGES.get(r['stage'], r['stage']))
            p.update(sb_header(d, r['sb']))
            p['reflection'] = reflection(d, r['sb'], end)
            programs.setdefault('%#x' % r['hash'], []).append(p)
    for ps in programs.values():
        for p in ps: p['mode'] = mode_ids.get(p['mode'], p['mode'])
    json.dump(dict(mode_ids={str(k): v for k, v in sorted(mode_ids.items())}, programs=programs), open(out, 'w'),
              indent=1)
    print(f'{len(files)} materials, {sum(len(v) for v in programs.values())} permutations, '
          f'{len(programs)} distinct programs')
    print('modes:', ', '.join(f'{k}={v}' for k, v in sorted(mode_ids.items())))
    print('conflicts:', len(conflicts), conflicts[:5])
    if used:
        found = [h for h in used if '%#x' % h in programs]
        print(f'hashes the game used: {len(used)}, from materials: {len(found)}')
        by = {}
        for h in found:
            for p in programs['%#x' % h][:1]:
                k = (p['stage'], p['mode'], p['slices'], p['variant'])
                by[k] = by.get(k, 0) + 1
        for k, n in sorted(by.items(), key=lambda x: -x[1]): print(f'  {n:4d}  {k}')


if __name__ == '__main__':
    main()
