"""The mini core's games (.a26 Atari 2600, .hex Arduboy, .ch8 CHIP-8): library folders, the options files
written next to CHIP-8 games (CHIP-8 Archive settings, classic games' controls), and cart support."""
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
import arduboy_art  # noqa: E402
import chip8_archive  # noqa: E402
import chip8_classics  # noqa: E402
import library  # noqa: E402

PONG = bytes(range(64)) * 4


def hex_line(kind, address, data=b''):
    record = bytes([len(data), address >> 8 & 255, address & 255, kind]) + data
    return ':%s%02X\r\n' % (record.hex().upper(), -sum(record) & 255)


def arduboy_hex(size=0x100):
    """An Intel HEX game of size bytes (16 per line), as avr-objcopy writes them."""
    body = bytes((i * 7 + 1) & 255 for i in range(size))
    text = ''.join(hex_line(0, a, body[a:a + 16]) for a in range(0, size, 16)) + hex_line(1, 0)
    return text.encode(), body
PONG_ENTRY = ('pong-test', 'Pong Test', len(PONG), 'schip', 30, 'shift,clip', '#102030', '#F0E0D0')
BRIX = bytes(range(100, 180))
BRIX_ENTRY = ('Brix Test', len(BRIX), 'schip', '--465---')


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
        patcher = unittest.mock.patch.dict(chip8_classics.GAMES, {zlib.crc32(BRIX): BRIX_ENTRY})
        patcher.start(); self.addCleanup(patcher.stop)

    def test_folders_and_names(self):
        self.assertEqual([library.EXTENSIONS[e] for e in ('.a26', '.hex', '.ch8')], ['A26', 'ARDUBOY', 'CH8'])
        self.assertEqual([library.SYSTEM_NAMES[s] for s in ('A26', 'ARDUBOY', 'CH8')],
                         ['Atari 2600', 'Arduboy', 'CHIP-8'])
        self.assertNotIn('.sv', library.EXTENSIONS)   # the Supervision left the core
        self.assertEqual(library.PACKS['A26'], [('atari', 'Atari2600')])
        self.assertEqual(library.PACKS['ARDUBOY'], [(arduboy_art.GROUP, '')])
        self.assertEqual(library.PACKS['CH8'], [])   # CHIP-8 games have no box art

    def test_add_games_sorts_them_and_writes_chip8_options(self):
        src = self.tmp / 'in'; src.mkdir()
        (src / 'Combat.a26').write_bytes(bytes(2048))
        (src / 'Arduventure.hex').write_bytes(arduboy_hex()[0])
        (src / 'Pong.ch8').write_bytes(PONG)
        (src / 'Own Game.ch8').write_bytes(b'\x00\xe0\x12\x00')
        result = library.add_games(library.FolderTarget(self.card), [src], log=lambda *a: None)
        games = self.card / 'CHROMAGIC/BACKUPS'
        self.assertTrue((games / 'A26/Combat.a26').is_file())
        self.assertTrue((games / 'ARDUBOY/Arduventure.hex').is_file())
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
        self.assertEqual(found, ['CHROMAGIC/BACKUPS/A26/Combat.a26', 'CHROMAGIC/BACKUPS/ARDUBOY/Arduventure.hex',
                                 'CHROMAGIC/BACKUPS/CH8/Own Game.ch8', 'CHROMAGIC/BACKUPS/CH8/Pong.ch8'])

    def test_arduboy_package_gives_its_hex(self):
        import zipfile
        text, _ = arduboy_hex()
        package = self.tmp / 'Mystic Balloon.arduboy'
        with zipfile.ZipFile(package, 'w') as z:
            z.writestr('info.json', '{"title": "Mystic Balloon"}')
            z.writestr('MysticBalloon.hex', text)
            z.writestr('banner.png', b'png')
        library.add_games(library.FolderTarget(self.card), [package], log=lambda *a: None)
        self.assertEqual((self.card / 'CHROMAGIC/BACKUPS/ARDUBOY/Mystic Balloon.hex').read_bytes(), text)

    def test_classic_game_gets_its_controls(self):
        src = self.tmp / 'Brix.ch8'; src.write_bytes(BRIX)
        library.add_games(library.FolderTarget(self.card), [src], log=lambda *a: None)
        self.assertEqual((self.card / 'CHROMAGIC/BACKUPS/CH8/Brix.ch8.cfg').read_text(),
                         '# Brix Test: controls for the Chromatic\nplatform=schip\nkeys=--465---\n')

    def test_game_already_on_the_card_gets_its_settings(self):
        games = self.card / 'CHROMAGIC/BACKUPS/CH8'; games.mkdir(parents=True)
        (games / 'Brix.ch8').write_bytes(BRIX)
        (games / 'Pong.ch8').write_bytes(PONG + b'x')   # not the same file: left alone
        src = self.tmp / 'in'; src.mkdir()
        (src / 'Brix.ch8').write_bytes(BRIX); (src / 'Pong.ch8').write_bytes(PONG)
        result = library.add_games(library.FolderTarget(self.card), [src], log=lambda *a: None)
        self.assertIn('keys=--465---', (games / 'Brix.ch8.cfg').read_text())
        self.assertFalse((games / 'Pong.ch8.cfg').exists())
        self.assertIn('2 were already on the card', result)
        self.assertIn('Added CHIP-8 settings (controls, speed) for 1 game already there.', result)
        self.assertEqual((games / 'Brix.ch8').read_bytes(), BRIX)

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

    def test_box_art_skips_chip8(self):
        self.card.joinpath('CHROMAGIC/BACKUPS/CH8').mkdir(parents=True)
        self.card.joinpath('CHROMAGIC/BACKUPS/CH8/Pong.ch8').write_bytes(PONG)
        loads = []
        result = library.get_covers(library.FolderTarget(self.card), log=lambda *a: None,
                                    load_index=lambda *a: loads.append(a))
        self.assertEqual(loads, [])
        self.assertIn('No box art was found for 1 game', result)

    def test_arduboy_cover_comes_from_the_collection(self):
        text, _ = arduboy_hex()
        row = 'Test Game\t%08x\t%d\tPuzzle/Test Game/banner.png' % (zlib.crc32(text), len(text))
        self.card.joinpath('CHROMAGIC/BACKUPS/ARDUBOY').mkdir(parents=True)
        self.card.joinpath('CHROMAGIC/BACKUPS/ARDUBOY/Renamed.hex').write_bytes(text)   # found by checksum
        urls = []
        from PIL import Image
        import io
        png = io.BytesIO(); Image.new('RGB', (128, 64), (255, 255, 255)).save(png, 'PNG')

        def download(url):
            urls.append(url); return png.getvalue()
        with unittest.mock.patch.object(arduboy_art, 'INDEX', row + '\n'):
            result = library.get_covers(library.FolderTarget(self.card), log=lambda *a: None, download=download)
        self.assertEqual(urls, ['https://raw.githubusercontent.com/eried/ArduboyCollection/%s/Puzzle/Test%%20Game/banner.png'
                                % arduboy_art.COMMIT])
        cover = self.card.joinpath('CHROMAGIC/ART/ARDUBOY/Renamed.hex.cma').read_bytes()
        self.assertEqual(len(cover), library.COVER_BYTES)
        self.assertIn('Added box art for 1 game', result)


