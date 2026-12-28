#!/usr/bin/env python3
"""Save-state insertion for a Gowin post-synthesis netlist (.vg).

The emulated systems in the mini core (Atari 2600, Watara Supervision, CHIP-8)
have no save states of their own. This tool gives them some, without touching
their RTL: GowinSynthesis turns a system into Gowin primitives, and this script
flattens that netlist and rewrites it so that

* every flip-flop runs on the board clock with a clock enable `ss_ce` (the
  system's own clock rate, made by a fractional divider), so stopping `ss_ce`
  freezes the system exactly between two of its clock edges;
* every flip-flop is on one scan chain: while `ss_scan` is high each one takes
  its neighbour's value on every clock (`ss_in` -> ... -> `ss_out`), so the
  whole register state can be shifted out and back in;
* every block RAM can be read and written by the state engine through its
  port A (`ss_ram_*`) while the system is frozen;
* every block RAM or ROM read port that the system uses gets a shadow
  register (on the chain) and a hold flag, so the value it last read survives
  a state save (the engine's own reads replace it in the RAM) and comes back
  with a state load.

A block RAM clocked by the inverted system clock (an INV of it, as Gowin
synthesises `posedge ~clk`) is a falling-edge RAM: it is moved to the board
clock with its own clock enable `ss_cef` (an input then), which the board
pulses half way between two ticks, after every tick.

Usage: scanify.py NETLIST.vg TOP OUT.v OUT.json [--not-in-state REGEX]

--not-in-state: block RAMs whose names match are left out of the state (no
engine port), like a ROM: their contents must be the same when a state is
loaded (the Arduboy's program flash, reloaded from the game file). Their read
ports are still shadowed.

Supported primitives: LUT1-4, MUX2, MUX2_LUT5-8, ALU, GND, VCC, DFF/DFFE and
their R/S/C/P variants (positive edge), SP, DPB, SDPB, pROM, and MULT12X12 /
MULTALU27X18 with every register bypassed. Anything else is an error, so a new
primitive is never silently left without state.
"""
import json
import re
import sys
from collections import OrderedDict

# ---------------------------------------------------------------- parsing

TOKEN = re.compile(r"""
    (?P<ws>\s+|//[^\n]*|/\*.*?\*/)
  | (?P<esc>\\\S+)
  | (?P<num>\d+'[bBhHdDoO][0-9a-fA-FxXzZ_]+|\d+)
  | (?P<str>"[^"]*")
  | (?P<id>[A-Za-z_][A-Za-z0-9_$]*)
  | (?P<punct>[()\[\]{}:;,.=#`])
""", re.S | re.X)


def tokens(text):
    pos, out = 0, []
    while pos < len(text):
        m = TOKEN.match(text, pos)
        if not m:
            raise SyntaxError('netlist: cannot read %r' % text[pos:pos + 40])
        pos = m.end()
        kind = m.lastgroup
        if kind == 'ws':
            continue
        value = m.group(kind)
        if kind == 'esc':
            value = value[1:]          # \foo[3]  -> name "foo[3]" (escaped names are plain names)
            kind = 'id'
        out.append((kind, value))
    return out


class Module:
    def __init__(self, name):
        self.name = name
        self.ports = []                # names in order
        self.dirs = {}                 # name -> input/output/inout
        self.ranges = {}               # name -> (msb, lsb) or None
        self.assigns = []              # (lhs expr, rhs expr)
        self.insts = []                # (type, name, {pin: expr})
        self.params = {}               # inst name -> {param: value}


