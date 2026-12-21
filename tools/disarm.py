#!/usr/bin/env python3
"""disarm.py -- ARM2/ARM3 (26-bit) tracing disassembler for RISC OS binaries.

Usage: disarm.py BINARY BASE ENTRY [--seeds FILE] [--swis FILE] [-o LISTING]

It traces control flow from ENTRY (and from any seed addresses) to separate
code from data, then writes an annotated listing of every byte of the file.

Seeds file: one address per line, '#' starts a comment. A line can name the
kind of an address with a second word: 'code' (default), 'func', 'data',
'jumptable N' (N branch words start at the address), 'ptrtable N' (N words
that hold code addresses), or 'stop' (code that never falls through, used
when the tracer cannot know that a routine does not return).
"""

import argparse
import re
import struct
import sys

COND = ['EQ', 'NE', 'CS', 'CC', 'MI', 'PL', 'VS', 'VC',
        'HI', 'LS', 'GE', 'LT', 'GT', 'LE', '', 'NV']
DPOPS = ['AND', 'EOR', 'SUB', 'RSB', 'ADD', 'ADC', 'SBC', 'RSC',
         'TST', 'TEQ', 'CMP', 'CMN', 'ORR', 'MOV', 'BIC', 'MVN']
SHIFTS = ['LSL', 'LSR', 'ASR', 'ROR']
REG = ['r0', 'r1', 'r2', 'r3', 'r4', 'r5', 'r6', 'r7',
       'r8', 'r9', 'r10', 'r11', 'r12', 'sp', 'lr', 'pc']

AL = 14
PC = 15


def h(v):
    """Acorn style hex."""
    return '&%X' % v


def ror(v, n):
    n &= 31
    return ((v >> n) | (v << (32 - n))) & 0xFFFFFFFF


def reglist(mask):
    out = []
    i = 0
    while i < 16:
        if mask & (1 << i):
            j = i
            while j + 1 < 16 and mask & (1 << (j + 1)):
                j += 1
            if j - i >= 2:
                out.append('%s-%s' % (REG[i], REG[j]))
                i = j
            else:
                out.append(REG[i])
        i += 1
    return '{' + ', '.join(out) + '}'


class Insn:
    """Decoded instruction. 'flow' tells the tracer what it does to the PC."""

    def __init__(self, addr, word):
        self.addr = addr
        self.word = word
        self.cond = word >> 28
        self.text = ''
        self.undefined = False
        self.target = None      # branch target
        self.link = False       # BL
        self.writes_pc = False  # any other write to the PC
        self.literal = None     # address of a PC-relative load
        self.adr = None         # address made by ADD/SUB rd, pc, #imm
        self.adr_reg = None
        self.swi = None
        self.jumptable = False  # ADD pc, pc, rX, LSL #2
        self.returns = False    # MOV(S) pc, lr / LDM ... pc


def shifted_reg(w):
    rm = w & 15
    stype = (w >> 5) & 3
    if w & 0x10:
        return '%s, %s %s' % (REG[rm], SHIFTS[stype], REG[(w >> 8) & 15])
    amt = (w >> 7) & 31
    if amt == 0:
        if stype == 0:
            return REG[rm]
        if stype == 3:
            return '%s, RRX' % REG[rm]
        amt = 32
    return '%s, %s #%d' % (REG[rm], SHIFTS[stype], amt)


