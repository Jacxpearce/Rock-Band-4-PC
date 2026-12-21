#!/usr/bin/env python3
"""Copies the game's generated material shaders (*.sgraph_ps4ps4.hlsl) out of the player's archives, for
compile_materials.py. Nothing extracted is part of RB4Recomp: it stays on the player's PC.

  extract_materials.py <the game's assets folder, with main_ps4.hdr> <out folder> [suffixes, comma-separated]

By default the generated sources (.sgraph_ps4ps4.hlsl); M2's tools also take the compiled materials
(.sgraph_ps4ps4) and the built-in shaders (.hlsl_ps4ps4)."""
import os, struct, sys

def rnd(k):
    q = int(k / 0x1F31D) if k >= 0 else -int(-k / 0x1F31D)
    r = ((k - q * 0x1F31D) * 0x41A7 - q * 0xB14)
    r = (r + 2**31) % 2**32 - 2**31
    return r + 0x7FFFFFFF if r <= 0 else r

def decrypt(data, xor=0):
    k = rnd(struct.unpack('<i', data[:4])[0])
    out = bytearray(len(data) - 4)
    for i, b in enumerate(data[4:]):
        out[i] = b ^ ((k ^ xor) & 0xFF)
        k = rnd(k)
    return bytes(out)

class Reader:
    def __init__(self, b): self.b, self.o = b, 0
    def i(self): v = struct.unpack_from('<i', self.b, self.o)[0]; self.o += 4; return v
    def u(self): v = struct.unpack_from('<I', self.b, self.o)[0]; self.o += 4; return v
    def l(self): v = struct.unpack_from('<q', self.b, self.o)[0]; self.o += 8; return v
    def s(self): n = self.i(); v = self.b[self.o:self.o + n].decode('utf-8', 'replace'); self.o += n; return v
    def arr(self, f): return [f() for _ in range(self.i())]

def main():
    assets, out = sys.argv[1], sys.argv[2]
    suffixes = tuple(sys.argv[3].split(',')) if len(sys.argv) > 3 else ('.sgraph_ps4ps4.hlsl',)
    raw = open(os.path.join(assets, 'main_ps4.hdr'), 'rb').read()
    hdr = decrypt(raw)
    if struct.unpack('<i', hdr[:4])[0] == -11: hdr = decrypt(raw, 0xFF)
    r = Reader(hdr)
    r.i(); r.i(); r.o += 16
    r.i(); sizes = r.arr(r.u); names = r.arr(r.s); r.arr(lambda: r.arr(r.s))
    entries = r.arr(lambda: (r.l(), r.s(), r.i(), r.u()))
    arks = [(os.path.basename(n), s) for n, s in zip(names, sizes)]
    wanted = {}
    for offset, path, _, size in entries:  # a later entry (the update's) replaces an earlier one
        if path.endswith(suffixes): wanted[path] = (offset, size)
    for path, (offset, size) in wanted.items():
        for name, ark_size in arks:
            if offset < ark_size: break
            offset -= ark_size
        with open(os.path.join(assets, name), 'rb') as f:
            f.seek(offset)
            data = f.read(size)
        target = os.path.join(out, path)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        open(target, 'wb').write(data)
    print(f'{len(wanted)} files in {out}')

if __name__ == '__main__':
    main()
