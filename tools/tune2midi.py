#!/usr/bin/env python3
"""tune2midi.py -- write the Magnetoids tune from Proggy as a MIDI file.

The tune follows the DSymphonyPlayer module in Proggy (see names.txt,
"The tune and the 3D objects"). This tool reads it from an unchanged copy
of Proggy and plays the sequencer's row logic without sound:

- 8 tracks, a sequence table of 33 positions, 71 patterns of 64 rows;
- note word: bits 0-5 note (1..36), 6-12 instrument, 14-19 effect,
  20-31 parameter;
- a tick lasts 20 / tempo seconds (tempo 1000 = 50 Hz), speed is ticks a
  row (6 at the start);
- flow effects: B position jump, D pattern break, &2B line jump,
  &16 pattern loop, &1E pattern delay; F speed, &2F tempo;
- note effects: C volume, &1C note cut, &1D note delay; 3 and 5 (tone
  portamento) slide to the note rather than start it.

The title screen calls DSym_PlaySingle with positions 0 to &30. The B 0
at the end of position 22 loops back, so the title tune is positions 0
to 22; the tool stops at the first backward jump. --first and --last
choose another range: a level starts with &1A to &40 (positions 26 to
32), and positions 24 and 25 are the arrival phrases.

Each instrument gets its own MIDI track, so that it can be given a sound.
Pitch slides, vibrato, arpeggio and volume slides are not converted.
Note 1 (period 856) becomes MIDI note 48 plus --transpose.

--full reads the full game's Maincode instead (load address &A000; the
player and song sit &35A4 bytes further on than in Proggy; 65 positions
and 142 patterns).

Usage: tune2midi.py proggy.bin out.mid [--first N] [--last N] [--transpose N]
       tune2midi.py --full maincode.bin out.mid [...]
"""

import argparse
import struct

BASE = 0x825C
TRACKS = 0x4E5D0
POSITIONS = 0x4FD08
PATTERNS = 0x4FD0C
INSTRUMENTS = 0x4FE60
SEQUENCE = 0x5353C
PERIODS = 0x4EFEC
PPQ = 24                      # MIDI ticks a quarter note = tracker ticks
PAL_CLOCK = 3546894.6         # Amiga period to Hz, for one-shot lengths


def word(d, a):
  return struct.unpack_from('<I', d, a - BASE)[0]


def vlq(n):
  out = [n & 0x7F]
  n >>= 7
  while n:
    out.append(0x80 | (n & 0x7F))
    n >>= 7
  return bytes(reversed(out))


def mtrk(events):
  """events: (tick, order, bytes); returns an MTrk chunk."""
  body = b''
  last = 0
  for t, _, e in sorted(events, key=lambda x: (x[0], x[1])):
    body += vlq(t - last) + e
    last = t
  body += b'\x00\xFF\x2F\x00'
  return b'MTrk' + struct.pack('>I', len(body)) + body


