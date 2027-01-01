"""PICO-8 carts (.p8, .p8.png) become .p8c files on the way to the card. A stand-in converter and a pretend
release page are used here."""
import hashlib
import shutil
import sys
import tempfile
import unittest
import unittest.mock
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import library  # noqa: E402
import pico8_convert  # noqa: E402

BIOS = b'JUMPP8X1' + bytes(8) + b'P8V1' + b'1.3.0 test'.ljust(28, b'\0') + bytes(range(208)) + b'rest of the BIOS'
FAKE = '''#!%s
import sys
cart, out = sys.argv[1], sys.argv[sys.argv.index('-o') + 1]
assert '--module' in sys.argv and sys.argv[sys.argv.index('--ext') + 1] == 'all'
data = open(cart, 'rb').read()
if data.startswith(b'bad'):
    sys.stderr.write(cart + ": syntax error line 3: 'end' expected\\n"); sys.exit(1)
open(out, 'wb').write(b'module of ' + data)
''' % sys.executable
BACKUPS = 'CHROMAGIC/BACKUPS/PICO8/'


@unittest.skipIf(sys.platform == 'win32', 'the stand-in converter is a script')
class Pico8ConvertTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp()); self.addCleanup(shutil.rmtree, self.tmp)
        self.tools = self.tmp / 'kept' / 'pico8'
        self.page = {'p8c': FAKE.encode(), 'boot.rom': BIOS}
        sha = {k: hashlib.sha256(v).hexdigest() for k, v in self.page.items()}
        for name, value in (('folder', lambda: self.tools), ('BIOS_FILE', ('boot.rom', sha['boot.rom'])),
                            ('TOOL_FILES', {sys.platform: ('p8c', sha['p8c'])})):
            patch = unittest.mock.patch.object(pico8_convert, name, value)
            patch.start(); self.addCleanup(patch.stop)
        self.asked = []
        self.card = self.tmp / 'card'; self.card.mkdir()
        self.src = self.tmp / 'my games'; self.src.mkdir()
        self.log = []

    def download(self, url):
        self.asked.append(url[len(pico8_convert.URL):])
        return self.page[self.asked[-1]]

    def add(self, *sources):
        return library.add_games(library.FolderTarget(self.card), sources or [self.src], log=self.log.append,
                                 download=self.download)

    def test_file(self):
        pico8_convert.prepare(self.download, self.log.append)
        made = pico8_convert.convert_bytes('a.p8', b'abc')
        self.assertEqual(made[:8], BIOS[:8])
        self.assertEqual(made[8:16], (256).to_bytes(4, 'little') + (13).to_bytes(4, 'little'))
        self.assertEqual(made[16:256], BIOS[16:256])
        self.assertEqual(made[256:], b'module of abc')

    def test_names(self):
        for name, want in (('Celeste.p8.png', 'Celeste.p8c'), ('A.B.P8.PNG', 'A.B.p8c'), ('x.p8', 'x.p8c')):
            self.assertTrue(pico8_convert.is_cart(name)); self.assertEqual(pico8_convert.card_name(name), want)
        for name in ('cover.png', 'x.p8c', 'p8.png.txt'):
            self.assertFalse(pico8_convert.is_cart(name))

    def test_add_games_converts_files_and_zips_and_brings_the_bios(self):
        (self.src / 'Celeste.p8.png').write_bytes(b'one'); (self.src / 'Text.p8').write_bytes(b'two')
        (self.src / 'cover.png').write_bytes(b'x'); (self.src / '._Celeste.p8.png').write_bytes(b'x')
        with zipfile.ZipFile(self.src / 'pack.zip', 'w') as z:
            z.writestr('carts/Zipped.p8.png', b'three'); z.writestr('carts/cover.png', b'x')
            z.writestr('__MACOSX/carts/._Zipped.p8.png', b'x')
        text = self.add()
        self.assertIn('Added 3 games. (3 PICO-8)', text)
        self.assertEqual(sorted(p.name for p in (self.card / BACKUPS).iterdir()),
                         ['Celeste.p8c', 'Text.p8c', 'Zipped.p8c'])
        self.assertTrue((self.card / BACKUPS / 'Zipped.p8c').read_bytes().endswith(b'module of three'))
        self.assertEqual((self.card / 'CHROMAGIC/BIOS/pico8.rom').read_bytes(), BIOS)
        self.assertIn('3 were already on the card', self.add())
        self.assertEqual(self.asked, ['p8c', 'boot.rom'])   # once, not again

    def test_subfolders_are_kept(self):
        for rel in ('RPG/Quest.p8.png', 'PICO-8/Puzzle/Gems.p8', 'Loose.p8'):
            (self.src / rel).parent.mkdir(parents=True, exist_ok=True); (self.src / rel).write_bytes(rel.encode())
        self.assertIn('Added 3 games. (3 PICO-8)', self.add())
        root = self.card / BACKUPS
        self.assertEqual(sorted(p.relative_to(root).as_posix() for p in root.rglob('*') if p.is_file()),
                         ['Loose.p8c', 'Puzzle/Gems.p8c', 'RPG/Quest.p8c'])
        self.assertIn('3 were already on the card', self.add())

    def test_a_bios_already_there_is_kept(self):
        folder = self.card / 'CHROMAGIC/BIOS'; folder.mkdir(parents=True); (folder / 'PICO8.ROM').write_bytes(b'mine')
        (self.src / 'a.p8').write_bytes(b'one'); self.add()
        self.assertEqual([(p.name, p.read_bytes()) for p in folder.iterdir()], [('PICO8.ROM', b'mine')])

    def test_one_bad_game_does_not_stop_the_others(self):
        (self.src / 'Broken.p8').write_bytes(b'bad'); (self.src / 'Good.p8').write_bytes(b'ok')
        (self.src / 'Tetris.gb').write_bytes(bytes(0x8000))
        text = self.add()
        self.assertIn('Added 2 games', text); self.assertIn('1 PICO-8 game couldn\'t be converted; the log says why', text)
        self.assertIn("Couldn't convert Broken: syntax error line 3: 'end' expected", self.log)
        self.assertFalse((self.card / BACKUPS / 'Broken.p8c').exists())

    def test_too_big(self):
        pico8_convert.prepare(self.download, self.log.append)
        with unittest.mock.patch.object(pico8_convert, 'MAX_BYTES', 260), self.assertRaisesRegex(ValueError, 'too big'):
            pico8_convert.convert_bytes('a.p8', b'abc')

    def check_no_converter(self, why):
        (self.src / 'a.p8').write_bytes(b'one'); (self.src / 'b.gb').write_bytes(bytes(0x8000))
        text = self.add()
        self.assertIn('Added 1 game', text)
        self.assertIn('1 PICO-8 game couldn\'t be converted: ', text); self.assertIn(why, text)
        self.assertFalse((self.card / 'CHROMAGIC/BIOS').exists())

    def test_no_internet(self):
        self.page.clear(); self.check_no_converter('couldn\'t be downloaded')
        self.assertEqual(self.asked, ['p8c'])

    def test_a_different_file_on_the_page_is_not_used(self):
        self.page['p8c'] += b' '; self.check_no_converter('not the expected file')
        self.assertFalse((self.tools / 'p8c').exists())

    def test_a_damaged_kept_file_is_replaced(self):
        pico8_convert.prepare(self.download, self.log.append); (self.tools / 'p8c').write_bytes(b'cut short')
        self.assertFalse(pico8_convert.available())
        pico8_convert.prepare(self.download, self.log.append)
        self.assertTrue(pico8_convert.available()); self.assertEqual(self.asked, ['p8c', 'boot.rom', 'p8c'])

    def test_a_computer_without_a_converter(self):
        with unittest.mock.patch.object(pico8_convert, 'TOOL_FILES', {}):
            self.check_no_converter('no PICO-8 converter for this kind of computer')

    def test_other_systems_do_not_bring_the_bios(self):
        (self.src / 'b.gb').write_bytes(bytes(0x8000)); self.add()
        self.assertFalse((self.card / 'CHROMAGIC/BIOS').exists()); self.assertEqual(self.asked, [])


if __name__ == '__main__':
    unittest.main()