def parse(text):
    text = re.sub(r'(?m)^\s*`.*$', '', text)     # `timescale and other directives
    toks = tokens(text)
    i = 0
    mods = OrderedDict()

    def peek(k=0):
        return toks[i + k] if i + k < len(toks) else (None, None)

    def take(expect=None):
        nonlocal i
        t = toks[i]
        if expect is not None and t[1] != expect:
            raise SyntaxError('netlist: expected %r, got %r near token %d' % (expect, t[1], i))
        i += 1
        return t[1]

    def expr():
        # identifier, identifier[n], identifier[m:l], {e, e}, sized constant
        k, v = peek()
        if v == '{':
            take('{')
            parts = [expr()]
            while peek()[1] == ',':
                take(',')
                parts.append(expr())
            take('}')
            return ('cat', parts)
        if k == 'num':
            take()
            return ('const', v)
        name = take()
        if peek()[1] == '[':
            take('[')
            a = int(take())
            if peek()[1] == ':':
                take(':')
                b = int(take())
                take(']')
                return ('slice', name, a, b)
            take(']')
            return ('bit', name, a)
        return ('net', name)

    while i < len(toks):
        if take() != 'module':
            continue
        m = Module(take())
        take('(')
        while peek()[1] != ')':
            v = take()
            if v != ',':
                m.ports.append(v)
        take(')')
        take(';')
        while True:
            v = peek()[1]
            if v == 'endmodule':
                take()
                break
            if v in ('input', 'output', 'inout', 'wire'):
                kind = take()
                rng = None
                if peek()[1] == '[':
                    take('[')
                    a = int(take())
                    take(':')
                    b = int(take())
                    take(']')
                    rng = (a, b)
                names = [take()]
                while peek()[1] == ',':
                    take(',')
                    names.append(take())
                take(';')
                for n in names:
                    m.ranges[n] = rng
                    if kind != 'wire':
                        m.dirs[n] = kind
                continue
            if v == 'assign':
                take()
                lhs = expr()
                take('=')
                rhs = expr()
                take(';')
                m.assigns.append((lhs, rhs))
                continue
            if v == 'defparam':
                take()
                path = take()
                # "inst.PARAM" may come as one escaped token or as  inst . PARAM
                if peek()[1] == '.':
                    take('.')
                    inst, param = path, take()
                else:
                    inst, param = path.rsplit('.', 1)
                take('=')
                value = take()
                if value == '-':           # negative numbers are not expected
                    raise SyntaxError('netlist: negative defparam')
                take(';')
                m.params.setdefault(inst, {})[param] = value
                continue
            # instance:  TYPE NAME ( .PIN(expr), ... );
            typ = take()
            name = take()
            take('(')
            pins = {}
            while peek()[1] != ')':
                if peek()[1] == ',':
                    take(',')
                    continue
                take('.')
                pin = take()
                take('(')
                pins[pin] = expr() if peek()[1] != ')' else None
                take(')')
            take(')')
            take(';')
            m.insts.append((typ, name, pins))
        mods[m.name] = m
    return mods


def const_bits(text):
    size, rest = text.split("'")
    base = {'b': 2, 'h': 16, 'd': 10, 'o': 8}[rest[0].lower()]
    value = int(rest[1:].replace('_', ''), base)
    n = int(size)
    return ['VCC' if (value >> (n - 1 - k)) & 1 else 'GND' for k in range(n)]


def parse_int(text):
    if "'" in text:
        size, rest = text.split("'")
        return int(rest[1:].replace('_', ''), {'b': 2, 'h': 16, 'd': 10, 'o': 8}[rest[0].lower()])
    return int(text)

# ---------------------------------------------------------------- flattening

class Flat:
    """Union-find over net bits; primitives with pins as lists of net ids (MSB first)."""

    def __init__(self):
        self.parent = {}
        self.prims = []            # dicts: type, name, params, pins {pin: [net]}

    def find(self, a):
        p = self.parent.setdefault(a, a)
        while p != a:
            q = self.parent.setdefault(p, p)
            self.parent[a] = q
            a, p = p, q
        return a

    def union(self, a, b):
        a, b = self.find(a), self.find(b)
        if a == b:
            return
        # constants win, so they stay recognisable
        if b in ('GND', 'VCC'):
            a, b = b, a
        if a in ('GND', 'VCC') and b in ('GND', 'VCC'):
            raise ValueError('netlist: GND tied to VCC')
        self.parent[b] = a


def bits_of(m, prefix, e, portmap):
    """Net bit names (MSB first) for expression e inside module m at prefix."""
    kind = e[0]
    if kind == 'cat':
        out = []
        for part in e[1]:
            out += bits_of(m, prefix, part, portmap)
        return out
    if kind == 'const':
        return const_bits(e[1])

    def one(name, idx):
        if name in ('GND', 'VCC') and name not in portmap and m.ranges.get(name, 'x') is None \
                and not prefix:
            pass
        key = (name, idx)
        if key in portmap:
            return portmap[key]
        return prefix + name + ('' if idx is None else '[%d]' % idx)

    name = e[1]
    rng = m.ranges.get(name)
    if kind == 'net':
        if rng is None:
            return [one(name, None)]
        a, b = rng
        step = -1 if a >= b else 1
        return [one(name, k) for k in range(a, b + step, step)]
    if kind == 'bit':
        return [one(name, e[2])]
    a, b = e[2], e[3]
    step = -1 if a >= b else 1
    return [one(name, k) for k in range(a, b + step, step)]


