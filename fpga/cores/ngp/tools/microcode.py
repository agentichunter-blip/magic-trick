#!/usr/bin/env python3
"""Builds microcode.hex and dispatch.hex. Usage: microcode.py <NGPC_MiSTer>/rtl/t900/tables <outdir>

Field meanings are in engine.sv. Shorthand: hs = which 16-bit half (rep: both halves of a 32-bit operand,
adr: always 32 bits), sync = wait until the states set by bus='wait' have passed."""
import csv, sys
T, OUT = sys.argv[1], sys.argv[2]
SEQ = dict(inc=0, jmp=1, dsp=2, end=3)
XC = ['ext0', 'ext13', 'extidx', 'q2', 'ss', 'sd', 'an', 'cc', 'fC', 'fV', 'sh0', 'an^sd', 'ss^sd']
CND = dict(always=0, ccf=1, szB=2, zlast=3, loop=4, szL=5, fZ=6)
HS = dict(lo=0, hi=1, rep=2, adr=3); SZ = dict(op=0, B=1, W=2, cls=3)
ALU = dict(ADD=0, ADC=1, ADDP=2, MUL=3, SUB=4, SBC=5, DIV=6, DAA=7, AND=8, OR=9, XOR=10, PASS=11, CPL=12, ANDN=13, MIRR=14, EXTS=15,
           ADDX=16, SUBX=20, DIVS=22, NIBL=28, NIBR=29, IR=31)
AS = dict(reg=0, zero=1, pc=2, sh=3, sr=4, mem=5, div=6, mar=7)
RK = dict(R=0, r=1, rc=2, q=3, A=4, BC=5, SP=6, XHL=7, XDE=8, rm1=9, Rp=10, rp=11, cr=12, NEST=13, ALT=14, TMP=15)
BS = dict(reg=0, mem=1, const=2, imm16=3, sxq=4, zxq=5, sh=6, misc=7)
MISC = dict(inc=0, daa=1, bit3=2, count=3, imm3=4, bytes=5, step=6, vec=7, sign=8, scan=9, bit4=10)
DST = dict(none=0, pc=1, mar=2, mdr=3, sh=4, sr=5, cnt=6, ctl=7)
CTL = dict(ei=0, ldf=1, incf=2, decf=3, halt=4, ss=5, sd=6, ev=7)
FL = dict(none=0, arith=1, incr=2, incm=3, and_=4, orx=5, cpl=6, shift=7, cbit=8, load=9, daa=10, bit=11, v=12, chn=13, tset=14, table=15)
BUS = dict(none=0, rd=1, wr=2, rdl=3, wrl=4, bal=5, wait=6, quirk=7); SHC = dict(none=0, run=1, mul=2, div=3, rc=4, chold=5, phold=6, mp=7)
words, labels, fix = [], {}, []
def L(n): assert n not in labels, n; labels[n] = len(words)
def u(nx=0, seq='inc', cnd='always', hs='lo', sz='op', alu='PASS', a='zero', ar='R', b='const', br='R', rw=0, dst='none', fl='none', bus='none', shc='none', take=0, sync=0):
    if b in MISC: assert nx == 0 and seq != 'jmp'; nx, b = MISC[b], 'misc'
    if dst in CTL: assert nx == 0 and seq != 'jmp'; nx, dst = CTL[dst], 'ctl'
    if cnd in XC: assert b != 'reg'; br, cnd = XC.index(cnd), 7
    else: br, cnd = RK[br], CND[cnd]
    if isinstance(nx, str): assert seq == 'jmp'; fix.append((len(words), nx)); nx = 0
    else: assert seq != 'jmp'
    w = 0; p = 0
    for v, n in ((nx,10),(SEQ[seq] | sync << 2,3),(cnd,3),(HS[hs],2),(SZ[sz],2),(ALU[alu],5),(AS[a],3),(RK[ar],4),(BS[b],3),(br,4),(rw,1),(DST[dst],3),(FL[fl],4),(BUS[bus],3),(SHC[shc],3),(take,1)):
        assert 0 <= v < 1 << n; w |= v << p; p += n
    assert p == 54; words.append(w)
def jmp(to, cnd='always', **k): u(to, seq='jmp', cnd=cnd, **k)
def cp(hs='adr', **k): u(0, hs=hs, alu='OR', **k)           # copy operand a (b is the constant 0)
def spadd(n, **k): u(n, hs='adr', a='reg', ar='SP', alu='ADD', rw=1, **k)
def spsub(n, **k): u(n, hs='adr', a='reg', ar='SP', alu='SUB', rw=1, **k)

# ---------------------------------------------------------------- reset, traps, returns
jmp('reset'); jmp('int'); jmp('dma')                                 # words 0-3 are the fixed entry points (evk in engine.sv)
u(2, hs='adr', a='pc', alu='SUB', dst='pc', seq='end')               # a request breaks off a repeated string: run it again later
L('reset')
u(0, ar='NEST', sz='W', rw=1); u(0, ar='ALT', sz='W', rw=1)
u(0x100, hs='adr', alu='SUB', dst='mar', bus='rdl')                 # vector at FFFF00
u(0x100, hs='adr', ar='SP', rw=1)
u(hs='adr', b='mem', dst='pc', seq='end')
L('nop'); u(seq='end')
L('halt'); u(dst='halt', seq='end')
L('int'); u(1, bus='wait'); cp(a='pc', dst='mdr')
u(4, hs='adr', a='reg', ar='SP', alu='SUB', dst='mar', bus='wrl', shc='mp', sync=1); spsub(6)
cp('lo', sz='W', a='sr', dst='mdr'); cp(sz='W', a='reg', ar='SP', dst='mar', bus='wr', shc='mp')
u(sz='B', b='imm16', dst='sh'); u(0, sz='W', hs='hi', dst='sh'); u(0x100, hs='adr', a='sh', alu='SUB', dst='mar', bus='rdl', shc='mp')
u(6, bus='bal'); u(6, bus='bal'); u(6, bus='bal')                    # 18 states
u(hs='adr', b='mem', dst='pc'); u(dst='ev'); u(1, sz='W', a='reg', ar='NEST', alu='ADD', rw=1, seq='end')

