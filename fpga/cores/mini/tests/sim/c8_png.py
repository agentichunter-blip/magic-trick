#!/usr/bin/env python3
# c8_png.py DUMP FRAME OUT.png : one frame of a c8_tb / c8_ref.py dump as a 4x picture
import sys, zlib, struct
line = open(sys.argv[1]).read().split('\n')[int(sys.argv[2])].split()
words = [int(w, 16) for w in line[:512]]
S = 4; W, H = 128 * S, 64 * S
rows = []
for y in range(H):
    r = bytearray([0])
    for x in range(W):
        gy, gx = y // S, x // S
        on = words[gy * 8 + gx // 16] >> (15 - gx % 16) & 1
        r += b'\xff\xcc\x00' if on else b'\x40\x18\x00'
    rows.append(bytes(r))
def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(b''.join(rows))) + chunk(b'IEND', b'')
open(sys.argv[3], 'wb').write(png)
