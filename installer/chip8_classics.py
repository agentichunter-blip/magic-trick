"""Controls (and machine, where the file name doesn't say) for the classic CHIP-8 and SUPER-CHIP games, the
1990s collection that most CHIP-8 packs carry, written next to each game as the options file the
Chromatic's mini core reads ("<game>.ch8.cfg", mcu/main/mini_rom.h MiniRom_ApplyLine).

A CHIP-8 game reads a 16-key keypad (0-F), and every game picks its own keys. The firmware's default
buttons (Up 5, Down 8, Left 7, Right 9, A 6, B 4) suit Octo-era games, not these. The keys here come from
the CHIP-8 database (https://github.com/chip-8/chip-8-database, MIT) where it lists them, and otherwise
from each program's own key checks. The machine is the database's: "schip" for SUPER-CHIP games without
"(SCHIP)" in the file name, "chip48" for CHIP-48 (SUPER-CHIP's quirks at CHIP-8 speed). Programs are
matched by the CRC-32 and size of the file, so a renamed copy still gets its options.
"""
import zlib

# CRC-32: (title, size, machine ('' = by file name), keys for Up Down Left Right A B Select Start ('-' none))
GAMES = {
    0xb8d5810b: ('Alien', 806, '', '--3CA---'),
    0x4ad6578d: ('Ant - In Search of Coke', 3196, '', '--3CA---'),
    0x94274048: ('Blinky', 2528, '', '3678---1'),
    0x9d307e90: ('Blinky', 2356, 'schip', '3678---1'),
    0xd106c808: ('Blitz', 391, '', '----5---'),
    0xaaa44d0b: ('Brix', 280, '', '--46----'),
    0x57092130: ('Car Race', 320, '', '--78----'),
    0x9858889b: ('Connect 4', 194, 'schip', '--465---'),
    0x663e94c4: ('Field!', 860, '', 'CD7812-0'),
    0x432e2fe1: ('Guess the Number', 148, '', '----5---'),
    0x61861ae5: ('Hidden', 850, '', '28465---'),
    0xead625b8: ('Space Invaders', 1283, 'schip', '--465---'),
    0xa3d9307f: ('Joust', 2374, '', '--3CA---'),
    0x08a93fae: ('Kaleidoscope', 120, '', '284650--'),
    0x1096c3d5: ('Merlin', 345, '', '4875----'),
    0x6e485c29: ('Missile Command', 180, '', '----8---'),
    0xc4fe1d2c: ('Piper', 1828, '', '367814FB'),
    0x7d75a857: ('Pong', 246, '', '14------'),
    0x69970ad2: ('Pong 2', 264, '', '14------'),
    0x040ca946: ('Puzzle', 184, '', '2846----'),
    0x2ca57d57: ('Car Race Demo', 148, '', '--78----'),
    0x8819246c: ('Spacefight 2091', 2839, '', '--3CA---'),
    0x67e4bf9c: ('Syzygy', 946, 'chip48', '3678FE-B'),
    0xa929cb73: ('Tank Battle', 560, '', '28465---'),
    0x0ce70772: ('Tetris', 494, '', '4-564---'),
    0x3a297a10: ('Tic-Tac-Toe', 486, 'schip', ''),
    0xfbe18f8f: ('U-Boat', 2016, '', '-879E---'),
    0x331413e7: ('UFO', 224, '', '5-465---'),
    0x608c6ab0: ('Vertical Brix', 507, '', '14--7---'),
    0x0dbf7208: ('Vers', 230, '', '7A12----'),
    0xb2696048: ('Wipe Off', 206, '', '--465---'),
    0xfac6f666: ('SuperWorm V3', 360, '', '--98----'),
}

# machine -> its lines in the options file
_MACHINES = {'schip': ['platform=schip'], 'chip48': ['platform=chip8', 'quirks=shift,loadstore,jump,clip']}


def lookup(data):
    """The entry for a CHIP-8 file's bytes, or None."""
    entry = GAMES.get(zlib.crc32(data) & 0xffffffff)
    return entry if entry and entry[1] == len(data) else None


def options_text(data):
    """The options file for one of these games, or None for any other file."""
    entry = lookup(data)
    if not entry:
        return None
    title, _, machine, keys = entry
    lines = ['# %s: controls for the Chromatic' % title] + _MACHINES.get(machine, [])
    if keys:
        lines.append('keys=%s' % keys)
    return '\n'.join(lines) + '\n'