# micro-DMA: in here the register kinds A, BC, SP, XHL mean the channel's source, destination, count and mode
L('dma'); u(1, bus='wait'); u(sz='W', b='reg', br='XHL', dst='ev'); u(0x1F, sz='W', a='reg', ar='XHL', alu='AND', dst='sh')
u(0x14, sz='W', a='sh', alu='SUB'); jmp('dma_count', 'zlast')
cp(a='reg', ar='A', dst='mar', bus='rd', shc='mp', sync=1); u(6, bus='bal'); jmp('dma_long', 'szL'); u(2, bus='bal')   # 8 states, 12 for 32 bits
L('dma_go'); u(1, hs='rep', b='mem', dst='mdr', bus='wait')
cp(a='reg', ar='BC', dst='mar', bus='wr', shc='mp', sync=1); u(1, sz='W', a='reg', ar='SP', alu='SUB', rw=1, bus='wait')
u(0x10, sz='W', a='sh', alu='AND'); jmp('dma_step', 'zlast'); u(seq='end')
L('dma_step'); u(4, sz='W', a='sh', alu='AND'); jmp('dma_up', 'zlast')
for n, alu in (('dn', 'SUB'), ('up', 'ADD')):
    if n == 'up': L('dma_up')
    u(8, sz='W', a='sh', alu='AND'); jmp('dma_d'+n, 'zlast'); u(hs='adr', a='reg', ar='A', b='bytes', alu=alu, rw=1, seq='end')
    L('dma_d'+n); u(hs='adr', a='reg', ar='BC', b='bytes', alu=alu, rw=1, seq='end')
L('dma_long'); u(6, bus='bal'); jmp('dma_go')
L('dma_count'); u(5, bus='bal'); u(1, hs='adr', a='reg', ar='A', alu='ADD', rw=1); u(1, sz='W', a='reg', ar='SP', alu='SUB', rw=1, bus='wait', sync=1, seq='end')
L('undef'); u(8, sz='W', dst='sh'); jmp('trap')
L('swi'); u(sz='W', b='vec', dst='sh')
L('trap'); u(0, sz='W', hs='hi', dst='sh'); u(1, bus='wait')
cp(a='pc', dst='mdr', sync=1); u(4, hs='adr', a='reg', ar='SP', alu='SUB', dst='mar', bus='wrl', shc='mp'); spsub(6)
cp('lo', sz='W', a='sr', dst='mdr'); cp(sz='W', a='reg', ar='SP', dst='mar', bus='wr', shc='mp')
u(0x100, hs='adr', a='sh', alu='SUB', dst='mar', bus='rdl', shc='mp'); u(hs='adr', b='mem', dst='pc', seq='end')
L('reti'); u(1, bus='wait'); cp(sz='W', a='reg', ar='SP', dst='mar', bus='rd', shc='mp', sync=1); spadd(6)
u(4, hs='adr', a='reg', ar='SP', alu='SUB', dst='mar', bus='rdl', shc='mp')
u(1, sz='W', b='mem', dst='sr', bus='wait'); u(hs='adr', b='mem', dst='pc', sync=1); u(1, sz='W', a='reg', ar='NEST', alu='SUB', rw=1, seq='end')
L('ret'); cp(a='reg', ar='SP', dst='mar', bus='rdl'); spadd(4)
L('retx'); u(hs='adr', b='mem', dst='pc', seq='end')
L('not_taken'); u(8, bus='bal', seq='end')                           # 8 = -8: the table charges CALL cc and RET cc as taken
L('retcc'); jmp('not_taken', 'ccf'); cp(a='reg', ar='SP', dst='mar', bus='rdl'); spadd(4, shc='chold'); jmp('retx')
L('retd'); cp(a='reg', ar='SP', dst='mar', bus='rdl'); spadd(4); u(take=1)
u(hs='adr', a='reg', ar='SP', b='imm16', alu='ADD', rw=1, take=1, shc='chold'); jmp('retx')

# ---------------------------------------------------------------- jumps and calls
L('jr'); jmp('jrn', 'ccf'); u(3, hs='adr', a='pc', b='sxq', alu='ADDP', take=1, dst='pc', bus='bal', seq='end')
L('jrl'); jmp('jrln', 'ccf'); u(take=1); u(3, hs='adr', a='pc', b='imm16', alu='ADDP', take=1, dst='pc', bus='bal', seq='end')
L('jrln'); u(take=1)
L('jrn'); u(take=1, seq='end')
L('djnz'); u(1, a='reg', ar='r', alu='SUB', rw=1); jmp('jrn', 'zlast'); u(2, hs='adr', a='pc', b='sxq', alu='ADDP', take=1, dst='pc', bus='bal', seq='end')
L('jp16'); u(take=1); u(sz='W', b='imm16', dst='pc', take=1); u(0, sz='W', hs='hi', dst='pc', seq='end')
L('jp24'); u(take=1); u(sz='W', b='imm16', dst='sh', take=1); u(sz='W', hs='hi', b='zxq', dst='pc', take=1); cp('lo', sz='W', a='sh', dst='pc', seq='end')
L('jpcc'); jmp('nop', 'ccf'); cp(a='mar', dst='pc'); u(3, bus='bal', seq='end')
L('call16'); spsub(4, dst='mar'); u(2, hs='adr', a='pc', alu='ADD', dst='mdr', take=1)
u(sz='W', b='imm16', dst='pc', take=1); u(0, sz='W', hs='hi', dst='pc', bus='wrl', seq='end')
L('call24'); spsub(4, dst='mar'); u(3, hs='adr', a='pc', alu='ADD', dst='mdr', take=1); u(sz='W', b='imm16', dst='sh', take=1)
u(sz='W', hs='hi', b='zxq', dst='pc', take=1); cp('lo', sz='W', a='sh', dst='pc', bus='wrl', seq='end')
L('calr'); spsub(4, dst='mar'); u(2, hs='adr', a='pc', alu='ADD', dst='mdr', take=1)
u(hs='adr', a='pc', b='imm16', alu='ADDP', take=1, dst='pc', bus='wrl', seq='end')
L('callcc'); jmp('not_taken', 'ccf', hs='adr', a='pc', alu='OR', dst='mdr'); cp(a='mar', dst='pc'); spsub(4, dst='mar', bus='wrl', seq='end')

