#!/usr/bin/env python3
"""board-rtl/mini_a26_colors.hex: the 2600 colour table as panel colours.

Index {pal, hue[3:0], lum[2:0]} (256 entries), from the NTSC and PAL tables in
a26-rtl/TIA/VGAColorTable.vhd, as BGR555 (B 14:10, G 9:5, R 4:0)."""
import re, os
here = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(here, '../a26-rtl/TIA/VGAColorTable.vhd')).read()
table = {int(k, 16): int(v, 16) for k, v in re.findall(r'when X"([0-9a-fA-F]{4})" => outColor <= x"([0-9a-fA-F]{6})"', src)}
out = []
for i in range(256):
    rgb = table[i]   # 0x000-0x07F NTSC, 0x080-0x0FF PAL
    r, g, b = rgb >> 16, rgb >> 8 & 255, rgb & 255
    out.append('%04x' % ((b >> 3) << 10 | (g >> 3) << 5 | (r >> 3)))
open(os.path.join(here, '../board-rtl/mini_a26_colors.hex'), 'w').write('\n'.join(out) + '\n')
