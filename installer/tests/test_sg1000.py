"""SG-1000 games (.sg): their own library folder and box art catalogue, the Game Gear core on a cart."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import cart_replacement  # noqa: E402
import cartridge  # noqa: E402
import library  # noqa: E402


class Sg1000Test(unittest.TestCase):
    def test_library_folder_and_art(self):
        self.assertEqual(library.EXTENSIONS['.sg'], 'SG')
        self.assertEqual(library.SYSTEM_NAMES['SG'], 'SG-1000')
        self.assertEqual(library.PACKS['SG'], [('sega', 'SG-1000')])

    def test_pico8_folder(self):
        self.assertEqual(library.EXTENSIONS['.p8c'], 'PICO8')
        self.assertEqual(library.SYSTEM_NAMES['PICO8'], 'PICO-8')
        self.assertEqual(library.PACKS['PICO8'], [])   # no box art

    def test_neo_geo_pocket_folder(self):
        self.assertEqual([library.EXTENSIONS[e] for e in ('.ngp', '.ngc')], ['NGP', 'NGP'])
        self.assertEqual(library.SYSTEM_NAMES['NGP'], 'Neo Geo Pocket')
        self.assertEqual(library.PACKS['NGP'][0], ('snk', 'NeoGeoPocket-Color'))

    def test_cart_uses_game_gear_core_with_own_name(self):
        game = cartridge.Game('Zaxxon (Japan).sg', bytes(32768))
        self.assertEqual(game.system, 1)
        self.assertEqual(game.system_name, 'SG-1000')
        self.assertEqual(cartridge.Game('Sonic.sms', bytes(8192)).system_name, 'Master System')
        cartridge.check_name('Zaxxon (Japan).sg')

    def test_replacement_keeps_the_mode(self):
        kinds = [k for k in cart_replacement.SAME_KIND if '.sg' in k]
        self.assertEqual(kinds, [{'.sg'}])


if __name__ == '__main__':
    unittest.main()