# ---------------------------------------------------------------- effective addresses: _rd starts the operand read
def eix(): u(sz='W', hs='hi', b='sign', dst='sh'); u(hs='adr', a='reg', ar='rc', b='sh', alu='ADD', dst='mar', seq='dsp', **rd)
for s, rd in (('', {}), ('_rd', dict(bus='rd', sz='cls'))):
    L('xrr'+s); cp(a='reg', ar='r', dst='mar', seq='dsp', **rd)
    L('d8'+s);  u(hs='adr', a='reg', ar='r', b='sxq', alu='ADD', take=1, dst='mar', seq='dsp', **rd)
    L('n8'+s);  u(hs='adr', b='zxq', take=1, dst='mar', seq='dsp', **rd)
    L('n16'+s); u(take=1, shc='phold' if rd else 'none'); u(sz='W', b='imm16', dst='mar', take=1); u(0, **{**rd, 'hs': 'hi', 'dst': 'mar', 'seq': 'dsp', 'sz': rd.get('sz', 'W')})
    L('n24'+s); u(take=1); u(sz='W', b='imm16', dst='mar', take=1); u(**{**rd, 'hs': 'hi', 'b': 'zxq', 'take': 1, 'dst': 'mar', 'seq': 'dsp', 'sz': rd.get('sz', 'W')})
    L('dec'+s); u(hs='adr', a='reg', ar='q', b='step', alu='SUB', rw=1, dst='mar', take=1, seq='dsp', **rd)
    L('pinc'+s); cp(a='reg', ar='q', dst='mar', take=1, shc='rc', **rd); u(hs='adr', a='reg', ar='rc', b='step', alu='ADD', rw=1, seq='dsp')
    L('ext'+s); u(take=1, shc='rc'); jmp('e0'+s, 'ext0'); jmp('e13'+s, 'ext13'); jmp('eidx'+s, 'extidx'); u(2, bus='bal')
    u(take=1); u(hs='adr', a='reg', ar='rc', b='imm16', alu='ADD', dst='mar', take=1, seq='dsp', **rd)
    L('e0'+s); cp(a='reg', ar='rc', dst='mar', seq='dsp', **rd)
    L('e13'+s); u(2, bus='bal'); u(take=1); u(hs='adr', a='pc', b='imm16', alu='ADDP', dst='mar', take=1, seq='dsp', **rd)
    L('eidx'+s); jmp('eiw'+s, 'q2'); u(2, bus='bal'); u(take=1, shc='rc'); u(sz='B', b='reg', br='q', alu='EXTS', dst='sh', take=1); eix()
    L('eiw'+s); u(2, bus='bal'); u(take=1, shc='rc'); u(sz='W', b='reg', br='q', dst='sh', take=1)
    eix()
L('rcode'); u(take=1, shc='rc', seq='dsp')

# ---------------------------------------------------------------- loads
L('ldi_b'); u(b='zxq', ar='R', rw=1, take=1, seq='end')
L('ldi_w'); u(take=1); u(b='imm16', ar='R', rw=1, take=1, seq='end')
L('ldi_l'); u(take=1); u(b='imm16', ar='R', rw=1, take=1); u(take=1); u(b='imm16', hs='hi', ar='R', rw=1, take=1, seq='end')
L('ld_Rm'); u(hs='rep', b='mem', ar='R', rw=1, seq='end')
L('ld_mR'); u(hs='rep', b='reg', br='R', dst='mdr', bus='wr', seq='end')
L('ld_Rr'); u(hs='rep', b='reg', br='r', ar='R', rw=1, seq='end')
L('ld_rR'); u(hs='rep', b='reg', br='R', ar='r', rw=1, seq='end')
L('ld_r3'); u(hs='rep', b='imm3', ar='r', rw=1, seq='end')
L('ld_n8'); u(hs='adr', b='zxq', dst='mar', take=1); jmp('ld_mi', 'szB'); u(take=1)
u(b='imm16', dst='mdr', bus='wr', take=1, seq='end')
L('ld_mi'); u(b='zxq', dst='mdr', bus='wr', take=1, seq='end')
L('ld_mi16'); u(take=1); u(b='imm16', dst='mdr', bus='wr', take=1, seq='end')
L('ldx'); u(take=1); u(hs='adr', b='zxq', dst='mar', take=1); u(take=1); u(b='zxq', dst='mdr', take=1); u(sz='B', bus='wr', take=1, seq='end')
L('ld_mM'); cp(a='mar', dst='sh'); u(take=1); u(sz='W', b='imm16', dst='mar', take=1); u(0, hs='hi', dst='mar', bus='rd'); cp(a='sh', dst='mar'); u(b='mem', dst='mdr', bus='wr', seq='end')
L('ld_Mm'); u(take=1); u(sz='W', b='imm16', dst='sh', take=1); u(0, sz='W', hs='hi', dst='sh'); cp(a='sh', dst='mar'); u(b='mem', dst='mdr', bus='wr', seq='end')
L('lda'); cp('rep', a='mar', ar='R', rw=1, seq='end')
L('pushR'); u(hs='rep', b='reg', br='R', dst='mdr'); u(hs='adr', a='reg', ar='SP', b='bytes', alu='SUB', rw=1, dst='mar', bus='wr', seq='end')
L('pushr'); u(hs='rep', b='reg', br='r', dst='mdr'); u(hs='adr', a='reg', ar='SP', b='bytes', alu='SUB', rw=1, dst='mar', bus='wr', seq='end')
L('pushA'); u(b='reg', br='A', dst='mdr'); u(hs='adr', a='reg', ar='SP', b='bytes', alu='SUB', rw=1, dst='mar', bus='wr', seq='end')
L('pushsr'); cp('lo', a='sr', dst='mdr'); u(hs='adr', a='reg', ar='SP', b='bytes', alu='SUB', rw=1, dst='mar', bus='wr', seq='end')
L('pushi8'); spsub(1, dst='mar'); u(sz='B', b='zxq', dst='mdr', bus='wr', take=1, seq='end')
L('pushi16'); spsub(2, dst='mar'); u(take=1); u(sz='W', b='imm16', dst='mdr', bus='wr', take=1, seq='end')
L('pushm'); u(hs='adr', a='reg', ar='SP', b='bytes', alu='SUB', rw=1, dst='mar'); u(b='mem', dst='mdr', bus='wr', seq='end')
def pop(): cp(a='reg', ar='SP', dst='mar', bus='rd'); u(hs='adr', a='reg', ar='SP', b='bytes', alu='ADD', rw=1)
L('popR'); pop(); jmp('ld_Rm')
L('popr'); pop(); u(hs='rep', b='mem', ar='r', rw=1, seq='end')
L('popA'); pop(); u(b='mem', ar='A', rw=1, seq='end')
L('popsr'); pop(); u(b='mem', dst='sr', seq='end')
L('popf'); pop(); u(b='mem', fl='load', seq='end')
L('popm'); cp(a='mar', dst='sh'); pop(); cp(a='sh', dst='mar'); u(b='mem', dst='mdr', bus='wr', seq='end')
L('exff'); cp('lo', sz='B', a='sr', dst='sh'); u(sz='B', b='reg', br='ALT', fl='load'); cp('lo', sz='B', a='sh', ar='ALT', rw=1, seq='end')
L('ex_mR'); u(b='reg', br='R', dst='mdr'); u(b='mem', ar='R', rw=1, bus='wr', seq='end')
L('ex_Rr'); u(hs='rep', b='reg', br='R', dst='sh'); u(hs='rep', b='reg', br='r', ar='R', rw=1); cp('rep', a='sh', ar='r', rw=1); u(1, bus='wait', seq='end')      # the original writes its second register one state later
L('link'); u(hs='adr', b='reg', br='r', dst='mdr'); spsub(4, dst='mar'); u(hs='adr', b='reg', br='SP', ar='r', rw=1); u(take=1)
u(hs='adr', a='reg', ar='SP', b='imm16', alu='ADD', rw=1, bus='wrl', take=1); u(1, bus='wait', seq='end')
L('unlk'); cp(a='reg', ar='r', dst='mar', bus='rdl'); u(hs='adr', b='reg', br='r', ar='SP', rw=1); spadd(4); u(hs='adr', b='mem', ar='r', rw=1, seq='end')
L('ldc_cr'); u(hs='rep', b='reg', br='r', ar='cr', rw=1, take=1, seq='end')
L('ldc_rc'); u(hs='rep', b='reg', br='cr', ar='r', rw=1, take=1, seq='end')

