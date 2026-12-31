"""Magic Trick carts: Game Gear, Master System, SG-1000, NES, Lynx, Atari 2600, 5200 and 7800, Arduboy, CHIP-8,
Neo Geo Pocket, PICO-8 and Game Boy games on a reflashable Game Boy cart (ModRetro carts), for the installer's Cartridge tab and mcu/tools/mtcart.py.

A cart either keeps its own Game Boy game (games go in the flash after it) or
is a dedicated Magic Trick cart (a small Game Boy program showing a title
card, then the games). The directory format matches mcu/main/cart_store.h:

  version 2 (written here): 64-byte header "MAGICTRICKCART02", entry count,
  CRC-32 of the entries, directory bytes, CRC-32 of the header's first 28
  bytes; then 128-byte entries "MTE2", system, flags, offset, size, CRC, art
  offset, art size, art CRC, 72-byte name. No fixed game limit.
  version 1 (read only): 10 slots of 96 bytes, written by the console's cartadd.

Writing: the cart is changed 64 KiB block by block (128 KiB on chips whose
erase sectors are that big, as the firmware reports), and a block that
already holds the wanted bytes is never touched, so a kept game stays
exactly as it was.
"""
import struct
import zlib
from dataclasses import dataclass, field
from pathlib import Path

BLOCK = 1024
LINE_GAP = 2                     # s of silence that ends a USB read request: the Chromatic waits only 5 s
                                 # for the next request (PCBackup_ReadUpload), so a lost OK must not be waited out
READ_TRIES = 8                   # USB read requests in a row that bring nothing before giving up
ERASE_BLOCK = 64 * 1024
DEDICATED_DIR = 0x4000
NAME_SIZE = 72
DIR1_MAGIC, ENTRY1_MAGIC = b'MAGICTRICKCART01', b'MTE1'
DIR2_MAGIC, ENTRY2_MAGIC = b'MAGICTRICKCART02', b'MTE2'
SLOTS1, SLOT1_BASE, SLOT1_SIZE = 10, 64, 96
DIR2_HEADER, ENTRY2_SIZE = 64, 128
SYSTEMS = {'.gg': 1, '.sms': 1, '.sg': 1, '.nes': 3, '.lnx': 2, '.lyx': 2, '.o': 2, '.gb': 0, '.gbc': 0,
           '.a26': 4, '.hex': 4, '.ch8': 4, '.a78': 5, '.a52': 5, '.ngp': 6, '.ngc': 6,
           '.p8c': 7}
# System 4: the mini core (Atari 2600, Arduboy and CHIP-8 on one FPGA image; mcu/main/mini_rom.h).
SYSTEM_NAMES = {0: 'Game Boy', 1: 'Game Gear', 2: 'Atari Lynx', 3: 'NES', 4: 'Mini core', 5: 'Atari core',
                6: 'Neo Geo Pocket', 7: 'PICO-8'}
ATARI_NAMES = {'.a78': 'Atari 7800', '.a52': 'Atari 5200'}
# The player's own Neo Geo Pocket Color BIOS, on a cart with those games so that they start without an SD card
# (mcu/main/cart_store.h CART_STORE_NGP_BIOS). The Chromatic never lists "[BIOS]..." files as games.
NGP_BIOS_NAME = '[BIOS] Neo Geo Pocket Color.ngc'
# pico8.rom, once for all of a cart's PICO-8 games (CART_STORE_PICO8_BIOS).
PICO8_BIOS_NAME = '[BIOS] PICO-8.p8c'
MINI_NAMES = {'.a26': 'Atari 2600', '.hex': 'Arduboy', '.ch8': 'CHIP-8'}
ART_SIZE = 16 + 128 * 92 * 2         # the menu's .cma box art (library.COVER_BYTES)
ASSETS = Path(__file__).resolve().parent / 'assets'

# Saves and states live on the microSD card, or with no card in the
# Chromatic's internal store (mcu/main/sd_card.c: FAT on MCU flash
# 0x110000-0x25F000, less wear levelling and FAT overhead).
STORE_BYTES = 1_300_000
STATE_SLOTS = 3
STATE_HEADER = 64
GB_STATE_CORE = 8 + 128 * 8 + 32768 + 16384 + 160 + 128
GG_STATE, LYNX_STATE, NES_STATE, MINI_STATE, ATARI_STATE = 57 * 1024, 65 * 1024, 21 * 1024, 17 * 1024, 31 * 1024
NGP_SAVE = 64 * 1024      # a save rewrites the cart's flash in blocks of up to 64 KB; most games use one
PICO8_WORK = 16 * 1024    # .staged.p8: up to 14 KB of the game and its BIOS
NGP_WORK = 32 * 1024      # .staged.ngp (virtual_cart.c): checksums of the game and up to 14 KB of it
NES_SAVE_MAX = 8 * 1024   # battery PRG RAM ($6000-$7FFF)
GG_SAVE_MAX, GG_MIRROR = 32 * 1024, 57 * 1024
CLUSTER = 4096


# Only the Chromatic's Game Boy side (the GB core) can reach a cartridge.
GB_SIDE_ONLY = ('The Chromatic reaches the cart only from its Game Boy side, and it\'s on another system\'s game '
                'now. Switch it off and on with the cart in. If the cart then starts a game for another system, switch '
                'off and on again holding B, to stay in the menu. Then try again.')


MBC5_ONLY = ('This cart switches banks like an MBC1 or MBC3, and Magic Trick only writes MBC5 carts such as '
             'ModRetro\'s and the ChisFlash-MBC5: on this one, writing past the first banks would land on the start '
             'of the chip. Nothing was changed.')


class CartError(Exception):
    pass


class LinkError(CartError):
    """The USB or Wi-Fi link lost a request (a timeout, a damaged or short reply): worth reconnecting for."""


# Words in a Chromatic's error that mean the request can never work, so reconnecting won't help.
FINAL_ERRORS = ('ESP_ERR_INVALID_SIZE', 'ESP_ERR_NOT_SUPPORTED', 'ESP_ERR_INVALID_VERSION', 'ESP_ERR_NO_MEM',
                'ESP_ERR_NOT_FOUND')


