"""CHIP-8 and SUPER-CHIP options for the programs of the CHIP-8 Archive, written next to each game as the
options file the Chromatic's mini core reads ("<game>.ch8.cfg", mcu/main/mini_rom.h MiniRom_ApplyLine).

The table comes from the archive's programs.json (https://github.com/JohnEarnest/chip8Archive, released
under CC0 1.0): per program the speed (Octo's tickrate: instructions per frame), the quirk flags and the
display colours. XO-CHIP programs are left out (the mini core runs CHIP-8 and SUPER-CHIP only). Programs
are matched by the CRC-32 of the file, so a renamed copy still gets its options.

Regenerate with:  python chip8_archive.py path/to/chip8Archive/programs.json path/to/chip8Archive/roms
"""
import json
import os
import sys
import zlib

# CRC-32: (archive name, title, size, platform, instructions per frame, quirks, background, foreground)
PROGRAMS = {
    0xe4df7599: ('1dcell', '1D Cellular Automata', 150, 'chip8', 1000, 'none', '#274A17', '#00F80A'),
    0x6181bfb8: ('8ceattourny_d1', '8CE Attourny - Disc 1', 2480, 'chip8', 7, 'none', '#0F0F0F', '#F1F1F1'),
    0xa0855bf8: ('8ceattourny_d2', '8CE Attourny - Disc 2', 2591, 'chip8', 7, 'none', '#0F0F0F', '#F1F1F1'),
    0x92464021: ('8ceattourny_d3', '8CE Attourny - Disc 3', 2285, 'chip8', 7, 'none', '#0F0F0F', '#F1F1F1'),
    0xf26e97f1: ('BadKaiJuJu', 'Bad Kaiju Ju', 346, 'chip8', 7, 'none', '#AAAAFF', '#330033'),
    0x7caf14b6: ('DVN8', 'DVN8', 3340, 'schip', 20, 'none', '#F0F0F0', '#1F1F1F'),
    0xcc8dacc1: ('RPS', 'RPS', 2017, 'chip8', 7, 'none', '#AA9999', '#220000'),
    0xdd2e5359: ('applejak', 'Applejak', 3580, 'schip', 100, 'shift,loadstore,jump,clip', '#001000', '#B00000'),
    0xf66a28d1: ('binding', 'The Binding of COSMAC', 3552, 'schip', 1000, 'clip', '#996600', '#FFCC00'),
    0x8bd69060: ('blackrainbow', 'Black Rainbow', 3302, 'schip', 20, 'none', '#808080', '#D3D3D3'),
    0xd5911fb9: ('br8kout', 'Br8kout', 199, 'chip8', 7, 'none', '#CA2553', '#FF84FE'),
    0x4fdc1b4a: ('bulb', 'Bulb', 3264, 'schip', 100, 'shift,loadstore,jump,clip', '#F9FFB3', '#1E90FF'),
    0x8958dbf2: ('carbon8', 'Carbon8', 2297, 'chip8', 15, 'none', '#0000FF', '#FFCC00'),
    0xca1ac4c4: ('caveexplorer', 'Cave Explorer', 3299, 'chip8', 20, 'none', '#996600', '#FFCC00'),
    0xc2947345: ('chipcross', 'Chipcross', 800, 'schip', 20, 'none', '#996600', '#FFCC00'),
    0xacae9fe6: ('chipquarium', 'Chipquarium', 1748, 'chip8', 15, 'logic,clip,vblank', '#0072FF', '#FFFFFF'),
    0xd3ae6f4c: ('chipwar', 'ChipWar', 1777, 'chip8', 15, 'none', '#6699FF', '#000066'),
    0x7a70657e: ('danm8ku', 'Danm8ku', 1319, 'chip8', 1000, 'none', '#000000', '#00FF00'),
    0x2d165ad4: ('dinorun', 'Dino Run', 520, 'chip8', 15, 'logic,clip,vblank', '#C7F0D8', '#004020'),
    0xedf2fe36: ('dodge', 'Dodge', 56, 'schip', 1000, 'none', '#996600', '#FFCC00'),
    0x407ab08d: ('down8', 'down8', 1610, 'chip8', 15, 'none', '#3DBDFA', '#27130F'),
    0x92e250ca: ('eaty', 'Eaty The Alien', 3431, 'schip', 200, 'none', '#AA7700', '#443300'),
    0x0927a336: ('flightrunner', 'Flight Runner', 295, 'chip8', 15, 'none', '#0000FF', '#FFCC00'),
    0x7bf7a0cc: ('fuse', 'Fuse', 424, 'chip8', 15, 'none', '#8BAC0F', '#306230'),
    0xe91548e2: ('ghostEscape', 'Ghost Escape', 135, 'chip8', 7, 'none', '#00FFFF', '#FF00FF'),
    0x611da88d: ('glitchGhost', 'Glitch Ghost', 2907, 'chip8', 200, 'none', '#555555', '#FFFFFF'),
    0x1e6e34bd: ('gradsim', 'Grad School Simulator 2014', 1326, 'schip', 20, 'none', '#808080', '#000000'),
    0x56e2dde0: ('horseWorldOnline', 'Horse World Online', 732, 'chip8', 30, 'none', '#A0CB6D', '#783809'),
    0x13b8e78e: ('horseyJump', 'Horsey Jump', 326, 'schip', 20, 'none', '#006C00', '#C3C3C3'),
    0x6c9503da: ('knight', 'Knight', 2684, 'schip', 200, 'none', '#996600', '#FFCC00'),
    0xda924def: ('knumberknower', 'Knumber Knower', 3220, 'chip8', 15, 'logic,clip,vblank', '#FFFFFF', '#000000'),
    0x97cd7896: ('masquer8', 'Masquer8', 3166, 'chip8', 15, 'none', '#1A3674', '#FF6666'),
    0x74f8eff0: ('mastermind', 'Mastermind', 2853, 'chip8', 20, 'none', '#005E20', '#FCFCFC'),
    0x7256fced: ('mato8', 'Mato8', 373, 'chip8', 15, 'none', '', ''),
    0xf0e63d84: ('mini-lights-out', 'Mini Lights Out', 563, 'chip8', 7, 'none', '', ''),
    0xebc46cb1: ('mondrian', 'Mondri8', 117, 'schip', 100, 'none', '#996600', '#FFCC00'),
    0x8951e67c: ('mrworm', 'Mr Worm', 507, 'schip', 20, 'none', '#664400', '#AA55AA'),
    0x093c5706: ('nokiatemplate', 'Nokia 3310 Template', 290, 'schip', 30, 'none', '#43523D', '#C7F0D8'),
    0x96eb506d: ('octoachip8story', 'Octo: a Chip 8 Story', 3581, 'chip8', 7, 'none', '#111111', '#EEEEEE'),
    0x35c089ce: ('octogon', 'Super Octogon', 3581, 'schip', 200, 'shift,loadstore,jump,clip', '#000000', '#FF69B4'),
    0x05b78845: ('octojam10title', 'Octojam 10 Title', 1890, 'chip8', 7, 'none', '#662200', '#FFAA00'),
    0xdcd6f5fc: ('octojam1title', 'Octojam 1 Title', 426, 'chip8', 7, 'none', '#AA4400', '#FFAA00'),
    0x7e6232aa: ('octojam2title', 'Octojam 2 Title', 1240, 'chip8', 7, 'none', '#AA4400', '#FFAA00'),
    0x51ad00fc: ('octojam3title', 'Octojam 3 Title', 402, 'chip8', 7, 'none', '#AA4400', '#FFAA00'),
    0x85cb8541: ('octojam4title', 'Octojam 4 Title', 472, 'chip8', 30, 'none', '#AA4400', '#FFAA00'),
    0x5d5d4ce3: ('octojam5title', 'Octojam 5 Title', 192, 'chip8', 7, 'none', '#FF69B4', '#000080'),
    0x997533d5: ('octojam6title', 'Octojam 6 Title', 1316, 'chip8', 7, 'none', '#AAAAFF', '#330033'),
    0x8ec85d5e: ('octojam7title', 'Octojam 7 Title', 1784, 'chip8', 30, 'none', '#662200', '#FF8C1F'),
    0x293224be: ('octojam8title', 'Octojam 8 Title', 444, 'chip8', 7, 'none', '#AA4400', '#FFAA00'),
    0x41e09a50: ('octojam9title', 'Octojam 9 Title', 690, 'chip8', 15, 'vblank', '#996600', '#FFCC00'),
    0xbc7eb54d: ('octopeg', 'Octopeg', 3512, 'schip', 200, 'none', '#113152', '#ACD5FF'),
    0xa5569572: ('octorancher', 'Octo Rancher', 3284, 'chip8', 7, 'none', '#0F0F0F', '#F1F1F1'),
    0x1325c13d: ('octovore', 'Octovore', 3549, 'schip', 120, 'none', '#8BDCE8', '#5B1B96'),
    0x04bcde0a: ('outlaw', 'Outlaw', 512, 'chip8', 15, 'none', '#664400', '#AA4400'),
    0x894aa05c: ('petdog', 'Pet Dog', 1869, 'chip8', 7, 'none', '#0C0C0C', '#FAFAFA'),
    0x661fc093: ('piper', 'Piper', 1588, 'chip8', 200, 'none', '#0000FF', '#FFCC00'),
    0x7245c957: ('pumpkindressup', 'Pumpkin "Dreess" Up', 1374, 'chip8', 7, 'none', '#FFA500', '#111122'),
    0x36df976a: ('rockto', 'Rockto', 1594, 'schip', 15, 'none', '#333333', '#CCCCCC'),
    0x8d462e0c: ('sens8tion', 'Sens8tion', 3575, 'schip', 20, 'shift,loadstore,jump', '#BAD9B6', '#1A3279'),
    0x7713ca7a: ('slipperyslope', 'Slippery Slope', 2482, 'chip8', 30, 'none', '#B0E0E6', '#000080'),
    0xc5847648: ('snake', 'Snake', 1438, 'schip', 15, 'none', '#30283E', '#84A174'),
    0xff73793b: ('snek', 'Snek', 65, 'chip8', 1000, 'none', '#996600', '#FFCC00'),
    0x1672d0eb: ('spacejam', 'Spacejam!', 1490, 'chip8', 100, 'none', '#111111', '#FCFCFC'),
    0x8267bfa6: ('spaceracer', 'Space Racer', 2270, 'chip8', 20, 'none', '#111111', '#FCFCFC'),
    0xf7cc571e: ('spockpaperscissors', 'Spock Paper Scissors', 1348, 'chip8', 15, 'none', '#323232', '#B4B4B4'),
    0x8d138689: ('squad', 'Squad', 2577, 'schip', 500, 'shift,loadstore,jump,clip', '#663300', '#FFAF00'),
    0x80433485: ('sub8', 'Sub-Terr8nia', 3579, 'schip', 60, 'none', '#000000', '#FFFFFF'),
    0x949512fa: ('superpong', 'Super Pong', 595, 'chip8', 30, 'none', '#C7F0D8', '#43523D'),
    0x0d5fe155: ('supersquare', 'Super Square', 1569, 'schip', 500, 'none', '#552200', '#FFFFFF'),
    0x846a766a: ('sweetcopter', 'Sw8 Copter', 409, 'schip', 100, 'none', '#117799', '#FFFFFF'),
    0xb9ee2e0b: ('tank', 'Tank!', 1993, 'chip8', 200, 'none', '', ''),
    0x586fbd42: ('tick', 'Tick', 826, 'chip8', 12, 'logic', '#1E1E1E', '#7BFF00'),
    0xecd5422f: ('tombstontipp', 'TOMB STON TIPP', 492, 'chip8', 7, 'none', '#000000', '#FFFFFF'),
    0x57bf1f94: ('turnover77', "Turnover '77", 2144, 'schip', 200, 'none', '#ED7F37', '#FFE900'),
    0x9af75a01: ('ultimatetictactoe', 'Ultimate Tic-tac-toe', 1596, 'schip', 7, 'none', '#FFFFFF', '#553300'),
    0x7f0d4ee5: ('wdl', 'WDL', 2905, 'chip8', 15, 'logic,clip,vblank', '#D3D3D3', '#808080'),
}

