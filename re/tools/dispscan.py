# find functions (.pdata ranges) containing memory operands with ALL given displacements
import sys, struct, pefile, capstone
pe = pefile.PE(sys.argv[1], fast_load=True); base = pe.OPTIONAL_HEADER.ImageBase
disps = [int(x, 0) for x in sys.argv[2:]]
text = next(s for s in pe.sections if s.Name.startswith(b'.text')); tb = text.get_data(); t0 = base + text.VirtualAddress
pd = next(s for s in pe.sections if s.Name.startswith(b'.pdata')).get_data()
needles = [struct.pack('<i', d) for d in disps]
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
for i in range(0, len(pd) - 12, 12):
    b, e, u = struct.unpack_from('<III', pd, i)
    if b == 0: break
    body = tb[base + b - t0: base + e - t0]
    if all(n in body for n in needles):
        print(f'{base+b:#x} {base+e:#x} size={e-b:#x}')
