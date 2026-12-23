#!/usr/bin/env python3
"""Testi dei menu aggiunti dal progetto moderno (src/modern/cres/p*.rc): cres.py USCITA. La libreria del gioco originale non li ha."""
import glob, os, re, sys
N = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); ids, rows = {}, {}
for f in sorted(glob.glob(N + "/src/modern/cres/p*.h")): ids.update((a, int(b)) for a, b in re.findall(r"#define\s+(IDS_\w+)\s+(\d+)", open(f, encoding="latin-1").read()))
for f in sorted(glob.glob(N + "/src/modern/cres/p*.rc")):
    for a, b in re.findall(r'^\s+(IDS_\w+),?\s+"((?:[^"]|"")*)"', open(f, encoding="latin-1").read(), re.M): rows[ids[a]] = b.replace('""', '\\"')
t = "".join('\t{ %d, "%s" },\n' % (i, rows[i]) for i in sorted(rows)); o = sys.argv[1]
if not os.path.exists(o) or open(o).read() != t: open(o, "w").write(t)
print(len(rows), "testi, senza testo:", [a for a, i in ids.items() if i not in rows])