# Octo option names -> the mini core's quirk names (c8-rtl/c8_sys.v); missing options are off, as in Octo.
QUIRKS = [('shiftQuirks', 'shift'), ('loadStoreQuirks', 'loadstore'), ('jumpQuirks', 'jump'),
          ('logicQuirks', 'logic'), ('clipQuirks', 'clip'), ('vBlankQuirks', 'vblank')]
NAMED_COLORS = {'gray': '#808080', 'grey': '#808080', 'hotpink': '#FF69B4', 'white': '#FFFFFF', 'black': '#000000',
                'lightgray': '#D3D3D3', 'lightgrey': '#D3D3D3', 'powderblue': '#B0E0E6', 'navy': '#000080'}
CONFIG_SUFFIX = '.cfg'


def lookup(data):
    """The archive entry for a CHIP-8 file's bytes, or None."""
    entry = PROGRAMS.get(zlib.crc32(data) & 0xffffffff)
    return entry if entry and entry[2] == len(data) else None


def options_text(data):
    """The options file for a CHIP-8 Archive program, or None for any other file."""
    entry = lookup(data)
    if not entry:
        return None
    _, title, _, platform, ipf, quirks, background, foreground = entry
    lines = ['# %s, from the CHIP-8 Archive (CC0)' % title, 'platform=%s' % platform, 'ipf=%d' % ipf,
             'quirks=%s' % quirks]
    if background and foreground:
        lines.append('colors=%s,%s' % (background, foreground))
    return '\n'.join(lines) + '\n'


