# Lists a PS4 SELF/ELF module's imports: library name, NID, and how many relocations use it.
# Reads only the dynamic tables (names and ids), not code. Usage: python3 list_imports.py <eboot.bin or .prx>
import struct, sys, collections

ALPHA = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-"
def decode_id(s):
    v = 0
    for ch in s:
        v = v * 64 + ALPHA.index(ch)
    return v

def load(path):
    data = open(path, "rb").read()
    if data[:4] == b"\x7fELF":
        return data, None
    magic, = struct.unpack_from("<I", data, 0)
    assert magic == 0x1D3D154F, hex(magic)
    seg_count, = struct.unpack_from("<H", data, 0x18)
    segs = [struct.unpack_from("<QQQQ", data, 0x20 + 0x20 * i) for i in range(seg_count)]
    elf_off = 0x20 + 0x20 * seg_count
    return data, (elf_off, segs)

def main(path):
    data, self_info = load(path)
    base = self_info[0] if self_info else 0
    e_phoff, = struct.unpack_from("<Q", data, base + 0x20)
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, base + 0x36)
    phdrs = []
    for i in range(e_phnum):
        p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = struct.unpack_from(
            "<IIQQQQQQ", data, base + e_phoff + i * e_phentsize)
        phdrs.append((p_type, p_offset, p_filesz))
    def seg_data(index):
        p_type, p_offset, p_filesz = phdrs[index]
        if self_info:
            for flags, off, fsize, msize in self_info[1]:
                if (flags >> 20) & 0xFFF == index and flags & 0x800:
                    return data[off:off + fsize]
            # Not a segment of its own: inside another one's file range (PT_DYNAMIC in DYNLIBDATA).
            for j, (t2, off2, size2) in enumerate(phdrs):
                if j != index and off2 <= p_offset and p_offset + p_filesz <= off2 + size2:
                    for flags, off, fsize, msize in self_info[1]:
                        if (flags >> 20) & 0xFFF == j and flags & 0x800:
                            start = off + (p_offset - off2)
                            return data[start:start + p_filesz]
        return data[p_offset:p_offset + p_filesz]
    dyn = dynlib = None
    for i, (t, _, _) in enumerate(phdrs):
        if t == 2: dyn = seg_data(i)
        if t == 0x61000000: dynlib = seg_data(i)
    tags = collections.defaultdict(list)
    for i in range(0, len(dyn), 16):
        tag, val = struct.unpack_from("<qQ", dyn, i)
        if tag == 0: break
        tags[tag].append(val)
    strtab = tags[0x61000035][0]; symtab = tags[0x61000039][0]; symsz = tags[0x6100003F][0]
    jmprel = tags[0x61000029][0]; pltsz = tags[0x6100002D][0]
    rela = tags.get(0x6100002F, [0])[0]; relasz = tags.get(0x61000031, [0])[0]
    def cstr(off):
        end = dynlib.index(b"\0", strtab + off)
        return dynlib[strtab + off:end].decode()
    libs = {}
    for v in tags[0x61000015]:  # DT_SCE_IMPORT_LIB
        libs[v >> 48] = cstr(v & 0xFFFFFFFF)
    mods = {}
    for v in tags[0x6100000F]:  # DT_SCE_NEEDED_MODULE
        mods[v >> 48] = cstr(v & 0xFFFFFFFF)
    syms = []
    for i in range(0, symsz, 24):
        st_name, st_info, st_other, st_shndx, st_value, st_size = struct.unpack_from("<IBBHQQ", dynlib, symtab + i)
        syms.append(cstr(st_name) if st_name else "")
    uses = collections.Counter()
    for off, size in ((jmprel, pltsz), (rela, relasz)):
        for i in range(0, size, 24):
            r_offset, r_info, r_addend = struct.unpack_from("<QQq", dynlib, off + i)
            uses[r_info >> 32] += 1
    out = collections.defaultdict(list)
    for index, name in enumerate(syms):
        parts = name.split("#")
        if len(parts) != 3 or not uses[index]:
            continue
        lib = libs.get(decode_id(parts[1]), parts[1])
        out[lib].append(parts[0])
    for lib in sorted(out):
        for nid in sorted(set(out[lib])):
            print(f"{lib}\t{nid}")

main(sys.argv[1])