# ---------------------------------------------------------------- arithmetic and logic
L('al_Rm'); u(hs='rep', a='reg', ar='R', b='mem', alu='IR', rw=1, fl='table', seq='end')
L('cp_Rm'); u(hs='rep', a='reg', ar='R', b='mem', alu='IR', fl='table', seq='end')
L('al_mR'); u(hs='rep', a='mem', b='reg', br='R', alu='IR', dst='mdr', bus='wr', fl='table', seq='end')
L('cp_mR'); u(hs='rep', a='mem', b='reg', br='R', alu='IR', fl='table', seq='end')
L('inc_m'); u(a='mem', b='inc', alu='IR', dst='mdr', bus='wr', fl='table', seq='end')
L('al_Rr'); u(hs='rep', a='reg', ar='R', b='reg', br='r', alu='IR', rw=1, fl='table', seq='end')
L('cp_Rr'); u(hs='rep', a='reg', ar='R', b='reg', br='r', alu='IR', fl='table', seq='end')
L('inc_r'); u(hs='rep', a='reg', ar='r', b='inc', alu='IR', rw=1, fl='table', seq='end')
L('cp_r3'); u(hs='rep', a='reg', ar='r', b='imm3', alu='IR', fl='table', seq='end')
def imm(name, **k):                                                  # collect an immediate of the operand's size in the shift pair
    L(name); jmp(name+'_b', 'szB'); u(take=1); u(sz='W', b='imm16', dst='sh', take=1); jmp(name+'_l', 'szL'); u(**k, seq='end')
    L(name+'_l'); u(take=1); u(sz='W', hs='hi', b='imm16', dst='sh', take=1); u(**k, seq='end')
    L(name+'_b'); u(b='zxq', dst='sh', take=1); u(**k, seq='end')
imm('ld_ri', hs='rep', b='sh', ar='r', rw=1)
imm('al_ri', hs='rep', a='reg', ar='r', b='sh', alu='IR', rw=1, fl='table')
imm('cp_ri', hs='rep', a='reg', ar='r', b='sh', alu='IR', fl='table')
imm('al_mi', a='mem', b='sh', alu='IR', dst='mdr', bus='wr', fl='table')
imm('cp_mi', a='mem', b='sh', alu='IR', fl='table')
L('neg'); u(b='reg', br='r', ar='r', alu='SUB', rw=1, fl='arith', seq='end')
L('cpl'); u(0, a='reg', ar='r', alu='CPL', rw=1, fl='cpl', seq='end')
L('daa'); u(a='reg', ar='r', b='daa', alu='DAA', rw=1, fl='daa', seq='end')
L('extz'); jmp('extzl', 'szL'); u(0xFF, a='reg', ar='r', alu='AND', rw=1, seq='end')
L('extzl'); u(0, hs='hi', ar='r', rw=1, seq='end')
L('exts'); jmp('extsl', 'szL'); u(b='reg', br='r', ar='r', alu='EXTS', rw=1, seq='end')
L('extsl'); u(b='reg', br='r'); u(hs='hi', b='sign', ar='r', rw=1, seq='end')
L('paa'); u(hs='rep', b='reg', br='r', dst='sh'); u(1, hs='rep', a='reg', ar='r', alu='MUL', rw=1, seq='end')
L('mirr'); u(b='reg', br='r', ar='r', alu='MIRR', rw=1, seq='end')
L('scc'); jmp('scc0', 'ccf'); u(1, ar='r', rw=1, seq='end')
L('scc0'); u(0, ar='r', rw=1, seq='end')
for n in (1, 2, 4):
    L(f'minc{n}'); u(take=1); u(b='imm16', dst='sh', take=1); u(a='sh', b='reg', br='r', alu='ANDN'); jmp('mwsub', 'zlast'); u(n, a='reg', ar='r', alu='ADD', rw=1, seq='end')
    L(f'mdec{n}'); u(take=1); u(b='imm16', dst='sh', take=1); u(a='sh', b='reg', br='r', alu='AND'); jmp('mwadd', 'zlast'); u(n, a='reg', ar='r', alu='SUB', rw=1, seq='end')
