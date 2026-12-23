#!/usr/bin/env python3
"""Legge prof.bin: profilo.py FILE ELF [PRIMO ULTIMO blocco da 5 s] [righe]"""
import struct, subprocess, sys
d = open(sys.argv[1], "rb").read(); elf = sys.argv[2]; lo, hi = (int(x) for x in (sys.argv[3:5] or ["-3", "0"])); n = int(sys.argv[5]) if len(sys.argv) > 5 else 60
B = []; i = 0
while i + 16 <= len(d):
    m, a, t, k = struct.unpack_from("<4I", d, i); assert m == 0x50524f46; B.append((a, t, struct.unpack_from(f"<{k*3}I", d, i + 16))); i += 16 + k * 12
print(len(B), "blocchi"); S = {}; tot = 0
for a, t, v in B[lo:hi or None]:
    tot += t
    for j in range(0, len(v), 3): x = S.setdefault(v[j], [0, 0]); x[0] += v[j + 1]; x[1] += v[j + 2]
sym = {}
nm = subprocess.run(["arm-vita-eabi-nm", "-C", elf], capture_output=True, text=True, errors="replace").stdout
for l in nm.splitlines():
    p = l.split(" ", 2)
    if len(p) == 3 and p[0] and p[1] in "tTwW": sym.setdefault(int(p[0], 16) & ~1, p[2])
base = B[0][0] - [int(l.split()[0], 16) for l in nm.splitlines() if l.endswith(" __cyg_profile_func_enter")][0]; base &= ~1
nome = lambda a: sym.get((a - base) & ~1, hex(a - base))[:95]
for t, c in (("SUA", 0), ("COMPRESA", 1)):
    print(t)
    for a, x in sorted(S.items(), key=lambda z: -z[1][c])[:n]: print(f"{100*x[0]/tot:6.2f} {100*x[1]/tot:6.2f}  {nome(a)}")
