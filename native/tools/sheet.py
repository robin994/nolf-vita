#!/usr/bin/env python3
"""Riunisce gli scatti di rd_Present in un solo PNG (3 per riga): sheet.py OUT.png SHOT.bmp..."""
import struct, sys, zlib
out, fs = sys.argv[1], sys.argv[2:]
W, H, C = 480, 272, 3; rows = (len(fs) + C - 1) // C
img = [bytearray(W * C * 3) for _ in range(H * rows)]
for i, f in enumerate(fs):
    d = open(f, "rb").read()[54:]
    for y in range(H):
        r = d[(H - 1 - y) * W * 3:(H - y) * W * 3]
        if len(r) < W * 3: continue
        o = bytearray(r); o[0::3], o[2::3] = r[2::3], r[0::3]
        img[i // C * H + y][i % C * W * 3:(i % C + 1) * W * 3] = o
raw = b"".join(b"\0" + bytes(r) for r in img)
def ch(t, b): return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
open(out, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", W * C, H * rows, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw)) + ch(b"IEND", b""))
print("scatti:", len(fs), out)
