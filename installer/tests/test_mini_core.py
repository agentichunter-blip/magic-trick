"""The mini core's games (.a26 Atari 2600, .sv Supervision, .ch8 CHIP-8): library folders, the CHIP-8 Archive
options files written next to CHIP-8 games, and cart support."""
import shutil
import sys
import tempfile
import unittest
import unittest.mock
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import cart_replacement  # noqa: E402
import cartridge  # noqa: E402
import chip8_archive  # noqa: E402
import library  # noqa: E402

PONG = bytes(range(64)) * 4
PONG_ENTRY = ('pong-test', 'Pong Test', len(PONG), 'schip', 30, 'shift,clip', '#102030', '#F0E0D0')


def offline(url, *args, **kwargs):
    raise OSError('offline in tests')


class MiniLibraryTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp()); self.addCleanup(shutil.rmtree, self.tmp)
        self.card = self.tmp / 'card'; self.card.mkdir()
        patcher = unittest.mock.patch.object(library, 'fetch', offline)
        patcher.start(); self.addCleanup(patcher.stop)
        patcher = unittest.mock.patch.dict(chip8_archive.PROGRAMS, {zlib.crc32(PONG): PONG_ENTRY})
        patcher.start(); self.addCleanup(patcher.stop)

    def test_folders_and_names(self):
        self.assertEqual([library.EXTENSIONS[e] for e in ('.a26', '.sv', '.ch8')], ['A26', 'SV', 'CH8'])
        self.assertEqual([library.SYSTEM_NAMES[s] for s in ('A26', 'SV', 'CH8')],
                         ['Atari 2600', 'Supervision', 'CHIP-8'])
        for system in ('A26', 'SV', 'CH8'):
            self.assertEqual(library.PACKS[system], [])   # no box art catalogue

    def test_add_games_sorts_them_and_writes_chip8_options(self):
        src = self.tmp / 'in'; src.mkdir()
        (src / 'Combat.a26').write_bytes(bytes(2048))
        (src / 'Crystball.sv').write_bytes(bytes(32768))
        (src / 'Pong.ch8').write_bytes(PONG)
        (src / 'Own Game.ch8').write_bytes(b'\x00\xe0\x12\x00')
        result = library.add_games(library.FolderTarget(self.card), [src], log=lambda *a: None)
        games = self.card / 'CHROMAGIC/BACKUPS'
        self.assertTrue((games / 'A26/Combat.a26').is_file())
        self.assertTrue((games / 'SV/Crystball.sv').is_file())
        self.assertEqual((games / 'CH8/Pong.ch8').read_bytes(), PONG)
        self.assertEqual((games / 'CH8/Pong.ch8.cfg').read_text(), (
            '# Pong Test, from the CHIP-8 Archive (CC0)\nplatform=schip\nipf=30\nquirks=shift,clip\n'
            'colors=#102030,#F0E0D0\n'))
        self.assertFalse((games / 'CH8/Own Game.ch8.cfg').exists())   # not an archive program: firmware defaults
        self.assertIn('Added 4 games', result)
        self.assertIn('1 Atari 2600', result)
        self.assertIn('2 CHIP-8', result)
        # The options file isn't a game; the games are.
        found = sorted(p for p, _, _ in library.card_games(library.FolderTarget(self.card)))
        self.assertEqual(found, ['CHROMAGIC/BACKUPS/A26/Combat.a26', 'CHROMAGIC/BACKUPS/CH8/Own Game.ch8',
                                 'CHROMAGIC/BACKUPS/CH8/Pong.ch8', 'CHROMAGIC/BACKUPS/SV/Crystball.sv'])

    def test_existing_options_file_is_kept(self):
        path = self.card / 'CHROMAGIC/BACKUPS/CH8/Pong.ch8.cfg'
        path.parent.mkdir(parents=True); path.write_text('ipf=99\n')
        src = self.tmp / 'Pong.ch8'; src.write_bytes(PONG)
        library.add_games(library.FolderTarget(self.card), [src], log=lambda *a: None)
        self.assertEqual(path.read_text(), 'ipf=99\n')

    def test_remove_takes_the_options_file_too(self):
        games = self.card / 'CHROMAGIC/BACKUPS/CH8'; games.mkdir(parents=True)
        (games / 'Pong.ch8').write_bytes(PONG); (games / 'Pong.ch8.cfg').write_text('ipf=30\n')
        (games / 'Pong.state').write_bytes(b'x')
        library.remove_games(library.FolderTarget(self.card), ['CHROMAGIC/BACKUPS/CH8/Pong.ch8'], log=lambda *a: None)
        self.assertEqual(sorted(p.name for p in games.iterdir()), ['Pong.state'])

    def test_box_art_skips_the_mini_systems(self):
        self.card.joinpath('CHROMAGIC/BACKUPS/A26').mkdir(parents=True)
        self.card.joinpath('CHROMAGIC/BACKUPS/A26/Combat.a26').write_bytes(bytes(2048))
        loads = []
        result = library.get_covers(library.FolderTarget(self.card), log=lambda *a: None,
                                    load_index=lambda *a: loads.append(a))
        self.assertEqual(loads, [])
        self.assertIn('No box art was found for 1 game', result)