class ArduboyArtTest(unittest.TestCase):
    def test_index(self):
        rows = [line.split('\t') for line in arduboy_art.INDEX.splitlines()]
        self.assertEqual(len(rows), 354)
        crcs = set()
        for name, crc, size, key in rows:
            self.assertEqual(len(crc), 8, name)
            self.assertTrue(int(size) > 0, name)
            self.assertTrue(key.lower().endswith(('.png', '.jpg', '.gif')), name)
            crcs.add((crc, size))
        self.assertEqual(len(crcs), len(rows))   # one picture per file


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


class Chip8ClassicsTest(unittest.TestCase):
    def test_table(self):
        self.assertEqual(len(chip8_classics.GAMES), 32)
        for crc, (title, size, machine, keys) in chip8_classics.GAMES.items():
            self.assertNotIn(crc, chip8_archive.PROGRAMS, title)   # one options file per game
            self.assertTrue(0 < size <= 0xE00, title)
            self.assertIn(machine, ('', 'schip', 'chip48'), title)
            self.assertTrue(keys == '' or (len(keys) == 8 and set(keys) <= set('0123456789ABCDEF-')), title)
            self.assertTrue(machine or keys, title)

    def test_chip48_is_superchip_quirks_at_chip8_speed(self):
        entry = ('Syzygy Test', len(BRIX), 'chip48', '3678FE-B')
        with unittest.mock.patch.dict(chip8_classics.GAMES, {zlib.crc32(BRIX): entry}):
            self.assertEqual(chip8_classics.options_text(BRIX), '# Syzygy Test: controls for the Chromatic\n'
                             'platform=chip8\nquirks=shift,loadstore,jump,clip\nkeys=3678FE-B\n')
        self.assertIsNone(chip8_classics.options_text(BRIX + b'x'))


