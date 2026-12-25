#!/usr/bin/env python3
"""Reference CHIP-8 / SUPER-CHIP machine with the same rules as c8-rtl/c8_sys.v.

Used to check the FPGA machine frame by frame, and to write the font file the
board loads (board-rtl/mini_c8_font.hex). Usage:
  c8_ref.py font OUT.hex
  c8_ref.py run ROM KEYS FRAMES OPTS OUT     (OPTS = ipf,shift,loadstore,jump,logic,clip,vblank)
OUT gets one line per frame: 512 framebuffer words in hex, then beep and hires.
"""
import sys

SMALL = [0xF0,0x90,0x90,0x90,0xF0, 0x20,0x60,0x20,0x20,0x70, 0xF0,0x10,0xF0,0x80,0xF0, 0xF0,0x10,0xF0,0x10,0xF0,
         0x90,0x90,0xF0,0x10,0x10, 0xF0,0x80,0xF0,0x10,0xF0, 0xF0,0x80,0xF0,0x90,0xF0, 0xF0,0x10,0x20,0x40,0x40,
         0xF0,0x90,0xF0,0x90,0xF0, 0xF0,0x90,0xF0,0x10,0xF0, 0xF0,0x90,0xF0,0x90,0x90, 0xE0,0x90,0xE0,0x90,0xE0,
         0xF0,0x80,0x80,0x80,0xF0, 0xE0,0x90,0x90,0x90,0xE0, 0xF0,0x80,0xF0,0x80,0xF0, 0xF0,0x80,0xF0,0x80,0x80]
BIG = [0x3C,0x7E,0xE7,0xC3,0xC3,0xC3,0xC3,0xE7,0x7E,0x3C, 0x18,0x38,0x58,0x18,0x18,0x18,0x18,0x18,0x18,0x3C,
       0x3E,0x7F,0xC3,0x06,0x0C,0x18,0x30,0x60,0xFF,0xFF, 0x3C,0x7E,0xC3,0x03,0x0E,0x0E,0x03,0xC3,0x7E,0x3C,
       0x06,0x0E,0x1E,0x36,0x66,0xC6,0xFF,0xFF,0x06,0x06, 0xFF,0xFF,0xC0,0xC0,0xFC,0xFE,0x03,0xC3,0x7E,0x3C,
       0x3E,0x7C,0xC0,0xC0,0xFC,0xFE,0xC3,0xC3,0x7E,0x3C, 0xFF,0xFF,0x03,0x06,0x0C,0x18,0x30,0x60,0x60,0x60,
       0x3C,0x7E,0xC3,0xC3,0x7E,0x7E,0xC3,0xC3,0x7E,0x3C, 0x3C,0x7E,0xC3,0xC3,0x7F,0x3F,0x03,0x03,0x3E,0x7C,
       0x7E,0xFF,0xC3,0xC3,0xC3,0xFF,0xFF,0xC3,0xC3,0xC3, 0xFC,0xFC,0xC3,0xC3,0xFC,0xFC,0xC3,0xC3,0xFC,0xFC,
       0x3C,0xFF,0xC3,0xC0,0xC0,0xC0,0xC0,0xC3,0xFF,0x3C, 0xFC,0xFE,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xFE,0xFC,
       0xFF,0xFF,0xC0,0xC0,0xFF,0xFF,0xC0,0xC0,0xFF,0xFF, 0xFF,0xFF,0xC0,0xC0,0xFF,0xFF,0xC0,0xC0,0xC0,0xC0]
assert len(SMALL) == 80 and len(BIG) == 160

def font_image():
    img = [0] * 0x200
    img[0:80] = SMALL
    img[0x50:0x50 + 160] = BIG
    return img