L('mwsub'); u(a='reg', ar='r', b='sh', alu='SUB', rw=1, seq='end')
L('mwadd'); u(a='reg', ar='r', b='sh', alu='ADD', rw=1, seq='end')
L('bs1'); u(b='reg', br='r', alu='IR', dst='sh'); jmp('bs1z', 'zlast'); u(sz='B', b='scan', ar='A', rw=1, fl='v', seq='end')
L('bs1z'); u(0, alu='SUB', fl='v', seq='end')
L('rcf'); u(0, fl='chn', seq='end')
L('scf'); u(1, fl='chn', seq='end')
L('ccf'); jmp('rcf', 'fC'); jmp('scf')
L('zcf'); jmp('rcf', 'fZ'); jmp('scf')
L('ei'); u(dst='ei', take=1, seq='end')
L('ldf'); u(dst='ldf', take=1, seq='end')
L('incf'); u(dst='incf', seq='end')
L('decf'); u(dst='decf', seq='end')

# ---------------------------------------------------------------- shifts and nibble rotates
L('shift'); u(hs='rep', b='reg', br='r', dst='sh'); u(b='zxq', dst='cnt', shc='run', take=1); cp('rep', a='sh', ar='r', rw=1, fl='shift', seq='end')
L('shiftA'); u(hs='rep', b='reg', br='r', dst='sh'); u(1, sz='B', b='reg', br='A', dst='cnt', shc='run', bus='wait'); cp('rep', a='sh', ar='r', rw=1, fl='shift', seq='end')
L('shiftm'); u(b='mem', dst='sh'); u(1, dst='cnt', shc='run', bus='wait'); cp('lo', a='sh', dst='mdr', bus='wr', fl='shift', sync=1, seq='end')
L('rld'); u(0, sz='B', dst='cnt'); u(sz='B', a='reg', ar='A', b='mem', alu='NIBL', dst='mdr', bus='wr')
u(sz='B', b='mem', alu='NIBR', dst='sh'); jmp('rxd')                # low nibble = memory's high nibble
L('rrd'); u(0, sz='B', dst='cnt'); u(sz='B', a='reg', ar='A', b='mem', alu='NIBR', dst='mdr', bus='wr')
u(0x0F, sz='B', a='mem', alu='AND', dst='sh')
L('rxd'); u(0xF0, sz='B', a='reg', ar='A', alu='AND', rw=1); u(sz='B', a='reg', ar='A', b='sh', alu='OR', rw=1, fl='shift', seq='end')

# ---------------------------------------------------------------- bits: the bit number goes to the counter first
for w, src in (('i', dict(b='zxq', take=1)), ('A', dict(b='reg', br='A'))):
    L('bmod_r'+w); u(sz='B', dst='cnt', **src); u(a='reg', ar='r', b='bit3', alu='IR', rw=1, seq='end')
    L('btset_r'+w); u(sz='B', dst='cnt', **src); u(a='reg', ar='r', b='bit3', alu='AND', fl='tset'); u(a='reg', ar='r', b='bit3', alu='OR', rw=1, seq='end')
    L('bit_r'+w); u(sz='B', dst='cnt', **src); u(a='reg', ar='r', b='bit4', alu='AND', fl='bit', seq='end')
    L('bcf_r'+w); u(sz='B', dst='cnt', **src); u(a='reg', ar='r', b='bit3', alu='AND', fl='cbit', seq='end')
    L('stcf_r'+w); u(sz='B', dst='cnt', **src); jmp('stcf1_r'+w, 'fC'); u(a='reg', ar='r', b='bit4', alu='ANDN', rw=1, seq='end')
    L('stcf1_r'+w); u(a='reg', ar='r', b='bit4', alu='OR', rw=1, seq='end')
for w, src in (('3', dict(b='imm3')), ('A', dict(b='reg', br='A'))):
    def go(): u(sz='B', dst='cnt', bus='none', **src)
    def rd(): u(sz='B', bus='rd')
    L('bmod_m'+w); rd(); go(); u(sz='B', a='mem', b='bit3', alu='IR', dst='mdr', bus='wr', seq='end')
    L('btset_m'+w); rd(); go(); u(sz='B', a='mem', b='bit3', alu='AND', fl='tset'); u(sz='B', a='mem', b='bit3', alu='OR', dst='mdr', bus='wr', seq='end')
    L('bit_m'+w); rd(); go(); u(sz='B', a='mem', b='bit4', alu='AND', fl='bit', seq='end')
    L('bcf_m'+w); rd(); go(); u(sz='B', a='mem', b='bit3', alu='AND', fl='cbit', seq='end')
    L('stcf_m'+w); rd(); go(); jmp('stcf1_m'+w, 'fC'); u(sz='B', a='mem', b='bit4', alu='ANDN', dst='mdr', bus='wr', seq='end')
    L('stcf1_m'+w); u(sz='B', a='mem', b='bit4', alu='OR', dst='mdr', bus='wr', seq='end')

