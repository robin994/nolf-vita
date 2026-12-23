#!/usr/bin/env python3
"""Tempi per livello da un registro della console: tempi.py [REGISTRO]. Per ogni livello il momento più lento, in ms."""
import re, sys, os
f = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__)) + "/../../build/vita/ultimo.log"
p = re.split(r"auto: livello (\S+)", open(f, errors="replace").read())
K = [("fotogr", r"fotogramma ([\d.]+)"), ("server", r"server ([\d.]+)"), ("scena", r"scena ([\d.]+)"), ("core", r"attesa core ([\d.]+)"), ("visib", r"visibilità ([\d.]+)"),
     ("cielo", r"cielo ([\d.]+)"), ("mondo", r"mondo ([\d.]+)"), ("oggetti", r"oggetti ([\d.]+)"), ("nodi", r"nodi ([\d.]+)"), ("vertici", r"vertici ([\d.]+)\)"), ("interf", r"interfaccia ([\d.]+)"),
     ("movim", r"movimento ([\d.]+)"), ("camera", r"camera ([\d.]+)"), ("disegno", r"disegno ([\d.]+)"), ("dopo", r"dopo ([\d.]+)")]
print("livello  fps min/med  " + " ".join(f"{k:>7}" for k, _ in K))
for l, t in zip(p[1::2], p[2::2]):
    R = []
    for b in re.split(r"(?m)^shot ", t.split("auto: uscita")[0])[1:]:
        m = re.match(r"\d+: (\d+) fotogrammi in (\d+) ms", b); v = [re.search(r, b) for _, r in K]
        if m and int(m[2]) < 7000 and v[2] and float(v[2][1]) > 1: R.append([float(x[1]) if x else 0 for x in v])
    if R:
        q = sorted(1000 / r[0] for r in R); w = max(R); print(f"{l:7} {q[0]:5.0f}/{q[len(q)//2]:3.0f}    " + " ".join(f"{x:7.1f}" for x in w))
