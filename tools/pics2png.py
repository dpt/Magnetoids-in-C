#!/usr/bin/env python3
"""pics2png.py -- write the Magnetoids pictures from Proggy as PNG files.

It checks the picture formats against the data: each picture's header
must account for exactly the bytes of its workspace field. The output
holds the original art, so git ignores *.png.

Formats (mode 13: 320 x 256, one byte a pixel, a row is &140 bytes):

- rect (rect_copy): two words {width in bytes, height}, then the rows,
  top first.
- masked (rect_copy_masked): {width, height}, then for each word of a
  row a data word and a mask word. screen := (screen BIC mask) OR data.
- sprite12: 12 x 12 masked sprite, each row (data, mask) x 3 words.
- font: 45 characters from '0', each 7 rows of (data0, mask0, data1,
  mask1): 8 x 7 pixels.

The colours are the default 256-colour palette of VIDC1: a pixel byte
has bits B3 G3 G2 R3 B2 R2 T1 T0, and each 4-bit gun is its two high
bits and the two tint bits.

With --full it reads the full game's Maincode instead, taking each
field's offset from full/names.txt, and adds its high-score picture.

Usage: pics2png.py proggy.bin OUTDIR
       pics2png.py --full maincode.bin OUTDIR
"""

import os
import struct
import sys
import zlib

BASE = 0x825C
WS = 0x17704

# (name, workspace offset, size, format)
PICTURES = [
  ('hud_top', 0xE4F4, 4416, 'rect'),
  ('hud_top_left', 0xF634, 1268, 'rect'),
  ('hud_left', 0xFB28, 236, 'rect'),
  ('hud_top_right', 0xFC14, 548, 'rect'),
  ('hud_bottom', 0xFE38, 264, 'rect'),
  ('hud_gauge_l', 0xFF40, 1736, 'masked'),
  ('hud_gauge_r', 0x10608, 1520, 'masked'),
  ('game_over_picture', 0x10BF8, 2600, 'masked'),
  ('level_picture', 0x11620, 1448, 'masked'),
  ('acorn_picture', 0x11BC8, 520, 'masked'),
  ('rtfm_picture', 0x11DD0, 520, 'masked'),
  ('keys_picture', 0x11FD8, 1032, 'masked'),
  ('mouse_picture', 0x123E0, 520, 'masked'),
  ('title_logo', 0x9FDC, 8104, 'masked'),
  ('title_band', 0xBF84, 3688, 'rect'),
  ('title_ship', 0xCDEC, 5896, 'masked'),
]
SPRITES = [
  ('digit_sprites', 0x799C, 10),
  ('icon_sprites', 0x8B9C, 16),
  ('life_sprite_a', 0x89EC, 1),
]


def palette(b):
  t = b & 3
  r = ((b >> 4 & 1) << 3 | (b >> 2 & 1) << 2 | t) * 17
  g = ((b >> 6 & 1) << 3 | (b >> 5 & 1) << 2 | t) * 17
  bl = ((b >> 7 & 1) << 3 | (b >> 3 & 1) << 2 | t) * 17
  return r, g, bl


def png(path, w, h, pixels):
  """pixels: list of rows of (byte, opaque)."""
  raw = b''
  for row in pixels:
    raw += b'\0' + b''.join(bytes(palette(c) + (255 if o else 0,))
                            for c, o in row)

  def chunk(t, data):
    return (struct.pack('>I', len(data)) + t + data +
            struct.pack('>I', zlib.crc32(t + data)))
  with open(path, 'wb') as f:
    f.write(b'\x89PNG\r\n\x1a\n' +
            chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def masked_rows(d, a, wbytes, h):
  rows = []
  for _ in range(h):
    row = []
    for _ in range(wbytes // 4):
      data = d[a:a + 4]
      mask = d[a + 4:a + 8]
      row += [(data[i], mask[i] != 0) for i in range(4)]
      a += 8
    rows.append(row)
  return rows, a


def full_layout():
  """Switch to the full game: its addresses, offsets from full/names.txt."""
  global BASE, WS, PICTURES, SPRITES, FONT
  BASE, WS = 0xA000, 0x19B50
  names = os.path.join(os.path.dirname(__file__), '..', 'full', 'names.txt')
  ws = {}
  for line in open(names):
    f = line.split()
    if len(f) > 3 and f[0] == 'ws':
      ws[f[3]] = int(f[1], 0)
  PICTURES = [(n, ws[n], s, fmt) for n, _, s, fmt in PICTURES]
  PICTURES.append(('hiscore_picture', ws['hiscore_picture'], 2792, 'masked'))
  SPRITES = [(n, ws[n], c) for n, _, c in SPRITES]
  FONT = ws['font']


FONT = 0x65EC


def main():
  args = sys.argv[1:]
  if args[0] == '--full':
    full_layout()
    args = args[1:]
  d = open(args[0], 'rb').read()
  out = args[1]
  os.makedirs(out, exist_ok=True)
  for name, off, size, fmt in PICTURES:
    a = WS + off - BASE
    w, h = struct.unpack_from('<II', d, a)
    need = 8 + w * h * (2 if fmt == 'masked' else 1)
    # The field may have up to 3 bytes of padding after the picture.
    assert w % 4 == 0 and need <= size < need + 4, (name, w, h, need, size)
    if fmt == 'rect':
      rows = [[(c, True) for c in d[a + 8 + y * w:a + 8 + (y + 1) * w]]
              for y in range(h)]
    else:
      rows, _ = masked_rows(d, a + 8, w, h)
    png(os.path.join(out, name + '.png'), w, h, rows)
    print('%-18s %-6s %3d x %3d' % (name, fmt, w, h))
  for name, off, n in SPRITES:
    a = WS + off - BASE
    rows = [[] for _ in range(12)]
    for i in range(n):
      r, a = masked_rows(d, a, 12, 12)
      for y in range(12):
        rows[y] += r[y]
    png(os.path.join(out, name + '.png'), 12 * n, 12, rows)
    print('%-18s sprite12 x %d' % (name, n))
  a = WS + FONT - BASE
  rows = [[] for _ in range(7)]
  for i in range(45):
    r, a = masked_rows(d, a, 8, 7)
    for y in range(7):
      rows[y] += r[y]
  png(os.path.join(out, 'font.png'), 8 * 45, 7, rows)
  print('font               8 x 7 x 45')


if __name__ == '__main__':
  main()
