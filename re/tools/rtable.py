# dump reflection field table entries (stride 0x40) around an address
import sys, struct, pefile
pe = pefile.PE(sys.argv[1], fast_load=True); base = pe.OPTIONAL_HEADER.ImageBase
img = pe.get_memory_mapped_image()
def cs(va):
    if not (base <= va < base + len(img)): return None
    s = img[va-base:va-base+80].split(b'\0')[0]
    return s.decode('latin1') if s and all(32 <= c < 127 for c in s) else None
at = int(sys.argv[2], 0); n = int(sys.argv[3]) if len(sys.argv) > 3 else 20
for k in range(-n, n):
    a = at + k*0x40 - 0x10
    q = [struct.unpack_from('<Q', img, a-base+j*8)[0] for j in range(8)]
    print(f'{a:#x}: type={cs(q[0])!s:24} name={cs(q[2])!s:32} off={q[3]&0xffffffff:#x} size={q[3]>>32:#x} flags={q[4]:#x}')