# ---------------------------------------------------------------- strings: one state per step, as the original
def string(n, cmp, rep):
    L(n); u(1, bus='wait'); L(n+'1')
    if cmp: u(1, sz='cls', a='reg', ar='A', b='mem', alu='SUB', fl='incm', bus='wait', sync=1)
    else: u(1, sz='cls', b='mem', dst='mdr', bus='wait', sync=1)
    u(hs='adr', sz='cls', a='reg', ar='r', b='bytes', alu='IR', rw=1)
    if not cmp: cp(sz='cls', a='reg', ar='rm1', dst='mar', bus='wr', sync=1); u(1, bus='wait'); u(hs='adr', sz='cls', a='reg', ar='rm1', b='bytes', alu='IR', rw=1)
    u(1, sz='W', a='reg', ar='BC', alu='SUB', rw=1, sync=1); u(1, sz='W', a='reg', ar='BC', alu='SUB', fl='v')   # V = count not zero
    if not cmp: cp('lo', sz='W', a='sr', fl='chn')
    if rep:
        if cmp: jmp('nop', 'fZ')
        jmp(n+'2', 'fV')
    u(seq='end')
    if rep: L(n+'2'); u(0x200 | (6 if cmp else 7), bus='quirk'); cp(sz='cls', a='reg', ar='r', dst='mar', bus='rd'); jmp(n+'1')
STR = {}
for op in ('LDI', 'LDD', 'LDIR', 'LDDR', 'CPI', 'CPD', 'CPIR', 'CPDR'):
    n = ('cpstr' if op[0] == 'C' else 'ldstr') + ('r' if op[-1] == 'R' else ''); STR[op] = n
    if n not in labels: string(n, op[0] == 'C', op[-1] == 'R')

# ---------------------------------------------------------------- multiply and divide
def start(op, k2):                                                   # states until the original's unit is done, counted from operand arrival
    by, wd = (5, 9) if op in ('MUL', 'MULS') else (10, 18)
    n = f'{op}{k2}{len(words)}'; jmp(n+'b', 'szB')
    if k2 == 'imm': k = 4 if op in ('MUL', 'DIVS') else 2; u(wd+k, bus='wait'); u(k, bus='bal')
    else: u(0, bus='quirk'); u(wd, bus='wait', sync=1)
    jmp(n+'x'); L(n+'b'); u(by, bus='wait'); L(n+'x')
def mulbody(n, signed, sz='op'):                                     # TMP x sh.lo -> sh
    u(0, hs='hi', sz='W', dst='sh'); u(b='count', dst='cnt')
    L(n+'_l'); u(n+'_l', seq='jmp', cnd='loop', sz=sz, hs='hi', a='sh', b='reg', br='TMP', alu='MUL', shc='mul')
    if signed:
        jmp(n+'_n', 'ss^sd'); jmp(n+'_w')
        L(n+'_n'); u(sz=sz, b='sh', alu='SUB', dst='sh'); u(sz=sz, hs='hi', b='sh', alu='SUBX', dst='sh'); L(n+'_w')
def magsrc(n):                                                       # ss = sign of TMP, TMP = |TMP|
    u(b='reg', br='TMP', dst='ss'); jmp(n+'_p', 'ss'); jmp(n+'_q'); L(n+'_p'); u(b='reg', br='TMP', ar='TMP', alu='SUB', rw=1); L(n+'_q')
def mul(op, p, k2):
    n = f'{op}{p}{k2}'; wr = lambda: (cp('lo', a='sh', ar=p, rw=1), cp('hi', a='sh', ar=p, rw=1, seq='end'))
    start(op, k2); u(b='reg', br=p, dst='sh')
    if op == 'MULS':
        magsrc(n); u(b='reg', br=p, dst='sd'); jmp(n+'_a', 'sd'); jmp(n+'_b'); L(n+'_a'); u(b='sh', alu='SUB', dst='sh'); L(n+'_b')
    mulbody(n, op == 'MULS'); wr()
def div(op, p, k2):
    n = f'{op}{p}{k2}'; t = dict(b='reg', br='TMP')
    load = lambda: (u(b='reg', br=p, dst='sh'), u(hs='hi', b='reg', br=p, dst='sh'))
    loop = lambda alu: (u(b='count', dst='cnt'), L(n+'_l'), u(n+'_l', seq='jmp', cnd='loop', hs='hi', a='div', alu=alu, shc='div', **t))
    start(op, k2)
    if op == 'DIV':
        load(); u(hs='hi', a='sh', alu='SUB', fl='v', **t); jmp(n+'_i', 'cc'); jmp(n+'_s'); L(n+'_i'); u(hs='hi', a='sh', alu='SUB', dst='sh', **t); L(n+'_s')
        loop('DIV'); cp('lo', a='sh', ar=p, rw=1); cp('hi', a='sh', ar=p, rw=1, seq='end'); return
    magsrc(n); u(hs='hi', b='reg', br=p, dst='sd')
    # V: is the quotient too large? Works on magnitudes
    load(); jmp(n+'_dn', 'sd'); jmp(n+'_dp'); L(n+'_dn'); u(b='sh', alu='SUB', dst='sh'); u(hs='hi', b='sh', alu='SUBX', dst='sh'); L(n+'_dp')
    jmp(n+'_en', 'ss^sd'); jmp(n+'_ev'); L(n+'_en'); u(a='sh', alu='SUB', dst='sh', **t); u(0, hs='hi', a='sh', alu='SUBX', dst='sh'); jmp(n+'_ev', 'cc'); u(0, alu='ADD', fl='v'); jmp(n+'_go')
    L(n+'_ev'); u(hs='hi', a='div', alu='SUB', fl='v', **t)
    L(n+'_go'); load(); jmp(n+'_in', 'sd')
    u(hs='hi', a='sh', alu='SUB', **t); jmp(n+'_is', 'cc'); jmp(n+'_st'); L(n+'_is'); u(hs='hi', a='sh', alu='SUB', dst='sh', **t); jmp(n+'_st')
    L(n+'_in'); u(hs='hi', a='sh', alu='ADD', **t); jmp(n+'_ia', 'zlast'); u(hs='hi', a='sh', alu='ADD', **t); jmp(n+'_st', 'cc'); L(n+'_ia'); u(hs='hi', a='sh', alu='ADD', dst='sh', **t)
    L(n+'_st'); loop('DIVS')
    # correct remainder (sh.hi) and quotient (sh.lo); the odd cases follow the original exactly
    cp('hi', a='sh'); jmp(n+'_z', 'zlast'); L(n+'_nz'); jmp(n+'_sf', 'an^sd'); jmp(n+'_e', 'sd'); jmp(n+'_ok')
    L(n+'_e'); u(hs='hi', a='sh', alu='ADD', **t); jmp(n+'_e2', 'cc'); jmp(n+'_ok')
    L(n+'_e2'); u(hs='hi', a='sh', alu='ADD', **t); jmp(n+'_ef', 'zlast')
    L(n+'_ok'); jmp(n+'_okn', 'ss'); jmp(n+'_keep', 'sh0'); cp('lo', a='sh'); jmp(n+'_keep', 'zlast'); u(1, a='sh', alu='ADD', dst='sh'); jmp(n+'_keep')
    L(n+'_okn'); jmp(n+'_neg', 'sh0'); L(n+'_com'); u(0, a='sh', alu='CPL', dst='sh'); jmp(n+'_keep')
    L(n+'_sf'); jmp(n+'_sa', 'an'); u(hs='hi', a='sh', alu='SUB', dst='sh', **t); jmp(n+'_sq'); L(n+'_sa'); u(hs='hi', a='sh', alu='ADD', dst='sh', **t)
    L(n+'_sq'); jmp(n+'_sn', 'ss'); u(1, a='sh', alu='MUL', dst='sh'); jmp(n+'_keep')
    L(n+'_sn'); jmp(n+'_com', 'sh0'); jmp(n+'_neg')
    L(n+'_z'); jmp(n+'_nz', 'an'); jmp(n+'_dq')
    L(n+'_ef'); u(0, hs='hi', dst='sh')
    L(n+'_dq'); jmp(n+'_neg', 'ss'); jmp(n+'_keep')
    L(n+'_neg'); u(b='sh', alu='SUB', dst='sh')
    L(n+'_keep'); cp('lo', a='sh', ar=p, rw=1); cp('hi', a='sh', ar=p, rw=1, seq='end')