def decode(addr, w):
    i = Insn(addr, w)
    c = COND[i.cond]
    pc = addr + 8

    if (w & 0x0FC000F0) == 0x00000090:                      # MUL/MLA
        rd, rn, rs, rm = (w >> 16) & 15, (w >> 12) & 15, (w >> 8) & 15, w & 15
        s = 'S' if w & (1 << 20) else ''
        if w & (1 << 21):
            i.text = 'MLA%s%s %s, %s, %s, %s' % (c, s, REG[rd], REG[rm], REG[rs], REG[rn])
        else:
            i.text = 'MUL%s%s %s, %s, %s' % (c, s, REG[rd], REG[rm], REG[rs])
        if rd == PC:
            i.undefined = True
        return i

    if (w & 0x0FB00FF0) == 0x01000090:                      # SWP (ARM3)
        b = 'B' if w & (1 << 22) else ''
        i.text = 'SWP%s%s %s, %s, [%s]' % (c, b, REG[(w >> 12) & 15], REG[w & 15], REG[(w >> 16) & 15])
        return i

    top = (w >> 25) & 7

    if top in (0, 1):                                       # data processing
        if top == 0 and (w & 0x90) == 0x90:
            i.undefined = True                              # not ARM2/ARM3
            i.text = 'undefined'
            return i
        op = (w >> 21) & 15
        s = (w >> 20) & 1
        rn, rd = (w >> 16) & 15, (w >> 12) & 15
        if top == 1:
            imm = ror(w & 0xFF, ((w >> 8) & 15) * 2)
            op2 = '#%s' % (h(imm) if imm > 9 else str(imm))
        else:
            imm = None
            op2 = shifted_reg(w)
        name = DPOPS[op]
        if 8 <= op <= 11:                                   # TST TEQ CMP CMN
            if not s:
                i.undefined = True                          # MRS/MSR on later ARMs
                i.text = 'undefined'
                return i
            p = 'P' if rd == PC else ''
            i.text = '%s%s%s %s, %s' % (name, c, p, REG[rn], op2)
            return i
        sfx = 'S' if s else ''
        if op in (13, 15):                                  # MOV MVN
            i.text = '%s%s%s %s, %s' % (name, c, sfx, REG[rd], op2)
        else:
            i.text = '%s%s%s %s, %s, %s' % (name, c, sfx, REG[rd], REG[rn], op2)
        if rn == PC and imm is not None and op in (2, 4):  # ADR
            i.adr = (pc + imm if op == 4 else pc - imm) & 0xFFFFFFFF
            i.adr_reg = rd
        if rd == PC:
            i.writes_pc = True
            if op == 13 and top == 0 and (w & 0xFFF) == 14:
                i.returns = True                            # MOV(S) pc, lr
            if op == 4 and rn == PC and top == 0 and not w & 0x10:
                i.jumptable = True                          # ADD pc, pc, rX, <shift> #n
            if i.adr is not None:
                i.target = i.adr                            # ADD pc, pc, #imm
        return i

    if top in (2, 3):                                       # LDR/STR
        if top == 3 and w & 0x10:
            i.undefined = True
            i.text = 'undefined'
            return i
        p, u, b, wb, l = [(w >> n) & 1 for n in (24, 23, 22, 21, 20)]
        rn, rd = (w >> 16) & 15, (w >> 12) & 15
        name = ('LDR' if l else 'STR') + c + ('B' if b else '') + ('T' if (not p and wb) else '')
        if top == 2:
            off = w & 0xFFF
            offs = '#%s%s' % ('' if u else '-', h(off) if off > 9 else str(off))
            zero = off == 0
        else:
            offs = ('' if u else '-') + shifted_reg(w)
            zero = False
        if p:
            addrs = '[%s]' % REG[rn] if zero else '[%s, %s]' % (REG[rn], offs)
            addrs += '!' if wb else ''
        else:
            addrs = '[%s], %s' % (REG[rn], offs)
        i.text = '%s %s, %s' % (name, REG[rd], addrs)
        if rn == PC and top == 2 and p and not wb:
            i.literal = (pc + (off if u else -off)) & 0xFFFFFFFF
        if l and rd == PC:
            i.writes_pc = True
        return i

    if top == 4:                                            # LDM/STM
        p, u, s, wb, l = [(w >> n) & 1 for n in (24, 23, 22, 21, 20)]
        rn = (w >> 16) & 15
        mode = ['DA', 'IA', 'DB', 'IB'][p * 2 + u]
        if rn == 13:
            mode = ({'IA': 'FD', 'IB': 'ED', 'DA': 'FA', 'DB': 'EA'} if l else
                    {'IA': 'EA', 'IB': 'FA', 'DA': 'ED', 'DB': 'FD'})[mode]
        i.text = '%s%s%s %s%s, %s%s' % ('LDM' if l else 'STM', c, mode, REG[rn],
                                        '!' if wb else '', reglist(w & 0xFFFF),
                                        '^' if s else '')
        if l and w & 0x8000:
            i.writes_pc = True
            i.returns = True
        return i

    if top == 5:                                            # B/BL
        off = w & 0xFFFFFF
        if off & 0x800000:
            off -= 1 << 24
        i.target = (pc + off * 4) & 0x3FFFFFC
        i.link = bool(w & (1 << 24))
        i.text = '%s%s %s' % ('BL' if i.link else 'B', c, h(i.target))
        return i

    if top == 6:                                            # LDC/STC
        p, u, n, wb, l = [(w >> k) & 1 for k in (24, 23, 22, 21, 20)]
        off = (w & 0xFF) * 4
        i.text = '%s%s%s p%d, c%d, [%s, #%s%s]%s' % (
            'LDC' if l else 'STC', c, 'L' if n else '', (w >> 8) & 15,
            (w >> 12) & 15, REG[(w >> 16) & 15], '' if u else '-', h(off),
            '!' if wb else '')
        return i

    if (w >> 24) & 15 == 15:                                # SWI
        i.swi = w & 0xFFFFFF
        i.text = 'SWI%s %s' % (c, h(i.swi))
        return i

    cp = (w >> 8) & 15                                      # CDP/MRC/MCR
    if w & 0x10:
        i.text = '%s%s p%d, %d, %s, c%d, c%d, %d' % (
            'MRC' if w & (1 << 20) else 'MCR', c, cp, (w >> 21) & 7,
            REG[(w >> 12) & 15], (w >> 16) & 15, w & 15, (w >> 5) & 7)
    else:
        i.text = 'CDP%s p%d, %d, c%d, c%d, c%d, %d' % (
            c, cp, (w >> 20) & 15, (w >> 12) & 15, (w >> 16) & 15, w & 15, (w >> 5) & 7)
    return i


def load_swis(path):
    names = {}
    if path:
        text = open(path).read()
        for num, name in re.findall(r'\{0x([0-9a-fA-F]+),\s*"([^"]+)"\}', text):
            names[int(num, 16)] = name
        names[2] = 'OS_Write0'                              # typo in Arculator's table
    return names


def swi_name(names, n):
    x = 'X' if n & 0x20000 else ''
    b = n & ~0x20000
    if 0x100 <= b < 0x200:
        ch = b - 0x100
        shown = ' "%s"' % chr(ch) if 32 <= ch < 127 else ''
        return 'OS_WriteI+%d%s' % (ch, shown)
    return x + names.get(b, 'SWI_%X' % b)


