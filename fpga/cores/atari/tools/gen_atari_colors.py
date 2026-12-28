#!/usr/bin/env python3
"""board-rtl/atari_colors.hex: the Atari core's colour tables as panel colours,
BGR555 (B 14:10, G 9:5, R 4:0), 1024 entries:
  0-255    7800 NTSC, index {chroma, luma}: Atari7800_MiSTer's "Warm" table
           (vendor/Atari7800_MiSTer/rtl/palettes/NWARM.hex, its default)
  256-511  7800 PAL (PWARM.hex)
  512-767  5200, index = GTIA colour: Altirra's default table, as in
           vendor/Atari800_MiSTer/rtl/common/a8core/gtia_palette.vhdl
  768-1023 unused (black)"""
import re, os
here = os.path.dirname(os.path.abspath(__file__))
v = os.path.join(here, '../vendor')

def bgr(r, g, b):
    return '%04x' % ((b >> 3) << 10 | (g >> 3) << 5 | (r >> 3))

out = []
for name in ('NWARM', 'PWARM'):
    rows = open(os.path.join(v, 'Atari7800_MiSTer/rtl/palettes/%s.hex' % name)).read().split()
    assert len(rows) == 256, name
    out += [bgr(int(x[0:2], 16), int(x[2:4], 16), int(x[4:6], 16)) for x in rows]
src = open(os.path.join(v, 'Atari800_MiSTer/rtl/common/a8core/gtia_palette.vhdl')).read()
cases = re.findall(r'when X"([0-9a-fA-F]{2})" =>\s*R_next <= X"([0-9a-fA-F]{2})";\s*G_next <= X"([0-9a-fA-F]{2})";\s*'
                   r'B_next <= X"([0-9a-fA-F]{2})";', src)
table = {int(k, 16): (int(r, 16), int(g, 16), int(b, 16)) for k, r, g, b in cases}
assert sorted(table) == list(range(256)), len(table)
out += [bgr(*table[i]) for i in range(256)]
out += ['0000'] * 256
open(os.path.join(here, '../board-rtl/atari_colors.hex'), 'w').write('\n'.join(out) + '\n')