def flatten(mods, top):
    f = Flat()

    def walk(mname, prefix, portmap):
        m = mods[mname]
        for lhs, rhs in m.assigns:
            lb, rb = bits_of(m, prefix, lhs, portmap), bits_of(m, prefix, rhs, portmap)
            if len(lb) != len(rb):
                raise ValueError('netlist: assign width mismatch in %s' % mname)
            for a, b in zip(lb, rb):
                f.union(a, b)
        for typ, name, pins in m.insts:
            path = prefix + name
            if typ in mods:
                sub = mods[typ]
                sub_map = {}
                for pin, e in pins.items():
                    if e is None:
                        continue
                    pb = bits_of(m, prefix, e, portmap)
                    rng = sub.ranges.get(pin)
                    if rng is None:
                        keys = [(pin, None)]
                    else:
                        a, b = rng
                        step = -1 if a >= b else 1
                        keys = [(pin, k) for k in range(a, b + step, step)]
                    if len(keys) != len(pb):
                        raise ValueError('netlist: port width mismatch %s.%s' % (path, pin))
                    for k, net in zip(keys, pb):
                        sub_map[k] = net
                walk(typ, path + '/', sub_map)
                continue
            if typ == 'GND':
                for e in pins.values():
                    for b in bits_of(m, prefix, e, portmap):
                        f.union('GND', b)
                continue
            if typ == 'VCC':
                for e in pins.values():
                    for b in bits_of(m, prefix, e, portmap):
                        f.union('VCC', b)
                continue
            f.prims.append({'type': typ, 'name': path, 'params': dict(m.params.get(name, {})),
                            'pins': {p: (bits_of(m, prefix, e, portmap) if e is not None else [])
                                     for p, e in pins.items()}})

    top_mod = mods[top]
    walk(top, '', {})
    for p in f.prims:
        p['pins'] = {k: [f.find(b) for b in v] for k, v in p['pins'].items()}
    ports = []
    for name in top_mod.ports:
        rng = top_mod.ranges.get(name)
        bits = bits_of(top_mod, '', ('net', name), {})
        ports.append({'name': name, 'dir': top_mod.dirs[name], 'range': rng,
                      'bits': [f.find(b) for b in bits]})
    return f, ports

# ---------------------------------------------------------------- transformation

FF_TYPES = {  # type: (has CE, sync reset pin, sync set pin, async clear pin, async preset pin)
    'DFF': (False, None, None, None, None), 'DFFE': (True, None, None, None, None),
    'DFFR': (False, 'RESET', None, None, None), 'DFFRE': (True, 'RESET', None, None, None),
    'DFFS': (False, None, 'SET', None, None), 'DFFSE': (True, None, 'SET', None, None),
    'DFFC': (False, None, None, 'CLEAR', None), 'DFFCE': (True, None, None, 'CLEAR', None),
    'DFFP': (False, None, None, None, 'PRESET'), 'DFFPE': (True, None, None, None, 'PRESET'),
}
WITH_CE = {'DFF': 'DFFE', 'DFFR': 'DFFRE', 'DFFS': 'DFFSE', 'DFFC': 'DFFCE', 'DFFP': 'DFFPE'}
COMB = {'INV', 'LUT1', 'LUT2', 'LUT3', 'LUT4', 'MUX2', 'MUX2_LUT5', 'MUX2_LUT6', 'MUX2_LUT7', 'MUX2_LUT8', 'ALU'}
RAMS = {'SP', 'DPB', 'SDPB'}
ROMS = {'pROM', 'pROMX9'}
OUT_PINS = {'F', 'O', 'Q', 'SUM', 'COUT', 'DO', 'DOA', 'DOB', 'DOUT', 'CASO', 'SOA'}
WIDTH_ABITS = {1: 14, 2: 13, 4: 12, 8: 11, 16: 10, 32: 9}
MUX = 0xCA   # LUT3: I2 ? I1 : I0


class Emitter:
    def __init__(self):
        self.lines, self.wires, self.prims, self.n = [], [], [], 0

    def wire(self, prefix):
        self.n += 1
        w = '%s_%d' % (prefix, self.n)
        self.wires.append(w)
        return w

    def lut(self, out, init, *ins):
        k = len(ins)
        self.prims.append({'type': 'LUT%d' % k, 'name': 'g_' + out, 'params': {'INIT': "%d'h%X" % (1 << k, init)},
                           'pins': dict([('F', [out])] + [('I%d' % i, [x]) for i, x in enumerate(ins)])})


