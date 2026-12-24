#!/usr/bin/env python3
"""Makes src/port/kanji.inc: the 12 x 12 characters of JIS X 0208 for playing in
Japanese without a System Card. Source: the Shinonome font (public domain), in the
form plan9port has it: https://github.com/9fans/plan9port/tree/master/font/shinonome
Usage: make_kanji.py FOLDER_WITH_k12_FILES > src/port/kanji.inc"""
import base64, os, sys

def subfont(data):
    packed = data[:11] == b'compressed\n'; at = 11 if packed else 0
    depth, x0, y0, x1, y1 = data[at:at + 60].split(); at += 60
    x0, y0, x1, y1 = map(int, (x0, y0, x1, y1)); wide = (x1 + 7) // 8 - x0 // 8
    if packed:
        rows = b''; y = y0
        while y < y1:
            end, size = (int(v) for v in data[at:at + 24].split()); at += 24; part, stop, out = data[at:at + size], 0, bytearray()
            while stop < len(part):
                c = part[stop]; stop += 1
                if c & 0x80: n = (c & 0x7F) + 1; out += part[stop:stop + n]; stop += n
                else:
                    n, back = (c >> 2) + 3, ((c & 3) << 8 | part[stop]) + 1; stop += 1
                    for _ in range(n): out.append(out[-back])
            at += size; rows += bytes(out); y = end
    else: rows = data[at:at + wide * (y1 - y0)]; at += wide * (y1 - y0)
    n, height, ascent = (int(v) for v in data[at:at + 36].split()); at += 36
    info = [data[at + 6 * i:at + 6 * i + 6] for i in range(n + 1)]; out = []
    for i in range(n):
        left, top, bottom, right = info[i][0] | info[i][1] << 8, info[i][2], info[i][3], info[i + 1][0] | info[i + 1][1] << 8; glyph = [0] * 12
        for y in range(top, min(bottom, 12)):
            for x in range(left, min(right, left + 12)):
                if depth == b'k1' or depth == b'0':
                    if rows[y * wide + x // 8] >> (7 - x % 8) & 1: glyph[y] |= 0x800 >> (x - left)
        out.append(glyph)
    return out

glyphs = {}; folder = sys.argv[1]
for line in open(os.path.join(folder, 'k12.font')):
    f = line.split()
    if len(f) != 3: continue
    for i, g in enumerate(subfont(open(os.path.join(folder, f[2]), 'rb').read())):
        if any(g): glyphs[int(f[0], 16) + i] = g
bits, have, want = '', 0, 0
for row in [*range(1, 9), *range(16, 85)]:
    for cell in range(1, 95):
        g = [0] * 12
        try: g = glyphs.get(ord(bytes((row + 0xA0, cell + 0xA0)).decode('euc_jp')), g); want += 1; have += any(g)
        except UnicodeDecodeError: pass
        bits += ''.join(f'{r:012b}' for r in g)
data = int(bits, 2).to_bytes(len(bits) // 8, 'big'); text = base64.b64encode(data).decode()
print('// The Shinonome font, 12 x 12 dots, public domain. Made by tools/make_kanji.py: JIS rows 1 to 8 and 16 to 84,\n// 94 characters each, 18 bytes a character, in base64.')
for i in range(0, len(text), 150): print('"' + text[i:i + 150] + '"')
print(f'{have} of {want} characters', file=sys.stderr)