class C8:
    def __init__(self, prog, opts):
        self.ipf, self.q_shift, self.q_ls, self.q_jump, self.q_logic, self.q_clip, self.q_vblank = opts
        self.mem = font_image() + [0] * (0x1040 - 0x200)
        for i, b in enumerate(prog[:0xE00]): self.mem[0x200 + i] = b
        self.pc, self.ri, self.sp, self.dt, self.st = 0x200, 0, 0, 0, 0
        self.hires, self.halt, self.lfsr = False, False, 0xACE1
        self.fb = [0] * 512
        self.wait = None   # FX0A: (phase, key, x)

    def V(self, i): return self.mem[0x1000 + i]
    def setV(self, i, v): self.mem[0x1000 + i] = v & 0xFF
    def step_lfsr(self):
        l = self.lfsr
        self.lfsr = ((l << 1) | (((l >> 15) ^ (l >> 13) ^ (l >> 12) ^ (l >> 10)) & 1)) & 0xFFFF

    def frame(self, keys):
        if self.dt: self.dt -= 1
        if self.st: self.st -= 1
        if keys: self.step_lfsr()
        budget = self.ipf or 1
        while budget and not self.halt:
            if self.wait is not None:
                phase, key, x = self.wait
                if phase == 0:
                    if not keys: return
                    key = min(k for k in range(16) if keys >> k & 1)
                    self.wait = (1, key, x)
                if keys >> key & 1: return
                self.wait = None
                self.setV(x, key)
                self.step_lfsr(); budget -= 1
                continue
            end = self.execute(keys)
            if end == 'wait': continue          # FX0A: counts when the key comes up
            self.step_lfsr(); budget -= 1
            if end: return

    def cls(self): self.fb = [0] * 512

    trace = None; frame_no = 0
    def execute(self, keys):
        m = self.mem
        ir = m[self.pc] << 8 | m[(self.pc + 1) & 0xFFF]
        if self.trace:
            self.trace.write('%d %03x %04x %03x %s\n' % (self.frame_no, self.pc, ir, self.ri, ' '.join('%02x' % m[0x1000 + i] for i in range(16))))
        x, y, n, nn, nnn = ir >> 8 & 15, ir >> 4 & 15, ir & 15, ir & 0xFF, ir & 0xFFF
        vx, vy = self.V(x), self.V(y)
        self.pc = (self.pc + 2) & 0xFFF
        op = ir >> 12
        def skip(c):
            if c: self.pc = (self.pc + 2) & 0xFFF
        if op == 0:
            if ir == 0x00E0: self.cls()
            elif ir == 0x00EE:
                self.sp = (self.sp - 1) & 15
                self.pc = (m[0x1010 + 2 * self.sp] & 15) << 8 | m[0x1011 + 2 * self.sp]
            elif ir >> 4 in (0x00C, 0x00D): self.vscroll(ir >> 4 == 0x00D, n if self.hires else 2 * n)
            elif ir in (0x00FB, 0x00FC): self.hscroll(ir == 0x00FB)
            elif ir == 0x00FD: self.halt = True
            elif ir in (0x00FE, 0x00FF): self.hires = ir == 0x00FF; self.cls()
        elif op == 1: self.pc = nnn
        elif op == 2:
            m[0x1010 + 2 * self.sp] = self.pc >> 8; m[0x1011 + 2 * self.sp] = self.pc & 0xFF
            self.sp = (self.sp + 1) & 15; self.pc = nnn
        elif op == 3: skip(vx == nn)
        elif op == 4: skip(vx != nn)
        elif op == 5: skip(n == 0 and vx == vy)
        elif op == 9: skip(n == 0 and vx != vy)
        elif op == 6: self.setV(x, nn)
        elif op == 7: self.setV(x, vx + nn)
        elif op == 8:
            r = f = None
            if n == 0: r = vy
            elif n in (1, 2, 3):
                r = vx | vy if n == 1 else vx & vy if n == 2 else vx ^ vy
                if self.q_logic: f = 0
            elif n == 4: r = vx + vy; f = r >> 8
            elif n == 5: r = vx - vy; f = int(vx >= vy)
            elif n == 7: r = vy - vx; f = int(vy >= vx)
            elif n == 6: s = vx if self.q_shift else vy; r = s >> 1; f = s & 1
            elif n == 14: s = vx if self.q_shift else vy; r = s << 1; f = s >> 7
            if r is not None:
                self.setV(x, r)
                if f is not None: self.setV(15, f)
        elif op == 0xA: self.ri = nnn
        elif op == 0xB: self.pc = (nnn + (vx if self.q_jump else self.V(0))) & 0xFFF
        elif op == 0xC: self.setV(x, self.lfsr & nn)
        elif op == 0xD: self.draw(vx, vy, n); return self.q_vblank
        elif op == 0xE:
            if nn == 0x9E: skip(keys >> (vx & 15) & 1)
            elif nn == 0xA1: skip(not keys >> (vx & 15) & 1)
        elif op == 0xF:
            if nn == 0x07: self.setV(x, self.dt)
            elif nn == 0x0A: self.wait = (0, 0, x); return 'wait'
            elif nn == 0x15: self.dt = vx
            elif nn == 0x18: self.st = vx
            elif nn == 0x1E: self.ri = (self.ri + vx) & 0xFFF
            elif nn == 0x29: self.ri = (vx & 15) * 5
            elif nn == 0x30: self.ri = 0x50 + (vx & 15) * 10
            elif nn == 0x33:
                for i, d in enumerate((vx // 100, vx // 10 % 10, vx % 10)): m[(self.ri + i) & 0xFFF] = d
            elif nn in (0x55, 0x65):
                for i in range(x + 1):
                    a = (self.ri + i) & 0xFFF
                    if nn == 0x55: m[a] = self.V(i)
                    else: self.setV(i, m[a])
                if not self.q_ls: self.ri = (self.ri + x + 1) & 0xFFF
            elif nn == 0x75:
                for i in range(x + 1): m[0x1030 + i] = self.V(i)
            elif nn == 0x85:
                for i in range(x + 1): self.setV(i, m[0x1030 + i])
        return False

    def draw(self, vx, vy, n):
        hx = vx & 127 if self.hires else (vx & 63) * 2
        hy = vy & 63 if self.hires else (vy & 31) * 2
        big = n == 0
        rows = 16 if big else n
        cf = 0
        for r in range(rows):
            if big:
                b0 = self.mem[(self.ri + 2 * r) & 0xFFF]; b1 = self.mem[(self.ri + 2 * r + 1) & 0xFFF]
            else:
                b0 = self.mem[(self.ri + r) & 0xFFF]; b1 = 0
            bits16 = b0 << 8 | b1
            if self.hires: bits = bits16 << 16
            else:
                bits = 0
                for j in range(16):
                    if bits16 >> j & 1: bits |= 3 << (2 * j)
            window = (bits << 16) >> (hx & 15)
            for rep in ((0,) if self.hires else (0, 1)):
                row = hy + rep
                for wk in range(3):
                    mask = window >> (32 - 16 * wk) & 0xFFFF
                    col = (hx >> 4) + wk
                    if mask == 0 or (self.q_clip and (col > 7 or row > 63)): continue
                    a = (row & 63) * 8 + (col & 7)
                    if self.fb[a] & mask: cf = 1
                    self.fb[a] ^= mask
            hy += 1 if self.hires else 2
        self.setV(15, cf)

    def vscroll(self, up, sn):
        old = self.fb[:]
        for row in range(64):
            src = row + sn if up else row - sn
            for c in range(8):
                self.fb[row * 8 + c] = old[src * 8 + c] if 0 <= src <= 63 else 0

    def hscroll(self, right):
        sh = 4 if self.hires else 8
        for row in range(64):
            w = self.fb[row * 8:row * 8 + 8]
            bits = 0
            for v in w: bits = bits << 16 | v
            bits = (bits >> sh) if right else (bits << sh) & ((1 << 128) - 1)
            for c in range(8): self.fb[row * 8 + c] = bits >> (16 * (7 - c)) & 0xFFFF

def main():
    if sys.argv[1] == 'font':
        with open(sys.argv[2], 'w') as f:
            f.write('\n'.join('%02x' % b for b in font_image()) + '\n')
        return
    prog = list(open(sys.argv[2], 'rb').read())
    keys = [int(l, 16) for l in open(sys.argv[3])]
    frames = int(sys.argv[4])
    opts = [int(v) for v in sys.argv[5].split(',')]
    c = C8(prog, opts)
    import os
    if os.environ.get('C8_TRACE'): c.trace = open(os.environ['C8_TRACE'], 'w')
    with open(sys.argv[6], 'w') as out:
        for fr in range(frames):
            c.frame_no = fr
            c.frame(keys[fr % len(keys)])
            out.write(' '.join('%04x' % w for w in c.fb) + ' %d %d\n' % (int(c.st != 0), int(c.hires)))

if __name__ == '__main__':
    main()
