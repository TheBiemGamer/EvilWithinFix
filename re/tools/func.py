import sys, struct, pefile
pe = pefile.PE(sys.argv[1], fast_load=True); base = pe.OPTIONAL_HEADER.ImageBase
pd = next(s for s in pe.sections if s.Name.startswith(b'.pdata')).get_data()
addr = int(sys.argv[2], 16) - base
for i in range(0, len(pd) - 12, 12):
    b, e, u = struct.unpack_from('<III', pd, i)
    if b <= addr < e: print(f'{base+b:#x} {base+e:#x} size={e-b:#x}')