def convert(d, first, last, transpose):
  tracks = word(d, TRACKS)
  npos = word(d, POSITIONS)
  npat = word(d, PATTERNS)
  seqlen = (tracks * npos * 2 + 3) & ~3
  pat_base = SEQUENCE + seqlen

  def ins(i, table):
    return word(d, INSTRUMENTS + table + 4 * i)

  def cell(pos, row, trk):
    if pos >= npos:
      return 0
    h = struct.unpack_from('<H', d, SEQUENCE - BASE +
                           2 * (pos * tracks + trk))[0]
    if h & 0x1000 or (h & 0xFFF) >= npat:
      return 0
    return word(d, pat_base + 256 * (h & 0xFFF) + 4 * row)

  notes = {}                  # instrument -> list of (start, end, key, vel)
  tempo = [(0, 1000)]
  playing = [None] * tracks   # (instrument, start, key, vel, end limit)
  cur_ins = [0] * tracks
  loop_row = [0] * tracks
  loop_count = [0] * tracks
  speed = 6
  t = 0

  def stop(trk, when):
    p = playing[trk]
    if p:
      i, s, k, v, lim = p
      notes.setdefault(i, []).append((s, min(when, lim), k, v))
      playing[trk] = None

  def start(trk, i, key, vol, when):
    stop(trk, when)
    if vol <= 0:
      return
    lim = 1 << 62
    if ins(i, 0x400) <= 2:    # one-shot sample: ends with its data
      period = word(d, PERIODS + 4 * key)
      secs = ins(i, 0x100) / (PAL_CLOCK / period)
      lim = when + max(1, round(secs * tempo[-1][1] / 20))
    playing[trk] = (i, when, 47 + key + transpose,
                    max(1, vol * 127 // 64), lim)

  pos, row = first, 0
  while first <= pos <= last and pos < npos:
    jump = None               # (position, row) after this row
    delay = 0
    cut = {}
    for trk in range(tracks):
      w = cell(pos, row, trk)
      if not w:
        continue
      key = w & 0x3F
      i = (w >> 6) & 0x7F
      fx = (w >> 14) & 0x3F
      prm = w >> 20
      if i:
        cur_ins[trk] = i
      i = cur_ins[trk]
      vol = ins(i, 0x200) if i else 0
      if fx == 0x0C:
        vol = min(prm & 0xFF, 64)
      if fx == 0x0F and prm:
        speed = prm
      elif fx == 0x2F and prm:
        tempo.append((t, prm))
      elif fx == 0x0B:
        jump = (prm, 0)
      elif fx == 0x0D:
        jump = ((jump or (pos + 1,))[0], prm & 0xFF if prm & 0xFF < 64 else 0)
      elif fx == 0x2B:
        jump = ((jump or (pos,))[0], prm & 0xFF if prm & 0xFF < 64 else 0)
      elif fx == 0x16:
        if prm == 0:
          loop_row[trk] = row
        elif loop_count[trk] == 0:
          loop_count[trk] = prm
          jump = ((jump or (pos,))[0], loop_row[trk])
        else:
          loop_count[trk] -= 1
          if loop_count[trk]:
            jump = ((jump or (pos,))[0], loop_row[trk])
      elif fx == 0x1E:
        delay = prm
      elif fx == 0x1C:
        cut[trk] = prm
      if key and i and fx not in (3, 5):
        at = t + (prm if fx == 0x1D else 0)
        if fx != 0x1D or prm < speed:
          start(trk, i, min(key, 36), vol, at)
    rowlen = speed * (1 + delay)
    for trk, x in cut.items():
      if x < speed:
        stop(trk, t + x)
    t += rowlen
    if jump:
      np, row = jump
      np = np if np < npos else 0
      if np < pos:
        break                 # a backward jump: the song loops
      pos = np
    else:
      row += 1
      if row == 64:
        row = 0
        pos += 1
  for trk in range(tracks):
    stop(trk, t)

  out = [mtrk([(at, 0, b'\xFF\x51\x03' +
                (PPQ * 20000000 // tp).to_bytes(3, 'big'))
               for at, tp in tempo] +
              [(0, 0, b'\xFF\x03' + vlq(9) + b'Magnetoid')])]
  chans = [c for c in range(16) if c != 9]
  for n, i in enumerate(sorted(notes)):
    ch = chans[n % len(chans)]
    name = ('Instrument %d' % i).encode()
    ev = [(0, 0, b'\xFF\x03' + vlq(len(name)) + name)]
    for s, e, k, v in notes[i]:
      k = max(0, min(127, k))
      ev.append((s, 2, bytes([0x90 | ch, k, v])))
      ev.append((max(e, s + 1), 1, bytes([0x80 | ch, k, 0])))
    out.append(mtrk(ev))
  head = b'MThd' + struct.pack('>IHHH', 6, 1, len(out), PPQ)
  return head + b''.join(out), t, len(notes)


def main():
  ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
  ap.add_argument('proggy')
  ap.add_argument('out')
  ap.add_argument('--first', type=lambda x: int(x, 0), default=0)
  ap.add_argument('--last', type=lambda x: int(x, 0), default=0x30)
  ap.add_argument('--transpose', type=int, default=0)
  ap.add_argument('--full', action='store_true')
  a = ap.parse_args()
  if a.full:
    global BASE
    BASE = 0xA000 - 0x35A4      # demo address + &35A4 = full game address
  d = open(a.proggy, 'rb').read()
  midi, ticks, n = convert(d, a.first, a.last, a.transpose)
  open(a.out, 'wb').write(midi)
  print('%s: %d instruments, %d ticks (%.1f s at 50 Hz)' %
        (a.out, n, ticks, ticks / 50))


if __name__ == '__main__':
  main()
