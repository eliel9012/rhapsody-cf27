#!/usr/bin/env python3
"""xpm2tiff.py IN.xpm OUT.tiff  -- the application icon, from Links' own XPM
(GPL), as an uncompressed RGBA TIFF."""
import re, struct, sys

rows = re.findall(r'"([^"]*)"', open(sys.argv[1], encoding='latin-1').read())
w, h, n, cpp = map(int, rows[0].split()[:4])
colours = {}
for line in rows[1:n + 1]:
    key, spec = line[:cpp], line[cpp:]
    value = spec.split()[spec.split().index('c') + 1]
    if value.lower() == 'none':
        colours[key] = bytes(4)
    elif value.startswith('#'):
        v, d = value[1:], (len(value) - 1) // 3
        colours[key] = bytes(int(v[i * d:i * d + 2], 16) for i in range(3)) + b'\xff'
    else:
        g = {'black': 0, 'white': 255}.get(value.lower(), 128)
        colours[key] = bytes((g, g, g, 255))
data = b''.join(colours[r[i:i + cpp]] for r in rows[n + 1:n + 1 + h]
                for i in range(0, w * cpp, cpp))
tags = [(256, 3, 1, w), (257, 3, 1, h), (258, 3, 4, 0), (259, 3, 1, 1),
        (262, 3, 1, 2), (273, 4, 1, 0), (277, 3, 1, 4), (278, 3, 1, h),
        (279, 4, 1, len(data)), (284, 3, 1, 1), (338, 3, 1, 1)]
bits_at = 8 + 2 + 12 * len(tags) + 4
data_at = bits_at + 8
ifd = struct.pack('>H', len(tags))
for tag, kind, count, value in tags:
    value = {258: bits_at, 273: data_at}.get(tag, value)
    field = struct.pack('>HH', value, 0) if kind == 3 and count == 1 else struct.pack('>I', value)
    ifd += struct.pack('>HHI', tag, kind, count) + field
open(sys.argv[2], 'wb').write(b'MM\0*' + struct.pack('>I', 8) + ifd + bytes(4)
                              + struct.pack('>4H', 8, 8, 8, 8) + data)
