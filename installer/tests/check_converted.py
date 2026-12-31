"""check_converted.py CARD_FOLDER  After `--library games CARD_FOLDER tests/fixtures/converter-check.p8` (the installer
workflow does this with each packaged app): the converter ran on this computer and made the same file as on the others."""
import hashlib
import sys
from pathlib import Path

WANT = {'BIOS/pico8.rom': 'f0284dadd579d28e552b0502fd7d9c4f4c6bfd08c62e4bc3210b2014edce165e',
        'BACKUPS/PICO8/converter-check.p8c': 'fa5be1d7da9f9cee3c6cef8aa822a1f5c7d2a491caa14cc3a51d63dbd8f39af4'}
bad = 0
for name, want in WANT.items():
    path = Path(sys.argv[1]) / 'CHROMAGIC' / name
    have = hashlib.sha256(path.read_bytes()).hexdigest() if path.is_file() else 'missing'
    print(name, 'OK' if have == want else 'WRONG: %s, not %s' % (have, want)); bad += have != want
sys.exit(bad != 0)
