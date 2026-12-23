#!/usr/bin/env python3
"""Funzioni eseguite mentre il server lavora in parallelo al disegno: corse.py ELF corse.bin...
Build con NOLF_CORSE=1 tools/profilo.sh. Elenca quelle di entrambi i thread e quelle del motore sul principale."""
import struct, subprocess, sys
sym = {}
for l in subprocess.run(["arm-vita-eabi-nm", sys.argv[1]], capture_output=True, text=True).stdout.splitlines():
    p = l.split(" ", 2)
    if len(p) == 3 and p[0] and p[1] in "tTwW": sym.setdefault(int(p[0], 16) & ~1, p[2])
rev = {v: k for k, v in sym.items()}; F = {}
for f in sys.argv[2:]:
    d = struct.unpack("<%dI" % (16384 * 3 + 1), open(f, "rb").read()); b = (d[0] & ~1) - rev["nolf_corse_dump"]
    for i in range(1, len(d), 3):
        if d[i]: n = sym.get((d[i] - b) & ~1, hex(d[i])); x = F.setdefault(n, [0, 0]); x[0] |= d[i + 1]; x[1] = x[1] or (d[i + 2] - b if d[i + 2] else 0)
r = lambda n: n.startswith(("_Z", "nolf_"))
where = subprocess.run(["arm-vita-eabi-addr2line", "-Cfs", "-e", sys.argv[1]] + [hex(max(v[1] - 2, 0)) for v in F.values()], capture_output=True, text=True, errors="replace").stdout.splitlines()
da = {n: where[i * 2][:46] + " " + where[i * 2 + 1] for i, n in enumerate(F)}
print("ENTRAMBI"); [print("  ", n[:88], "<-", da[n]) for n, v in sorted(F.items()) if v[0] == 3]
print("SOLO PRINCIPALE, motore e gioco"); [print("  ", n[:88], "<-", da[n]) for n, v in sorted(F.items()) if v[0] == 1 and not r(n)]
print("server:", sum(v[0] == 2 for v in F.values()))