def transform(f, ports, not_in_state=None):
    e = Emitter()
    used = set()
    for p in f.prims:
        for pin, bits in p['pins'].items():
            if pin not in OUT_PINS:
                used.update(bits)
    for port in ports:
        if port['dir'] == 'output':
            used.update(port['bits'])

    cache = {}

    # Folding: a flip-flop's D (or a CE / sync set-reset net) made by a LUT of at
    # most two inputs that drives nothing else gets the scan mux (or the gate)
    # built into that LUT, one LUT4 instead of two LUTs.
    port_bits = {b for port in ports for b in port['bits']}
    fan, ce_uses, sr_uses = {}, {}, {}
    for p in f.prims:
        for pin, bits in p['pins'].items():
            if pin not in OUT_PINS:
                for b in bits:
                    fan[b] = fan.get(b, 0) + 1
        if p['type'] in FF_TYPES:
            has_ce, sr, st, ac, ap = FF_TYPES[p['type']]
            if has_ce:
                n = p['pins']['CE'][0]
                ce_uses[n] = ce_uses.get(n, 0) + 1
            for x in (sr, st):
                if x:
                    n = p['pins'][x][0]
                    sr_uses[n] = sr_uses.get(n, 0) + 1
    small = {}
    for p in f.prims:
        if p['type'] == 'INV':
            small[p['pins']['O'][0]] = p
        elif p['type'] in ('LUT1', 'LUT2'):
            small[p['pins']['F'][0]] = p

    def small_fn(p):
        """the folded LUT's inputs and its truth table as a function of them"""
        if p['type'] == 'INV':
            return [p['pins']['I'][0]], lambda a, b: 1 - a
        init = parse_int(p['params']['INIT'])
        if p['type'] == 'LUT1':
            return [p['pins']['I0'][0]], lambda a, b: (init >> a) & 1
        return [p['pins']['I0'][0], p['pins']['I1'][0]], lambda a, b: (init >> (a + 2 * b)) & 1

    fold_d, fold_g = {}, {}
    for p in f.prims:
        if p['type'] in FF_TYPES:
            d = p['pins']['D'][0]
            if d in small and fan.get(d) == 1 and d not in port_bits:
                fold_d[d] = small[d]
    for n, p in small.items():
        if n in fold_d or n in port_bits:
            continue
        if ce_uses.get(n) == fan.get(n):
            fold_g[('ce', n)] = p
        elif sr_uses.get(n) == fan.get(n):
            fold_g[('sr', n)] = p
    folded = {id(p) for p in fold_d.values()} | {id(p) for p in fold_g.values()}

    def folded_lut(out, p, extra, fn):
        """emit out = fn(v, extra...) where v is the folded LUT's value"""
        ins, g = small_fn(p)
        k, m = len(ins), len(extra)
        init = 0
        for i in range(1 << (k + m)):
            a = i & 1
            b = (i >> 1) & 1 if k == 2 else 0
            v = g(a, b)
            ex = [(i >> (k + j)) & 1 for j in range(m)]
            if fn(v, *ex):
                init |= 1 << i
        e.lut(out, init, *(ins + extra))

    def gate(kind, net):
        """ce: CE' = scan | (CE & ss_ce);  sr: R' = R & ss_ce & ~scan;  ar: async R' = R & ~scan & ss_run
        (an async reset driven by the system's own registers, such as the 5200 POKEY's pot divider,
        would otherwise fire while the chain shifts other values through them);
        pce: RAM/ROM port CE & ss_ce; pcef: the same with ss_cef (falling-edge RAMs)."""
        key = (kind, net)
        if key in cache:
            return cache[key]
        if net == 'GND':
            out = 'ss_scan' if kind == 'ce' else 'GND'
        elif kind == 'pce' and net == 'VCC':
            out = 'ss_ce'
        elif kind == 'pcef' and net == 'VCC':
            out = 'ss_cef'
        elif (kind, net) in fold_g:
            out = e.wire(kind)
            if kind == 'ce':
                folded_lut(out, fold_g[(kind, net)], ['ss_ce', 'ss_scan'], lambda v, ce, sc: sc or (v and ce))
            else:
                folded_lut(out, fold_g[(kind, net)], ['ss_ce', 'ss_scan'], lambda v, ce, sc: v and ce and not sc)
        else:
            out = e.wire(kind)
            if kind == 'ce':
                e.lut(out, 0xE, 'ss_ce', 'ss_scan') if net == 'VCC' else e.lut(out, 0xF8, net, 'ss_ce', 'ss_scan')
            elif kind == 'sr':
                e.lut(out, 0x2, 'ss_ce', 'ss_scan') if net == 'VCC' else e.lut(out, 0x08, net, 'ss_ce', 'ss_scan')
            elif kind == 'ar':
                e.lut(out, 0x20, net, 'ss_scan', 'ss_run')
            else:
                e.lut(out, 0x8, net, 'ss_cef' if kind == 'pcef' else 'ss_ce')
        cache[key] = out
        return out

    chain = []
    state = {'prev': 'ss_in'}

    def link(d, q, what):
        d2 = e.wire('d')
        if d in fold_d:
            folded_lut(d2, fold_d[d], [state['prev'], 'ss_scan'], lambda v, pv, sc: pv if sc else v)
        else:
            e.lut(d2, MUX, d, state['prev'], 'ss_scan')
        chain.append(what)
        state['prev'] = q
        return d2

    clocks, mems = set(), []
    inverted = {p['pins']['O'][0]: p['pins']['I'][0] for p in f.prims if p['type'] == 'INV'}
    fall = set()                       # falling-edge RAMs (clocked by an INV of the clock)
    for p in f.prims:
        t, pins = p['type'], p['pins']
        if t == 'GSR':
            if p['pins'].get('GSRI') != ['VCC']:
                raise ValueError('scanify: GSR driven by logic')
            continue                       # global set/reset never asserted: drop it
        if t in ('MULT12X12', 'MULTALU27X18'):
            regs = [k for k, v in p['params'].items() if k.endswith('_CLK') and v.strip('"') != 'BYPASS']
            regs += [k for k, v in p['params'].items() if k.endswith('_EN') and v.strip('"') != 'FALSE']
            if regs:
                raise ValueError('scanify: %s has registers %s (not supported)' % (p['name'], regs))
            if t == 'MULTALU27X18':
                # only a plain multiplier: DOUT = A * B (the simulation model is no more)
                for pin in ('C', 'D', 'CASI', 'SIA', 'ACCSEL', 'PSEL', 'ASEL', 'PADDSUB', 'CSEL', 'CASISEL', 'ADDSUB'):
                    if any(b != 'GND' for b in pins.get(pin, [])):
                        raise ValueError('scanify: %s uses %s (not supported)' % (p['name'], pin))
                for k in ('DYN_P_SEL', 'DYN_P_ADDSUB', 'DYN_A_SEL', 'DYN_ADD_SUB_0', 'DYN_ADD_SUB_1', 'DYN_C_SEL',
                          'DYN_CASI_SEL', 'DYN_ACC_SEL'):
                    if p['params'].get(k, '"FALSE"').strip('"') != 'FALSE':
                        raise ValueError('scanify: %s has %s (not supported)' % (p['name'], k))
                for k in ('P_SEL', 'ACC_SEL', 'A_SEL', 'C_SEL', 'CASI_SEL', 'ADD_SUB_0', 'ADD_SUB_1', 'P_ADDSUB'):
                    if k in p['params'] and parse_int(p['params'][k]) != 0:
                        raise ValueError('scanify: %s has %s=%s (not supported)' % (p['name'], k, p['params'][k]))
            e.prims.append(p)              # all registers bypassed: combinational
            continue
        if t in COMB:
            if id(p) not in folded:
                e.prims.append(p)
        elif t in FF_TYPES:
            has_ce, sr, st, ac, ap = FF_TYPES[t]
            clocks.add(pins['CLK'][0])
            q = pins['Q'][0]
            np = OrderedDict([('Q', [q]), ('D', [link(pins['D'][0], q, p['name'])]), ('CLK', pins['CLK']),
                              ('CE', [gate('ce', pins['CE'][0] if has_ce else 'VCC')])])
            if sr:
                np['RESET'] = [gate('sr', pins[sr][0])]
            if st:
                np['SET'] = [gate('sr', pins[st][0])]
            if ac:
                np['CLEAR'] = [gate('ar', pins[ac][0])]
            if ap:
                np['PRESET'] = [gate('ar', pins[ap][0])]
            e.prims.append({'type': WITH_CE.get(t, t), 'name': p['name'], 'params': p['params'], 'pins': np})
        elif t in RAMS or t in ROMS:
            cks = {b for k in ('CLK', 'CLKA', 'CLKB') for b in pins.get(k, [])} - {'GND'}
            if cks and all(c in inverted for c in cks):
                fall.add(p['name'])
                cks = {inverted[c] for c in cks}
                for k in ('CLK', 'CLKA', 'CLKB'):
                    if k in pins:
                        pins[k] = [inverted[pins[k][0]]]
            clocks.update(cks)
            mems.append(p)
        else:
            raise ValueError('scanify: unsupported primitive %s (%s)' % (t, p['name']))
    clocks.discard('GND')
    if len(clocks) != 1:
        raise ValueError('scanify: expected one clock, found %s' % sorted(clocks))
    clock = clocks.pop()

    rams, holds, do_cases = [], [], []
    for p in mems:
        t, prm = p['type'], p['params']
        pk = 'pcef' if p['name'] in fall else 'pce'
        ce_sig = 'ss_cef' if p['name'] in fall else 'ss_ce'
        pins = OrderedDict((k, list(v)) for k, v in p['pins'].items())
        dual = t == 'DPB'
        simple = t == 'SDPB'          # port A writes (CEA), port B reads (CEB, DO)
        width = parse_int(prm.get('BIT_WIDTH_0' if dual or simple else 'BIT_WIDTH', '32'))
        if simple and parse_int(prm.get('BIT_WIDTH_1', '32')) != width:
            raise ValueError('scanify: %s has different port widths (not supported)' % p['name'])
        for key in (('READ_MODE0', 'READ_MODE1') if dual else ('READ_MODE',)):
            if parse_int(prm.get(key, "1'b0")) != 0:
                raise ValueError('scanify: %s uses pipeline read mode (not supported)' % p['name'])
        # shadow + hold for each read port the system uses
        for sfx in (('A', 'B') if dual else ('',)):
            do_pin = 'DO' + sfx
            do = pins[do_pin]
            used_bits = [k for k, n in enumerate(do) if n in used]
            if not used_bits:
                continue
            hold = e.wire('hold')
            wmode = 0 if simple else parse_int(prm.get(('WRITE_MODE0' if sfx == 'A' else 'WRITE_MODE1') if dual else 'WRITE_MODE', '0'))
            holds.append((hold, pins['CEB' if simple else 'CE' + sfx][0], pins['WRE' + sfx][0] if 'WRE' + sfx in pins else 'GND', wmode,
                          '%s.%s' % (p['name'], do_pin), ce_sig))
            for k in used_bits:
                visible, raw, shadow = do[k], e.wire('raw'), e.wire('sh')
                do[k] = raw
                e.lut(visible, MUX, raw, shadow, hold)
                ce = gate('shce', 'run') if False else None
                ce = cache.get('shce')
                if ce is None:
                    ce = cache['shce'] = e.wire('shce')
                    e.lut(ce, 0xE, 'ss_run', 'ss_scan')
                e.prims.append({'type': 'DFFE', 'name': 'r_' + shadow, 'params': {'INIT': "1'b0"},
                                'pins': OrderedDict([('Q', [shadow]), ('D', [link(visible, shadow, '%s.%s[%d]' % (
                                    p['name'], do_pin, len(do) - 1 - k))]), ('CLK', [clock]), ('CE', [ce])])})
        if t in ROMS or (not_in_state and re.search(not_in_state, p['name'])):
            if t not in ROMS and t != 'SP':
                raise ValueError('scanify: %s: only SP RAMs can be left out of the state' % p['name'])
            pins['CE'] = [gate(pk, pins['CE'][0])]
            e.prims.append({'type': t, 'name': p['name'], 'params': prm, 'pins': pins})
            continue
        idx = len(rams)
        sfx = 'A' if dual or simple else ''
        abits = WIDTH_ABITS[width]
        sel = e.wire('rsel')
        e.lines.append("  assign %s = ss_ram_own & (ss_ram_idx == 8'd%d);" % (sel, idx))

        def take(pin, engine, shared=False):
            # shared: address and data inputs switch to the engine for every RAM
            # at once (ss_ram_own; only the selected RAM's CE comes on), so RAMs
            # on the same nets share one mux
            out = []
            for k, n in enumerate(pins[pin]):
                key = ('take', engine[k], n)
                if shared and key in cache:
                    out.append(cache[key])
                    continue
                o = e.wire('m')
                e.lines.append('  assign %s = %s ? %s : %s;' % (o, 'ss_ram_own' if shared else sel, engine[k], n))
                if shared:
                    cache[key] = o
                out.append(o)
            pins[pin] = out

        ad = pins['AD' + sfx]
        eng = []
        for k in range(len(ad)):                      # MSB first: AD[13] .. AD[0]
            bit = len(ad) - 1 - k
            if bit >= 14 - abits:
                eng.append('ss_ram_ad[%d]' % (bit - (14 - abits)))
            else:
                eng.append('VCC' if width >= 16 else 'GND')   # byte enables for 16/32-bit ports
        take('AD' + sfx, eng, True)
        if simple:
            take('ADB', eng, True)
        di = pins['DI' if simple else 'DI' + sfx]
        take('DI' if simple else 'DI' + sfx, ['ss_ram_di[%d]' % (len(di) - 1 - k) for k in range(len(di))], True)
        if simple:
            # engine: write through A (CEA = ce & we), read through B (CEB = ce)
            cea, ceb = e.wire('rce'), e.wire('rce')
            e.lines.append('  assign %s = %s ? (ss_ram_ce & ss_ram_we) : %s;' % (cea, sel, gate(pk, pins['CEA'][0])))
            e.lines.append('  assign %s = %s ? ss_ram_ce : %s;' % (ceb, sel, gate(pk, pins['CEB'][0])))
            pins['CEA'], pins['CEB'] = [cea], [ceb]
            for bs, key in (('BLKSELA', 'BLK_SEL_0'), ('BLKSELB', 'BLK_SEL_1')):
                if bs in pins:
                    blk = parse_int(prm.get(key, '0'))
                    n = len(pins[bs])
                    take(bs, ['VCC' if (blk >> (n - 1 - k)) & 1 else 'GND' for k in range(n)])
            do_cases.append((idx, pins['DO']))
            rams.append({'index': idx, 'name': p['name'], 'type': t, 'width': width, 'words': 1 << abits,
                         'addr_bits': abits, 'fall': p['name'] in fall})
            e.prims.append({'type': t, 'name': p['name'], 'params': prm, 'pins': pins})
            continue
        ce = e.wire('rce')
        e.lines.append('  assign %s = %s ? ss_ram_ce : %s;' % (ce, sel, gate(pk, pins['CE' + sfx][0])))
        pins['CE' + sfx] = [ce]
        we = e.wire('rwe')
        e.lines.append('  assign %s = %s ? ss_ram_we : %s;' % (we, sel, pins['WRE' + sfx][0]))
        pins['WRE' + sfx] = [we]
        bs = 'BLKSEL' + sfx
        if bs in pins:
            blk = parse_int(prm.get('BLK_SEL_0' if dual else 'BLK_SEL', '0'))
            n = len(pins[bs])
            take(bs, ['VCC' if (blk >> (n - 1 - k)) & 1 else 'GND' for k in range(n)])
        if dual:
            pins['CEB'] = [gate(pk, pins['CEB'][0])]
        do_cases.append((idx, pins['DO' + sfx]))
        rams.append({'index': idx, 'name': p['name'], 'type': t, 'width': width, 'words': 1 << abits,
                     'addr_bits': abits, 'fall': p['name'] in fall})
        e.prims.append({'type': t, 'name': p['name'], 'params': prm, 'pins': pins})

    e.lines.append('  assign ss_out = %s;' % state['prev'])
    e.lines.append('  always @* begin')
    e.lines.append("    case (ss_ram_idx)")
    for idx, do in do_cases:
        pad = 32 - len(do)
        e.lines.append("      8'd%d: ss_ram_do = {%s%s};" % (idx, "%d'd0, " % pad if pad else '', ', '.join(do)))
    e.lines.append("      default: ss_ram_do = 32'd0;")
    e.lines.append('    endcase')
    e.lines.append('  end')
    for hold, ce, wre, wmode, what, ce_sig in holds:
        update = ce_sig + ' & ~ss_ram_own' + ('' if ce == 'VCC' else ' & %s' % ce)
        if wmode == 0 and wre != 'GND':
            update += ' & ~%s' % wre
        e.lines.append("  reg %s_r = 1'b0;  // %s" % (hold, what))
        e.lines.append('  assign %s = %s_r;' % (hold, hold))
        e.lines.append("  always @(posedge %s) if (ss_hold_set) %s_r <= 1'b1; else if (%s) %s_r <= 1'b0;"
                       % (clock, hold, update, hold))
    return e, chain, rams, clock, len(holds), bool(fall)