class Image:
    def __init__(self, data, base):
        self.data = data
        self.base = base
        self.end = base + len(data)
        self.kind = {}          # addr -> 'code' / 'lit' / 'jt' / 'ptr' / 'data'
        self.insn = {}
        self.labels = {}        # addr -> name
        self.xrefs = {}         # addr -> set of from-addresses
        self.notes = {}         # addr -> comment
        self.problems = []
        self.stops = set()
        self.selfmod = set()    # code words that are also loaded or stored as data
        self.made = {}          # address -> instructions that compute it in a register
        self.computed = {}      # instruction address -> (register, address it makes)
        self.patch_slots = {}   # address -> description of the code that fills it
        self.stores = {}        # address -> STR instructions whose address is known
        self.chain_mid = set()  # (value, instruction): first step of a two-step address
        self.callnames = {}     # routine -> (register, prefix, names) from the names file
        self.macros = []        # (name, example address, words, text) from the names file
        self.macro_at = {}      # address -> (name, words, text, kind) of a copy that starts there
        self.macro_counts = {}  # name -> number of copies
        self.comments = {}      # address -> end-of-line comment from the names file
        self.blocks = {}        # address -> comment lines printed above the address
        self.ws_names = {}      # workspace offset -> (name, size in bytes)
        self.ws_base = None     # workspace address held in r12 by the game code
        self.ws_code = (0, 0)   # code range in which r12 is the workspace pointer
        self.ws_entry = None    # where r12 is set up (it is not valid there yet)
        self.ws_good = set()    # addresses where r12 may be the workspace pointer
        self.ws_bad = set()     # addresses where r12 may not be the workspace pointer

    def word(self, a):
        return struct.unpack_from('<I', self.data, a - self.base)[0]

    def inside(self, a):
        return self.base <= a < self.end and a % 4 == 0

    def label(self, a, prefix):
        if a not in self.labels or (prefix == 'sub' and self.labels[a].startswith('L')):
            self.labels[a] = '%s_%X' % (prefix, a)

    def xref(self, a, frm):
        self.xrefs.setdefault(a, set()).add(frm)

    def track(self, ins, regs):
        """Follow addresses held in registers within one straight-line run.

        ADR (ADD/SUB rd, pc, #imm) sets a register. ADD/SUB rd, rn, #imm and
        MOV rd, rn carry it on. Any other write to rd forgets it. Each address
        that is made this way is recorded in self.made.
        """
        w = ins.word
        top = (w >> 25) & 7
        if ins.adr is not None:
            regs[ins.adr_reg] = ins.adr
            return
        if top in (0, 1) and not ins.undefined and not (8 <= (w >> 21) & 15 <= 11) \
           and (w & 0x0FC000F0) != 0x00000090:
            op = (w >> 21) & 15
            rn, rd = (w >> 16) & 15, (w >> 12) & 15
            val = None
            if ins.cond == AL:
                if top == 1 and op in (2, 4) and rn in regs:
                    imm = ror(w & 0xFF, ((w >> 8) & 15) * 2)
                    val = (regs[rn] + imm if op == 4 else regs[rn] - imm) & 0xFFFFFFFF
                    prev = self.insn.get(ins.addr - 4)
                    if rn == rd and prev is not None and \
                       (prev.adr_reg == rd if prev.adr is not None else
                        self.computed.get(ins.addr - 4, (None,))[0] == rd):
                        self.chain_mid.add((regs[rn], ins.addr - 4))   # only a step on the way
                elif top == 0 and op == 13 and (w & 0xFF0) == 0 and (w & 15) in regs:
                    val = regs[w & 15]
            if val is not None:
                regs[rd] = val
                self.computed[ins.addr] = (rd, val)
                self.made.setdefault(val, set()).add(ins.addr)
            elif ins.cond == AL or rd in regs:
                regs.pop(rd, None)
            return
        if (w & 0x0FC000F0) == 0x00000090:                  # MUL/MLA
            regs.pop((w >> 16) & 15, None)
        elif top in (2, 3) and (w >> 20) & 1:               # LDR
            regs.pop((w >> 12) & 15, None)
            if (w >> 21) & 1 or not (w >> 24) & 1:          # write-back
                regs.pop((w >> 16) & 15, None)
        elif top in (2, 3):                                 # STR
            rn = (w >> 16) & 15
            if rn in regs and top == 2:
                off = w & 0xFFF if (w >> 23) & 1 else -(w & 0xFFF)
                t = regs[rn] + (off if (w >> 24) & 1 else 0)
                self.stores.setdefault(t & ~3, set()).add(ins.addr)
            if (w >> 21) & 1 or not (w >> 24) & 1:
                regs.pop(rn, None)
        elif top == 4:                                      # LDM/STM
            if (w >> 20) & 1:
                for r in range(16):
                    if w & (1 << r):
                        regs.pop(r, None)
            if (w >> 21) & 1:
                regs.pop((w >> 16) & 15, None)
        elif ins.swi is not None or ins.link:
            regs.clear()                                    # calls may change any register

    def trace(self, roots):
        work = list(roots)
        while work:
            a = work.pop()
            start = a
            regs = {}
            while self.inside(a):
                k = self.kind.get(a)
                if k == 'code':
                    break
                if k == 'lit':
                    self.selfmod.add(a)                     # code also used as data
                elif k in ('jt', 'ptr', 'data'):
                    self.problems.append('%s: flow runs into %s' % (h(a), k))
                    break
                ins = decode(a, self.word(a))
                if ins.undefined:
                    self.problems.append('%s: undefined instruction %08X on a traced path' % (h(a), ins.word))
                    break
                self.kind[a] = 'code'
                self.insn[a] = ins
                if a in self.labels and a != start:
                    regs = {}                               # another path joins here
                self.track(ins, regs)
                if ins.literal is not None and self.inside(ins.literal):
                    if self.kind.get(ins.literal) is None:
                        self.kind[ins.literal] = 'lit'
                    elif self.kind.get(ins.literal) == 'code':
                        self.selfmod.add(ins.literal)
                    self.xref(ins.literal, a)
                    if ins.writes_pc:
                        t = self.word(ins.literal)
                        if self.inside(t):
                            self.label(t, 'L')
                            self.xref(t, a)
                            work.append(t)
                if ins.adr is not None and self.inside(ins.adr & ~3):
                    self.xref(ins.adr, a)
                    nxt = decode(a + 4, self.word(a + 4)) if self.inside(a + 4) else None
                    if ins.adr_reg == 14 and nxt and (nxt.writes_pc or (nxt.target is not None and not nxt.link)):
                        self.label(ins.adr, 'L')            # return address of a call
                        work.append(ins.adr)
                    elif ins.adr not in self.labels:
                        self.labels[ins.adr] = 'd_%X' % ins.adr
                if ins.target is not None:
                    if self.inside(ins.target):
                        self.label(ins.target, 'sub' if ins.link else 'L')
                        self.xref(ins.target, a)
                        work.append(ins.target)
                    else:
                        self.problems.append('%s: branch to %s outside the image' % (h(a), h(ins.target)))
                if ins.jumptable:
                    # Each entry is one instruction, usually a B. The bound
                    # comes from a CMP rX, #N just before, if there is one.
                    rm = ins.word & 15
                    n = None
                    prev = self.insn.get(a - 4)
                    if prev and (prev.word & 0x0FF00000) == 0x03500000 and \
                       ((prev.word >> 16) & 15) == rm:
                        n = ror(prev.word & 0xFF, ((prev.word >> 8) & 15) * 2)
                        if ins.cond == 9:                   # LS: 0..N inclusive
                            n += 1
                    t = a + 8
                    k = 0
                    while self.inside(t) and (k < n if n is not None else
                                              (self.word(t) >> 24) == 0xEA):
                        self.label(t, 'L')
                        self.xref(t, a)
                        work.append(t)
                        k += 1
                        t += 4
                    self.notes[a] = 'jump table: %d entries at %s%s' % (
                        k, h(a + 8), '' if n is not None else ' (bound guessed)')
                    if ins.cond != AL:
                        work.append(a + 4)                  # taken when out of range
                if ins.swi is not None and ins.cond == AL and (ins.swi & ~0x20000) in (0x11,):
                    break                                   # OS_Exit
                if a in self.stops:
                    break
                uncond = ins.cond == AL
                if ins.target is not None and not ins.link and uncond:
                    break
                if ins.writes_pc and uncond:
                    break
                if ins.jumptable:
                    break
                a += 4

    def mark_data(self, a, n, kind, roots):
        for k in range(n):
            t = a + 4 * k
            if not self.inside(t):
                break
            self.kind[t] = kind
            if kind == 'jt':
                e = decode(t, self.word(t))
                self.insn[t] = e
                if e.target is not None:
                    self.label(e.target, 'L')
                    self.xref(e.target, t)
                    roots.append(e.target)
            elif kind == 'ptr':
                v = self.word(t) & 0x3FFFFFC
                if self.inside(v):
                    self.label(v, 'sub')
                    self.xref(v, t)
                    roots.append(v)