MD = {}
for op in ('MUL', 'MULS', 'DIV', 'DIVS'):
    body = {}
    for k2 in ('r', 'mem', 'imm'):
        p = 'rp' if k2 == 'imm' else 'Rp'; e = f'{op.lower()}_{k2}'; MD[op, k2] = e; L(e)
        if k2 == 'r': u(b='reg', br='r', ar='TMP', rw=1)
        elif k2 == 'mem': u(b='mem', ar='TMP', rw=1)
        else: jmp(e+'_b', 'szB'); u(take=1); u(b='imm16', ar='TMP', rw=1, take=1); jmp(e+'_g'); L(e+'_b'); u(b='zxq', ar='TMP', rw=1, take=1); L(e+'_g')
        if k2 == 'mem': jmp(f'{op.lower()}_go')                      # same as the register form from here on
        else:
            if k2 == 'r': L(f'{op.lower()}_go')
            (mul if op.startswith('MUL') else div)(op, p, k2)
L('mula'); cp(sz='W', a='reg', ar='XDE', dst='mar', bus='rd', shc='mp'); cp(sz='W', a='reg', ar='XHL', dst='mar', bus='rd', shc='mp')
u(2, hs='adr', a='reg', ar='XHL', alu='SUB', rw=1); u(1, sz='W', b='mem', ar='TMP', rw=1, bus='wait')
u(10, sz='W', b='mem', dst='sh', bus='wait', sync=1); magsrc('mula'); u(b='sh', dst='sd'); jmp('mula_a', 'sd'); jmp('mula_b'); L('mula_a'); u(b='sh', alu='SUB', dst='sh'); L('mula_b')
mulbody('mula', True); cp('lo', sz='W', a='sr', ar='TMP', rw=1); u(hs='adr', a='reg', ar='r', b='sh', alu='ADD', rw=1, fl='incm')
u(0x13, a='reg', ar='TMP', alu='AND', rw=1); u(0, a='sr', alu='OR', dst='sh'); u(0xC4, a='sh', alu='AND', dst='sh'); u(a='reg', ar='TMP', b='sh', alu='OR', fl='load', seq='end')

# ---------------------------------------------------------------- opcode tables
def bitgroup(op):
    return {'RES': 'bmod', 'SET': 'bmod', 'CHG': 'bmod', 'TSET': 'btset', 'BIT': 'bit', 'STCF': 'stcf'}.get(op, 'bcf')
BITS = 'RES SET CHG TSET BIT STCF ANDCF ORCF XORCF LDCF'.split()
A = dict(ADD='ADD', ADC='ADC', SUB='SUB', SBC='SBC', AND='AND', OR='OR', XOR='XOR', CP='SUB', INC='ADD', DEC='SUB', RES='ANDN', SET='OR', CHG='XOR',
         ANDCF='AND', ORCF='OR', XORCF='XOR', LDCF='PASS', BS1F='MIRR', BS1B='PASS', LDI='ADD', LDIR='ADD', CPI='ADD', CPIR='ADD', LDD='SUB', LDDR='SUB', CPD='SUB', CPDR='SUB')
