#!/usr/bin/env python3
"""Measure how much of the listing is documented.

Usage: python3 tools/coverage.py proggy.s [--gap N] [--list]

Two figures:

  fields    The workspace offsets that the code uses, and how many of them
            have a name (the listing shows unnamed ones as ws+&n).
  code      The instructions that have a comment line (a block comment from
            names.txt, or a macro marker) within the previous N instructions
            (default 32). A long run of code with no explanation is not
            covered. Unrolled code counts once: an instruction that repeats
            the one 1 to 8 places before it, as the one before it also did
            at that distance, does not count towards the gap.

--list prints the unnamed fields and the uncovered runs.
"""

import re
import sys


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    gap = 32
    if '--gap' in sys.argv:
        gap = int(sys.argv[sys.argv.index('--gap') + 1])
        args.remove(str(gap))
    listing = args[0]
    show = '--list' in sys.argv

    named, unnamed = set(), set()
    total = covered = 0
    since = gap + 1
    runs = []
    start = None
    pending = None
    insn = re.compile(r'^([0-9A-F]{8})  [0-9A-F]{8}  ')
    in_macro = False
    hist = []
    streak = [0] * 9
    for line in open(listing):
        if line.startswith(';   <<<'):
            in_macro = False
            since = 0
            continue
        if line.startswith(';'):
            in_macro = in_macro or line.startswith(';   >>>')
            since = 0
            continue
        m = insn.match(line)
        if not m:
            continue
        if in_macro:                                        # a marked macro body is explained
            since = 0
        # The first ADD of "ADD rX,r12,#a; ADD rX,rX,#b" is a step, not a field.
        if pending:
            for f in re.findall(r'ws\+&([0-9A-F]+)', pending[1]):
                if not re.match(r'ADD %s, %s, #' % (pending[0], pending[0]), line[20:]):
                    unnamed.add(int(f, 16))
        pending = None
        for f in re.findall(r'ws\.(\w+)', line):
            named.add(f)
        step = re.match(r'ADD (\w+), r12, #', line[20:])
        if step:
            pending = (step.group(1), line)
        else:
            for f in re.findall(r'ws\+&([0-9A-F]+)', line):
                unnamed.add(int(f, 16))
        total += 1
        # Unrolled code (a block of 1 to 8 instructions repeated) counts once.
        text = line[20:].split(';')[0]
        repeat = False
        for p in range(1, 9):
            if len(hist) >= p and hist[-p] == text:
                streak[p] += 1
                repeat = repeat or streak[p] >= 2 or p == 1
            else:
                streak[p] = 0
        if not repeat:
            since += 1
        hist = (hist + [text])[-8:]
        if since <= gap:
            covered += 1
            if start is not None:
                runs.append((start, prev))
                start = None
        elif start is None:
            start = int(m.group(1), 16)
        prev = int(m.group(1), 16)
    if start is not None:
        runs.append((start, prev))

    print('fields  %d named, %d unnamed: %.1f%%'
          % (len(named), len(unnamed), 100.0 * len(named) / max(1, len(named) + len(unnamed))))
    print('code    %d of %d instructions covered: %.1f%%'
          % (covered, total, 100.0 * covered / max(1, total)))
    if show:
        print('unnamed fields:', ' '.join('&%X' % o for o in sorted(unnamed)))
        for a, b in runs:
            print('uncovered &%X-&%X (%d)' % (a, b, (b - a) // 4 + 1))


if __name__ == '__main__':
    main()
