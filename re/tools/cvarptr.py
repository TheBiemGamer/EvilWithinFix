import sys, struct, pefile
exe, names = sys.argv[1], sys.argv[2:]
pe = pefile.PE(exe, fast_load=True); base = pe.OPTIONAL_HEADER.ImageBase; data = pe.__data__
def off2rva(off):
    for s in pe.sections:
        if s.PointerToRawData <= off < s.PointerToRawData + s.SizeOfRawData: return off - s.PointerToRawData + s.VirtualAddress, s
def rva2off(rva):
    for s in pe.sections:
        if s.VirtualAddress <= rva < s.VirtualAddress + s.SizeOfRawData: return rva - s.VirtualAddress + s.PointerToRawData
def cstr(va):
    o = rva2off(va - base)
    if o is None: return None
    e = data.find(b'\0', o, o+200)
    s = data[o:e]
    return s.decode('latin1') if e != -1 and all(32 <= c < 127 for c in s) else None
print('sections:', [(s.Name.rstrip(b'\0').decode(), hex(base+s.VirtualAddress)) for s in pe.sections])
for n in names:
    o = data.find(b'\0' + n.encode() + b'\0') + 1
    rva, s = off2rva(o); va = base + rva
    print(f'== {n} @ {hex(va)} ({s.Name.rstrip(bytes(1)).decode()})')
    p = data.find(struct.pack('<Q', va))
    while p != -1:
        prva, ps = off2rva(p)
        print(f'  ptr at {hex(base+prva)} ({ps.Name.rstrip(bytes(1)).decode()})')
        for k in range(-2, 12):
            q = struct.unpack_from('<Q', data, p + 8*k)[0]
            d = struct.unpack_from('<ii', data, p + 8*k)
            f = struct.unpack_from('<ff', data, p + 8*k)
            print(f'    [{k:+3d}] {q:#018x} {cstr(q)!r:60.60} ints={d} floats=({f[0]:.4g},{f[1]:.4g})')
        p = data.find(struct.pack('<Q', va), p + 1)
