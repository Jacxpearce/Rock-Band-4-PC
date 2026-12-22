#!/usr/bin/env python3
"""Compiles the game's generated material shaders (*.sgraph_ps4ps4.hlsl, taken from the player's archives) to
SPIR-V with glslang, against RB4Recomp's own include/ headers: each material in every shading mode it supports
(all but those its own "#error" lines reject), its vertex and pixel programs.

  compile_materials.py <glslang> <sources folder> <out folder or -> [--jobs N] [--only substring] [--keep]

Writes <out>/report.tsv (material, mode, stage, ok/error, first error line) and prints a summary."""
import argparse, os, re, subprocess, sys, concurrent.futures as cf

HERE = os.path.dirname(os.path.abspath(__file__))
SHADERS = os.path.dirname(HERE)  # holds include/
MODES = {}
for line in open(os.path.join(SHADERS, 'include', 'Common.hlsl')):
    m = re.match(r'#define (HX_SHADING_MODE_\w+) (\d+)', line)
    if m: MODES[m.group(1)] = int(m.group(2))
# Modes that only the engine's debug views use.
DEBUG_MODES = {'HX_SHADING_MODE_WIREFRAME', 'HX_SHADING_MODE_DEBUG_MISC', 'HX_SHADING_MODE_IMPOSTOR_MAPS'}

def supported_modes(text):
    rejected = set(re.findall(r'\(HX_SHADING_MODE == (HX_SHADING_MODE_\w+)\)\s*\n# error', text))
    return [m for m in MODES if m not in rejected and m not in DEBUG_MODES]

# The one change made to a source before it is compiled: its local TiledLightingBuffers (a struct of buffers,
# which SPIR-V cannot hold) and the assignments to it go; include/TiledFwdLightingUtl.hlsl reads the globals.
def prepare(text):
    text = re.sub(r'^[ \t]*(TiledLightingBuffers[ \t]+lightingBuffers|BRDFTextures[ \t]+brdfTextures|'
                  r'(lightingBuffers|brdfTextures)\.\w+[ \t]*=[ \t]*\w+)[ \t]*;[ \t]*$', '', text, flags=re.M)
    # The forward lighting reads the material's lighting globals, so it goes after their declarations
    # (TiledFwdLightingImpl.hlsl).
    text = re.sub(r'^(?=PIXEL_FN\b)', '#include "include/TiledFwdLightingImpl.hlsl"\n', text, flags=re.M)
    # GetTexture2DDimensions(t) is Rb4TextureDimensions_t() (Common.hlsl): one function a texture, written here before
    # each program's function (inside its program type's #if), as a function taking the texture would hold it in a
    # local variable, which Vulkan does not allow.
    names = sorted(set(re.findall(r'GetTexture2DDimensions\((\w+)\)', text)))
    if names:
        defs = ''.join(f'#ifdef HX_USE_TEXTURE_{n}\nfloat2 Rb4TextureDimensions_{n}() {{ float w, h; {n}.GetDimensions(w, h); '
                       f'return float2(w, h); }}\n#endif\n' for n in names)
        text = re.sub(r'^(?=(VERTEX_FN|PIXEL_FN)\b)', lambda _: defs, text, flags=re.M)
    # m._12_22_32 is float3(m._12, m._22, m._32): glslang compiles a matrix swizzle of more than one element to a
    # constant 1.
    def split(m):
        parts = re.findall(r'_m?\d\d', m[2])
        return f'float{len(parts)}(' + ', '.join(f'{m[1]}.{p}' for p in parts) + ')'
    return re.sub(r'\b([A-Za-z_]\w*)\.((?:_m?\d\d){2,4})\b', split, text)

def compile_one(glslang, src, mode, stage, out):
    entry, kind = ('pshader', 'frag') if stage == 'ps' else ('vshader', 'vert')
    program = 2 if stage == 'ps' else 1
    cmd = [glslang, '-D', '-V', '-S', kind, '-e', entry, '--target-env', 'vulkan1.1', '--hlsl-dx-position-w',
           f'-DHX_PROGRAM_TYPE={program}', f'-DHX_SHADING_MODE={MODES[mode]}',
           f'-DRB4_VS_SKINNED={1 if stage == "vs_skinned" else 0}', '-I' + SHADERS, '-o', out, src]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode == 0: return True, ''
    text = (r.stdout + r.stderr).strip()
    lines = [l for l in text.splitlines() if l.startswith('ERROR') and 'compilation errors' not in l]
    return False, lines[0] if lines else (text.splitlines() or ['?'])[-1]

def main():
    a = argparse.ArgumentParser()
    a.add_argument('glslang'); a.add_argument('sources'); a.add_argument('out')
    a.add_argument('--jobs', type=int, default=os.cpu_count()); a.add_argument('--only', default='')
    a.add_argument('--keep', action='store_true')
    o = a.parse_args()
    files = sorted(os.path.join(d, f) for d, _, fs in os.walk(o.sources) for f in fs if f.endswith('.sgraph_ps4ps4.hlsl'))
    files = [f for f in files if o.only in f]
    os.makedirs(o.out, exist_ok=True)
    # Prepared copies (prepare()) beside the output, under the same relative paths.
    prepared = os.path.join(o.out, 'prepared')
    for f in files:
        p = os.path.join(prepared, os.path.relpath(f, o.sources))
        os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, 'w', encoding='latin1').write(prepare(open(f, encoding='latin1').read()))
    sources, o.sources = o.sources, prepared
    files = [os.path.join(prepared, os.path.relpath(f, sources)) for f in files]
    jobs = []
    for f in files:
        for mode in supported_modes(open(f, encoding='latin1').read()):
            for stage in ('vs', 'vs_skinned', 'ps'):  # the game compiles static and skinned vertex programs
                name = os.path.relpath(f, o.sources).replace(os.sep, '__')
                spv = os.path.join(o.out, f'{name}.{mode[16:].lower()}.{stage}.spv') if o.keep else os.devnull
                jobs.append((f, mode, stage, spv))
    results = []
    with cf.ThreadPoolExecutor(o.jobs) as ex:
        for job, res in zip(jobs, ex.map(lambda j: compile_one(o.glslang, j[0], j[1], j[2], j[3]), jobs)):
            results.append((job, res))
    with open(os.path.join(o.out, 'report.tsv'), 'w') as rep:
        for (f, mode, stage, _), (ok, err) in results:
            rep.write(f'{os.path.relpath(f, o.sources)}\t{mode[16:]}\t{stage}\t{"ok" if ok else "error"}\t{err}\n')
    ok = sum(1 for _, (k, _) in results if k)
    mats_ok = len({j[0] for j, (k, _) in results}) - len({j[0] for j, (k, _) in results if not k})
    print(f'{len(files)} materials, {len(results)} programs: {ok} compiled, {len(results) - ok} failed; '
          f'{mats_ok} materials compiled in every mode')
    errs = {}
    for _, (k, e) in results:
        if not k: errs[re.sub(r"'[^']*'", "'…'", re.sub(r'\S+\.hlsl:\d+:', '', e))] = errs.get(re.sub(r"'[^']*'", "'…'", re.sub(r'\S+\.hlsl:\d+:', '', e)), 0) + 1
    for e, n in sorted(errs.items(), key=lambda x: -x[1])[:25]: print(f'{n:6d}  {e[:200]}')

if __name__ == '__main__':
    main()
