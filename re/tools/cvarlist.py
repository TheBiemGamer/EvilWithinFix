import sys, struct, re, pefile
pe = pefile.PE(sys.argv[1], fast_load=True); base = pe.OPTIONAL_HEADER.ImageBase
rx = re.compile(sys.argv[2])
text = next(s for s in pe.sections if s.Name.startswith(b'.text')); tb = text.get_data(); t0 = base + text.VirtualAddress
def cs(va):
    try: return pe.get_data(va-base, 160).split(b'\0')[0].decode('latin1')
    except Exception: return None
# pattern of cvar ctor stub: 48 83 EC 38 | 48 8D 05 d32 (desc) | 4C 8D 05 d32 (value) | 48 8D 15 d32 (name) | 48 8D 0D d32 (obj) | 41 B9 imm32 (flags)
pat = re.compile(rb'\x48\x8D\x05(....)\x4C\x8D\x05(....)\x48\x8D\x15(....)\x48\x8D\x0D(....)\x41\xB9(....)', re.S)
for m in pat.finditer(tb):
    a = t0 + m.start()
    d = [struct.unpack('<i', m.group(i))[0] for i in range(1,5)]
    desc = cs(a+7+d[0]); val = cs(a+14+d[1]); name = cs(a+21+d[2]); obj = a+28+d[3]
    flags = struct.unpack('<I', m.group(5))[0]
    if name and rx.search(name): print(f'{name:40s} default={val!r:10s} flags={flags:#x} obj={obj:#x} desc={desc!r}')