def string_at(img, a, limit=200):
    """Return a printable run that starts at a and ends in 0, 10 or 13, or None."""
    s = []
    p = a
    while p < img.end and len(s) < limit:
        ch = img.data[p - img.base]
        if ch in (0, 10, 13):
            return ''.join(s) if len(s) >= 4 else None
        if ch < 32 or ch > 126:
            return None
        s.append(chr(ch))
        p += 1
    return None


def code_likeness(img, a, n):
    """Share of words in [a, a+4n) that decode to a defined AL instruction."""
    good = 0
    for k in range(n):
        w = img.word(a + 4 * k)
        if w >> 28 == AL and not decode(a, w).undefined:
            good += 1
    return good / n if n else 0


def ws_field(img, off):
    """Name a workspace offset: 'name', 'name+&n' (inside a known field) or '&n'."""
    best = None
    for o, (name, size) in img.ws_names.items():
        if o <= off < o + size and (best is None or o > best):
            best = o
    if best is None:
        return 'ws+%s' % h(off)
    name = img.ws_names[best][0]
    return 'ws.%s' % name if off == best else 'ws.%s+%s' % (name, h(off - best))


def ws_annotate(img, ins, wsregs):
    """Comment on a use of the workspace pointer and the registers derived from it.

    In the game code r12 always holds the workspace address. wsregs maps each
    register that holds workspace + offset to that offset. It is kept along a
    straight run and reset at each label.
    """
    w = ins.word
    top = (w >> 25) & 7
    com = None
    made = ins.adr if ins.adr is not None else img.computed.get(ins.addr, (None, None))[1]
    if made == img.ws_base:                                 # the pointer is set up again
        wsregs[ins.adr_reg if ins.adr is not None else img.computed[ins.addr][0]] = 0
        return '%s = workspace pointer' % REG[ins.adr_reg if ins.adr is not None else img.computed[ins.addr][0]]
    if top in (0, 1) and not ins.undefined and (w & 0x0FC000F0) != 0x00000090:
        op = (w >> 21) & 15
        rn, rd = (w >> 16) & 15, (w >> 12) & 15
        if 8 <= op <= 11:
            return None
        if top == 1 and op in (2, 4) and rn in wsregs:
            imm = ror(w & 0xFF, ((w >> 8) & 15) * 2)
            off = wsregs[rn] + (imm if op == 4 else -imm)
            com = '%s = &%s (%s)' % (REG[rd], ws_field(img, off), h(img.ws_base + off))
            st = string_at(img, img.ws_base + off) if img.base <= img.ws_base + off < img.end else None
            if st:
                com += ' "%s"' % st[:48]
            if ins.cond == AL:
                wsregs[rd] = off
            # A conditional write leaves the old value: that suits the usual
            # pair "ADDGT r0,r0,#a; ADDLE r0,r0,#b", where both act on it.
        elif rd != 12 or ins.cond == AL:
            wsregs.pop(rd, None)
        return com
    if top == 2 and (w >> 16) & 15 in wsregs:                # LDR/STR with immediate offset
        rn = (w >> 16) & 15
        off = w & 0xFFF if (w >> 23) & 1 else -(w & 0xFFF)
        pre = (w >> 24) & 1
        com = ws_field(img, wsregs[rn] + (off if pre else 0))
        if (w >> 21) & 1 or not pre:
            wsregs[rn] = wsregs[rn] + off
        if (w >> 20) & 1:
            wsregs.pop((w >> 12) & 15, None)
        return com
    if top == 4 and (w >> 16) & 15 in wsregs:                # LDM/STM
        rn = (w >> 16) & 15
        com = ws_field(img, wsregs[rn])
        if (w >> 21) & 1:
            wsregs.pop(rn, None)
        if (w >> 20) & 1:
            for r in range(16):
                if w & (1 << r):
                    wsregs.pop(r, None)
        return com
    if top in (2, 3) and (w >> 20) & 1:
        wsregs.pop((w >> 12) & 15, None)
    elif top == 4 and (w >> 20) & 1:
        for r in range(16):
            if w & (1 << r):
                wsregs.pop(r, None)
    elif ins.swi is not None or ins.link:
        for r in list(wsregs):
            if r != 12:
                del wsregs[r]
    return None