class Chip8ArchiveTest(unittest.TestCase):
    def test_table(self):
        self.assertEqual(len(chip8_archive.PROGRAMS), 76)   # 50 CHIP-8 + 26 SUPER-CHIP; XO-CHIP left out
        quirks = {'shift', 'loadstore', 'jump', 'logic', 'clip', 'vblank'}
        for crc, (key, title, size, platform, ipf, names, bg, fg) in chip8_archive.PROGRAMS.items():
            self.assertIn(platform, ('chip8', 'schip'), key)
            self.assertTrue(0 < size <= 0xE00, key)
            self.assertTrue(0 < ipf <= 1000, key)
            self.assertTrue(names == 'none' or set(names.split(',')) <= quirks, key)
            for colour in (bg, fg):
                self.assertTrue(colour == '' or (len(colour) == 7 and colour[0] == '#'), key)

    def test_size_must_match_too(self):
        with unittest.mock.patch.dict(chip8_archive.PROGRAMS, {zlib.crc32(PONG): PONG_ENTRY}):
            self.assertIsNotNone(chip8_archive.lookup(PONG))
            bad = dict(chip8_archive.PROGRAMS)
            bad[zlib.crc32(PONG)] = PONG_ENTRY[:2] + (len(PONG) + 1,) + PONG_ENTRY[3:]
            with unittest.mock.patch.dict(chip8_archive.PROGRAMS, bad):
                self.assertIsNone(chip8_archive.options_text(PONG))

    def test_colour_names_and_short_hex(self):
        self.assertEqual(chip8_archive._color('#640'), '#664400')
        self.assertEqual(chip8_archive._color('hotpink'), '#FF69B4')
        self.assertEqual(chip8_archive._color('#abcdef'), '#ABCDEF')
        self.assertEqual(chip8_archive._color('rebeccapurple'), '')

    def test_no_colours_leaves_the_line_out(self):
        entry = PONG_ENTRY[:6] + ('', '')
        with unittest.mock.patch.dict(chip8_archive.PROGRAMS, {zlib.crc32(PONG): entry}):
            self.assertNotIn('colors=', chip8_archive.options_text(PONG))


class MiniCartTest(unittest.TestCase):
    def test_cart_uses_the_mini_core_with_own_names(self):
        for name, label in (('Combat.a26', 'Atari 2600'), ('Crystball.sv', 'Supervision'), ('Pong.ch8', 'CHIP-8')):
            game = cartridge.Game(name, bytes(1024))
            self.assertEqual(game.system, 4)
            self.assertEqual(game.system_name, label)
            cartridge.check_name(name)

    def test_size_limits(self):
        self.assertIsNone(cartridge.game_problem('a.a26', bytes(64 * 1024)))
        self.assertIn('at most 65,536', cartridge.game_problem('a.a26', bytes(64 * 1024 + 1)))
        self.assertIsNone(cartridge.game_problem('a.sv', bytes(512 * 1024)))
        self.assertIsNotNone(cartridge.game_problem('a.sv', bytes(512 * 1024 + 1)))
        self.assertIsNone(cartridge.game_problem('a.ch8', bytes(0xE00)))
        self.assertIsNotNone(cartridge.game_problem('a.ch8', bytes(0xE01)))
        self.assertEqual(cartridge.game_problem('a.ch8', b''), 'the file is empty')

    def test_states_only_no_battery_save(self):
        game = cartridge.Game('Combat.a26', bytes(2048))
        self.assertEqual(cartridge.save_bytes(game), 3 * 20480)   # 64 + 17 KiB, in 4 KiB clusters

    def test_replacement_keeps_the_system(self):
        for ext in ('.a26', '.sv', '.ch8'):
            self.assertEqual([k for k in cart_replacement.SAME_KIND if ext in k], [{ext}])
        game = cartridge.Game('Combat.a26', bytes(2048))
        with self.assertRaises(cartridge.CartError):
            cart_replacement.replace_game(game, 'Pong.ch8', PONG)
        with self.assertRaisesRegex(cartridge.CartError, 'Atari 2600'):
            cart_replacement.replace_game(game, 'Big.a26', bytes(64 * 1024 + 1))
        self.assertEqual(cart_replacement.replace_game(game, 'Other.a26', bytes(4096)).data, bytes(4096))


if __name__ == '__main__':
    unittest.main()
