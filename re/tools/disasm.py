import sys, pefile, capstone, re
pe = pefile.PE(sys.argv[1], fast_load=True); base = pe.OPTIONAL_HEADER.ImageBase
def rd(va, n):
    return pe.get_data(va - base, n)
def cstr(va):
    try:
        b = rd(va, 120); s = b.split(b'\0')[0]
        if len(s) > 1 and all(32 <= c < 127 for c in s): return s.decode()
    except Exception: pass
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
va, n = int(sys.argv[2], 16), int(sys.argv[3], 0)
for ins in md.disasm(rd(va, n), va):
    note = ''
    m = re.search(r'\[rip ([+-]) (0x[0-9a-f]+)\]', ins.op_str)
    if m:
        t = ins.address + ins.size + (int(m.group(2),16) * (1 if m.group(1)=='+' else -1))
        s = cstr(t); note = f'  ; {hex(t)}' + (f' "{s}"' if s else '')
    print(f'{ins.address:x}: {ins.mnemonic} {ins.op_str}{note}')
