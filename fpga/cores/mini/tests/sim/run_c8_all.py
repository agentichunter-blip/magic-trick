#!/usr/bin/env python3
# Every CHIP-8 / SUPER-CHIP program in the CHIP-8 Archive, RTL against the reference
import json, subprocess, sys, os
arch = sys.argv[1]; frames = sys.argv[2] if len(sys.argv) > 2 else '600'
progs = json.load(open(os.path.join(arch, 'programs.json')))
def q(o, k):
    v = o.get(k, False)
    return 1 if v in (True, 1, '1', 'true', 'True') else 0
fails = 0; n = 0
for name, p in sorted(progs.items()):
    if p.get('platform') == 'xochip': continue
    o = p.get('options') or {}
    rom = os.path.join(arch, 'roms', name + '.ch8')
    if not os.path.exists(rom): print('missing', rom); continue
    opts = '%d,%d,%d,%d,%d,%d,%d' % (int(o.get('tickrate', 20)), q(o, 'shiftQuirks'), q(o, 'loadStoreQuirks'),
                                     q(o, 'jumpQuirks'), q(o, 'logicQuirks'), q(o, 'clipQuirks'), q(o, 'vBlankQuirks'))
    r = subprocess.run([os.path.join(os.path.dirname(__file__), 'run_c8.sh'), rom, opts, frames], capture_output=True, text=True)
    line = (r.stdout + r.stderr).strip().split('\n')
    n += 1
    if r.returncode or not line[-1].startswith('PASS') or any('did not finish' in l for l in line): fails += 1
    print(opts.ljust(18), line[-1], '| ' + line[0] if 'did not finish' in line[0] else '')
print('%d programs, %d failed' % (n, fails))
