# find 8-byte absolute pointers to given string names anywhere in the image, dump surrounding qwords
import sys, struct, pefile
pe = pefile.PE(sys.argv[1], fast_load=True); base = pe.OPTIONAL_HEADER.ImageBase
img = pe.get_memory_mapped_image()
for s in sys.argv[2:]:
    o = img.find(b'\0' + s.encode() + b'\0') + 1
    va = base + o
    print(f'== {s} @ {va:#x}')
    needle = struct.pack('<Q', va); i = 0
    while (i := img.find(needle, i)) >= 0:
        q = [struct.unpack_from('<Q', img, i + k*8)[0] for k in range(-2, 6)]
        print(f'  ptr at {base+i:#x}: ' + ' '.join(f'{x:#x}' for x in q))
        i += 8