FR = dict(ADD=1, ADC=1, SUB=1, SBC=1, CP=1, AND=4, OR=5, XOR=5)
SHIFTS = 'RLC RRC RL RR SLA SRA SLL SRL'.split()
def routine(m, op, k1, s1, k2, s2):
    al = 'cp' if op == 'CP' else 'al'
    if op == 'UNDEF': return 'undef'
    if op in STR: return STR[op]
    if m == 'main':
        t = {('PUSH', 'SR'): 'pushsr', ('PUSH', 'F'): 'pushsr', ('PUSH', 'A'): 'pushA', ('PUSH', 'R'): 'pushR', ('PUSH', 'imm8'): 'pushi8', ('PUSH', 'imm16'): 'pushi16',
             ('POP', 'SR'): 'popsr', ('POP', 'F'): 'popf', ('POP', 'A'): 'popA', ('POP', 'R'): 'popR', ('LD', 'mem8'): 'ld_n8', ('LD', 'R'): 'ldi_'+s1.lower(),
             ('JP', 'imm16'): 'jp16', ('JP', 'imm24'): 'jp24', ('CALL', 'imm16'): 'call16', ('CALL', 'imm24'): 'call24', ('EX', 'F'): 'exff'}
        return t.get((op, k1)) or op.lower()
    if op in BITS: return bitgroup(op) + '_' + ('r' if m == 'reg' else 'm') + {'imm8': 'i', 'imm3': '3', 'A': 'A'}[k1]
    if m == 'src':
        if op in ('MUL', 'MULS', 'DIV', 'DIVS'): return MD[op, 'mem']
        if op in SHIFTS: return 'shiftm'
        if op in FR: return al + ('_mi' if k2 == 'imm' else '_Rm' if k1 == 'R' else '_mR')
        if op in ('INC', 'DEC'): return 'inc_m'
        return {'LD': 'ld_Rm' if k1 == 'R' else 'ld_Mm', 'PUSH': 'pushm', 'EX': 'ex_mR'}.get(op) or op.lower()
    if m == 'dst':
        return {'LD': {'imm8': 'ld_mi', 'imm16': 'ld_mi16', 'mem16': 'ld_mM', 'R': 'ld_mR'}.get(k2), 'POP': 'popm', 'JP': 'jpcc', 'CALL': 'callcc', 'RET': 'retcc'}.get(op) or op.lower()
    if op in ('MUL', 'MULS', 'DIV', 'DIVS'): return MD[op, 'imm' if k2 == 'imm' else 'r']
    if op in SHIFTS: return 'shift' if k1 == 'imm8' else 'shiftA'
    if op in FR: return al + {'imm': '_ri', 'imm3': '_r3', 'r': '_Rr'}[k2]
    if op in ('INC', 'DEC'): return 'inc_r'
    if op == 'LD': return {'imm': 'ld_ri', 'imm3': 'ld_r3', 'r': 'ld_Rr', 'R': 'ld_rR'}[k2]
    return {'PUSH': 'pushr', 'POP': 'popr', 'EX': 'ex_Rr', 'BS1F': 'bs1', 'BS1B': 'bs1', 'LDC': 'ldc_cr' if k1 == 'cr' else 'ldc_rc'}.get(op) or op.lower()
MAPS = dict(main=0, src=1, dst=2, reg=3); S = dict(B=0, W=1, L=2, z=3)
EA = {'xrr': ('xrr', 0), 'xrr+d8': ('d8', 1), 'n8': ('n8', 1), 'n16': ('n16', 2), 'n24': ('n24', 3), 'ext': ('ext', 1), '-xrr': ('dec', 1), 'xrr+': ('pinc', 1), 'rcode': ('rcode', 1), 'R': ('nop', 0)}
tab, used = [], set()
for m in MAPS:
    rows = {int(r['opcode'], 16): r for r in csv.DictReader(open(f'{T}/{m}.tsv'), delimiter='\t')}
    for o in range(256):
        r = rows[o]; op, k1, k2, s1, s2 = r['mnemonic'].split()[0], r['op1_kind'], r['op2_kind'], r['op1_size'], r['op2_size']
        alu = osz = csz = nm = fr = pfx = dr = ea = 0
        if op.startswith('PFX'):
            pfx = 1; csz = S.get(s1, 0); nm = dict(PFX_SRC=1, PFX_DST=2, PFX_REG=3)[op]; ua, ea = EA[k1]
            if k1 == 'n24' and op == 'PFX_DST': ea = 4
            dr = int(k1 == 'R')
            if op == 'PFX_SRC': ua += '_rd'
            st = [0, 0, 0]
        else:
            ua = routine(m, op, k1, s1, k2, s2)
            osz = S.get(s2, 0) if op in BITS + SHIFTS and m == 'reg' or op in ('BS1F', 'BS1B') else S.get(s1, S.get(s2, 0))
            if m == 'src' and op in SHIFTS: osz = 3
            if op in STR: osz = 3
            alu = ALU[A.get(op, 'ADD')]; fr = {'inc_m': 3, 'inc_r': 2}.get(ua) or FR.get(op, 0)
            st = r['states_900h'].split('/'); st = [int(x) if x.isdigit() else 0 for x in (st * 3 if len(st) == 1 else st)]
            if op == 'UNDEF': st = [19] * 3
            if op == 'RETI': st = [11] * 3
            if m == 'dst' and op in ('CALL', 'RET'): st = [x + 8 for x in st]
        used.add(ua)
        w = labels[ua] if ua in labels else None
        assert w is not None, (m, hex(o), op, ua)
        tab.append(w | alu << 10 | osz << 15 | csz << 17 | nm << 19 | fr << 21 | st[0] << 25 | st[1] << 31 | st[2] << 37 | ea << 43 | pfx << 46 | dr << 47 | int(op in STR) << 48)
for i, n in fix: words[i] |= labels[n]
assert len(words) <= 1024, len(words)
open(f'{OUT}/microcode.hex', 'w').write(''.join(f'{w:014x}\n' for w in words + [words[labels['nop']]] * (1024 - len(words))))
open(f'{OUT}/dispatch.hex', 'w').write(''.join(f'{w:014x}\n' for w in tab))
# opcode list for the test program generator
KN = {}
with open(f'{OUT}/optab.h', 'w') as f:
    f.write('struct Op { const char *m; const char *k1; char s1; const char *k2; char s2; unsigned char ok; };  // ok: legal classes, bit 0 B, 1 W, 2 L\nstatic const Op OPS[4][256] = {\n')
    for m in MAPS:
        f.write('{\n')
        rows = {int(r['opcode'], 16): r for r in csv.DictReader(open(f'{T}/{m}.tsv'), delimiter='\t')}
        for o in range(256):
            r = rows[o]; st = r['states_900h'].split('/'); ok = 7 if len(st) == 1 else sum(1 << i for i in range(3) if st[i].isdigit())
            f.write('{"%s","%s",\'%s\',"%s",\'%s\',%d},\n' % (r['mnemonic'].split()[0], r['op1_kind'], r['op1_size'][0], r['op2_kind'], r['op2_size'][0], ok))
        f.write('},\n')
    f.write('};\n')
print(f'{len(words)} micro-words')
