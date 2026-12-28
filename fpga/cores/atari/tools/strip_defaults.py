"""strip_defaults.py FILE... : remove ':=' defaults from VHDL input ports, for Gowin synthesis.

Gowin does not honour input port defaults either way:
  - a connected input with a default takes the default instead of its connection
    (broke the 2600's WSYNC: see the mini core);
  - an input left out of a port map is not given its default (the 5200's address
    decoder saw its unused sample-engine request as '1', SAMPLE_RAM_ADDRESS as all
    ones, and issued phantom memory requests in every idle bus slot).
So every instance that leaves out an input with a default gets it written in as
an explicit connection (port => default), and then every default on an input
of an instantiated entity is removed. Entities no file instantiates (the top
level) are left alone."""
import re, sys
files = sys.argv[1:]
txt = {f: open(f, errors='replace').read() for f in files}
# comments blanked to spaces, so positions in nocom are positions in txt
nocom = {f: re.sub(r'--[^\n]*', lambda m: ' ' * len(m.group()), t) for f, t in txt.items()}

def port_list(body):
    pm = re.search(r'\bport\s*\(', body, re.I)
    if not pm: return None
    i = pm.end(); d = 1; j = i
    while d:
        d += body[j] == '('; d -= body[j] == ')'; j += 1
    return body[i:j - 1]

def split_top(s, sep=';'):
    out, d, cur = [], 0, ''
    for ch in s:
        d += ch == '('; d -= ch == ')'
        if ch == sep and d == 0: out.append(cur); cur = ''
        else: cur += ch
    out.append(cur)
    return out

# entity -> {input port: default expression}
ents = {}
for f, t in nocom.items():
    for m in re.finditer(r'\bentity\s+(\w+)\s+is(.*?)\bend\b', t, re.S | re.I):
        pl = port_list(m.group(2))
        if pl is None: continue
        ds = {}
        for d in split_top(pl):
            mm = re.match(r'\s*([\w\s,]+?)\s*:\s*in\b[^:]*:=(.*)$', d, re.S | re.I)
            if mm:
                for n in mm.group(1).split(','): ds[n.strip().lower()] = ' '.join(mm.group(2).split())
        ents[m.group(1).lower()] = (f, ds)

inst_re = re.compile(r'\w+\s*:\s*(?:entity\s+work\.)?(\w+)\s*(?:\(\w+\)\s*)?(?:generic\s+map\s*\(.*?\)\s*)?port\s+map\s*\(', re.S | re.I)
inserts = {}   # file -> [(position, text)]
instantiated = set()
for f, t in nocom.items():
    for m in inst_re.finditer(t):
        e = m.group(1).lower()
        if e not in ents: continue
        instantiated.add(e)
        i = m.end(); d = 1; j = i
        while d:
            d += t[j] == '('; d -= t[j] == ')'; j += 1
        formals = set(x.lower() for x in re.findall(r'(\w+)\s*(?:\([^)]*\))?\s*=>', t[i:j]))
        missing = [p for p in ents[e][1] if p not in formals]
        if missing:
            add = ''.join(',\n\t\t%s => %s' % (p.upper(), ents[e][1][p]) for p in missing)
            k = j - 1
            while t[k - 1].isspace(): k -= 1   # after the last connection
            inserts.setdefault(f, []).append((k, add))
            print('%s: %s instance gets %s' % (f.split('/')[-1], e, ', '.join(missing)))

for f, ins in inserts.items():
    t = txt[f]
    for k, add in sorted(ins, reverse=True): t = t[:k] + add + t[k:]
    txt[f] = t

for e in instantiated:
    f, ds = ents[e]
    if not ds: continue
    out = []
    for line in txt[f].splitlines(True):
        m = re.match(r'(\s*)(\w+)(\s*:\s*in\s+[^:;]*?)\s*:=[^;\-\n]*?(\s*;|\s*$|\s*--)', line, re.I)
        if m and m.group(2).lower() in ds:
            line = line[:m.start()] + m.group(1) + m.group(2) + m.group(3) + m.group(4) + line[m.end():]
        out.append(line)
    txt[f] = ''.join(out)
    print(f.split('/')[-1], e, 'defaults removed:', sorted(ds))

# component declarations of those entities (cpu.vhd declares cpu_65xx): their defaults go too
comp_files = set()
for f in list(txt):
    t = txt[f]
    for m in re.finditer(r'\bcomponent\s+(\w+)(.*?)\bend\s+component', t, re.S | re.I):
        e = m.group(1).lower()
        if e not in instantiated: continue
        seg = m.group(0)
        new = re.sub(r'(\n\s*\w+\s*:\s*in\s+[^:;\n]*?)\s*:=[^;\-\n]*?(\s*;|\s*\n|\s*--)', r'\1\2', seg, flags=re.I)
        if new != seg:
            txt[f] = t = t.replace(seg, new); comp_files.add(f)
            print(f.split('/')[-1], 'component', e, 'defaults removed')

for f in set(inserts) | {ents[e][0] for e in instantiated} | comp_files:
    open(f, 'w').write(txt[f])
