#!/usr/bin/env python3
"""port_names.py -- carry the demo's names and seeds over to the full game.

Usage: port_names.py DEMO DEMO_BASE FULL FULL_BASE NAMES SEEDS OUTDIR

It aligns the two binaries word by word (branch offsets ignored), so that each
demo address in a run of matching words has a full-game address. Then it
writes OUTDIR/names.txt and OUTDIR/seeds.txt with every address moved. Lines
whose address does not map are written commented out with "#?" so that they
can be placed by hand. Workspace offsets ("ws" lines) are moved the same way:
offset + demo r12 is mapped and the full r12 is subtracted.

The alignment takes some minutes; it is cached in OUTDIR/align.txt.
"""

import difflib
import os
import re
import struct
import sys


def words(path):
    b = open(path, 'rb').read()
    b += b'\0' * (-len(b) % 4)
    return list(struct.unpack('<%dI' % (len(b) // 4), b))


def norm(w):
    return w & 0xFF000000 if (w >> 25) & 7 == 5 else w     # B/BL: drop offset


def align(demo, full, cache):
    """Runs of (demo index, full index, length) whose words correspond."""
    if os.path.exists(cache):
        return [tuple(int(x) for x in l.split()) for l in open(cache)]
    sm = difflib.SequenceMatcher(None, [norm(w) for w in demo],
                                 [norm(w) for w in full], autojunk=False)
    runs = []
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        # A replace of equal length is taken as the same words with changed
        # operands (offsets, constants).
        if tag == 'equal' or (tag == 'replace' and i2 - i1 == j2 - j1):
            runs.append((i1, j1, i2 - i1))
    with open(cache, 'w') as f:
        for r in runs:
            f.write('%d %d %d\n' % r)
    return runs


def main():
    demo_path, dbase, full_path, fbase, names, seeds, out = sys.argv[1:8]
    dbase, fbase = int(dbase, 0), int(fbase, 0)
    os.makedirs(out, exist_ok=True)
    runs = align(words(demo_path), words(full_path), os.path.join(out, 'align.txt'))
    starts = [dbase + 4 * i for i, _, _ in runs]

    import bisect

    def move(a):
        # A routine that starts with the r12 set-up (ADD r12,pc,#..; ADD
        # r12,r12,#..) starts with two changed words: map the word after.
        if a == dbase:
            return fbase
        b = move1(a)
        if b is None and move1(a + 8) is not None:
            b = move1(a + 8) - 8
        return b

    def move1(a):
        k = bisect.bisect_right(starts, a) - 1
        if k < 0:
            return None
        i, j, n = runs[k]
        off = a - (dbase + 4 * i)
        if off >= 4 * n:
            return None
        return fbase + 4 * j + off

    ws_demo = ws_full = None
    for raw in open(names):
        f = raw.split()
        if f and f[0] == 'workspace':
            ws_demo = int(f[1], 0)
            # The full game's r12: the same two ADDs at its entry.
            ws_full = move(ws_demo)

    # A workspace field moves with its bytes. A field whose bytes differ (a
    # list of stale pointers, say) moves as the nearest mapped field below it.
    ws_move, delta = {}, 0
    offs = sorted(int(l.split()[1], 0) for l in open(names) if l.startswith('ws '))
    for o_ in offs:
        b = move(ws_demo + o_)
        if b is not None:
            delta = b - ws_full - o_
        ws_move[o_] = o_ + delta

    def sub(line, field):
        """Move the address in whitespace field FIELD of line."""
        f = re.split(r'(\s+)', line)
        a = int(f[2 * field], 0)
        b = move(a)
        if b is None:
            return '#? ' + line
        f[2 * field] = '0x%X' % b
        return ''.join(f)

    lost = 0
    with open(os.path.join(out, 'names.txt'), 'w') as o:
        for raw in open(names):
            line = raw.rstrip('\n')
            kw = line.split(None, 1)[0] if line.strip() else ''
            if kw in ('label', 'note', '|', 'callnames'):
                line = sub(line, 1)
            elif kw == 'macro':
                line = sub(line, 2)
            elif kw == 'workspace':
                f = line.split()
                # The game code ends the same distance before r12.
                end = ws_full - (ws_demo - int(f[3], 0))
                line = 'workspace 0x%X 0x%X 0x%X' % (ws_full, fbase, end)   # FROM is the entry
            elif kw == 'ws':
                f = re.split(r'(\s+)', line)
                f[2] = '0x%X' % ws_move[int(f[2], 0)]
                line = ''.join(f)
            if line.startswith('#?'):
                lost += 1
            o.write(line + '\n')
    with open(os.path.join(out, 'seeds.txt'), 'w') as o:
        for raw in open(seeds):
            line = raw.rstrip('\n')
            if line.strip() and not line.lstrip().startswith('#'):
                line = sub(line, 0)
                f = line.split()
                # patch lines name the writer's address as &XXXX
                if len(f) > 4 and f[1] == 'patch' and f[4].startswith('&'):
                    b = move(int(f[4][1:], 16))
                    line = line.replace(f[4], '&%X' % b if b else f[4])
                if line.startswith('#?'):
                    lost += 1
            o.write(line + '\n')
    print('workspace &%X -> &%X; %d lines not mapped' % (ws_demo, ws_full, lost))


if __name__ == '__main__':
    main()