class CartFull(CartError):
    def __init__(self, needed, capacity):
        super().__init__('These games need %d KB; the cart holds %d KB.' % (needed // 1024, capacity // 1024))
        self.needed, self.capacity = needed, capacity


@dataclass
class Game:
    name: str
    data: bytes
    art: bytes = None          # a .cma file (header + 72x80 RGB565), or None

    @property
    def system(self):
        return SYSTEMS[Path(self.name).suffix.lower()]

    @property
    def is_bios(self):
        return is_bios(self.name)

    @property
    def system_name(self):
        """Master System and SG-1000 games share the Game Gear core (system 1), and Atari 2600, Arduboy and
        CHIP-8 games the mini core (system 4), but each keeps its own name."""
        if self.is_bios:
            return 'NGP BIOS' if self.system == 6 else 'PICO-8 BIOS'
        return {'.sms': 'Master System', '.sg': 'SG-1000', **MINI_NAMES, **ATARI_NAMES}.get(Path(self.name).suffix.lower(),
                                                                             SYSTEM_NAMES[self.system])


@dataclass
class Cart:
    """What a cart image holds."""
    capacity: int
    own_title: str = None      # the cart's own Game Boy game, if kept
    own_size: int = 0          # bytes it spans from offset 0
    dedicated: bool = False
    version: int = 0           # directory version, 0 for none
    games: list = field(default_factory=list)
    damaged: int = 0           # entries whose data doesn't match their CRC
    own_art: bytes = None      # box art of the cart's own game (version 2 header), or None


def is_bios(name):
    return name.upper().startswith('[BIOS]')


def playable(games):
    """The games, without a BIOS that is there for them."""
    return [g for g in games if not g.is_bios]


def needs_ngp_bios(games):
    """Neo Geo Pocket games are on the cart and their BIOS isn't."""
    ngp = [g for g in games if g.system == 6]
    return bool(ngp) and not any(g.is_bios for g in ngp)


def needs_pico8_bios(games):
    """PICO-8 games are on the cart and the BIOS they run on isn't."""
    pico8 = [g for g in games if g.system == 7]
    return bool(pico8) and not any(g.is_bios for g in pico8)


def drop_unused_bios(games):
    """Without a BIOS whose last game was taken off (PICO-8's is 1.7 MB)."""
    used = {g.system for g in playable(games)}
    return [g for g in games if not g.is_bios or g.system in used]


def crc32(data):
    return zlib.crc32(data) & 0xffffffff


def check_name(name):
    raw = name.encode('utf-8')
    if not 0 < len(raw) < NAME_SIZE or '/' in name or '\\' in name or name.startswith('.'):
        raise CartError('Game names must be 1 to %d characters: %r' % (NAME_SIZE - 1, name))
    if Path(name).suffix.lower() not in SYSTEMS:
        raise CartError('Not a Game Boy, Game Gear, Master System, SG-1000, NES, Lynx, Atari, Arduboy, CHIP-8, '
                        'Neo Geo Pocket or PICO-8 (.p8c) game: %s' % name)
    return raw


# Mappers the Chromatic's NES core runs (mcu/main/nes_rom.h).
NES_MAPPERS = {0, 1, 2, 3, 4, 7, 9, 10, 11, 21, 22, 23, 25, 28, 30, 66, 69, 71}
# The core has 8 KiB of CHR RAM; Action 53 (28) and UNROM 512 (30) games that ask for more are refused.
NES_CHR_RAM_LIMIT, NES_CHR_RAM_BANKED = 8192, {28, 30}


def nes_problem(data):
    """Why the Chromatic can't run this .nes file, or None (same checks as the firmware)."""
    if len(data) < 16 or data[:4] != b'NES\x1a':
        return 'not an NES game (no iNES header)'
    f6, f7 = data[6], data[7]
    nes2 = (f7 & 0x0c) == 0x08
    prg, chr_, mapper = data[4], data[5], f6 >> 4
    if nes2:
        mapper |= (f7 & 0xf0) | ((data[8] & 0x0f) << 8)
        prg |= (data[9] & 0x0f) << 8
        chr_ |= (data[9] >> 4) << 8
    elif not any(data[12:16]):
        mapper |= f7 & 0xf0
    size = 16 + (512 if f6 & 0x04 else 0) + prg * 16384 + chr_ * 8192
    if not prg or len(data) < size:
        return 'the file is shorter than its header says'
    if mapper not in NES_MAPPERS:
        return 'mapper %d is not supported' % mapper
    chr_ram = 64 << (data[11] & 0x0f) if nes2 and data[11] & 0x0f else 0
    if not chr_ and mapper in NES_CHR_RAM_BANKED and chr_ram > NES_CHR_RAM_LIMIT:
        return 'it needs %d KB of CHR RAM and the Chromatic has %d KB' % (chr_ram // 1024, NES_CHR_RAM_LIMIT // 1024)
    return None


def gb_rom_size(code):
    """Bytes for a Game Boy header ROM size code (0x148), or 0 (mcu/main/virtual_cart.c DecodeRomSize)."""
    if code <= 8:
        return 0x8000 << code
    return {0x52: 72, 0x53: 80, 0x54: 96}.get(code, 0) * 0x4000


def gb_problem(data):
    """Why the Chromatic can't load this .gb/.gbc file, or None (the firmware's header and size checks)."""
    if not header_ok(data):
        return 'its header doesn\'t check out'
    size = gb_rom_size(data[0x148])
    if not size:
        return 'its header gives an unknown ROM size (0x%02X)' % data[0x148]
    if len(data) != size:
        return 'the file is %s bytes but its header says %s; the Chromatic only loads files of the exact size ' \
               '(ROM hacks, translations and trimmed ROMs are often off)' % (format(len(data), ','), format(size, ','))
    return None


# Largest files the mini core takes (mcu/main/mini_rom.h, mini_board_core.sv).
MINI_LIMITS = {'.a26': 64 * 1024, '.hex': 256 * 1024, '.ch8': 0xE00}
ARDUBOY_FLASH = 32 * 1024


def arduboy_image(data):
    """The flash image an Arduboy .hex file makes, as the firmware builds it (mcu/main/mini_rom.h MiniRom_HexNext,
    virtual_cart.c UploadArduboyHex): data records (00), segment (02) and linear (04) addresses, the end record (01);
    start addresses (03, 05) ignored; every checksum checked; records in 1 KiB-block order. Raises ValueError."""
    image, base, block, done = bytearray(b'\xff' * ARDUBOY_FLASH), 0, 0, False
    end = 0
    for number, line in enumerate(data.decode('ascii', 'replace').splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        if done:
            break
        if not line.startswith(':') or len(line) < 11 or (len(line) - 1) % 2:
            raise ValueError('line %d is not an Intel HEX record' % number)
        try:
            record = bytes.fromhex(line[1:])
        except ValueError:
            raise ValueError('line %d is not an Intel HEX record' % number)
        if len(record) > 64 + 5 or len(record) != record[0] + 5 or sum(record) & 255:
            raise ValueError('line %d is damaged (length or checksum)' % number)
        kind, offset, payload = record[3], record[1] << 8 | record[2], record[4:-1]
        if kind == 0:
            address = base + offset
            if address + len(payload) > ARDUBOY_FLASH:
                raise ValueError('it needs %s bytes of flash and the Arduboy has %s' % (
                    format(address + len(payload), ','), format(ARDUBOY_FLASH, ',')))
            for k, b in enumerate(payload):
                start = (address + k) & ~1023
                if start < block:
                    raise ValueError('its records are out of order (line %d)' % number)
                block = start
                image[address + k] = b
            end = max(end, address + len(payload))
        elif kind == 1:
            done = True
        elif kind == 2 and len(payload) == 2:
            base = (payload[0] << 8 | payload[1]) << 4
        elif kind == 4 and len(payload) == 2:
            base = (payload[0] << 8 | payload[1]) << 16
        elif kind not in (3, 5):
            raise ValueError('line %d has record type %02X' % (number, kind))
    if not done:
        raise ValueError('it has no end record')
    if not end:
        raise ValueError('it has no program in it')
    return bytes(image[:end])


def mini_problem(name, data):
    """Why the mini core can't run this Atari 2600, Arduboy or CHIP-8 file, or None (the firmware's checks)."""
    ext = Path(name).suffix.lower()
    if not data:
        return 'the file is empty'
    if ext == '.hex' and len(data) <= MINI_LIMITS[ext]:
        try:
            arduboy_image(data)
        except ValueError as e:
            return 'it is not an Arduboy game the Chromatic can load: %s' % e
        return None
    if ext == '.a26' and len(data) % 8448 == 0:
        return 'it is a Starpath Supercharger game, which needs the Supercharger\'s RAM and BIOS'
    if len(data) > MINI_LIMITS[ext]:
        return 'the file is %s bytes and %s games can be at most %s' % (
            format(len(data), ','), MINI_NAMES[ext], format(MINI_LIMITS[ext], ','))
    return None


# mcu/main/atari_rom.h, ngp_rom.h
A78_HEADER, A78_MAX = 128, 0x100000
A52_SIZES = {0x1000, 0x2000, 0x4000, 0x8000, 40960, 0x10000, 0x20000, 0x40000, 0x80000}
PICO8_MAX, PICO8_VERSION = 4 << 20, b'P8V11.3.0 e8c2d88 2026-12-15'
NGP_MAX, NGP_BIOS_BYTES, NGP_MONO_BIOS_CRC = 4 << 20, 64 * 1024, 0x6232df8d


def atari_problem(name, data):
    if Path(name).suffix.lower() == '.a52':
        return None if len(data) in A52_SIZES else ('no Atari 5200 cartridge is %s bytes' % format(len(data), ','))
    size = len(data) - (A78_HEADER if data[1:10] == b'ATARI7800' and len(data) >= A78_HEADER else 0)
    if size <= 0:
        return 'the file is empty'
    return None if size <= A78_MAX else 'Atari 7800 games can be at most 1 MB'


def ngp_problem(data):
    if not 0x30 <= len(data) <= NGP_MAX:
        return 'Neo Geo Pocket games can be at most 4 MB'
    start = int.from_bytes(data[0x1c:0x1f], 'little')
    if data[:28] not in (b'COPYRIGHT BY SNK CORPORATION', b' LICENSED BY SNK CORPORATION') or \
            not 0x200000 <= start < 0xa00000:
        return 'not a Neo Geo Pocket game'
    return None


def pico8_problem(data):
    """mcu/main/pico8_rom.h: a prepared game, for the BIOS this installer puts on the cart."""
    if len(data) <= 48 or data[4:8] != b'P8X1' or data[16:20] != b'P8V1' or \
            int.from_bytes(data[8:12], 'little') + int.from_bytes(data[12:16], 'little') != len(data):
        return 'not a PICO-8 game prepared for the Chromatic'
    if len(data) > PICO8_MAX:
        return 'it is too big for the Chromatic'
    if data[16:48].rstrip(b'\0') != PICO8_VERSION:
        return 'it was prepared for another version: add the .p8 or .p8.png file instead'
    return None


def ngp_bios_problem(data):
    """Why this isn't the Neo Geo Pocket Color's BIOS, or None (the firmware's checks)."""
    vectors = data[0xff00:0xff20]
    if len(data) != NGP_BIOS_BYTES or any(vectors[i + 2] != 0xff or vectors[i + 3] not in (0, 0xff)
                                          for i in range(0, 32, 4)):
        return 'That file isn\'t a Neo Geo Pocket Color BIOS (it should be 64 KB).'
    if crc32(data) == NGP_MONO_BIOS_CRC:
        return 'That is the black-and-white Neo Geo Pocket\'s BIOS. Magic Trick needs the Color one.'
    return None


def game_problem(name, data):
    """Why the Chromatic can't run this game file, or None (the firmware's checks)."""
    ext = Path(name).suffix.lower()
    if ext == '.nes':
        return nes_problem(data)
    if ext in MINI_LIMITS:
        return mini_problem(name, data)
    if ext in ATARI_NAMES:
        return atari_problem(name, data)
    if ext in ('.ngp', '.ngc'):
        return ngp_problem(data)
    if ext == '.p8c':
        return pico8_problem(data)
    if ext in ('.gb', '.gbc'):
        return gb_problem(data)
    return None


def short_name(name):
    """Fit a file name in the directory's 72 bytes, keeping its extension."""
    stem, ext = Path(name).stem, Path(name).suffix
    while len((stem + ext).encode('utf-8')) >= NAME_SIZE:
        stem = stem[:-1].rstrip()
    return stem + ext


def header_ok(image):
    if len(image) < 0x150:
        return False
    total = 0
    for b in image[0x134:0x14d]:
        total = (total - b - 1) & 0xff
    return total == image[0x14d]


def header_title(image):
    color = image[0x143] & 0x80
    raw = bytes(image[0x134:0x143 if color else 0x144]).split(b'\0')[0]
    return ''.join(chr(c) if 32 <= c < 127 else ' ' for c in raw).strip() or 'GAME BOY'


def own_size(image):
    """Bytes of the cart's own game (the header's ROM size), or 0."""
    code = image[0x148] if len(image) > 0x148 else 0xff
    return 0x8000 << code if header_ok(image) and code <= 8 else 0


# ----------------------------------------------------------------- parse

def _parse_v1(image, d):
    games, damaged = [], 0
    block = image[d:d + BLOCK]
    for i in range(SLOTS1):
        slot = bytearray(block[SLOT1_BASE + i * SLOT1_SIZE:SLOT1_BASE + (i + 1) * SLOT1_SIZE])
        if slot == b'\xff' * SLOT1_SIZE:
            continue
        crc = struct.unpack('<I', slot[20:24])[0]
        slot[20:24] = b'\0\0\0\0'
        if slot[:4] != ENTRY1_MAGIC or crc32(bytes(slot)) != crc:
            damaged += 1
            continue
        offset, size, data_crc = struct.unpack('<III', slot[8:20])
        name = bytes(slot[24:]).split(b'\0')[0].decode('utf-8', 'replace')
        data = bytes(image[offset:offset + size])
        if crc32(data) != data_crc:
            damaged += 1
            continue
        games.append(Game(name, data))
    return games, damaged


def _parse_v2(image, d):
    head = image[d:d + DIR2_HEADER]
    if struct.unpack('<I', head[28:32])[0] != crc32(bytes(head[:28])):
        return None
    count, entries_crc, _ = struct.unpack('<III', head[16:28])
    entries = image[d + DIR2_HEADER:d + DIR2_HEADER + count * ENTRY2_SIZE]
    if len(entries) != count * ENTRY2_SIZE or crc32(bytes(entries)) != entries_crc:
        return None
    games, damaged = [], 0
    for i in range(count):
        e = entries[i * ENTRY2_SIZE:(i + 1) * ENTRY2_SIZE]
        if e[:4] != ENTRY2_MAGIC:
            damaged += 1
            continue
        offset, size, data_crc, art_offset, art_size, art_crc = struct.unpack('<IIIIII', e[8:32])
        name = bytes(e[32:32 + NAME_SIZE]).split(b'\0')[0].decode('utf-8', 'replace')
        data = bytes(image[offset:offset + size])
        if crc32(data) != data_crc:
            damaged += 1
            continue
        art = bytes(image[art_offset:art_offset + art_size]) if art_size else None
        if art is not None and crc32(art) != art_crc:
            art = None
        games.append(Game(name, data, art))
    return games, damaged


def parse(image):
    """Read a whole-cart image (a backup)."""
    cart = Cart(capacity=len(image))
    size = own_size(image)
    candidates = [DEDICATED_DIR] + ([size] if size >= 0x8000 and size < len(image) else [])
    for d in candidates:
        magic = bytes(image[d:d + 16])
        parsed = None
        if magic == DIR2_MAGIC:
            parsed, cart.version = _parse_v2(image, d), 2
        elif magic == DIR1_MAGIC:
            parsed, cart.version = _parse_v1(image, d), 1
        if parsed is None:
            cart.version = 0
            continue
        cart.games, cart.damaged = parsed
        cart.dedicated = d == DEDICATED_DIR
        if cart.version == 2 and not cart.dedicated:
            cart.own_art = _own_art(image, d)
        break
    if not cart.dedicated and size and header_ok(image) and not bytes(image[0x134:0x13f]).startswith(b'MAGIC TRICK'):
        cart.own_title, cart.own_size = header_title(image), size
    elif bytes(image[0x134:0x13f]).startswith(b'MAGIC TRICK'):
        cart.dedicated = True
    return cart


# ------------------------------------------------ the cart's own game

MAPPERS = {0x00: 'ROM only', 0x01: 'MBC1', 0x02: 'MBC1', 0x03: 'MBC1', 0x05: 'MBC2', 0x06: 'MBC2',
           0x0f: 'MBC3', 0x10: 'MBC3', 0x11: 'MBC3', 0x12: 'MBC3', 0x13: 'MBC3',
           0x19: 'MBC5', 0x1a: 'MBC5', 0x1b: 'MBC5', 0x1c: 'MBC5', 0x1d: 'MBC5', 0x1e: 'MBC5'}
RAM_SIZES = {0: 0, 1: 2048, 2: 8192, 3: 32768, 4: 131072, 5: 65536}


def own_game(rom, save_size=32768):
    """Check a Game Boy / Game Boy Color ROM for use as the cart's own game
    (what an original Game Boy plays). Returns (padded image, title, notes):
    notes are warnings about how well the cart's own controller (which acts
    like an MBC5, as on ModRetro carts) can run it."""
    if not header_ok(rom):
        raise CartError('That isn\'t a Game Boy or Game Boy Color game (its header doesn\'t check out).')
    size = 0x8000 << rom[0x148] if rom[0x148] <= 8 else 0
    if not size or len(rom) > size:
        raise CartError('That game\'s size doesn\'t match its header.')
    padded = bytes(rom) + b'\xff' * (size - len(rom))
    notes = []
    mapper = MAPPERS.get(rom[0x147])
    if mapper is None:
        notes.append('It uses a special cartridge chip (type 0x%02X) that this cart can\'t act like, so it '
                     'probably won\'t run on an original Game Boy.' % rom[0x147])
    elif mapper == 'MBC1':
        notes.append('It was made for an MBC1 cartridge. This cart acts like an MBC5, so on an original Game Boy '
                     'it may not run or may crash later on.')
    elif mapper == 'MBC2':
        notes.append('It was made for an MBC2 cartridge (with save memory built into the chip), which this cart '
                     'can\'t act like.')
    elif mapper == 'MBC3':
        notes.append('It was made for an MBC3 cartridge. It should mostly run, but %s' %
                     ('its clock won\'t work.' if rom[0x147] in (0x0f, 0x10) else 'test it on a Game Boy.'))
    ram = 512 if mapper == 'MBC2' else RAM_SIZES.get(rom[0x149], 0)
    if ram > save_size:
        notes.append('It saves %d KB, but this cart\'s save memory holds %d KB.' % (ram // 1024, save_size // 1024))
    return padded, header_title(rom), notes


# ---------------------------------------------------------------- layout

def _directory(games, placed, own_art=None, own_art_offset=0):
    entries = bytearray()
    for g, (offset, art_offset) in zip(games, placed):
        e = bytearray(ENTRY2_SIZE)
        e[0:4] = ENTRY2_MAGIC
        e[4] = g.system
        e[5] = 1 if g.art else 0
        e[6:8] = b'\xff\xff'
        art = g.art or b''
        e[8:32] = struct.pack('<IIIIII', offset, len(g.data), crc32(g.data),
                              art_offset if art else 0, len(art), crc32(art) if art else 0)
        raw = check_name(g.name)
        e[32:32 + len(raw)] = raw
        e[104:128] = b'\xff' * 24
        entries += e
    size = (DIR2_HEADER + len(entries) + BLOCK - 1) // BLOCK * BLOCK
    head = bytearray(b'\xff' * DIR2_HEADER)
    head[0:16] = DIR2_MAGIC
    head[16:28] = struct.pack('<III', len(games), crc32(bytes(entries)), size)
    head[28:32] = struct.pack('<I', crc32(bytes(head[:28])))
    if own_art:
        fields = struct.pack('<III', own_art_offset, len(own_art), crc32(own_art))
        head[OWN_ART_AT:OWN_ART_AT + 16] = fields + struct.pack('<I', crc32(fields))
    return bytes(head + entries)


OWN_ART_AT = 32   # in the version 2 header: own-game art offset, size, CRC, then a CRC-32 of those 12 bytes


def _own_art(image, d):
    """The own game's box art recorded in the version 2 header at d, or None."""
    f = bytes(image[d + OWN_ART_AT:d + OWN_ART_AT + 16])
    offset, size, art_crc, check = struct.unpack('<IIII', f)
    if check != crc32(f[:12]) or not 0 < size <= 0x10000 or offset + size > len(image):
        return None
    art = bytes(image[offset:offset + size])
    return art if crc32(art) == art_crc else None


def _align(n, a=BLOCK):
    return (n + a - 1) // a * a


def directory_bytes(count):
    return _align(DIR2_HEADER + count * ENTRY2_SIZE)


def usage(capacity, games, own=0, dedicated=False, own_art=None):
    """Where the space goes: [(label, kind, bytes)], kind in own/stub/directory/game/art/free."""
    parts = []
    base = own if not dedicated else 0x4000
    parts.append(('Cart program' if dedicated else 'Cart\'s own game', 'stub' if dedicated else 'own', base))
    parts.append(('Game list', 'directory', directory_bytes(len(games))))
    for g in games:
        parts.append((g.name, 'game', _align(len(g.data))))
    art = sum(_align(len(g.art)) for g in games if g.art) + (_align(len(own_art)) if own_art and not dedicated else 0)
    if art:
        parts.append(('Box art', 'art', art))
    used = sum(p[2] for p in parts)
    parts.append(('Free', 'free', max(0, capacity - used)))
    return parts, used


def build(capacity, games, own_image=None, dedicated=False, own_art=None):
    """A whole-cart image (0xFF where unused). own_image: the current cart
    contents, whose own game is kept when not dedicated; own_art: its box art."""
    own_art = None if dedicated else own_art
    seen = set()
    for g in games:
        check_name(g.name)
        if g.name.lower() in seen:
            raise CartError('Two games are named %s.' % g.name)
        seen.add(g.name.lower())
    if dedicated:
        image = bytearray(b'\xff' * capacity)
        image[0:0x4000] = stub_bank(games)
        d = DEDICATED_DIR
    else:
        size = own_size(own_image) if own_image else 0
        if not size:
            raise CartError('This cart has no Game Boy game of its own to keep.')
        image = bytearray(b'\xff' * capacity)
        image[0:size] = own_image[0:size]
        d = size
    offset = d + directory_bytes(len(games))
    placed = []
    for g in games:
        placed.append([offset, 0])
        offset = _align(offset + len(g.data))
    for p, g in zip(placed, games):
        if g.art:
            p[1] = offset
            offset = _align(offset + len(g.art))
    own_art_offset = offset
    if own_art:
        offset = _align(offset + len(own_art))
    if offset > capacity:
        raise CartFull(offset, capacity)
    for (game_offset, art_offset), g in zip(placed, games):
        image[game_offset:game_offset + len(g.data)] = g.data
        if g.art:
            image[art_offset:art_offset + len(g.art)] = g.art
    if own_art:
        image[own_art_offset:own_art_offset + len(own_art)] = own_art
    directory = _directory(games, placed, own_art, own_art_offset)
    image[d:d + len(directory)] = directory
    if dedicated:
        finish_header(image)
    return bytes(image)


def plan(current, target, erase_block=ERASE_BLOCK):
    """Per erase block (64 KiB, or the chip's bigger sector): ('keep', o), ('program', o, [1 KiB offsets]) or
    ('erase', o, [1 KiB offsets to program after the erase])."""
    steps = []
    for o in range(0, len(target), erase_block):
        cur, want = current[o:o + erase_block], target[o:o + erase_block]
        if cur == want:
            steps.append(('keep', o))
            continue
        clears_only = all((w & ~c) & 0xff == 0 for c, w in zip(cur, want))
        if clears_only:
            blocks = [o + b for b in range(0, len(want), BLOCK) if cur[b:b + BLOCK] != want[b:b + BLOCK]]
            steps.append(('program', o, blocks))
        else:
            blocks = [o + b for b in range(0, len(want), BLOCK) if want[b:b + BLOCK] != b'\xff' * BLOCK]
            steps.append(('erase', o, blocks))
    return steps


def erase_block_for(sector):
    """The erase block for a chip whose largest sector the firmware reports (0 or absent: older firmware,
    whose chips all have 64 KiB or smaller sectors)."""
    sector = int(sector or 0)
    if sector <= ERASE_BLOCK:
        return ERASE_BLOCK
    if sector & (sector - 1) or sector > 4 * ERASE_BLOCK:
        raise CartError('This cart\'s flash erases %d KB at a time, which Magic Trick can\'t handle.' % (sector // 1024))
    return sector


def plan_bytes(steps):
    return sum(len(s[2]) * BLOCK for s in steps if s[0] != 'keep')


# ---------------------------------------------------- saves and states

def _cluster(n):
    return _align(n, CLUSTER) if n else 0


def save_bytes(game):
    """Worst case the game needs for its save and three save states."""
    if game.system == 1:
        return _cluster(GG_SAVE_MAX) + STATE_SLOTS * _cluster(STATE_HEADER + GG_STATE)
    if game.system == 2:
        return _cluster(512) + STATE_SLOTS * _cluster(STATE_HEADER + LYNX_STATE)
    if game.system == 3:
        return _cluster(NES_SAVE_MAX) + STATE_SLOTS * _cluster(STATE_HEADER + NES_STATE)
    if game.system == 4:   # no battery saves
        return STATE_SLOTS * _cluster(STATE_HEADER + MINI_STATE)
    if game.system == 5:   # no battery saves
        return STATE_SLOTS * _cluster(STATE_HEADER + ATARI_STATE)
    if game.system == 6:   # no save states
        return 0 if game.is_bios else _cluster(NGP_SAVE)
    if game.system == 7:   # save states only on an SD card (up to several MB each)
        return 0 if game.is_bios else _cluster(512)
    ram = 0
    if len(game.data) > 0x149:
        ram = {0: 0, 1: 2048, 2: 8192, 3: 32768, 4: 131072, 5: 65536}.get(game.data[0x149], 0)
        if game.data[0x147] in (0x05, 0x06):   # MBC2: 512 nibbles
            ram = 512
    rtc = 48 if len(game.data) > 0x147 and game.data[0x147] in (0x0f, 0x10) else 0
    return _cluster(ram) + _cluster(rtc) + STATE_SLOTS * _cluster(STATE_HEADER + GB_STATE_CORE + ram)


def store_usage(games):
    """[(name, bytes)] for the internal store, plus the Game Gear working copy."""
    parts = [(g.name, save_bytes(g)) for g in playable(games)]
    if any(g.system == 6 for g in playable(games)):
        parts.append(('Neo Geo Pocket working copy', NGP_WORK))
    if any(g.system == 7 for g in playable(games)):
        parts.append(('PICO-8 working copy', PICO8_WORK))
    if any(g.system == 1 for g in games):
        parts.append(('Game Gear working copy', _cluster(GG_MIRROR + 20)))
    return parts, sum(p[1] for p in parts)


# ------------------------------------------------- dedicated cart program
# A small Game Boy Color program: the Magic Trick logo, the game and
# LOADING..., shown after the intro while a Magic Trick Chromatic loads it.

W, H = 160, 144
NAVY, WHITE, BLUE, SKY = (6, 10, 25), (244, 247, 249), (47, 103, 192), (91, 196, 255)
CANDIDATES = [NAVY, WHITE, BLUE, SKY, (236, 50, 78), (255, 185, 92), (146, 175, 220), (26, 56, 108)]
HIDE_FRAMES = 180   # black for ~3 s at power-on, so the card only shows after the intro
DMG_BGP = 0x1b
LOGO = bytes.fromhex('ceed6666cc0d000b03730083000c000d0008111f8889000edccc6ee6dddd'
                     'd999bbbb67636e0eecccdddc999fbbb9333e')


def read_ppm(path):
    data = Path(path).read_bytes()
    parts, pos = [], 0
    while len(parts) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        parts.append(data[pos:end])
        pos = end
    pos += 1
    w, h = int(parts[1]), int(parts[2])
    px = data[pos:pos + w * h * 3]
    return w, h, [[tuple(px[(y * w + x) * 3:(y * w + x) * 3 + 3]) for x in range(w)] for y in range(h)]


def banner_font():
    """The menu's 8x8 banner face (components/osd/system/banner_font.c)."""
    values = (ASSETS / 'cart_font.bin').read_bytes()
    return {chr(32 + i): list(values[i * 8:i * 8 + 8]) for i in range(95)}


def text_width(text, scale=1):
    if not text:
        return 0
    adv = sum((4 if c == ' ' else 9) * scale for c in text)
    return adv - (4 if text[-1] == ' ' else 1) * scale


def draw_text(pixels, font, text, x, y, scale, color):
    for c in text:
        rows = font.get(c, font['?'])
        for r, bits in enumerate(rows):
            for col in range(8):
                if bits & (0x80 >> col):
                    for dy in range(scale):
                        for dx in range(scale):
                            px, py = x + col * scale + dx, y + r * scale + dy
                            if 0 <= px < W and 0 <= py < H:
                                pixels[py][px] = color
        x += (4 if c == ' ' else 9) * scale


def centered(pixels, font, text, y, scale, color):
    draw_text(pixels, font, text, (W - text_width(text, scale)) // 2, y, scale, color)


def game_title(names):
    names = [n for n in names if not is_bios(n)]
    if len(names) != 1:
        return '%d GAMES' % len(names)
    # "Ninja Gaiden III - The Ancient Ship of Doom (USA, Europe)" -> "NINJA GAIDEN III".
    stem = Path(names[0]).stem
    return (stem.split(' (')[0].split(' - ')[0].strip() or stem).upper()


def title_card(names):
    font = banner_font()
    pixels = [[NAVY] * W for _ in range(H)]
    lw, lh, logo = read_ppm(ASSETS / 'cart_logo.ppm')
    top, left = 12, (W - lw) // 2
    for y in range(lh):
        pixels[top + y][left:left + lw] = logo[y]
    title = game_title(names)
    while text_width(title) > 152:
        title = title[:-1].rstrip()
    centered(pixels, font, title, 114, 1, WHITE)
    centered(pixels, font, 'LOADING...', 128, 1, SKY)
    return pixels


def _dist(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b))


def _nearest(color, choices):
    return min(choices, key=lambda c: _dist(color, c))


def cgb_screen(pixels):
    """Game Boy Color background: each 8x8 tile picks one of 8 palettes of 4
    colors. Returns (tiles bank 0, tiles bank 1, map, attributes, palettes)."""
    blocks = []
    for ty in range(18):
        for tx in range(20):
            block = [_nearest(pixels[ty * 8 + r][tx * 8 + c], CANDIDATES) for r in range(8) for c in range(8)]
            counts = {}
            for c in block:
                counts[c] = counts.get(c, 0) + 1
            keep = sorted(counts, key=lambda c: -counts[c])[:4]
            blocks.append([_nearest(c, keep) for c in block])
    sets = sorted({frozenset(b) for b in blocks}, key=len, reverse=True)
    palettes = []
    for colors in sets:
        if any(colors <= p for p in palettes):
            continue
        fits = [p for p in palettes if len(p | colors) <= 4]
        if fits:
            best = min(fits, key=lambda p: len(p | colors))
            palettes[palettes.index(best)] = best | colors
        elif len(palettes) < 8:
            palettes.append(set(colors))
        else:
            raise CartError('title card needs more than 8 palettes')
    palettes = [sorted(p, key=lambda c: (c != NAVY, c)) for p in palettes]
    pal_bytes = bytearray()
    for p in palettes:
        p = p + [p[0]] * (4 - len(p))
        for r, g, b in p:
            pal_bytes += struct.pack('<H', (r >> 3) | (g >> 3) << 5 | (b >> 3) << 10)
    pal_bytes += bytes(64 - len(pal_bytes))
    tiles, index, tmap, attrs = [], {}, bytearray(), bytearray()
    for block in blocks:
        best = min(range(len(palettes)),
                   key=lambda i: sum(_dist(c, _nearest(c, palettes[i])) for c in block))
        pal = palettes[best]
        ids = [pal.index(_nearest(c, pal)) for c in block]
        tile = bytearray()
        for r in range(8):
            row = ids[r * 8:r * 8 + 8]
            tile.append(sum(0x80 >> i for i, v in enumerate(row) if v & 1))
            tile.append(sum(0x80 >> i for i, v in enumerate(row) if v & 2))
        tile = bytes(tile)
        if tile not in index:
            index[tile] = len(tiles)
            tiles.append(tile)
        n = index[tile]
        tmap.append(n & 0xff)
        attrs.append(best | (0x08 if n >= 256 else 0))
    if len(tiles) > 512:
        raise CartError('title card needs %d tiles (max 512)' % len(tiles))
    return b''.join(tiles[:256]), b''.join(tiles[256:]), bytes(tmap), bytes(attrs), bytes(pal_bytes), palettes, blocks


def preview_pixels(blocks, palettes):
    """What the Game Boy Color shows (tile colors after the palette fit)."""
    px = [[NAVY] * W for _ in range(H)]
    for i, block in enumerate(blocks):
        ty, tx = divmod(i, 20)
        best = min(palettes, key=lambda p: sum(_dist(c, _nearest(c, p)) for c in block))
        for j, c in enumerate(block):
            px[ty * 8 + j // 8][tx * 8 + j % 8] = _nearest(c, best)
    return px


def write_ppm(pixels, path, zoom=4):
    out = bytearray(('P6\n%d %d\n255\n' % (W * zoom, H * zoom)).encode())
    for row in pixels:
        line = b''.join(bytes(c) * zoom for c in row)
        out += line * zoom
    Path(path).write_bytes(out)


def assemble(tiles0, tiles1, tmap, attrs, pal):
    """SM83 code at 0x150; data follows. Returns bank 0 (16 KiB). Loads the
    background with the LCD off and every palette black, keeps it black for
    HIDE_FRAMES (the Magic Trick intro plays over it), then sets the palettes
    and idles."""
    code = bytearray()
    fix = {}

    def emit(*b):
        code.extend(b)

    def ref(label):
        fix[len(code)] = label
        code.extend(b'\0\0')

    def copy(dst, label, length):
        emit(0x21, *struct.pack('<H', dst))      # ld hl,dst
        emit(0x11); ref(label)                   # ld de,label
        emit(0x01, *struct.pack('<H', length))   # ld bc,length
        emit(0xcd); ref('copy')                  # call copy

    def copy_map(label):
        emit(0x21, 0x00, 0x98)                   # ld hl,$9800
        emit(0x11); ref(label)                   # ld de,label
        emit(0xcd); ref('copymap')               # call copymap

    wait_vblank = (0xf0, 0x44, 0xfe, 0x90, 0x20, 0xfa)
    emit(0xf3)                                   # di
    emit(0x31, 0xfe, 0xff)                       # ld sp,$fffe
    emit(0xf0, 0x44, 0xfe, 0x90, 0x38, 0xfa)     # wait for vblank
    emit(0xaf, 0xe0, 0x40)                       # LCD off
    emit(0x3e, 0x80, 0xe0, 0x68)                 # BG palettes, auto-increment
    emit(0x06, 64, 0xaf)
    emit(0xe0, 0x69, 0x05, 0x20, 0xfb)           # all black
    emit(0x3e, 0x01, 0xe0, 0x4f)                 # VRAM bank 1
    copy(0x8000, 'tiles1', len(tiles1))
    copy_map('attrs')
    emit(0xaf, 0xe0, 0x4f)                       # VRAM bank 0
    copy(0x8000, 'tiles0', len(tiles0))
    copy_map('map')
    emit(0x3e, DMG_BGP, 0xe0, 0x47)
    emit(0xaf, 0xe0, 0x42, 0xe0, 0x43)
    emit(0x3e, 0x91, 0xe0, 0x40)                 # LCD on
    emit(0x0e, HIDE_FRAMES)
    emit(*wait_vblank)
    emit(0xf0, 0x44, 0xfe, 0x90, 0x28, 0xfa)
    emit(0x0d, 0x20, 0xf1)
    emit(*wait_vblank)
    emit(0x3e, 0x80, 0xe0, 0x68)
    emit(0x21); ref('pal')
    emit(0x06, 64)
    emit(0x2a, 0xe0, 0x69, 0x05, 0x20, 0xfa)
    emit(0x18, 0xfe)                             # idle
    labels = {'copy': 0x150 + len(code)}
    emit(0x78, 0xb1, 0xc8)
    emit(0x1a, 0x13, 0x22, 0x0b, 0x78, 0xb1, 0x20, 0xf8, 0xc9)
    labels['copymap'] = 0x150 + len(code)
    emit(0x0e, 18)
    emit(0x06, 20)
    emit(0x1a, 0x13, 0x22, 0x05, 0x20, 0xfa)
    emit(0xd5, 0x11, 12, 0x00, 0x19, 0xd1)
    emit(0x0d, 0x20, 0xef, 0xc9)

    data = bytearray()
    for name, blob in (('tiles0', tiles0), ('tiles1', tiles1), ('map', tmap), ('attrs', attrs), ('pal', pal)):
        labels[name] = 0x150 + len(code) + len(data)
        data += blob
    for at, label in fix.items():
        code[at:at + 2] = struct.pack('<H', labels[label])
    bank = bytearray(b'\xff' * 0x4000)
    bank[0:0x100] = b'\0' * 0x100
    bank[0x100:0x104] = bytes([0x00, 0xc3, 0x50, 0x01])   # nop; jp $150
    bank[0x104:0x134] = LOGO
    body = bytes(code) + bytes(data)
    assert 0x150 + len(body) <= 0x4000, len(body)
    bank[0x150:0x150 + len(body)] = body
    return bank


def stub_bank(games):
    tiles0, tiles1, tmap, attrs, pal, _, _ = cgb_screen(title_card([g.name for g in games]))
    return assemble(tiles0, tiles1, tmap, attrs, pal)


def finish_header(image, title=b'MAGIC TRICK'):
    image[0x134:0x143] = title.ljust(15, b'\0')[:15]
    image[0x143] = 0x80          # Game Boy Color compatible
    image[0x144:0x146] = b'00'
    image[0x146] = 0
    image[0x147] = 0x19          # MBC5
    code = (len(image) // 0x8000).bit_length() - 1
    assert 0x8000 << code == len(image)
    image[0x148] = code
    image[0x149] = 0
    image[0x14a] = 1
    image[0x14b] = 0x33
    image[0x14c] = 0
    image[0x14d] = (-sum(image[0x134:0x14d]) - (0x14d - 0x134)) & 0xff
    total = (sum(image) - image[0x14e] - image[0x14f]) & 0xffff
    image[0x14e:0x150] = struct.pack('>H', total)


# --------------------------------------------------------- USB and Wi-Fi

class CartAccess:
    """The cartridge in a Chromatic's Game Boy core: read, erase 64 KiB blocks,
    program, CRC. Subclasses move the bytes (USB console or Wi-Fi Files)."""
    capacity = 0
    save_size = 0                # cartridge save memory (battery RAM / FRAM)
    erase_block = ERASE_BLOCK    # what one erase clears: 64 KiB, or the chip's bigger sector (firmware's "sector")
    run_limit = BLOCK            # bytes per program request

    REUSE_GIVE_UP = 8   # blocks checked in a row with none unchanged: the earlier backup is another cart
    crc_saves_time = True   # False where a CRC costs as much as reading the block (Wi-Fi)
    RETRIES = 5         # reconnects for one request before a write stops
    RETRY_PAUSE = 2     # s before the first reconnect; more for each one after

    # ---- every request goes through again(): the link can drop one now and then (a timeout, a damaged reply,
    # the Chromatic ending the session), and on a 32 MB cart a write makes thousands of them. Each request is
    # safe to repeat: reads and checksums change nothing, an erase finds blocks already erased blank, and
    # programming the same 1 KiB again writes the same bits.

    can_reconnect = False

    def reconnect(self):
        """Open the link and the cart again after a dropped request."""
        raise NotImplementedError

    @staticmethod
    def transient(exc):
        if isinstance(exc, CartError) and not isinstance(exc, LinkError):
            return False
        if not isinstance(exc, (LinkError, TimeoutError, OSError)) and type(exc).__name__ != 'UsbError':
            return False
        return not any(word in str(exc) for word in FINAL_ERRORS)

    def again(self, what, call, *args):
        import time
        tries = 0
        while True:
            try:
                return call(*args)
            except Exception as exc:
                tries += 1
                if tries > self.RETRIES or not self.can_reconnect or not self.transient(exc):
                    raise
                print('%s stopped (%s). Reconnecting and trying again (%d of %d).' % (what, exc, tries, self.RETRIES),
                      flush=True)
            while True:   # a reconnect that fails counts as a try: the Chromatic may still be ending the session
                time.sleep(min(self.RETRY_PAUSE * tries, 5 * self.RETRY_PAUSE))
                try:
                    self.reconnect()
                    break
                except Exception as exc:
                    tries += 1
                    if tries > self.RETRIES or not self.transient(exc):
                        raise
                    print('Reconnecting didn\'t work (%s). Trying again (%d of %d).' % (exc, tries, self.RETRIES),
                          flush=True)

    def crc(self, offset, length):
        return self.again('Checking 0x%x' % offset, self._crc, offset, length)

    def erase(self, offset):
        return self.again('Erasing 0x%x' % offset, self._erase, offset)

    def program(self, offset, data):
        return self.again('Writing 0x%x' % offset, self._program, offset, data)

    def read_range(self, offset, length):
        return self.again('Reading 0x%x' % offset, self._read_range, offset, length)

    def read(self, progress=None):
        """The whole cart, 64 KiB per request."""
        out = bytearray(self.capacity)
        step = 64 * BLOCK
        for o in range(0, self.capacity, step):
            n = min(step, self.capacity - o)
            out[o:o + n] = self.read_range(o, n)
            if progress:
                progress(o + n, self.capacity)
        return bytes(out)

    def read_save(self):
        return self.again('Reading the save memory', self._read_save)

    def write_save(self, data):
        return self.again('Writing the save memory', self._write_save, data)

    def write_check(self, current, target, steps, after_stop=False):
        """Before a write: is this the cart that was read, and what is left to do? Each block the write changes
        (and block 0, the cart's identity) must still hold what was read, or already hold what is to be written:
        a write that stopped part way leaves those, and they are skipped now. after_stop (a write of this same
        target stopped earlier): one block may hold neither, the one being written when it stopped, and it is
        written again. Returns (the steps to do, bytes already written), or None when the cart isn't the one
        that was read."""
        unit = self.erase_block
        touched = {s[1] for s in steps if s[0] != 'keep'}
        done, neither = set(), 0
        for o in sorted(touched | {0}):
            n = min(unit, len(target) - o)
            crc = self.crc(o, n)
            if crc == crc32(current[o:o + n]):
                continue
            if crc == crc32(target[o:o + n]):
                done.add(o)
            else:
                neither += 1
                if neither > (1 if after_stop else 0):
                    return None
        left = [s for s in steps if s[0] == 'keep' or s[1] not in done]
        return left, sum(len(s[2]) * BLOCK for s in steps if s[0] != 'keep' and s[1] in done)

    def read_reusing(self, earlier, progress=None, log=print):
        """Read the whole cart, taking each 64 KiB block whose CRC on the cart matches an earlier backup
        from that backup instead of moving it over the link (over USB a CRC costs about half a read).
        earlier: paths of earlier whole-cart backups, newest first. Block 0 is always read; the backup
        whose block 0 is the same is preferred. Returns (image, backup used or None, bytes reused).
        Where CRCs save nothing, the cart is read plainly and only an identical earlier backup is named."""
        if not self.crc_saves_time:
            image = self.read(progress)
            for path in earlier:
                try:
                    same = Path(path).read_bytes() == image
                except OSError:
                    continue
                if same:
                    log('The cart is unchanged since the backup %s.' % Path(path).name)
                    return image, path, len(image)
            return image, None, 0
        first = self.read_range(0, min(ERASE_BLOCK, self.capacity))
        chosen, old = None, b''
        for path in earlier:
            try:
                data = Path(path).read_bytes()
            except OSError:
                continue
            if len(data) != self.capacity:
                continue
            if data[:len(first)] == first:
                chosen, old = path, data
                break
            if chosen is None:
                chosen, old = path, data
        out = bytearray(self.capacity)
        out[:len(first)] = first
        reused = len(first) if old[:len(first)] == first else 0
        hits = misses = 0   # blocks after block 0 (a header alone says little)
        if progress:
            progress(len(first), self.capacity)
        for o in range(len(first), self.capacity, ERASE_BLOCK):
            n = min(ERASE_BLOCK, self.capacity - o)
            if old and self.crc(o, n) == crc32(old[o:o + n]):
                out[o:o + n] = old[o:o + n]
                reused, hits = reused + n, hits + 1
            else:
                out[o:o + n] = self.read_range(o, n)
                misses += 1
                if old and not hits and misses >= self.REUSE_GIVE_UP:
                    log('The cart doesn\'t match its last backup here, so it is read in full.')
                    old = b''
            if progress:
                progress(o + n, self.capacity)
        if chosen is not None and reused == self.capacity:
            log('The cart is unchanged since the backup %s, so only its checksums were read.' % Path(chosen).name)
        elif chosen is not None and reused:
            log('%d of %d KB were unchanged since the backup %s, so only the rest was read.'
                % (reused // 1024, self.capacity // 1024, Path(chosen).name))
        return bytes(out), (chosen if reused else None), reused

    def matches(self, image, offsets):
        """Whether the cart holds image's bytes in these erase blocks."""
        n = self.erase_block
        return all(self.crc(o, min(n, len(image) - o)) == crc32(image[o:o + n]) for o in offsets)

    def program_blocks(self, target, offsets, progress=None, done=0, total=None):
        """Program these 1 KiB blocks of target, contiguous ones together."""
        offsets = sorted(offsets)
        total = total or len(offsets) * BLOCK
        i = 0
        while i < len(offsets):
            j = i + 1
            while j < len(offsets) and offsets[j] == offsets[j - 1] + BLOCK and (j - i + 1) * BLOCK <= self.run_limit:
                j += 1
            start, end = offsets[i], offsets[j - 1] + BLOCK
            self.program(start, target[start:end])
            done += end - start
            if progress:
                progress(done, total)
            i = j
        return done

    def write(self, current, target, progress=None, log=print, after_stop=False):
        """Change the cart from current to target (both whole-cart images).
        Only the blocks that change (and block 0, the cart's identity) are
        checked before and after: every programmed 1 KiB is read back by the
        firmware as it goes. Returns the plan's steps."""
        steps = plan(current, target, self.erase_block)
        touched = [s[1] for s in steps if s[0] != 'keep']
        checked = self.write_check(current, target, steps, after_stop)
        if checked is None:
            raise CartError('The cart isn\'t the one that was read (or it changed since). Nothing was written.')
        left, done = checked
        total = max(1, plan_bytes(steps))
        for step in left:
            if step[0] == 'keep':
                continue
            if step[0] == 'erase':
                self.erase(step[1])
            done = self.program_blocks(target, step[2], progress, done, total)
        if not self.matches(target, touched):
            raise CartError('The cart doesn\'t match what was written. Nothing was lost: write it again '
                            'or restore the backup.')
        return steps


class CartUsb(CartAccess):
    """Over USB (USB TRANSFERS on), through library.UsbTarget's session."""

    def __init__(self, usb, connect=None):
        """connect: makes a new library.UsbTarget, for reconnecting after a dropped request."""
        self.usb, self.connect = usb, connect
        self._open()

    def _open(self):
        usb = self.usb
        usb._timeout(30)
        usb._send(b'\x20')
        rec = usb._record()
        if not rec.startswith('CART capacity='):
            raise CartError('The Chromatic did not open the cart (%r).' % rec)
        fields = dict(f.split('=', 1) for f in rec.split()[1:])
        capacity, save_size = int(fields['capacity']), int(fields.get('save', 0))
        erase_block = erase_block_for(fields.get('sector', 0))
        if self.capacity and (capacity, save_size, erase_block) != (self.capacity, self.save_size, self.erase_block):
            raise CartError('The cart answered as a different one after reconnecting. Read it again.')
        self.capacity, self.save_size, self.erase_block = capacity, save_size, erase_block
        self._end_request()

    @property
    def can_reconnect(self):
        return self.connect is not None

    def reconnect(self):
        self.usb.drop()
        self.usb = self.connect()
        self._open()

    def _end_request(self):
        """The request's OK. If that line arrives damaged or not at all, the Chromatic has still finished
        the request and waits for the next one, so the sequence moves on."""
        usb = self.usb
        usb._timeout(LINE_GAP)
        while True:
            try:
                rec = usb._record()
            except TimeoutError:
                break
            if rec == 'OK seq=%d' % usb.seq or not rec.startswith(('OK seq=', 'CDATA ', 'CDIR ', 'CCRC ', 'CART ')):
                break   # (a line damaged beyond recognition ends it too)
        usb.seq += 1

    def _read_range(self, offset, length):
        return self._read(0x21, length, 64, start=offset)

    def _read(self, op, total, per, progress=None, start=0):
        """Read total bytes from start, per 1 KiB blocks to a request. Some USB serial links (seen on a Windows PC)
        drop a byte now and then: a block whose line arrives damaged, or not at all, is asked for again."""
        out = bytearray(start + total)
        end = start + total
        for o in range(start, end, per * BLOCK):
            want, stuck = set(range(o, min(o + per * BLOCK, end), BLOCK)), 0
            while want:
                lo, hi = min(want), max(want) + BLOCK
                got = self._request(op, lo, (hi - lo) // BLOCK, want, out)
                want -= got
                stuck = 0 if got else stuck + 1
                if stuck >= READ_TRIES:
                    raise LinkError('The USB connection kept losing data, so the cart couldn\'t be read. Nothing '
                                    'was changed. Try another USB port (not a hub) or cable, or use Wi-Fi.')
                if want:
                    print('USB: %d KB arrived damaged near 0x%x; reading it again' % (len(want), lo), flush=True)
            if progress:
                progress(min(o + per * BLOCK, end) - start, total)
        return bytes(out[start:])

    def _request(self, op, offset, n, want, out):
        """One read request: store the good blocks among want in out and return their offsets. Damaged lines
        and lines left over from an earlier request are skipped. The device always ends a request with its OK;
        if that line is lost, it is waiting for the next request, so the sequence moves on anyway."""
        import base64
        import binascii
        usb, got, heard = self.usb, set(), False
        usb._timeout(60)
        usb._send(bytes([op]) + struct.pack('<II', offset, n))
        while True:
            try:
                rec = usb._record()
            except TimeoutError:
                if not heard:
                    raise   # nothing came back: the Chromatic isn't answering
                usb.seq += 1
                return got
            heard = True
            usb._timeout(LINE_GAP)   # the next line comes quickly once data flows
            if rec.startswith('OK seq='):
                try:
                    seq = int(rec[7:])
                except ValueError:
                    continue
                if seq == usb.seq:
                    usb.seq += 1
                    return got
                continue   # a stale or damaged OK
            if not rec.startswith('CDATA '):
                continue
            try:
                at, data = rec[6:].split(' ', 1)
                at, block = int(at, 16), base64.b64decode(data, validate=True)
            except (ValueError, binascii.Error):
                continue
            if at in want and len(block) == BLOCK:
                out[at:at + BLOCK] = block
                got.add(at)

    def _crc(self, offset, length):
        self.usb._timeout(120)
        self.usb._send(b'\x24' + struct.pack('<II', offset, length))
        rec = self.usb._record()
        if not rec.startswith('CCRC crc='):
            raise LinkError('unexpected cart reply %r' % rec)
        self.usb._ok()
        return int(rec[9:], 16)

    def _erase(self, offset):
        length = b'' if self.erase_block == ERASE_BLOCK else struct.pack('<I', self.erase_block)
        self.usb._exchange(b'\x22' + struct.pack('<I', offset) + length, seconds=180)

    def _program(self, offset, data):
        for at in range(0, len(data), BLOCK):
            self.usb._exchange(b'\x23' + struct.pack('<I', offset + at) + data[at:at + BLOCK], seconds=30)

    def _read_save(self):
        return self._read(0x26, self.save_size, 32)

    def _write_save(self, data):
        for at in range(0, len(data), BLOCK):
            self.usb._exchange(b'\x27' + struct.pack('<I', at) + data[at:at + BLOCK], seconds=30)

    def close(self):
        usb, games = self.usb, None
        usb._timeout(60)
        usb._send(b'\x25')
        while True:   # skips lines left over from a read that stopped early
            rec = usb._record()
            if rec.startswith('CDIR games='):
                games = int(rec.split('=', 1)[1])
            elif rec == 'OK seq=%d' % usb.seq:
                usb.seq += 1
                return games


class CartWifi(CartAccess):
    """Over Wi-Fi Files (MCU with /api/cart), through library.WifiTarget's session."""
    run_limit = 32 * BLOCK
    crc_saves_time = False   # measured: 32 CRCs of a 2 MB cart 99.8 s, a whole read 102 s

    def __init__(self, wifi):
        import json
        self.wifi, self.json = wifi, json
        try:
            reply = json.loads(self._call('POST', 'cart/open', timeout=60))
        except CartError as exc:
            if '(404)' in str(exc) or '(405)' in str(exc):
                raise CartError('This Chromatic\'s firmware can\'t reach the cart over Wi-Fi yet. Update Magic '
                                'Trick, or use USB.') from None
            raise
        self.capacity, self.save_size = int(reply['capacity']), int(reply.get('save', 0))
        self.erase_block = erase_block_for(reply.get('sector', 0))

    def _call(self, method, route, body=None, timeout=120):
        try:
            return self.wifi._request(method, route, body=body, timeout=timeout,
                                      headers={'Content-Type': 'application/octet-stream'} if body else None)
        except Exception as exc:   # library.WifiError / ConnectionError: keep the device's words
            if getattr(exc, 'status', None) == 409:
                raise CartError(GB_SIDE_ONLY) from None
            if getattr(exc, 'status', None) == 401:   # Wi-Fi Files restarted: it needs the new WEB CODE
                raise CartError(str(exc)) from None
            raise LinkError(str(exc)) from None

    can_reconnect = True

    def reconnect(self):
        self._call('POST', 'cart/open', timeout=60)   # the same session if the Chromatic kept it open

    def _read_range(self, offset, length):
        data = self._call('GET', 'cart/read?offset=%d&length=%d' % (offset, length))
        if len(data) != length:
            raise LinkError('The Chromatic sent %d of %d bytes at 0x%x.' % (len(data), length, offset))
        return data

    def _crc(self, offset, length):
        return int(self.json.loads(self._call('GET', 'cart/crc?offset=%d&length=%d' % (offset, length)))['crc32'], 16)

    def _erase(self, offset):
        length = '' if self.erase_block == ERASE_BLOCK else '&length=%d' % self.erase_block
        self._call('POST', 'cart/erase?offset=%d%s' % (offset, length), timeout=180)

    def _program(self, offset, data):
        self._call('PUT', 'cart/write?offset=%d' % offset, body=bytes(data))

    def _read_save(self):
        data = self._call('GET', 'cart/save?offset=0&length=%d' % self.save_size) if self.save_size else b''
        if len(data) != self.save_size:
            raise LinkError('The Chromatic sent %d of %d save bytes.' % (len(data), self.save_size))
        return data

    def _write_save(self, data):
        self._call('PUT', 'cart/save?offset=0', body=bytes(data))

    def close(self):
        return int(self.json.loads(self._call('POST', 'cart/close', timeout=120)).get('games', 0))
