import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import cart_replacement  # noqa: E402
import cartridge  # noqa: E402

MTCART = Path(__file__).resolve().parents[2] / 'mcu' / 'tools' / 'mtcart.py'


def gb_rom(code=1, length=None):
    """A Game Boy ROM with a good header checksum and ROM size code `code`."""
    rom = bytearray(b'\xff' * (length if length is not None else cartridge.gb_rom_size(code)))
    rom[0x134:0x13a] = b'TESTGB'
    rom[0x147], rom[0x148], rom[0x149] = 0x19, code, 0   # MBC5
    total = 0
    for b in rom[0x134:0x14d]:
        total = (total - b - 1) & 0xff
    rom[0x14d] = total
    return bytes(rom)


class GbProblemTest(unittest.TestCase):
    def test_exact_size_is_fine(self):
        self.assertIsNone(cartridge.gb_problem(gb_rom(1)))
        self.assertIsNone(cartridge.game_problem('Game.gbc', gb_rom(2)))

    def test_size_mismatch(self):
        for length in (0x8000 * 3, 0x10000 + 0x4000, 0x8000):   # trimmed, overdumped, too short
            problem = cartridge.gb_problem(gb_rom(1, length))
            self.assertIn('exact size', problem)
            self.assertIn(format(0x10000, ','), problem)

    def test_bad_header_and_unknown_size(self):
        rom = bytearray(gb_rom(1))
        rom[0x14d] ^= 1
        self.assertIn('header', cartridge.gb_problem(bytes(rom)))
        self.assertIn('header', cartridge.gb_problem(b'\xff' * 0x100))
        self.assertIn('unknown ROM size', cartridge.gb_problem(gb_rom(0x20, 0x8000)))

    def test_odd_sizes(self):
        self.assertEqual(cartridge.gb_rom_size(0x52), 72 * 0x4000)
        self.assertIsNone(cartridge.gb_problem(gb_rom(0x52)))

    def test_other_systems_unchecked(self):
        self.assertIsNone(cartridge.game_problem('Game.gg', b'\0' * 100))
        self.assertIsNotNone(cartridge.game_problem('Game.nes', b'\0' * 100))

    def test_replace_refuses_wrong_size(self):
        game = cartridge.Game('Old.gb', gb_rom(1))
        with self.assertRaisesRegex(cartridge.CartError, 'exact size'):
            cart_replacement.replace_game(game, 'New.gb', gb_rom(1, 0x18000))
        self.assertEqual(cart_replacement.replace_game(game, 'New.gb', gb_rom(2)).name, 'Old.gb')

    def test_mtcart_refuses_wrong_size(self):
        with tempfile.TemporaryDirectory() as d:
            good, bad = Path(d, 'Good.gb'), Path(d, 'Trimmed.gb')
            good.write_bytes(gb_rom(1))
            bad.write_bytes(gb_rom(2, 0x18000))
            out = Path(d, 'cart.gb')
            run = subprocess.run([sys.executable, str(MTCART), 'build', str(out), str(good), str(bad)],
                                 capture_output=True, text=True)
            self.assertNotEqual(run.returncode, 0)
            self.assertIn('Trimmed.gb', run.stderr)
            self.assertIn('exact size', run.stderr)
            self.assertFalse(out.exists())
            run = subprocess.run([sys.executable, str(MTCART), 'build', str(out), str(good)],
                                 capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stderr)


if __name__ == '__main__':
    unittest.main()