def write_listing(img, swis, out):
    p = out.write
    p('; Listing of %s, %d bytes, based at %s\n' % (img.name, len(img.data), h(img.base)))
    p('; Columns: address, word, instruction, comment. "&" marks hexadecimal.\n')
    p('; Code was found by tracing control flow. Untraced bytes are listed as data.\n')
    if img.ws_base is not None:
        p('; In the game code r12 holds the workspace address %s. "ws.name" is a field\n'
          ';   of the workspace; "&ws.name" is its address.\n' % h(img.ws_base))
    p('\n')
    wsregs = {}
    macro_end = macro_name = None
    a = img.base
    while a < img.end:
        if a % 4:
            a += 1
            continue
        k = img.kind.get(a)
        if a == macro_end:
            p(';   <<< end of %s\n' % macro_name)
            macro_end = None
        if a in img.blocks:
            p('\n')
            for t in img.blocks[a]:
                p(('; ' + t).rstrip() + '\n')
        in_game = img.ws_base is not None and img.ws_code[0] <= a < img.ws_code[1]
        if not in_game:
            wsregs = {}
        elif a in img.labels or a == img.ws_code[0]:
            wsregs = {12: 0} if a in img.ws_good else {}
        if a in img.labels:
            refs = sorted(img.xrefs.get(a, ()))
            r = ''
            if refs:
                r = '   ; from ' + ', '.join(h(x) for x in refs[:8]) + (' ...' if len(refs) > 8 else '')
            if img.labels[a].startswith('sub'):
                p('\n')
            p('%s:%s\n' % (img.labels[a], r))
        if a in img.macro_at:
            macro_name, n, mtext, mkind = img.macro_at[a]
            macro_end = a + 4 * n
            p(';   >>> %s%s, %d words%s\n' % (macro_name, mkind, n, (': ' + mtext) if mtext else ''))
        w = img.word(a)
        if k in ('code', 'jt'):
            ins = img.insn[a]
            text = ins.text
            com = []
            if ins.target is not None and ins.target in img.labels:
                text = text.replace(h(ins.target), img.labels[ins.target])
            if ins.swi is not None:
                text = '%s %s' % (text.split()[0], swi_name(swis, ins.swi))
                com.append('SWI %s' % h(ins.swi))
                k = inkey_at(img, a) if ins.swi & ~0x20000 == 6 else None
                if k is not None:
                    com.append('INKEY %d: %s' % (k, KEYS.get(-k - 1, '?')))
            if ins.literal is not None and img.inside(ins.literal):
                v = img.word(ins.literal)
                com.append('= %s' % h(v))
            if ins.adr is not None:
                com.append('%s = %s' % (REG[ins.adr_reg], img.labels.get(ins.adr, h(ins.adr))))
                st = string_at(img, ins.adr) if img.base <= ins.adr < img.end else None
                if st:
                    com.append('"%s"' % st[:48])
            if a in img.computed and ins.adr is None:
                rd, v = img.computed[a]
                com.append('%s = %s' % (REG[rd], img.labels.get(v, h(v))))
            if a in img.patch_slots:
                com.append('PATCH SLOT: written at run time by ' + img.patch_slots[a])
            elif a in img.stores:
                com.append('PATCHED at run time by ' + ', '.join(h(x) for x in sorted(img.stores[a])))
            elif w == 0:
                com.append('ZERO WORD in code: probably a patch slot')
            if in_game:
                c = ws_annotate(img, ins, wsregs)
                if c:
                    if a in img.computed and ins.adr is None:
                        com.pop()                           # the same address, less clearly
                    com.insert(0, c)
                if a in img.ws_good and a in img.ws_bad and (w >> 26) & 3 == 1 \
                   and (w >> 16) & 15 == 12 and (w >> 25) & 7 != 5:
                    com.append('WARNING: on some path r12 is not the workspace here')
            if ins.link and ins.target in img.callnames:
                reg, pre, names = img.callnames[ins.target]
                for b in range(a - 4, a - 40, -4):
                    pw = img.word(b)
                    if img.kind.get(b) != 'code' or b + 4 != a and b + 4 in img.labels:
                        break
                    if (pw & 0x0FFFF000) == 0x03A00000 | reg << 12 and (pw & 0xF00) == 0:
                        n = pw & 0xFF
                        com.append('%s_%s' % (pre, names[n] if n < len(names) else '#%d' % n))
                        break
                    if img.kind.get(b) == 'code' and writes_reg(img.insn[b], reg):
                        break
            if a in img.notes:
                com.append(img.notes[a])
            if a in img.comments:
                com.append(img.comments[a])
            if k == 'jt':
                com.append('jump table entry')
            if a in img.selfmod:
                com.append('SELF-MODIFIED: also accessed as data by ' +
                           ', '.join(h(x) for x in sorted(img.xrefs.get(a, ()))))
            p('%08X  %08X  %-36s%s\n' % (a, w, text, ('; ' + '; '.join(com)) if com else ''))
            a += 4
            continue
        if k in ('lit', 'ptr'):
            com = 'literal' if k == 'lit' else 'code pointer'
            if img.inside(w & 0x3FFFFFC) and (w & 0x3FFFFFC) in img.labels:
                com += ' -> ' + img.labels[w & 0x3FFFFFC]
            p('%08X  %08X  DCD     %-28s; %s\n' % (a, w, h(w), com))
            a += 4
            continue
        # A run of untraced data: stop at the next traced word or label.
        e = a + 4
        while e < img.end and img.kind.get(e) not in ('code', 'jt', 'lit', 'ptr') and e not in img.labels:
            e += 4
        e = min(e, img.end)
        st = string_at(img, a)
        if st and a + len(st) < e:
            n = len(st) + 1
            p('%08X            DCB     "%s", %d\n' % (a, st.replace('"', '""'), img.data[a - img.base + len(st)]))
            a = (a + n + 3) & ~3
            continue
        span = e - a
        like = code_likeness(img, a, span // 4) if span >= 16 else 0
        if span >= 64 and like >= 0.6:
            p('; ---- %s..%s untraced, %d%% looks like code ----\n' % (h(a), h(e), int(like * 100)))
        q = a
        while q < e:
            row = img.data[q - img.base:min(q + 16, e) - img.base]
            ws = ' '.join('%08X' % struct.unpack_from('<I', row.ljust(((len(row) + 3) // 4) * 4, b'\0'), j)[0]
                          for j in range(0, len(row), 4))
            asc = ''.join(chr(c) if 32 <= c < 127 else '.' for c in row)
            p('%08X            DCD     %-36s; %s\n' % (q, ws, asc))
            q += 16
        a = e


def load_names(img, path):
    """Read the names file. Each line is a keyword and its arguments:

        workspace BASE FROM TO   r12 holds BASE in the code FROM..TO
        ws OFFSET SIZE NAME      a workspace field of SIZE bytes
        label ADDR NAME          name an address
        note ADDR TEXT           end-of-line comment
        | ADDR TEXT              comment line above ADDR (repeat for more lines)
        callnames ADDR rN PREFIX A,B,...
                                 a BL to ADDR picks an operation by the value
                                 in rN (MOV rN,#n before it): name it PREFIX_B
        macro NAME ADDR N TEXT   the N words at ADDR are an inlined sequence;
                                 mark every copy of it (see find_macros)

    '#' at the start of a line makes it a comment of the file itself; after
    a ws line's NAME, the rest is ignored.
    """
    for raw in open(path):
        if raw.lstrip().startswith('#') or not raw.strip():
            continue
        kw, rest = (raw.rstrip('\n').split(None, 1) + [''])[:2]
        if kw == '|':
            parts = rest.split(' ', 1)
            img.blocks.setdefault(int(parts[0], 0), []).append(parts[1] if len(parts) > 1 else '')
            continue
        f = rest.split(None, 2)
        if kw == 'workspace':
            img.ws_base, lo, hi = (int(x, 0) for x in rest.split())
            img.ws_code = (lo, hi)
            img.ws_entry = lo
        elif kw == 'ws':
            img.ws_names[int(f[0], 0)] = (f[2].split()[0], int(f[1], 0))
        elif kw == 'label':
            img.labels[int(f[0], 0)] = f[1]
        elif kw == 'note':
            a = int(f[0], 0)
            text = rest.split(None, 1)[1]
            img.comments[a] = img.comments[a] + '; ' + text if a in img.comments else text
        elif kw == 'callnames':
            g = rest.split(None, 3)
            img.callnames[int(g[0], 0)] = (int(g[1].lstrip('r')), g[2], g[3].split(','))
        elif kw == 'macro':
            g = rest.split(None, 3)
            img.macros.append((g[0], int(g[1], 0), int(g[2], 0), g[3] if len(g) > 3 else ''))
        else:
            raise SystemExit('%s: unknown keyword %r' % (path, kw))


# RISC OS internal key numbers (OS_Byte &79). INKEY -(n+1) tests key n.
# Only the keys that this program uses, and their neighbours, are listed.
KEYS = {
    0x00: 'Shift', 0x01: 'Ctrl', 0x02: 'Alt', 0x09: 'Select (mouse)',
    0x0A: 'Menu (mouse)', 0x0B: 'Adjust (mouse)', 0x19: 'Cursor Left',
    0x29: 'Cursor Down', 0x39: 'Cursor Up', 0x41: 'A', 0x42: 'X',
    0x49: 'Return', 0x4F: "'", 0x51: 'S', 0x61: 'Z', 0x62: 'Space',
    0x66: ',', 0x67: '.', 0x68: '/', 0x70: 'Escape', 0x71: 'F1',
    0x79: 'Cursor Right',
}


def inkey_at(img, a):
    """The INKEY number of an OS_Byte &81 at a with constant r1 < 0, or None."""
    r0 = r1 = None
    for b in range(a - 4, a - 28, -4):
        if img.kind.get(b) != 'code':
            break
        w = img.word(b)
        if w >> 28 != 0xE:
            continue
        if (w & 0x0FFFF000) == 0x03A00000 and r0 is None:          # MOV r0,#imm
            r0 = (w & 0xFF) >> ((w >> 8 & 15) * 2) | (w & 0xFF) << (32 - (w >> 8 & 15) * 2) & 0xFFFFFFFF
        elif (w & 0x0FFFF000) == 0x03E01000 and r1 is None:        # MVN r1,#imm
            v = (w & 0xFF) >> ((w >> 8 & 15) * 2) | (w & 0xFF) << (32 - (w >> 8 & 15) * 2) & 0xFFFFFFFF
            r1 = -(v & 0xFFFFFFFF) - 1
        elif b in img.insn and writes_reg(img.insn[b], 0) and r0 is None:
            r0 = -1
        elif b in img.insn and writes_reg(img.insn[b], 1) and r1 is None:
            r1 = 0
    if r0 == 0x81 and r1 is not None and r1 < 0:
        return r1
    return None


def writes_reg(ins, r):
    """True if ins can change register r (ignoring calls)."""
    w = ins.word
    top = (w >> 25) & 7
    if ins.undefined or ins.swi is not None:
        return False
    if (w & 0x0FC000F0) == 0x00000090:                      # MUL/MLA
        return (w >> 16) & 15 == r
    if top in (0, 1):
        return not (8 <= (w >> 21) & 15 <= 11) and (w >> 12) & 15 == r
    if top in (2, 3):
        return ((w >> 20) & 1 and (w >> 12) & 15 == r) or \
               (((w >> 21) & 1 or not (w >> 24) & 1) and (w >> 16) & 15 == r)
    if top == 4:
        return ((w >> 20) & 1 and w & (1 << r)) or ((w >> 21) & 1 and (w >> 16) & 15 == r)
    return False


def successors(img, a, ins):
    s = []
    if ins.target is not None and not ins.link and img.inside(ins.target):
        s.append(ins.target)
    if ins.jumptable:
        t = a + 8
        while img.kind.get(t) == 'code' and img.xrefs.get(t) and a in img.xrefs[t]:
            s.append(t)
            t += 4
    stop = ins.cond == AL and ((ins.target is not None and not ins.link) or ins.writes_pc
                               or ins.jumptable or a in img.stops)
    if not stop:
        s.append(a + 4)
    return s


def ws_flow(img):
    """Where r12 may hold the workspace address, and where it may not.

    Two forward flow analyses over the game code. r12 "may be good" after an
    instruction that sets it to the workspace address, until an instruction
    writes it with anything else. r12 "may be bad" at the entry point and
    after any such write, until it is set up again. A call (BL) is taken to
    keep r12, which is true of the game's routines. Returns (good, bad).
    """
    lo, hi = img.ws_code

    def sets_ws(a, ins):
        made = ins.adr if ins.adr is not None else img.computed.get(a, (None, None))[1]
        return made == img.ws_base and writes_reg(ins, 12)

    def reach(starts, stop):
        seen = set()
        work = list(starts)
        while work:
            a = work.pop()
            while lo <= a < hi and img.kind.get(a) == 'code' and a not in seen:
                ins = img.insn[a]
                seen.add(a)
                if stop(a, ins):
                    break
                ss = successors(img, a, ins)
                if not ss:
                    break
                work.extend(ss[:-1])
                a = ss[-1]
        return seen

    sets, clobbers = [], [img.ws_entry]
    for a, ins in img.insn.items():
        if lo <= a < hi and img.kind.get(a) == 'code' and writes_reg(ins, 12):
            (sets if sets_ws(a, ins) else clobbers).extend(successors(img, a, ins))
    good = reach(sets, lambda a, ins: writes_reg(ins, 12) and not sets_ws(a, ins))
    bad = reach(clobbers, sets_ws)
    return good, bad


FUZZY = 0xFFF000F0      # keep condition, class, opcode, S bit and shift type; drop registers


def macro_regmap(pat, ws):
    """The register renaming that turns the words pat into ws, or None."""
    m = {}
    for p, w in zip(pat, ws):
        if (p >> 25) & 7 == 5:
            continue
        for sh in (16, 12, 8, 0):
            a, b = (p >> sh) & 15, (w >> sh) & 15
            if a != b and m.setdefault(a, b) != b:
                return None
    return m


def macro_retext(text, m):
    """Rename the registers in a macro's description by the map m."""
    names = {'sp': 13, 'lr': 14, 'pc': 15}
    def sub(mo):
        r = names.get(mo.group(0))
        r = int(mo.group(0)[1:]) if r is None else r
        return REG[m.get(r, r)]
    return re.sub(r'\b(r1[0-5]|r[0-9]|sp|lr|pc)\b', sub, text)


def find_macros(img):
    """Mark every copy of each macro pattern in the traced code.

    A copy is the same sequence of words as the example. A copy that differs
    only in its register fields (FUZZY) is marked as a variant. Branch
    offsets are relative, so a copy of a branch inside the pattern is the
    same word. Patterns are tried in file order; a copy does not overlap one
    that is already marked.
    """
    taken = set()
    for name, ex, n, text in img.macros:
        pat = [img.word(ex + 4 * k) for k in range(n)]
        fz = [w & FUZZY if (w >> 25) & 7 != 5 else w for w in pat]
        count = 0
        a = img.base
        while a + 4 * n <= img.end:
            if img.kind.get(a) != 'code' or a in taken:
                a += 4
                continue
            ws = [img.word(a + 4 * k) for k in range(n)]
            if any(img.kind.get(a + 4 * k) != 'code' or a + 4 * k in taken for k in range(n)):
                a += 4
                continue
            if ws == pat:
                kind = ''
            elif [w & FUZZY if (w >> 25) & 7 != 5 else w for w in ws] == fz:
                kind = ' (variant: other registers)'
                m = macro_regmap(pat, ws)
                if m is not None:
                    kind = ' (variant)'
                    text = macro_retext(text, m)
            else:
                a += 4
                continue
            img.macro_at[a] = (name, n, text, kind)
            text = img.macros[[x[0] for x in img.macros].index(name)][3]
            taken.update(a + 4 * k for k in range(n))
            count += 1
            a += 4 * n
        img.macro_counts[name] = count


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('binary')
    ap.add_argument('base', type=lambda s: int(s, 0))
    ap.add_argument('entry', type=lambda s: int(s, 0))
    ap.add_argument('--seeds')
    ap.add_argument('--swis')
    ap.add_argument('--names', help='names and comments file (see load_names)')
    ap.add_argument('-o', '--output')
    ap.add_argument('--report', help='write the untraced regions that look like code here')
    args = ap.parse_args()

    img = Image(open(args.binary, 'rb').read(), args.base)
    img.name = args.binary
    swis = load_swis(args.swis)
    roots = [args.entry]
    img.labels[args.entry] = 'entry'
    if args.seeds:
        for line in open(args.seeds):
            line = line.split('#')[0].split()
            if not line:
                continue
            a = int(line[0], 0)
            kind = line[1] if len(line) > 1 else 'code'
            n = int(line[2], 0) if len(line) > 2 else 1
            name = line[3] if len(line) > 3 else None
            if kind == 'code':
                img.label(a, 'L')
                roots.append(a)
            elif kind == 'func':
                img.label(a, 'sub')
                roots.append(a)
            elif kind == 'stop':
                img.stops.add(a)
            elif kind == 'patch':                           # address patch COUNT STRIDE BY
                stride = int(line[3], 0)
                for j in range(n):
                    img.patch_slots[a + j * stride] = line[4] if len(line) > 4 else '?'
                continue
            elif kind in ('data', 'jt', 'jumptable', 'ptr', 'ptrtable'):
                k = {'jumptable': 'jt', 'ptrtable': 'ptr'}.get(kind, kind)
                img.mark_data(a, n, k, roots)
                if k == 'data':
                    img.labels.setdefault(a, 'd_%X' % a)
            if name:
                img.labels[a] = name
    img.trace(roots)

    if args.names:
        load_names(img, args.names)

    # An address made in a register that lands on an untraced word which
    # begins a run of code-like words is taken to be code (a handler or
    # routine passed by address). Repeat until nothing new is found.
    def drop_chain_mids():
        # The first step of "ADR rX; ADD rX, rX, #n" is not an address that
        # the program uses. Forget it, unless something else refers to it.
        for v, frm in img.chain_mid:
            if v in img.made:
                img.made[v].discard(frm)
                if not img.made[v]:
                    del img.made[v]
            if v in img.xrefs:
                img.xrefs[v].discard(frm)
                if not img.xrefs[v]:
                    del img.xrefs[v]
                    if img.labels.get(v, '').startswith('d_'):
                        del img.labels[v]

    while True:
        drop_chain_mids()
        new = []
        for v in sorted(img.made):
            if not img.inside(v) or img.kind.get(v) is not None:
                continue
            if code_likeness(img, v, 8) < 0.75 or decode(v, img.word(v)).undefined \
               or img.word(v) == 0:
                continue
            img.label(v, 'sub')
            img.notes.setdefault(v, 'address taken by ' + ', '.join(h(x) for x in sorted(img.made[v])))
            new.append(v)
        if not new:
            break
        img.trace(new)
    for v, frm in img.made.items():
        if img.inside(v & ~3):
            for f in frm:
                img.xref(v, f)
            if v not in img.labels:
                img.labels[v] = 'd_%X' % v

    find_macros(img)
    if img.ws_base is not None:
        img.ws_good, img.ws_bad = ws_flow(img)
    out = open(args.output, 'w') if args.output else sys.stdout
    write_listing(img, swis, out)
    for name, _, n, _ in img.macros:
        print('macro %-12s %3d words x %3d copies' % (name, n, img.macro_counts[name]), file=sys.stderr)

    code = sum(1 for v in img.kind.values() if v in ('code', 'jt')) * 4
    lit = sum(1 for v in img.kind.values() if v in ('lit', 'ptr')) * 4
    print('code %d bytes, literals %d bytes, untraced %d bytes, labels %d' %
          (code, lit, len(img.data) - code - lit, len(img.labels)), file=sys.stderr)
    for pr in img.problems:
        print('problem: ' + pr, file=sys.stderr)

    if args.report:
        with open(args.report, 'w') as r:
            a = img.base
            while a < img.end:
                if img.kind.get(a) is None:
                    e = a
                    while e < img.end and img.kind.get(e) is None:
                        e += 4
                    n = (e - a) // 4
                    like = code_likeness(img, a, n)
                    if n >= 4 and like >= 0.6:
                        r.write('%s %s %d words %d%%\n' % (h(a), h(e), n, int(like * 100)))
                    a = e
                else:
                    a += 4


if __name__ == '__main__':
    main()
