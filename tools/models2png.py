#!/usr/bin/env python3
"""models2png.py -- draw the Magnetoids 3D models as PNG files.

Each object record in the object table (ws+&2A4) holds its model: the
vertices at +&D4, (x, y, z) integer triples ending &80000000, and the face
list at the offset in +&14, 12 bytes a face: four vertex bytes, a word
with the colour in its low byte, and a light factor. This tool draws each
distinct model once, flat-shaded from the front and from behind, with the game's shades
table: 28 colours, colour c 23 two-pixel halfwords at shades + 48c,
darkest to lightest. Faces are sorted far to near and back faces are skipped, as in
the game; the shading uses the face normal rather than the game's light
factor, so the brightness is only close to the game's. Colour &17, the
exhaust, is drawn mid-grey.

The output holds the original art, so git ignores *.png.

Usage: models2png.py proggy.bin OUTDIR
       models2png.py --full maincode.bin OUTDIR
"""
import math
import os
import struct
import sys

from pics2png import png

SIZE = 160


def layout(full):
  """(load address, r12, shades offset) for the demo or the full game."""
  if full:
    return 0xA000, 0x19B50, 0x112C
  return 0x825C, 0x17704, 0xCF0


def models(d, base, ws):
  """Yield (index, type, vertices, faces) for each distinct model."""
  seen = set()
  o = ws + 0x2A4 - base
  i = 0
  while True:
    r = struct.unpack_from('<I', d, o)[0]
    o += 4
    if r == 0x80000000:
      return
    verts = []
    q = r + 0xD4
    while struct.unpack_from('<I', d, q)[0] != 0x80000000:
      verts.append(struct.unpack_from('<3i', d, q))
      q += 12
    faces = []
    q = r + struct.unpack_from('<I', d, r + 0x14)[0]
    while struct.unpack_from('<I', d, q)[0] != 0x80000000:
      v = d[q:q + 4]
      if max(v) >= len(verts):
        break
      faces.append((v, d[q + 4]))
      q += 12
    key = bytes(d[r + 0xD4:q])
    if key not in seen:
      seen.add(key)
      yield i, d[r + 0x18], verts, faces
    i += 1


def draw(verts, faces, colour_of, yaw):
  """Flat-shaded picture of one model: rows of (byte, opaque)."""
  yaw, pitch = math.radians(yaw), math.radians(25)
  cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
  pts = []
  for x, y, z in verts:
    x, z = x * cy - z * sy, x * sy + z * cy
    y, z = y * cp - z * sp, y * sp + z * cp
    pts.append((x, -y, z))
  # Scale to the vertices the faces use: a model can carry a lone point,
  # such as a gun position, far outside its shape.
  used = {k for v, _ in faces for k in v}
  r = max(math.sqrt(x * x + y * y + z * z)
          for k, (x, y, z) in enumerate(pts) if k in used) or 1
  dist = 3 * r
  scr = [(SIZE / 2 + x * SIZE * 1.1 / (z + dist), SIZE / 2 + y * SIZE * 1.1 / (z + dist))
         for x, y, z in pts]
  img = [[(0, False)] * SIZE for _ in range(SIZE)]
  order = sorted(faces, key=lambda f: -sum(pts[k][2] for k in f[0]))
  for v, c in order:
    p = [scr[k] for k in v]
    area = sum(p[k][0] * p[(k + 1) % 4][1] - p[(k + 1) % 4][0] * p[k][1]
               for k in range(4))
    if area <= 0:
      continue
    a, b, e = (pts[k] for k in v[:3])
    u = [b[k] - a[k] for k in range(3)]
    w = [e[k] - a[k] for k in range(3)]
    n = (u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2],
         u[0] * w[1] - u[1] * w[0])
    ln = math.sqrt(sum(k * k for k in n)) or 1
    light = (-0.4 * n[0] - 0.5 * n[1] - 0.77 * n[2]) / ln
    shade = max(0, min(22, round(11 + 11 * light)))
    fill(img, p, (colour_of(c, shade), True))
  return img


def fill(img, p, px):
  """Scan-convert the polygon p (screen points) into img."""
  ys = [y for _, y in p]
  for y in range(max(0, int(min(ys))), min(SIZE, int(max(ys)) + 1)):
    yc = y + 0.5
    xs = []
    for k in range(len(p)):
      (x0, y0), (x1, y1) = p[k], p[(k + 1) % len(p)]
      if (y0 <= yc) != (y1 <= yc):
        xs.append(x0 + (yc - y0) * (x1 - x0) / (y1 - y0))
    xs.sort()
    for j in range(0, len(xs) - 1, 2):
      for x in range(max(0, int(xs[j] + 0.5)), min(SIZE, int(xs[j + 1] + 0.5))):
        img[y][x] = px


def main():
  args = sys.argv[1:]
  full = args[0] == '--full'
  if full:
    args = args[1:]
  d = open(args[0], 'rb').read()
  out = args[1]
  os.makedirs(out, exist_ok=True)
  base, ws, shades = layout(full)

  def colour_of(c, shade):
    if c == 23:
      return 0x6B                # exhaust: a grey
    return d[ws + shades - base + 48 * c + 2 * shade]

  for i, t, verts, faces in models(d, base, ws):
    name = 'object%02d_type%02X' % (i, t)
    front = draw(verts, faces, colour_of, 35)
    back = draw(verts, faces, colour_of, 215)
    png(os.path.join(out, name + '.png'), 2 * SIZE, SIZE,
        [a + b for a, b in zip(front, back)])
    print('%-18s %3d vertices %3d faces' % (name, len(verts), len(faces)))


if __name__ == '__main__':
  main()
