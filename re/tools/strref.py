import sys, struct, pefile
pe = pefile.PE(sys.argv[1], fast_load=True); base = pe.OPTIONAL_HEADER.ImageBase; d = pe.__data__
text = next(s for s in pe.sections if s.Name.startswith(b'.text')); tb = text.get_data(); t0 = base + text.VirtualAddress
for s in sys.argv[2:]:
    o = d.find(s.encode('latin1') + b'\0')
    for sec in pe.sections:
        if sec.PointerToRawData <= o < sec.PointerToRawData + sec.SizeOfRawData: va = base + o - sec.PointerToRawData + sec.VirtualAddress
    print(f'== {s!r} @ {va:#x}')
    for i in range(len(tb)-7):
        if tb[i] in (0x48,0x4C) and tb[i+1] == 0x8D and (tb[i+2] & 0xC7) == 0x05:
            if t0 + i + 7 + struct.unpack_from('<i', tb, i+3)[0] == va: print(f'  lea at {t0+i:#x}')
