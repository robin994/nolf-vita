#!/usr/bin/env python3
"""sfo.py FILE CHIAVE TESTO: cambia un testo di un param.sfo, se entra nello spazio che ha."""
import struct, sys
p, key, text = sys.argv[1:]; b = bytearray(open(p, "rb").read()); k, d, n = struct.unpack_from("<3I", b, 8); v = text.encode() + b"\0"
for i in range(n):
    e = 20 + 16 * i; ko, _, l, m, do = struct.unpack_from("<HHIII", b, e)
    if b[k + ko:b.index(0, k + ko)].decode() != key: continue
    if len(v) > m: sys.exit("troppo lungo")
    b[d + do:d + do + m] = v.ljust(m, b"\0"); struct.pack_into("<I", b, e + 4, len(v)); open(p, "wb").write(b); sys.exit()
sys.exit("manca " + key)
