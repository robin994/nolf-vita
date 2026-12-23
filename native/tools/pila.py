#!/usr/bin/env python3
"""Traduce le righe PILA di un registro della console: pila.py REGISTRO ELF. La console carica il programma a un indirizzo
diverso ogni volta: la base è lo spostamento con cui più indirizzi seguono davvero una chiamata."""
import re, struct, subprocess, sys
A = [int(x, 16) & ~1 for l in re.findall(r"(?m)^PILA(.*)", open(sys.argv[1], errors="replace").read()) for x in l.split()]
d = open(sys.argv[2], "rb").read(); o, n = struct.unpack_from("<I", d, 28)[0], struct.unpack_from("<H", d, 44)[0]
P = [struct.unpack_from("<8I", d, o + 32 * i) for i in range(n)]; T = next(p for p in P if p[0] == 1 and p[6] & 1)
def call(v):
    k = v - T[2] + T[1]
    if not T[1] + 4 <= k < T[1] + T[4]: return False
    a, b = struct.unpack_from("<HH", d, k - 4)
    return (a & 0xF800) == 0xF000 and (b & 0xC000) == 0xC000 or (b & 0xFF87) == 0x4780
s = sorted(((sum(call(v - x) for v in A), x) for x in range(-0x400000, 0x400000, 0x1000)), reverse=True); B = s[0][1]
print("base %+x: %d di %d indirizzi (secondo %d)" % (B, s[0][0], len(A), s[1][0]))
K = ["0x%x" % (v - B - 2) for v in A if call(v - B)]
r = subprocess.run(["arm-vita-eabi-addr2line", "-Cfse", sys.argv[2]], input="\n".join(K), capture_output=True, text=True).stdout.split("\n")
Q = iter(zip(r[::2], r[1::2]))
for l in open(sys.argv[1], errors="replace"):
    if l.startswith("THREAD"): print("\n" + l.strip())
    elif l.startswith("PILA"):
        for x in l[4:].split():
            if call((int(x, 16) & ~1) - B): f, w = next(Q); print("  ", f[:70], w)
