#!/usr/bin/env python3
"""I testi delle lingue per il pacchetto: lang.py USCITA. Unisce i testi del port (assets/lang) a quelli delle
edizioni tradotte del gioco (build/lingue/<codice>.dll, le CRes.dll: non fanno parte della repo). Senza quelle resta l'inglese."""
import os, struct, sys
N = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); D = N + "/../build/lingue"; O = sys.argv[1]; os.makedirs(O, exist_ok=True)
def strings(b):
    pe = struct.unpack_from("<I", b, 60)[0]; so = pe + 24 + struct.unpack_from("<H", b, pe + 20)[0]
    secs = [struct.unpack_from("<4I", b, so + 40 * i + 8) for i in range(struct.unpack_from("<H", b, pe + 6)[0])]
    off = lambda r: next(r - va + rp for vs, va, rs, rp in secs if va <= r < va + max(vs, rs)); R = off(struct.unpack_from("<I", b, pe + 24 + 96 + 16)[0])
    ents = lambda o: [struct.unpack_from("<2I", b, o + 16 + 8 * i) for i in range(sum(struct.unpack_from("<2H", b, o + 12)))]
    out = {}
    for t, o in ents(R):
        if t != 6: continue
        for i, o2 in ents(R + (o & 0x7fffffff)):
            p = off(struct.unpack_from("<I", b, R + ents(R + (o2 & 0x7fffffff))[0][1])[0])
            for k in range(16):
                l = struct.unpack_from("<H", b, p)[0]; p += 2
                if l: out[(i - 1) * 16 + k] = b[p:p + 2 * l].decode("utf-16le")
                p += 2 * l
    return out
for f in sorted(os.listdir(N + "/assets/lang")):
    c = f[:-4]; own = dict(l.rstrip("\n").split("\t", 1) for l in open(f"{N}/assets/lang/{f}", encoding="utf-8")); s = {}
    if c != "en":
        if not os.path.exists(f"{D}/{c}.dll"): continue
        s = strings(open(f"{D}/{c}.dll", "rb").read())
    s = {i: t.replace("\\", "\\\\").replace("\r", "").replace("\n", "\\n").replace("\t", "\\t") for i, t in s.items() if i < 31000}; s.update((int(i), t) for i, t in own.items())
    open(f"{O}/{c}.txt", "w", encoding="utf-8", newline="").write("".join(f"{i}\t{s[i]}\n" for i in sorted(s))); print(c, len(s), end="  ")
print()