class MiniCartTest(unittest.TestCase):
    def test_cart_uses_the_mini_core_with_own_names(self):
        for name, label in (('Combat.a26', 'Atari 2600'), ('Arduventure.hex', 'Arduboy'), ('Pong.ch8', 'CHIP-8')):
            game = cartridge.Game(name, bytes(1024))
            self.assertEqual(game.system, 4)
            self.assertEqual(game.system_name, label)
            cartridge.check_name(name)

    def test_size_limits(self):
        self.assertIsNone(cartridge.game_problem('a.a26', bytes(64 * 1024)))
        self.assertIn('at most 65,536', cartridge.game_problem('a.a26', bytes(64 * 1024 + 1)))
        self.assertIn('Supercharger', cartridge.game_problem('Fireball (USA).a26', bytes(8448)))
        self.assertIn('Supercharger', cartridge.game_problem('Survival Island.a26', bytes(3 * 8448)))
        text, body = arduboy_hex(0x7000)
        self.assertIsNone(cartridge.game_problem('a.hex', text))
        self.assertEqual(cartridge.arduboy_image(text), body)
        self.assertIn('32,768', cartridge.game_problem('a.hex', hex_line(0, 0x7ff8, bytes(16)).encode() +
                                                       hex_line(1, 0).encode()))
        self.assertIn('checksum', cartridge.game_problem('a.hex', b':10000000' + b'00' * 16 + b'01\n:00000001FF\n'))
        self.assertIn('end record', cartridge.game_problem('a.hex', hex_line(0, 0, bytes(16)).encode()))
        self.assertIn('not an Arduboy game', cartridge.game_problem('a.hex', b'hello\n'))
        # linear address records (04) and start addresses (03, 05) as other tools write them
        extended = (hex_line(4, 0, b'\x00\x00') + hex_line(0, 0x10, b'\xaa') + hex_line(5, 0, bytes(4)) +
                    hex_line(1, 0)).encode()
        self.assertEqual(cartridge.arduboy_image(extended), b'\xff' * 16 + b'\xaa')
        self.assertIsNone(cartridge.game_problem('a.ch8', bytes(0xE00)))
        self.assertIsNotNone(cartridge.game_problem('a.ch8', bytes(0xE01)))
        self.assertEqual(cartridge.game_problem('a.ch8', b''), 'the file is empty')

    def test_states_only_no_battery_save(self):
        game = cartridge.Game('Combat.a26', bytes(2048))
        self.assertEqual(cartridge.save_bytes(game), 3 * 20480)   # 64 + 17 KiB, in 4 KiB clusters

    def test_replacement_keeps_the_system(self):
        for ext in ('.a26', '.hex', '.ch8'):
            self.assertEqual([k for k in cart_replacement.SAME_KIND if ext in k], [{ext}])
        game = cartridge.Game('Combat.a26', bytes(2048))
        with self.assertRaises(cartridge.CartError):
            cart_replacement.replace_game(game, 'Pong.ch8', PONG)
        with self.assertRaisesRegex(cartridge.CartError, 'Atari 2600'):
            cart_replacement.replace_game(game, 'Big.a26', bytes(64 * 1024 + 1))
        self.assertEqual(cart_replacement.replace_game(game, 'Other.a26', bytes(4096)).data, bytes(4096))


if __name__ == '__main__':
    unittest.main()
