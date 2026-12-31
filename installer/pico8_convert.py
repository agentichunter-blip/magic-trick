"""PICO-8 games for the Chromatic: a cart (.p8 or .p8.png) is converted once, on this computer, to the .p8c file
the PICO-8 core runs.

The converter is p8c by 1Retro, from their P8_MiSTer release. It isn't part of this installer: prepare() downloads it and
the matching BIOS from their release page the first time a PICO-8 game is added, and checks them against the hashes
below. A .p8c runs only on the BIOS version it was made for, so the two are always updated together. p8c makes
the game's module; the file is the BIOS's first 256 bytes, with the sizes filled in, followed by that module
(mcu/main/pico8_rom.h)."""
import hashlib, os, subprocess, sys, tempfile
from pathlib import Path

CART_SUFFIXES = ('.p8.png', '.p8')
BIOS_PATH = 'CHROMAGIC/BIOS/pico8.rom'
HEADER = 256
MAX_BYTES = 4 * 1024 * 1024      # kPico8MaxBytes in mcu/main/pico8_rom.h
TYPICAL_BYTES = 1300000          # median of 3,014 games, for time estimates before converting
TIMEOUT = 60                     # seconds; a game takes well under one
URL = 'https://github.com/one-retro/P8_MiSTer/releases/download/v1.3/'
BIOS_FILE = ('boot.rom', 'f0284dadd579d28e552b0502fd7d9c4f4c6bfd08c62e4bc3210b2014edce165e')
TOOL_FILES = {'darwin': ('p8c-macos-universal', 'f1b9902686aecdafd829797f636d9c157cd0be1fb5870af93129982f08d8e771'),
              'linux': ('p8c-linux-x86_64', '5412bfb96ab269462fdf8ffba81494769a18e0a0c50e4a14dd527fd6c0fcf691'),
              'win32': ('p8c-windows-x86_64.exe', 'efc28ebd7c84fd052ed794435cc937ee9352fab47c8ef24a1724fdb015bb745d')}


class ConvertError(ValueError):
    """This game can't be converted; the others can."""


def folder():
    """Where the two files are kept on this computer, one folder per release."""
    if sys.platform == 'darwin':
        base = Path.home() / 'Library' / 'Application Support'
    elif sys.platform == 'win32':
        base = Path(os.environ.get('LOCALAPPDATA') or Path.home() / 'AppData' / 'Local')
    else:
        base = Path(os.environ.get('XDG_DATA_HOME') or Path.home() / '.local' / 'share')
    return base / 'Magic Trick' / 'pico8-1.3'


def tool():
    return folder() / TOOL_FILES[sys.platform][0]


def bios():
    return (folder() / BIOS_FILE[0]).read_bytes()


def _good(path, sha):
    try:
        return hashlib.sha256(path.read_bytes()).hexdigest() == sha
    except OSError:
        return False


def available():
    """Both files are here and are the ones this installer was made for."""
    return sys.platform in TOOL_FILES and all(_good(folder() / name, sha) for name, sha in (TOOL_FILES[sys.platform], BIOS_FILE))


def prepare(download, log=print):
    """Get what's missing. download(url) returns the file's bytes. Raises ConvertError."""
    if sys.platform not in TOOL_FILES:
        raise ConvertError('there is no PICO-8 converter for this kind of computer')
    for name, sha in (TOOL_FILES[sys.platform], BIOS_FILE):
        path = folder() / name
        if _good(path, sha):
            continue
        log('Downloading %s from the P8 project\'s release page (only needed once)…' % name)
        try:
            data = download(URL + name)
        except Exception as exc:
            raise ConvertError('the converter couldn\'t be downloaded (%s). Check the internet connection and try again' % exc) from None
        if hashlib.sha256(data).hexdigest() != sha:
            raise ConvertError('the downloaded converter is not the expected file, so it was not used')
        try:
            path.parent.mkdir(parents=True, exist_ok=True)
            part = path.with_name(name + '.part')
            part.write_bytes(data)
            part.chmod(0o755)
            part.replace(path)
        except OSError as exc:
            raise ConvertError('the converter couldn\'t be saved on this computer (%s)' % exc) from None


class Cart:
    """Loads a cart as the .p8c it becomes: from a file on this computer, or (with read) from inside a zip."""
    def __init__(self, name, read=None):
        self.name, self.read = name, read

    def __call__(self):
        return convert_bytes(self.name, self.read()) if self.read else convert(self.name)


def is_cart(name):
    return name.lower().endswith(CART_SUFFIXES)


def card_name(name):
    """Celeste.p8.png -> Celeste.p8c"""
    for suffix in CART_SUFFIXES:
        if name.lower().endswith(suffix):
            return name[:-len(suffix)] + '.p8c'
    raise ValueError('Not a PICO-8 cart: ' + name)


def convert(path):
    """The .p8c for a cart file on this computer."""
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / 'module'
        try:
            result = subprocess.run([str(tool()), str(Path(path).absolute()), '-o', str(out), '--module', '--ext', 'all'],
                                    stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=TIMEOUT,
                                    **({'creationflags': subprocess.CREATE_NO_WINDOW} if sys.platform == 'win32' else {}))
        except subprocess.TimeoutExpired:
            raise ConvertError('converting it took too long') from None
        except OSError as exc:
            raise ConvertError('the converter did not start (%s)' % exc) from None
        if result.returncode or not out.is_file():
            lines = result.stderr.decode(errors='replace').strip().splitlines()
            reason = lines[-1].replace(str(Path(path).absolute()) + ': ', '') if lines else 'exit code %d' % result.returncode
            raise ConvertError(reason[:200])
        module = out.read_bytes()
    if HEADER + len(module) > MAX_BYTES:
        raise ConvertError('it is too big for the Chromatic')
    header = bytearray(bios()[:HEADER])
    header[8:16] = HEADER.to_bytes(4, 'little') + len(module).to_bytes(4, 'little')
    return bytes(header) + module


def convert_bytes(name, data):
    """The .p8c for a cart read from a zip file."""
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / ('cart' + ('.p8.png' if name.lower().endswith('.png') else '.p8'))
        path.write_bytes(data)
        return convert(path)
