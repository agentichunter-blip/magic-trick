"""SKIP BACKUP: the editor opens on an empty cart without reading the ROM, and the write checks every block."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import TestCase
from unittest.mock import Mock, patch

import app
import cart_backups
import cartridge
from test_cartridge import CAP, gb_rom


class MemoryCart(cartridge.CartAccess):
    """A flash cart in memory: erase sets a block to 0xFF, programming can only clear bits."""
    def __init__(self, rom, save=b''):
        self.rom, self.sram = bytearray(rom), bytearray(save)
        self.capacity, self.save_size = len(rom), len(save)
        self.reads = self.erases = 0
        self.programmed = []

    def _crc(self, offset, length):
        return cartridge.crc32(bytes(self.rom[offset:offset + length]))

    def _erase(self, offset):
        self.erases += 1
        self.rom[offset:offset + self.erase_block] = b'\xff' * self.erase_block

    def _program(self, offset, data):
        self.programmed.append(offset)
        for i, byte in enumerate(data):
            self.rom[offset + i] &= byte

    def _read_range(self, offset, length):
        self.reads += 1
        return bytes(self.rom[offset:offset + length])

    def _read_save(self):
        return bytes(self.sram)

    def _write_save(self, data):
        self.sram[:] = data

    def close(self):
        return 0


class SkipBackup(TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.backups = Path(temp.name) / 'Backups'
        old_game = cartridge.Game('Old Game.gg', bytes(range(256)) * 512, None)
        self.old = cartridge.build(CAP, [old_game], own_image=gb_rom(title=b'OLD GAME'))
        self.editor = app.App.__new__(app.App)
        self.editor.cart = None
        self.editor.busy = False
        self.editor.cart_connection = lambda: ('usb', 'simulated')
        self.editor.run = lambda op, work, folder: work()
        self.dialog = Mock()
        self.dialog.askyesno.return_value = True
        for name, value in (('CART_BACKUPS', self.backups), ('messagebox', self.dialog)):
            p = patch.object(app, name, value, create=True); p.start(); self.addCleanup(p.stop)

    def open(self, cart):
        self.editor.cart_open = Mock(return_value=(Mock(), cart))
        self.editor.begin_cart_fresh()
        self.editor.cart = self.editor.cart_loaded
        return self.editor.cart

    def test_opens_without_reading_the_rom_and_backs_up_the_save(self):
        cart = MemoryCart(self.old, b'\x42' * 32768)
        state = self.open(cart)
        self.assertEqual(cart.reads, 0)
        self.assertTrue(state['fresh'])
        self.assertEqual((state['games'], state['mode']), ([], 'magic'))
        self.assertEqual(state['info'].capacity, CAP)
        self.assertEqual(state['backup'].read_bytes(), b'\x42' * 32768)
        listed = cart_backups.list_save_snapshots(self.backups)
        self.assertEqual([(e.path, e.source) for e in listed], [(state['backup'], 'Cartridge save')])
        self.assertEqual(cart_backups.cart_images(self.backups, CAP), [])   # no ROM backup to restore by mistake

    def test_no_save_memory_means_no_backup_folder(self):
        state = self.open(MemoryCart(self.old))
        self.assertIsNone(state['backup'])
        self.assertFalse(self.backups.exists())

    def test_write_replaces_everything_and_leaves_the_cart_exact(self):
        cart = MemoryCart(self.old, b'\x42' * 32768)
        state = self.open(cart)
        state['games'] = [cartridge.Game('New Game.gg', b'\x5a' * 0x8000, None)]
        target, problem = self.editor.cart_target()
        self.assertEqual(problem, '')
        self.editor.begin_cart_write()
        self.assertEqual(bytes(cart.rom), target)                 # old game and leftovers gone
        self.assertEqual(bytes(cart.sram), b'\x42' * 32768)       # MAGIC TRICK CART leaves the save alone
        self.assertNotIn('fresh', self.editor.cart)               # later writes check as usual
        self.assertEqual(self.editor.cart['image'], target)
        title, text = self.dialog.askyesno.call_args[0][:2]
        self.assertIn('Write over the whole cart', title)
        self.assertIn("ROM wasn't backed up", text)

    def test_a_stopped_write_carries_on_and_skips_matching_blocks(self):
        cart = MemoryCart(self.old)
        state = self.open(cart)
        state['games'] = [cartridge.Game('New Game.gg', b'\x5a' * 0x8000, None)]
        target, _ = self.editor.cart_target()
        real_erase, calls = cart._erase, [0]

        def dies_on_third(offset):
            calls[0] += 1
            if calls[0] == 3:
                raise cartridge.CartError('the cable came out')
            real_erase(offset)
        cart._erase = dies_on_third
        with self.assertRaises(cartridge.CartError):
            self.editor.begin_cart_write()
        self.assertTrue(self.editor.cart['fresh'])
        cart._erase, before = real_erase, cart.erases
        self.editor.begin_cart_write()
        self.assertEqual(bytes(cart.rom), target)
        differ = sum(cartridge.crc32(self.old[o:o + cart.erase_block]) != cartridge.crc32(target[o:o + cart.erase_block])
                     for o in range(0, CAP, cart.erase_block))
        self.assertLess(cart.erases - before, differ)              # the two blocks done the first time are skipped

    def test_already_matching_cart_writes_nothing(self):
        cart = MemoryCart(self.old)
        state = self.open(cart)
        info = cartridge.parse(self.old)
        state.update(mode='replace', games=list(info.games),
                     own_rom={'image': self.old[:info.own_size], 'title': 'OLD GAME', 'notes': [], 'name': 'old.gb'},
                     clear_save=False)
        target, problem = self.editor.cart_target()
        self.assertEqual(problem, '')
        self.assertEqual(target, self.old)
        self.editor.begin_cart_write()
        self.assertEqual((cart.erases, cart.programmed), (0, []))
