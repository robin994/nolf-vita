#!/usr/bin/env python3
"""Filtro IR di nolfcc: allineamento dei float. Il gioco legge float a indirizzi qualsiasi, ma quasi sempre sono allineati,
e solo così l'ARM li carica direttamente (vldr) nei registri giusti. Ogni accesso ha un numero stabile (funzione + posizione).
  NOLF_ALIGN=profile   ogni accesso chiama nolf_al (platform/align.c), che annota in align.bin se l'indirizzo è allineato
  altrimenti           diventano "align 4" gli accessi elencati in native/align.dat: eseguiti nella campagna e mai disallineati
  align.py -m USCITA align.bin...   unisce i profili in align.dat"""
import os, re, struct, sys, zlib
DAT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + "/align.dat"
if sys.argv[1:2] == ["-m"]:
    st = {}
    for f in sys.argv[3:]:
        b = open(f, "rb").read(); b = b[:len(b) // 8 * 8]
        for i, s in struct.iter_unpack("<II", b): st[i] = st.get(i, 0) | s
    ok = sorted(i for i, s in st.items() if s == 1); open(sys.argv[2], "wb").write(struct.pack(f"<{len(ok)}I", *ok))
    print(f"accessi eseguiti {len(st)}, sempre allineati {len(ok)}, a volte no {sum(s & 2 > 0 for s in st.values())}"); sys.exit()
ir = sys.stdin.read(); prof = os.environ.get("NOLF_ALIGN") == "profile"
d = open(DAT, "rb").read() if os.path.exists(DAT) else b""; ok = set(struct.unpack(f"<{len(d) // 4}I", d))
A = re.compile(r"^  (?:%\S+ = (?:tail )?load|store) (?:volatile )?(?:float|double)[ ,].*?ptr (.+), align 1(?=[,\n])", re.M)
def fn(m):
    name, body = m[2], m[3]; loc = set(re.findall(r"^  (%\S+) = alloca", body, re.M))
    n = len(A.findall(body)); risky = re.search(r"packet|message|stream|parse", name, re.I); k = -1
    def acc(x):
        nonlocal k
        k += 1; four = x[0][:-1] + "4"
        if x[1] in loc: return four
        if risky: return x[0]
        i = zlib.crc32(f"{name}|{n}|{k}".encode()) or 1
        return f"  call void @nolf_al(i32 {i}, ptr {x[1]})\n{x[0]}" if prof else four if i in ok else x[0]
    return m[1] + A.sub(acc, body) + "}\n"
ir = re.sub(r'^(define [^\n]*?@("[^"]+"|[\w.$]+)\([^\n]*\{\n)(.*?)^\}\n', fn, ir, flags=re.S | re.M)
sys.stdout.write(ir + ("\ndeclare void @nolf_al(i32, ptr)\n" if prof else ""))