def _color(value):
    value = NAMED_COLORS.get(str(value).strip().lower(), str(value).strip())
    digits = value[1:] if value.startswith('#') else ''
    if len(digits) == 3:
        digits = ''.join(c * 2 for c in digits)
    if len(digits) != 6 or any(c not in '0123456789abcdefABCDEF' for c in digits):
        return ''
    return '#' + digits.upper()


def generate(programs_json, roms):
    """Rows of PROGRAMS from the archive's programs.json and roms folder."""
    with open(programs_json, encoding='utf-8') as f:
        programs = json.load(f)
    out = []
    for key, program in sorted(programs.items()):
        if program.get('platform') not in ('chip8', 'schip'):
            continue
        with open(os.path.join(roms, key + '.ch8'), 'rb') as f:
            data = f.read()
        options = program.get('options', {})
        quirks = ','.join(name for option, name in QUIRKS
                          if str(options.get(option, False)).lower() in ('true', '1')) or 'none'
        out.append('    0x%08x: (%r, %r, %r, %r, %d, %r, %r, %r),' % (
            zlib.crc32(data) & 0xffffffff, key, program['title'], len(data), program['platform'],
            int(options.get('tickrate', 15)), quirks, _color(options.get('backgroundColor', '')),
            _color(options.get('fillColor', ''))))
    return out


if __name__ == '__main__':
    print('\n'.join(generate(sys.argv[1], sys.argv[2])))
