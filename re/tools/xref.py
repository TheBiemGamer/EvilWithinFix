import sys, struct, pefile
pe = pefile.PE(sys.argv[1], fast_load=True); base = pe.OPTIONAL_HEADER.ImageBase
text = next(s for s in pe.sections if s.Name.startswith(b'.text'))
tb = text.get_data(); t0 = base + text.VirtualAddress
targets = [(int(a,16), int(a,16)+int(sys.argv[2+1+i*0],0) if False else int(a,16)+0x80) for i,a in enumerate(sys.argv[2:])]
# find any rip-relative disp32 whose target falls in [t, t+0x80): scan modrm (mod=00 rm=101) for common opcodes
import capstone
hits = {}
for i in range(len(tb)-6):
    # candidate disp32 at i; instruction end unknown => try ends i+4..i+5 (imm8/none) common
    d = struct.unpack_from('<i', tb, i)[0]
    for extra in (0, 1, 4):
        tgt = t0 + i + 4 + extra + d
        for lo, hi in targets:
            if lo <= tgt < hi: hits.setdefault((lo), set()).add((t0+i, tgt))
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
for lo, _ in targets:
    print(f'== refs into {hex(lo)}')
    seen=set()
    for at, tgt in sorted(hits.get(lo, [])):
        # verify by disassembling from a few bytes back
        for back in range(2, 8):
            st = at - back; ins = next(md.disasm(tb[st-t0:st-t0+16], st), None)
            if ins and ins.address+ins.size in (at+4, at+5, at+8) and 'rip' in ins.op_str:
                if ins.address in seen: break
                seen.add(ins.address)
                print(f'  {ins.address:x}: {ins.mnemonic} {ins.op_str}  -> {hex(ins.address+ins.size+int(ins.op_str.split("rip ")[1].split("]")[0].replace(" ","").replace("+",""),0) if "rip +" in ins.op_str or "rip -" in ins.op_str else 0)}')
                break
