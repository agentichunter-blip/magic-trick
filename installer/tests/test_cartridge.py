import struct, tempfile, time, unittest
from pathlib import Path
import cartridge as c
from unittest.mock import Mock, patch

CAP = 2 << 20


def gb_rom(size=0x40000, title=b'MR.TETRIS', color=0xc0):
    rom = bytearray(b'\x5a' * size)
    rom[0x134:0x134 + len(title)] = title
    rom[0x134 + len(title):0x143] = b'\0' * (0x143 - 0x134 - len(title))
    rom[0x143] = color
    rom[0x147] = 0x1b
    rom[0x148] = (size // 0x8000).bit_length() - 1
    rom[0x149] = 3
    rom[0x14d] = (-sum(rom[0x134:0x14d]) - (0x14d - 0x134)) & 0xff
    return bytes(rom)


def game(name, size, fill):
    return c.Game(name, bytes([fill]) * size)


def cart_with(rom, cap=CAP):
    return rom + b'\xff' * (cap - len(rom))


def v1_image(rom, games, cap=CAP):
    """A version 1 cart as the console's cartadd leaves it."""
    image = bytearray(cart_with(rom, cap))
    d = len(rom)
    block = bytearray(b'\xff' * c.BLOCK)
    block[:16] = c.DIR1_MAGIC
    offset = d + c.BLOCK
    for i, g in enumerate(games):
        slot = bytearray(c.SLOT1_SIZE)
        slot[0:4] = c.ENTRY1_MAGIC
        slot[4] = g.system
        slot[5:8] = b'\xff\xff\xff'
        slot[8:20] = struct.pack('<III', offset, len(g.data), c.crc32(g.data))
        raw = g.name.encode()
        slot[24:24 + len(raw)] = raw
        slot[20:24] = struct.pack('<I', c.crc32(bytes(slot)))
        block[c.SLOT1_BASE + i * c.SLOT1_SIZE:c.SLOT1_BASE + (i + 1) * c.SLOT1_SIZE] = slot
        image[offset:offset + len(g.data)] = g.data
        offset = (offset + len(g.data) + c.BLOCK - 1) // c.BLOCK * c.BLOCK
    image[d:d + c.BLOCK] = block
    return bytes(image)


class CartridgeTest(unittest.TestCase):
    def test_nes_and_sms_games(self):
        nrom = b'NES\x1a\x02\x01\x01\x00' + bytes(8) + bytes(32768 + 8192)
        self.assertIsNone(c.nes_problem(nrom))
        self.assertEqual(c.Game('Nes15.nes', nrom).system, 3)
        self.assertEqual(c.Game('Chase.sms', bytes(0x20000)).system, 1)
        self.assertEqual(c.Game('Chase.SMS', bytes(0x20000)).system_name, 'Master System')
        self.assertEqual(c.Game('Sonic.gg', bytes(0x20000)).system_name, 'Game Gear')
        self.assertEqual(c.Game('Nes15.nes', nrom).system_name, 'NES')
        self.assertIn('mapper 5', c.nes_problem(b'NES\x1a\x10\x10\x50\x00' + bytes(8) + bytes(0x60000)))
        self.assertIn('shorter', c.nes_problem(nrom[:-1]))
        self.assertIn('no iNES', c.nes_problem(bytes(64)))
        # UNROM 512 and Action 53 run; NES 2.0 headers asking for 32 KB of CHR RAM don't.
        unrom512 = b'NES\x1a\x20\x00\xe0\x18' + bytes(8) + bytes(0x80000)
        self.assertIsNone(c.nes_problem(unrom512))
        self.assertIsNone(c.nes_problem(b'NES\x1a\x20\x00\xc0\x10' + bytes(8) + bytes(0x80000)))
        big = bytearray(unrom512); big[11] = 0x09
        self.assertIn('32 KB of CHR RAM', c.nes_problem(bytes(big)))
        self.assertIn('mapper 34', c.nes_problem(b'NES\x1a\x08\x00\x20\x20' + bytes(8) + bytes(0x20000)))
        # 8 KiB battery save + three 21 KiB states, in 4 KiB clusters
        self.assertEqual(c.save_bytes(c.Game('Nes15.nes', nrom)), 8192 + 3 * 24576)

    def test_reads_version_1_and_own_game(self):
        rom = gb_rom()
        games = [game('Shinobi.gg', 0x40000, 1), game('Golf.lnx', 0x20000, 2)]
        cart = c.parse(v1_image(rom, games))
        self.assertEqual((cart.version, cart.own_title, cart.own_size, cart.dedicated), (1, 'MR.TETRIS', 0x40000, False))
        self.assertEqual([g.name for g in cart.games], ['Shinobi.gg', 'Golf.lnx'])
        self.assertEqual(cart.games[0].data, games[0].data)

    def test_conversion_keeps_own_game_and_rewrites_one_block(self):
        rom = gb_rom()
        games = [game('Shinobi.gg', 0x40000, 1), game('Golf.lnx', 0x20000, 2)]
        current = v1_image(rom, games)
        target = c.build(CAP, c.parse(current).games, own_image=current)
        self.assertEqual(target[:len(rom)], rom)
        steps = c.plan(current, target)
        self.assertTrue(all(s[0] == 'keep' for s in steps if s[1] < len(rom)))
        self.assertEqual([s[1] for s in steps if s[0] != 'keep'], [0x40000])
        back = c.parse(target)
        self.assertEqual((back.version, back.own_title), (2, 'MR.TETRIS'))
        self.assertEqual([g.data for g in back.games], [g.data for g in games])

    def test_more_than_ten_games_and_box_art(self):
        art = b'CMAR' + bytes(c.ART_SIZE - 4)
        games = [c.Game('Game %02d.gg' % i, bytes([i]) * 0x8000, art if i % 2 else None) for i in range(30)]
        image = c.build(CAP, games, dedicated=True)
        cart = c.parse(image)
        self.assertTrue(cart.dedicated)
        self.assertEqual(len(cart.games), 30)
        self.assertEqual(cart.games[3].art, art)
        self.assertIsNone(cart.games[4].art)
        self.assertTrue(c.header_ok(image))
        self.assertEqual(image[0x134:0x13f], b'MAGIC TRICK')

    def test_full_cart_and_names(self):
        with self.assertRaises(c.CartFull):
            c.build(CAP, [game('Big.gg', 0x200000, 1)], dedicated=True)
        with self.assertRaises(c.CartError):
            c.build(CAP, [game('A.gg', 64, 1), game('a.GG', 64, 2)], dedicated=True)
        with self.assertRaises(c.CartError):
            c.build(CAP, [game('notes.txt', 64, 1)], dedicated=True)
        long = 'X' * 90 + ' (USA).gg'
        self.assertTrue(c.short_name(long).endswith('.gg'))
        self.assertLess(len(c.short_name(long).encode()), c.NAME_SIZE)

    def test_plan_programs_without_erase_when_only_adding(self):
        rom = gb_rom()
        first = c.build(CAP, [game('A.gg', 0x8000, 1)], own_image=cart_with(rom))
        # Same layout with free space programmed: only clears bits, so no erase.
        target = bytearray(first)
        target[0x1f0000:0x1f0400] = b'\x00' * 0x400
        steps = c.plan(first, bytes(target))
        self.assertEqual([(s[0], s[1]) for s in steps if s[0] != 'keep'], [('program', 0x1f0000)])
        self.assertEqual(c.plan_bytes(steps), 0x400)

    def test_usage_and_store_budget(self):
        games = [game('A.gg', 0x40000, 1), game('B.lnx', 0x20000, 2), c.Game('C.gb', gb_rom(0x8000, b'C'))]
        parts, used = c.usage(CAP, games, own=0x40000)
        self.assertEqual(used + parts[-1][2], CAP)
        _, store = c.store_usage(games)
        gg = 32768 + 3 * c._cluster(64 + c.GG_STATE)
        self.assertEqual(c.save_bytes(games[0]), gg)
        self.assertGreater(store, gg + c.save_bytes(games[1]))


def ngp_game(size=0x80000):
    head = b' LICENSED BY SNK CORPORATION' + bytes([0x40, 0, 0x20, 0]) + bytes(4) + b'TEST GAME   '
    return head + bytes([7]) * (size - len(head))


def ngp_bios():
    data = bytearray(b'\x5a' * 65536)
    data[0xff00:0xff20] = bytes([0, 0x20, 0xff, 0]) * 8
    return bytes(data)


class AtariNgpTest(unittest.TestCase):
    def test_atari_games(self):
        self.assertEqual((c.Game('A.a78', b'x').system, c.Game('A.a78', b'x').system_name), (5, 'Atari 7800'))
        self.assertEqual(c.Game('A.A52', b'x').system_name, 'Atari 5200')
        header = b'\3ATARI7800' + bytes(118)
        for name, data, ok in (('A.a78', bytes(0x8000), True), ('A.a78', header + bytes(0x100000), True),
                               ('A.a78', bytes(0x100080), False), ('A.a78', header, False), ('A.a78', b'', False),
                               ('A.a52', bytes(40960), True), ('A.a52', bytes(0x4000), True), ('A.a52', bytes(5000), False)):
            self.assertEqual(c.game_problem(name, data) is None, ok, (name, len(data)))
        self.assertEqual(c.save_bytes(c.Game('A.a78', bytes(0x8000))), 3 * 32768)

    def test_neo_geo_pocket_games_and_bios(self):
        self.assertIsNone(c.game_problem('G.ngp', ngp_game()))
        self.assertIsNotNone(c.game_problem('G.ngc', bytes(0x80000)))
        self.assertIsNone(c.ngp_bios_problem(ngp_bios()))
        self.assertIsNotNone(c.ngp_bios_problem(bytes(65536)))
        self.assertIsNotNone(c.ngp_bios_problem(ngp_bios()[:-1]))
        self.assertIsNotNone(c.ngp_bios_problem(ngp_game()))
        game, bios = c.Game('G.ngc', ngp_game()), c.Game(c.NGP_BIOS_NAME, ngp_bios())
        self.assertTrue(c.needs_ngp_bios([game]))
        self.assertFalse(c.needs_ngp_bios([game, bios]))
        self.assertFalse(c.needs_ngp_bios([c.Game('A.gg', b'x')]))
        self.assertEqual(c.playable([game, bios]), [game])
        self.assertEqual(c.game_title([game.name, bios.name]), 'G')   # one game: it starts at power-on
        self.assertEqual(c.save_bytes(bios), 0)
        cart = c.parse(c.build(CAP, [game, bios], dedicated=True))
        self.assertEqual([(g.name, g.data, g.system) for g in cart.games],
                         [(game.name, game.data, 6), (bios.name, bios.data, 6)])
        self.assertEqual(bios.system_name, 'NGP BIOS')


def pico8_game(size=5000, version=b'P8V11.3.0 e8c2d88 2026-12-15'):
    head = bytearray(256)
    head[4:8], head[8:12], head[12:16] = b'P8X1', (256).to_bytes(4, 'little'), (size - 256).to_bytes(4, 'little')
    head[16:16 + len(version)] = version
    return bytes(head) + b'\3' * (size - 256)


class Pico8Test(unittest.TestCase):
    def editor(self, games=()):
        import app, queue
        e = app.App.__new__(app.App)
        e.cart, e.events, e.cart_note, e.draw_cart = {'games': list(games)}, queue.Queue(), Mock(), Mock()
        e.cart_is_first = lambda data: False
        return app, e

    def test_checks(self):
        self.assertIsNone(c.game_problem('G.p8c', pico8_game()))
        for bad in (b'', bytes(5000), pico8_game()[:-1], pico8_game(version=b'P8V11.2.0'), pico8_game((4 << 20) + 1)):
            self.assertIsNotNone(c.game_problem('G.p8c', bad))
        game, bios = c.Game('G.p8c', pico8_game()), c.Game(c.PICO8_BIOS_NAME, b'b' * 3000)
        self.assertEqual((game.system, game.system_name, bios.system_name), (7, 'PICO-8', 'PICO-8 BIOS'))
        self.assertTrue(c.needs_pico8_bios([game])); self.assertFalse(c.needs_pico8_bios([game, bios]))
        ngp = c.Game(c.NGP_BIOS_NAME, ngp_bios())
        self.assertEqual(c.drop_unused_bios([game, bios, ngp]), [game, bios])
        self.assertEqual(c.game_title([game.name, bios.name]), 'G')
        self.assertEqual(c.save_bytes(game), 4096); self.assertEqual(c.save_bytes(bios), 0)
        cart = c.parse(c.build(CAP, [game, bios], dedicated=True))
        self.assertEqual([(g.name, g.data, g.system) for g in cart.games], [(g.name, g.data, 7) for g in (game, bios)])

    def test_adding_converts_and_brings_the_bios_once(self):
        app, e = self.editor()
        import library, pico8_convert as p8
        carts = [('A.p8c', p8.Cart('A.p8'), 1), ('Bad.p8c', p8.Cart('Bad.p8'), 1), ('B.p8c', pico8_game, 1), ('S.sms', lambda: b's' * 4096, 4096)]
        def convert(name):
            if name == 'Bad.p8':
                raise p8.ConvertError('no code')
            return pico8_game(6000)
        with patch.object(app, 'ask_open_filenames', return_value=['x']), patch.object(library, 'collect_games', return_value=carts), \
                patch.object(p8, 'prepare') as prepare, patch.object(p8, 'convert', convert), patch.object(p8, 'available', return_value=True), \
                patch.object(p8, 'bios', return_value=b'bios'), patch.object(app, 'messagebox') as box:
            for _ in range(2):
                e.cart_add_games(); self.assertTrue(e.cart_adding)
                self.assertEqual(e.events.get(timeout=10)[0], 'cart_art'); e.cart_art_done()
        self.assertEqual([g.name for g in e.cart['games']], ['A.p8c', 'B.p8c', 'S.sms', c.PICO8_BIOS_NAME])
        self.assertIn('no code', box.showinfo.call_args_list[0].args[1]); self.assertFalse(e.cart_adding)
        self.assertEqual(prepare.call_count, 2)

    def test_without_the_converter_only_prepared_games_are_added(self):
        app, e = self.editor()
        import library, pico8_convert as p8
        with patch.object(p8, 'prepare', side_effect=p8.ConvertError('offline')), patch.object(p8, 'available', return_value=False), \
                patch.object(app, 'messagebox') as box:
            e.cart_prepare_pico8([('A.p8c', p8.Cart('A.p8'), 1), ('B.p8c', pico8_game, 1)])
            e.events.get(timeout=10); e.cart_art_done()
        self.assertEqual([g.name for g in e.cart['games']], ['B.p8c'])
        self.assertIn('offline', box.showinfo.call_args.args[1]); self.assertTrue(c.needs_pico8_bios(e.cart['games']))


class OwnGameTest(unittest.TestCase):
    def test_replace_own_game(self):
        tetris, other = gb_rom(), gb_rom(0x20000, b'POCKET', 0x80)
        current = c.build(CAP, [game('A.gg', 0x8000, 1)], own_image=cart_with(tetris))
        image, title, notes = c.own_game(other)
        self.assertEqual((title, len(image), notes), ('POCKET', 0x20000, []))   # MBC5 (0x1b), 32 KiB save: fine
        target = c.build(CAP, [game('A.gg', 0x8000, 1)], own_image=image)
        cart = c.parse(target)
        self.assertEqual((cart.own_title, cart.own_size, [g.name for g in cart.games]), ('POCKET', 0x20000, ['A.gg']))
        self.assertEqual(target[:0x20000], other)
        self.assertNotEqual(c.plan(current, target)[0][0], 'keep')   # block 0 now changes

    def test_own_game_warnings(self):
        rom = bytearray(gb_rom(0x8000, b'OLD'))
        rom[0x147], rom[0x149] = 0x03, 4          # MBC1, 128 KiB save
        rom[0x14d] = (-sum(rom[0x134:0x14d]) - (0x14d - 0x134)) & 0xff
        _, _, notes = c.own_game(bytes(rom))
        self.assertEqual(len(notes), 2)
        self.assertIn('MBC1', notes[0]); self.assertIn('128 KB', notes[1])
        with self.assertRaises(c.CartError):
            c.own_game(b'\0' * 0x8000)           # no valid header
        short = gb_rom(0x40000)[:0x30000]         # shorter than its header says: padded
        self.assertEqual(len(c.own_game(short)[0]), 0x40000)


class OwnArtTest(unittest.TestCase):
    def test_own_game_art_round_trip(self):
        art = b'CMAR' + bytes(range(256)) * 40
        games = [game('A.gg', 0x8000, 1), c.Game('B.lnx', b'\2' * 0x8000, b'CMAR' + bytes(100))]
        image = c.build(CAP, games, own_image=cart_with(gb_rom()), own_art=art)
        cart = c.parse(image)
        self.assertEqual((cart.own_title, cart.own_art), ('MR.TETRIS', art))
        self.assertEqual([g.data for g in cart.games], [g.data for g in games])
        self.assertEqual(c.parse(c.build(CAP, games, own_image=image)).own_art, None)   # dropped when not passed
        parts, used = c.usage(CAP, games, own=0x40000, own_art=art)
        self.assertEqual(used, len(image.rstrip(b'\xff')) + (-len(image.rstrip(b'\xff'))) % c.BLOCK)

    def test_own_art_needs_its_check(self):
        art = b'CMAR' + bytes(64)
        image = bytearray(c.build(CAP, [game('A.gg', 0x8000, 1)], own_image=cart_with(gb_rom()), own_art=art))
        d = 0x40000
        image[d + c.OWN_ART_AT + 4] ^= 1        # size changed, check no longer matches
        self.assertIsNone(c.parse(bytes(image)).own_art)
        self.assertEqual(len(c.parse(bytes(image)).games), 1)   # the games are unaffected
        ded = c.build(CAP, [game('A.gg', 0x8000, 1)], dedicated=True, own_art=art)
        self.assertIsNone(c.parse(ded).own_art)  # a Magic Trick cart has no own game


class FakeWifi:
    """Wi-Fi Files' /api/cart routes over a bytearray cart."""
    def __init__(self, image, sector=None):
        self.cart, self.calls = bytearray(image), []
        self.save = bytearray(b'\x5a' * 32768)
        self.sector = sector   # None: firmware before "sector"; else the chip's largest erase sector

    def _request(self, method, route, body=None, headers=None, timeout=None):
        import json, urllib.parse
        path, _, query = route.partition('?')
        q = {k: int(v[0]) for k, v in urllib.parse.parse_qs(query).items()}
        self.calls.append((method, path, q.get('offset'), len(body or b'')))
        if path == 'cart/open':
            reply = {'capacity': len(self.cart), 'save': len(self.save)}
            if self.sector is not None:
                reply['sector'] = self.sector
            return json.dumps(reply).encode()
        if path == 'cart/save' and method == 'GET':
            return bytes(self.save[q['offset']:q['offset'] + q['length']])
        if path == 'cart/save' and method == 'PUT':
            self.save[q['offset']:q['offset'] + len(body)] = body
            return b'{"ok":true}'
        if path == 'cart/read':
            return bytes(self.cart[q['offset']:q['offset'] + q['length']])
        if path == 'cart/crc':
            return json.dumps({'crc32': '%08x' % c.crc32(bytes(self.cart[q['offset']:q['offset'] + q['length']]))}).encode()
        if path == 'cart/erase':   # as CartStore_FlashErase: whole sectors, refused if they'd clear data outside
            o, n = q['offset'], q.get('length', c.ERASE_BLOCK)
            sector = max(c.ERASE_BLOCK, self.sector or 0)
            first, last = o - o % sector, -(-(o + n) // sector) * sector
            if any(b != 0xff for b in self.cart[first:o] + self.cart[o + n:last]):
                raise c.CartError('Cartridge error ESP_ERR_INVALID_SIZE.')
            self.cart[first:last] = b'\xff' * (last - first)
            return b'{"ok":true}'
        if path == 'cart/write':
            o = q['offset']
            assert all(old & new == new for old, new in zip(self.cart[o:o + len(body)], body)), 'programs only clear bits'
            self.cart[o:o + len(body)] = body
            return b'{"ok":true}'
        if path == 'cart/close':
            return json.dumps({'games': len(c.parse(bytes(self.cart)).games)}).encode()
        raise AssertionError(route)


class WifiCartTest(unittest.TestCase):
    def test_read_and_write_over_wifi(self):
        rom = gb_rom()
        current = c.build(CAP, [game('A.gg', 0x8000, 1)], own_image=cart_with(rom))
        fake = FakeWifi(current)
        cart = c.CartWifi(fake)
        self.assertEqual((cart.capacity, cart.read()), (CAP, current))
        target = c.build(CAP, [game('A.gg', 0x8000, 1), game('B.lnx', 0x30000, 2)], own_image=current)
        cart.write(current, target)
        self.assertEqual(bytes(fake.cart), target)
        writes = [x for x in fake.calls if x[1] == 'cart/write']
        self.assertTrue(writes and all(n <= cart.run_limit and n % c.BLOCK == 0 for *_, n in writes))
        self.assertLess(len(writes), c.plan_bytes(c.plan(current, target)) // c.BLOCK)   # batched
        self.assertEqual((cart.save_size, cart.read_save()), (32768, b'\x5a' * 32768))
        cart.write_save(b'\xff' * 32768)
        self.assertEqual(bytes(fake.save), b'\xff' * 32768)
        self.assertEqual(cart.close(), 2)

    def test_128k_sectors_erase_whole_sectors(self):
        """A chip with 128 KiB sectors (ChisFlash-MBC5 MAX, S29GL256N): a change in one half of a sector
        must not lose the other half, and erases go by whole sectors."""
        rom = gb_rom()
        current = c.build(CAP, [game('A.gg', 0x30000, 1), game('B.gg', 0x30000, 2)], own_image=cart_with(rom))
        info = c.parse(current)
        target = c.build(CAP, [info.games[0], game('C.gg', 0x30000, 3)], own_image=current)
        fake = FakeWifi(current, sector=0x20000)
        cart = c.CartWifi(fake)
        self.assertEqual(cart.erase_block, 0x20000)
        steps = cart.write(current, target)
        self.assertEqual(bytes(fake.cart), target)
        erases = [x for x in fake.calls if x[1] == 'cart/erase']
        self.assertTrue(erases and all(o % 0x20000 == 0 for _, _, o, _ in erases))
        self.assertTrue(any(s[0] == 'erase' for s in steps))
        # An installer that plans by 64 KiB is refused before anything is erased.
        old = FakeWifi(current, sector=0x20000)
        cart = c.CartWifi(old)
        cart.erase_block = c.ERASE_BLOCK
        with self.assertRaises(c.CartError):
            cart.write(current, target)
        self.assertEqual(bytes(old.cart), current)

    def test_sector_sizes(self):
        self.assertEqual([c.erase_block_for(s) for s in (None, 0, 0x2000, 0x10000, 0x20000, 0x40000)],
                         [0x10000] * 4 + [0x20000, 0x40000])
        for bad in (0x30000, 0x80000):
            with self.assertRaises(c.CartError):
                c.erase_block_for(bad)

    def test_changed_cart_is_refused(self):
        rom = gb_rom()
        current = c.build(CAP, [game('A.gg', 0x8000, 1)], own_image=cart_with(rom))
        fake = FakeWifi(current)
        fake.cart[0x150] ^= 0xff
        with self.assertRaises(c.CartError):
            c.CartWifi(fake).write(current, c.build(CAP, [], own_image=current))
        self.assertFalse([x for x in fake.calls if x[1] in ('cart/write', 'cart/erase')])



class FlakyWifi(FakeWifi):
    """Wi-Fi Files that loses some requests: every nth one times out, or every one after `dead_after` calls."""
    def __init__(self, image, every=0, dead_after=None):
        super().__init__(image)
        self.every, self.dead_after, self.n = every, dead_after, 0

    def _request(self, method, route, body=None, headers=None, timeout=None):
        self.n += 1
        if (self.every and self.n % self.every == 0) or (self.dead_after is not None and self.n > self.dead_after):
            self.calls.append((method, 'lost', None, 0))
            raise TimeoutError('timed out')
        return super()._request(method, route, body, headers, timeout)


class DroppedRequestTest(unittest.TestCase):
    """A long write survives requests the link loses (issue #16: a 32 MB ChisFlash MAX write over USB stopped on
    one ESP_ERR_TIMEOUT among hundreds of checksums), and a write that stops can carry on later."""

    def setUp(self):
        self.pause = c.CartAccess.RETRY_PAUSE
        c.CartAccess.RETRY_PAUSE = 0
        rom = gb_rom()
        self.current = c.build(CAP, [game('A.gg', 0x8000, 1)], own_image=cart_with(rom))
        self.target = c.build(CAP, [game('A.gg', 0x8000, 1), game('B.lnx', 0x30000, 2), game('C.gg', 0x50000, 3)],
                              own_image=self.current)

    def tearDown(self):
        c.CartAccess.RETRY_PAUSE = self.pause

    def test_lost_requests_are_sent_again(self):
        fake = FlakyWifi(self.current, every=7)
        cart = c.CartWifi(fake)
        self.assertEqual(cart.read(), self.current)
        cart.write(self.current, self.target)
        self.assertEqual(bytes(fake.cart), self.target)
        self.assertTrue([x for x in fake.calls if x[1] == 'lost'])
        self.assertGreater(len([x for x in fake.calls if x[1] == 'cart/open']), 1)   # reconnected

    def test_a_link_that_stays_down_stops_and_says_why(self):
        fake = FlakyWifi(self.current, dead_after=3)
        cart = c.CartWifi(fake)
        with self.assertRaisesRegex(c.LinkError, 'timed out'):
            cart.read()
        self.assertEqual(len([x for x in fake.calls if x[1] == 'lost']), c.CartAccess.RETRIES + 1)

    def test_errors_that_cannot_go_away_are_not_repeated(self):
        cart = c.CartWifi(FakeWifi(self.current))
        calls = []

        def refuse(offset):
            calls.append(offset)
            raise c.LinkError('Cartridge error ESP_ERR_INVALID_SIZE.')
        cart._erase = refuse
        with self.assertRaises(c.LinkError):
            cart.erase(0)
        self.assertEqual(calls, [0])
        cart._erase = lambda offset: (_ for _ in ()).throw(c.CartError(c.GB_SIDE_ONLY))
        with self.assertRaises(c.CartError):
            cart.erase(0)

    def test_a_write_that_stopped_carries_on(self):
        steps = c.plan(self.current, self.target)
        full = c.plan_bytes(steps)
        checks = 1 + len([x for x in steps if x[0] != 'keep']) + 1   # cart/open, then a CRC per block (+ block 0)
        for dead_after in (checks + 4, checks + 9, checks + 14):
            fake = FlakyWifi(self.current, dead_after=dead_after)
            with self.assertRaises(c.LinkError):
                c.CartWifi(fake).write(self.current, self.target)
            self.assertNotEqual(bytes(fake.cart), self.target)
            fake.dead_after = None
            fake.calls.clear()
            c.CartWifi(fake).write(self.current, self.target, after_stop=True)
            self.assertEqual(bytes(fake.cart), self.target)
            again = sum(n for m, path, o, n in fake.calls if path == 'cart/write')
            self.assertLess(again, full)   # blocks written before the stop are left alone

    def test_a_stop_is_needed_before_a_block_that_matches_nothing_is_rewritten(self):
        fake = FakeWifi(self.current)
        o = [s[1] for s in c.plan(self.current, self.target) if s[0] != 'keep'][2]   # a block the write changes
        fake.cart[o] ^= 0x01
        with self.assertRaises(c.CartError):
            c.CartWifi(fake).write(self.current, self.target)
        c.CartWifi(fake).write(self.current, self.target, after_stop=True)
        self.assertEqual(bytes(fake.cart), self.target)
        # Two such blocks: another cart, even after a stop.
        fake = FakeWifi(self.current)
        fake.cart[o] ^= 0x01
        fake.cart[0x150] ^= 0xff
        with self.assertRaises(c.CartError):
            c.CartWifi(fake).write(self.current, self.target, after_stop=True)
        self.assertFalse([x for x in fake.calls if x[1] in ('cart/write', 'cart/erase')])


SCALE = 0.1   # test time per second of real time


class LossyChromatic:
    """The Chromatic's USB console for cart reads, over a link that drops a byte now and then
    (seen on a Windows PC: about 1 byte in 4 KiB)."""

    def __init__(self, image, save, drop, seed, lose_ok=()):
        import random
        self.image, self.save, self.drop, self.rng = image, save, drop, random.Random(seed)
        self.lose_ok = set(lose_ok)   # requests whose OK line goes missing
        self.inbuf, self.out, self.seq, self.waiting = b'', bytearray(), 0, None

    def emit(self, text):
        self.out += bytes(b for b in text.encode() if self.rng.random() >= self.drop)

    def write(self, data):
        import base64
        self.inbuf += data
        while len(self.inbuf) >= 16:
            size = int.from_bytes(self.inbuf[8:12], 'little')
            if len(self.inbuf) < 16 + size:
                return
            seq, payload = int.from_bytes(self.inbuf[4:8], 'little'), self.inbuf[16:16 + size]
            self.inbuf = self.inbuf[16 + size:]
            if self.waiting and time.time() - self.waiting > 5 * SCALE:
                self.emit('PCSD FAIL error=ESP_ERR_TIMEOUT\n')   # it waits 5 s for the next request
                return
            if seq != self.seq:
                self.emit('PCSD FAIL error=ESP_ERR_INVALID_ARG\n')
                return
            if payload[0] == 0x20:
                self.emit('PCSD CART capacity=%d save=%d\n' % (len(self.image), len(self.save)))
            elif payload[0] in (0x21, 0x26):
                offset, n = struct.unpack('<II', payload[1:9])
                src = self.image if payload[0] == 0x21 else self.save
                for a in range(offset, offset + n * c.BLOCK, c.BLOCK):
                    self.emit('PCSD CDATA %x %s\n' % (a, base64.b64encode(src[a:a + c.BLOCK]).decode()))
            elif payload[0] == 0x25:
                self.emit('PCSD CDIR games=2\n')
            if self.seq not in self.lose_ok:
                self.emit('PCSD OK seq=%d\n' % self.seq)
            self.seq += 1
            self.waiting = time.time()

    def flush(self):
        pass

    def read(self, n):
        data = bytes(self.out[:min(n, 4096)])
        del self.out[:len(data)]
        return data


class CartUsbReadTest(unittest.TestCase):
    def read(self, drop, seed, lose_ok=()):
        import random, time, library
        rng = random.Random(seed)
        image, save = rng.randbytes(256 << 10), rng.randbytes(8 << 10)
        usb = object.__new__(library.UsbTarget)
        library.Target.__init__(usb)
        usb.port, usb.seq, usb._buf, usb.deadline = LossyChromatic(image, save, drop, seed, lose_ok), 0, b'', 0
        usb._timeout = lambda seconds: setattr(usb, 'deadline', time.time() + seconds * SCALE)
        cart = c.CartUsb(usb)
        got = cart.read(), cart.read_save(), cart.close()
        return got, (image, save, 2)

    def test_clean_link(self):
        got, want = self.read(0, 1)
        self.assertEqual(got, want)

    def test_lost_ok_moves_on_in_time(self):
        # The Chromatic waits only 5 s for the next request after its OK.
        got, want = self.read(0, 1, lose_ok=(0, 2, 5))
        self.assertEqual(got, want)

    def test_damaged_lines_are_read_again(self):
        for seed in (2, 3, 4):
            got, want = self.read(1 / 4000, seed)
            self.assertEqual(got, want)

    def test_save_that_never_arrives_stops_without_a_partial_backup(self):
        import random, time, library

        class SaveLost(LossyChromatic):   # every save-memory line is lost; the OK lines still arrive
            reading_save = False

            def write(self, data):
                buf = self.inbuf + data
                if len(buf) > 16:
                    self.reading_save = buf[16] == 0x26
                super().write(data)

            def emit(self, text):
                if not (self.reading_save and text.startswith('PCSD CDATA')):
                    super().emit(text)

        rng = random.Random(5)
        usb = object.__new__(library.UsbTarget)
        library.Target.__init__(usb)
        chromatic = SaveLost(rng.randbytes(64 << 10), rng.randbytes(8 << 10), 0, 5)
        usb.port, usb.seq, usb._buf, usb.deadline = chromatic, 0, b'', 0
        usb._timeout = lambda seconds: setattr(usb, 'deadline', time.time() + seconds * SCALE)
        with self.assertRaisesRegex(c.CartError, 'kept losing data'):
            c.CartUsb(usb).read_save()


    def test_usb_session_that_ends_is_opened_again(self):
        """The Chromatic ends the session on an error (PCSD FAIL): reconnect, reopen the cart and go on."""
        import random, time, library

        class FailsOnce(LossyChromatic):
            def __init__(self, *a, fail_at=None, **k):
                super().__init__(*a, **k)
                self.fail_at, self.dead = fail_at, False

            def write(self, data):
                if self.dead:
                    return
                if self.fail_at is not None and self.seq == self.fail_at and len(self.inbuf + data) >= 16:
                    self.dead = True
                    self.emit('PCSD FAIL error=ESP_ERR_TIMEOUT op=33 errno=0\n')
                    return
                super().write(data)

        rng = random.Random(9)
        image, save = rng.randbytes(256 << 10), rng.randbytes(8 << 10)
        links = []

        def make(fail_at=None):
            usb = object.__new__(library.UsbTarget)
            library.Target.__init__(usb)
            usb.port = FailsOnce(image, save, 0, 9, fail_at=fail_at)
            usb.port.close = lambda: None
            usb.seq, usb._buf, usb.deadline = 0, b'', 0
            usb._timeout = lambda seconds: setattr(usb, 'deadline', time.time() + seconds * SCALE)
            links.append(usb)
            return usb

        pause, c.CartAccess.RETRY_PAUSE = c.CartAccess.RETRY_PAUSE, 0
        try:
            cart = c.CartUsb(make(fail_at=3), connect=make)
            self.assertEqual(cart.read(), image)
            self.assertEqual(len(links), 2)
            self.assertIs(cart.usb, links[1])
            cart.close()
            # Without a way to reconnect, the error stops it as before.
            with self.assertRaisesRegex(library.UsbError, 'ESP_ERR_TIMEOUT'):
                c.CartUsb(make(fail_at=2)).read()
        finally:
            c.CartAccess.RETRY_PAUSE = pause


if __name__ == '__main__':
    unittest.main()


class FakeCart(c.CartAccess):
    def __init__(self, image):
        self.image, self.capacity, self.save_size = image, len(image), 0
        self.reads, self.crcs = [], []
    def read_range(self, offset, length):
        self.reads.append(offset); return self.image[offset:offset + length]
    def crc(self, offset, length):
        self.crcs.append(offset); return c.crc32(self.image[offset:offset + length])


class FakeWifiCart(FakeCart):
    crc_saves_time = False
    def read(self, progress=None):
        self.reads.append('all'); return self.image


class CartReuseTest(unittest.TestCase):
    def setUp(self):
        import random
        self.tmp = tempfile.TemporaryDirectory()
        self.image = random.Random(7).randbytes(2 << 20)

    def tearDown(self):
        self.tmp.cleanup()

    def backup(self, name, data):
        path = Path(self.tmp.name) / name; path.write_bytes(data); return path

    def test_unchanged_blocks_come_from_the_backup(self):
        old = bytearray(self.image); old[0x50000] ^= 1; old[0x1F0000:0x1F0004] = b'\xff' * 4
        path = self.backup('a.bin', bytes(old))
        cart = FakeCart(self.image)
        got, used, reused = cart.read_reusing([path], log=lambda *a: None)
        self.assertEqual(got, self.image)
        self.assertEqual(used, path)
        self.assertEqual(cart.reads, [0x0, 0x50000, 0x1F0000])
        self.assertEqual(reused, len(self.image) - 2 * c.ERASE_BLOCK)

    def test_backup_with_the_same_first_block_is_preferred(self):
        other = self.backup('other.bin', bytes(len(self.image)))
        mine = self.backup('mine.bin', self.image)
        cart = FakeCart(self.image)
        got, used, _ = cart.read_reusing([other, mine], log=lambda *a: None)
        self.assertEqual((got, used, cart.reads), (self.image, mine, [0]))

    def test_wifi_reads_plainly_and_names_only_an_identical_backup(self):
        changed = bytearray(self.image); changed[0x50000] ^= 1
        older = self.backup('older.bin', self.image)
        newer = self.backup('newer.bin', bytes(changed))
        cart = FakeWifiCart(self.image)
        said = []
        got, used, reused = cart.read_reusing([newer, older], log=said.append)
        self.assertEqual((got, used, reused), (self.image, older, len(self.image)))
        self.assertEqual((cart.reads, cart.crcs), (['all'], []))
        self.assertIn('older.bin', said[0])
        cart = FakeWifiCart(self.image)
        self.assertEqual(cart.read_reusing([newer], log=said.append), (self.image, None, 0))

    def test_another_cart_stops_the_checks(self):
        other = bytearray(len(self.image)); other[:c.ERASE_BLOCK] = self.image[:c.ERASE_BLOCK]   # same header only
        cart = FakeCart(self.image)
        said = []
        got, used, _ = cart.read_reusing([self.backup('o.bin', bytes(other))], log=said.append)
        self.assertEqual(got, self.image)
        self.assertEqual(len(cart.crcs), c.CartAccess.REUSE_GIVE_UP)
        self.assertEqual(len(cart.reads), len(self.image) // c.ERASE_BLOCK)
        other2 = bytes(len(self.image))
        cart = FakeCart(self.image)
        got, used, _ = cart.read_reusing([self.backup('z.bin', other2)], log=said.append)
        self.assertEqual((got, used), (self.image, None))
        self.assertEqual(len(cart.crcs), c.CartAccess.REUSE_GIVE_UP)
        self.assertTrue(any('read in full' in s for s in said))

    def test_no_backups_or_wrong_size_reads_everything(self):
        for earlier in ([], [self.backup('s.bin', self.image[:1 << 20])]):
            cart = FakeCart(self.image)
            got, used, reused = cart.read_reusing(earlier, log=lambda *a: None)
            self.assertEqual((got, used, reused, cart.crcs), (self.image, None, 0, []))

    def test_usb_range_read(self):
        import random, time, library
        rng = random.Random(3)
        image, save = rng.randbytes(256 << 10), rng.randbytes(8 << 10)
        usb = object.__new__(library.UsbTarget)
        library.Target.__init__(usb)
        usb.port, usb.seq, usb._buf, usb.deadline = LossyChromatic(image, save, 0, 3, ()), 0, b'', 0
        usb._timeout = lambda seconds: setattr(usb, 'deadline', time.time() + seconds * SCALE)
        cart = c.CartUsb(usb)
        self.assertEqual(cart.read_range(0x10000, 0x10000), image[0x10000:0x20000])
        self.assertEqual(cart.read_range(0x30000, 0x400), image[0x30000:0x30400])
        cart.close()
