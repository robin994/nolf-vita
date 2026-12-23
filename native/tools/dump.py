#!/usr/bin/env python3
"""Legge un psp2dmp della console: dump.py DUMP ELF -> thread caduto, registri e chiamate sullo stack."""
import gzip, struct, subprocess, sys
b = open(sys.argv[1], "rb").read(); b = gzip.decompress(b) if b[:2] == b"\x1f\x8b" else b
u = lambda o, n=1: struct.unpack_from("<%dI" % n, b, o)
po, pn = u(28)[0], struct.unpack_from("<H", b, 44)[0]; P = [u(po + 32 * i, 8) for i in range(pn)]; N = {}
for p in P:
    if p[0] != 4: continue
    o, e = p[1], p[1] + p[4]
    while o + 12 <= e:
        ns, ds, t = u(o, 3); d = o + 12 + (ns + 3 & ~3); N[t] = d; o = d + (ds + 3 & ~3)
def mem(a, n=4):
    for p in P:
        if p[0] == 1 and p[2] <= a and a + n <= p[2] + p[4]: return b[p[1] + a - p[2]:][:n]
T = {}; o = N[0x1003]; n = u(o + 4)[0]; o += 8
for _ in range(n): s = u(o)[0]; T[u(o + 4)[0]] = (b[o + 8:o + 40].split(b"\0")[0].decode(), u(o + 0x74)[0], u(o + 0x9C)[0]); o += s
R = {}; o = N[0x1004]; n = u(o + 4)[0]; o += 8
for _ in range(n): s = u(o)[0]; R[u(o + 4)[0]] = u(o + 8, 16); o += s
M = []; o = N[0x1005]; n = u(o + 4)[0]; o += 8
for _ in range(n):
    k = u(o + 0x4C)[0]; nm = b[o + 0x24:o + 0x44].split(b"\0")[0].decode("latin-1"); o += 0x50
    for i in range(k): M.append((nm, i + 1, u(o + 8)[0], u(o + 12)[0])); o += 0x14
    o += 0x10
d = open(sys.argv[2], "rb").read(); eo, en = struct.unpack_from("<I", d, 28)[0], struct.unpack_from("<H", d, 44)[0]
X = next(q for q in (struct.unpack_from("<8I", d, eo + 32 * i) for i in range(en)) if q[0] == 1 and q[6] & 1)
main = M and max((m for m in M if m[1] == 1), key=lambda m: m[3])
def where(a):
    for m in M:
        if m[2] <= a < m[2] + m[3]:
            if m[:2] != main[:2]: return "%s@%d + 0x%x" % (m[0], m[1], a - m[2])
            r = subprocess.run(["arm-vita-eabi-addr2line", "-Cfsie", sys.argv[2], hex((a & ~1) - m[2] + X[2])], capture_output=True, text=True).stdout.split("\n")
            return " < ".join("%s %s" % x for x in zip(r[::2], r[1::2]))
for i, (nm, why, pc) in T.items():
    if why in (0, 1, 2) or i not in R: 
        if why not in (0x30002, 0x30003, 0x30004, 0x20003): continue
    r = R[i]; print("THREAD", nm, "motivo 0x%x" % why); print(" ", " ".join("r%d=%08x" % x for x in enumerate(r)))
    print("  PC", where(r[15])); print("  LR", where(r[14])); k = 0
    for j in range(0, 0x3000, 4):
        w = mem(r[13] + j)
        if not w: break
        w = struct.unpack("<I", w)[0]; s = where(w - 4) if w & 1 else None
        if s and "@" not in s: print("  +%x %s" % (j, s[:150])); k += 1
        if k > 28: break
