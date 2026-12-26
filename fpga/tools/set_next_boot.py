#!/usr/bin/env python3
"""Set the multiboot next-boot flash address in a GW5A bitstream.

    set_next_boot.py IN OUT ADDRESS

IN is a .bin (raw bytes, compressed or not) or an uncompressed .fs; OUT is
always a .bin, the bytes openFPGALoader writes to the flash. The address is
one 32-bit big-endian word in the header, after the d2 00 ff ff command (a
build with a different -multiboot_spi_flash_address differs only there), so
this gives the same file as rebuilding with the new address.
"""
import sys

def read(path):
    if path.endswith('.fs'):
        bits = ''.join(l.strip() for l in open(path) if l.strip() and not l.startswith('//'))
        return bytearray(int(bits, 2).to_bytes(len(bits) // 8, 'big'))
    return bytearray(open(path, 'rb').read())

def main(argv):
    if len(argv) != 3:
        print(__doc__); return 2
    data, address = read(argv[0]), int(argv[2], 0)
    marker = bytes([0xd2, 0x00, 0xff, 0xff])
    at = data.find(marker, 0, 0x100)
    if at < 0 or data.find(marker, at + 1, 0x100) >= 0:
        raise SystemExit('next-boot word not found exactly once in the header')
    old = int.from_bytes(data[at + 4:at + 8], 'big')
    data[at + 4:at + 8] = address.to_bytes(4, 'big')
    open(argv[1], 'wb').write(data)
    print(f'{argv[0]}: next boot 0x{old:06x} -> 0x{address:06x}, {len(data)} bytes')
    return 0

if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
