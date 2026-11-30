import sys, struct, pefile
exe, names = sys.argv[1], sys.argv[2:]
pe = pefile.PE(exe, fast_load=True)
base = pe.OPTIONAL_HEADER.ImageBase
data = pe.__data__
def sec_of(rva):
    for s in pe.sections:
        if s.VirtualAddress <= rva < s.VirtualAddress + max(s.Misc_VirtualSize, s.SizeOfRawData): return s
def rva2off(rva):
    s = sec_of(rva); return rva - s.VirtualAddress + s.PointerToRawData
def off2rva(off):
    for s in pe.sections:
        if s.PointerToRawData <= off < s.PointerToRawData + s.SizeOfRawData: return off - s.PointerToRawData + s.VirtualAddress
def cstr(rva):
    o = rva2off(rva); e = data.index(b'\0', o); return data[o:e].decode('latin1')
text = next(s for s in pe.sections if s.Name.startswith(b'.text'))
t0, tbytes = text.VirtualAddress, data[text.PointerToRawData:text.PointerToRawData+text.SizeOfRawData]
# index all rip-relative lea targets in .text: REX(48/4C) 8D modrm(mod=00,rm=101)
leas = {}
for i in range(len(tbytes)-7):
    b0, b1, m = tbytes[i], tbytes[i+1], tbytes[i+2]
    if b0 in (0x48, 0x4C) and b1 == 0x8D and (m & 0xC7) == 0x05:
        disp = struct.unpack_from('<i', tbytes, i+3)[0]
        reg = ((m >> 3) & 7) + (8 if b0 == 0x4C else 0)
        leas.setdefault(t0 + i + 7 + disp, []).append((t0 + i, reg))
REG = ['rax','rcx','rdx','rbx','rsp','rbp','rsi','rdi','r8','r9','r10','r11','r12','r13','r14','r15']
for n in names:
    o = data.find(n.encode() + b'\0')
    while o != -1 and data[o-1] != 0: o = data.find(n.encode() + b'\0', o+1)
    if o == -1: print(n, 'NOT FOUND'); continue
    srva = off2rva(o)
    for site, reg in leas.get(srva, []):
        # look at neighbouring leas within +-48 bytes to recover ctor args
        args = {}
        for d in range(-48, 64):
            a = site + d
            j = a - t0
            if 0 <= j < len(tbytes)-7 and tbytes[j] in (0x48,0x4C) and tbytes[j+1]==0x8D and (tbytes[j+2]&0xC7)==0x05:
                tgt = a + 7 + struct.unpack_from('<i', tbytes, j+3)[0]
                r = REG[((tbytes[j+2]>>3)&7) + (8 if tbytes[j]==0x4C else 0)]
                try: v = cstr(tgt) if sec_of(tgt) and sec_of(tgt).Name.startswith(b'.rdata') else hex(base+tgt)
                except Exception: v = hex(base+tgt)
                args.setdefault(r, (d, v))
        # mov r9d, imm32 (41 B9 imm32) = flags
        win = tbytes[site-t0-48: site-t0+64]
        k = win.find(b'\x41\xB9')
        flags = hex(struct.unpack_from('<I', win, k+2)[0]) if k != -1 else '?'
        print(f'{n}: site={hex(base+site)} name_in={REG[reg]} flags(r9d)={flags}')
        for r,(d,v) in sorted(args.items(), key=lambda x:x[1][0]): print(f'    {d:+4d} {r:4s} {v[:90]!r}')