def main():
    src, top, out_v, out_json = sys.argv[1:5]
    not_in_state = None
    if len(sys.argv) > 5:
        if sys.argv[5] != '--not-in-state' or len(sys.argv) != 7:
            raise SystemExit('usage: scanify.py NETLIST.vg TOP OUT.v OUT.json [--not-in-state REGEX]')
        not_in_state = sys.argv[6]
    mods = parse(open(src).read())
    f, ports = flatten(mods, top)
    # short legal names for every net (GND / VCC stay symbolic)
    names = {'GND': 'GND', 'VCC': 'VCC'}
    original = {}

    def rename(n):
        if n not in names:
            names[n] = 'n%d' % len(names)
            original[names[n]] = n
        return names[n]
    for p in f.prims:
        p['pins'] = {k: [rename(b) for b in v] for k, v in p['pins'].items()}
    for port in ports:
        port['bits'] = [rename(b) for b in port['bits']]
    e, chain, rams, clock, n_holds, has_fall = transform(f, ports, not_in_state)

    def lit(s):
        return re.sub(r'\bGND\b', "1'b0", re.sub(r'\bVCC\b', "1'b1", s))
    decl = []
    for p in ports:
        rng = '' if p['range'] is None else '[%d:%d] ' % p['range']
        decl.append('  %s %s%s' % (p['dir'], rng, p['name']))
    if has_fall:
        decl.append('  input ss_cef,      // falling-edge RAMs: clock enable half way after each ss_ce')
    decl += ['  input ss_ce,       // system clock enable (the system runs on clock edges where it is 1)',
             '  input ss_run,      // the system is running (not frozen): shadows follow their RAM outputs',
             '  input ss_scan,     // shift the scan chain one bit per clock',
             '  input ss_in', '  output ss_out',
             '  input ss_hold_set, // release after a save or load: RAM outputs read from their shadows',
             '  input ss_ram_own,  // the state engine uses port A of RAM ss_ram_idx',
             '  input [7:0] ss_ram_idx', '  input [13:0] ss_ram_ad', '  input [31:0] ss_ram_di',
             '  input ss_ram_we', '  input ss_ram_ce', '  output reg [31:0] ss_ram_do']
    out = ['// Generated by tools/scanify.py from %s (top %s): do not edit.' % (src.split('/')[-1], top),
           '// %d scan chain bits (%d RAM read-port shadows), %d block RAMs.' % (len(chain), sum(
               1 for c in chain if c.endswith(']') and '.DO' in c), len(rams)),
           '/* verilator lint_off UNOPTFLAT */',
           'module %s_ss (\n%s\n);' % (top, ',\n'.join(decl))]
    nets = sorted(set(names.values()) - {'GND', 'VCC'}, key=lambda s: int(s[1:]))
    out += ['  wire %s;' % ', '.join(nets[i:i + 16]) for i in range(0, len(nets), 16)]
    out += ['  wire %s;' % ', '.join(e.wires[i:i + 16]) for i in range(0, len(e.wires), 16)]
    for p in ports:
        rng = p['range']
        if rng is None:
            idxs = [None]
        else:
            a, b = rng
            idxs = list(range(a, b - 1, -1)) if a >= b else list(range(a, b + 1))
        for k, b in zip(idxs, p['bits']):
            ref = p['name'] if k is None else '%s[%d]' % (p['name'], k)
            out.append(lit('  assign %s = %s;' % ((b, ref) if p['dir'] == 'input' else (ref, b))))
    for p in e.prims:
        conns = []
        for pin, bits in p['pins'].items():
            conns.append('.%s(%s)' % (pin, '' if not bits else bits[0] if len(bits) == 1 else
                                      '{%s}' % ', '.join(bits)))
        prm = ', '.join('.%s(%s)' % kv for kv in p['params'].items())
        iname = 'i_' + re.sub(r'\W', '_', p['name'])
        out.append(lit('  %s %s%s (%s);' % (p['type'], '#(%s) ' % prm if prm else '', iname, ', '.join(conns))))
    out += [lit(l) for l in e.lines]
    out.append('endmodule')
    out.append('/* verilator lint_on UNOPTFLAT */')
    open(out_v, 'w').write('\n'.join(out) + '\n')
    json.dump({'top': top, 'clock': original.get(clock, clock), 'chain_length': len(chain),
               'chain': [original.get(c, c) for c in chain], 'rams': rams}, open(out_json, 'w'), indent=1)
    print('%s: %d primitives, %d chain bits (%d read ports shadowed), %d RAMs: %s' % (
        top, len(e.prims), len(chain), n_holds, len(rams),
        ', '.join('%dx%d' % (r['words'], r['width']) for r in rams)))


if __name__ == '__main__':
    main()
