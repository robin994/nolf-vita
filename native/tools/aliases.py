#!/usr/bin/env python3
"""Applica al motore gli alias e le vtable della ricostruzione (aliases.rsp e
vtables.txt), portando i nomi x86 a quelli ARM: sull'ARM di Windows ogni
convenzione di chiamata è __cdecl, quindi cambia solo quella lettera.

  aliases.py OUTDIR ALIASES.RSP VTABLES.TXT OGGETTI...

Scrive OUTDIR/aliases.ld (simbolo = bersaglio), OUTDIR/vtables.s e un rapporto
con gli alias da controllare a mano (firme con float/int diversi)."""
import collections, os, re, subprocess, sys
out, rsp, vt, objs = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
NM = os.environ.get("NOLF_LLVM", "/opt/homebrew/opt/llvm@18/bin") + "/llvm-nm"

def canon(n):
    """Nome indipendente dalla convenzione di chiamata."""
    if n.startswith("_") and not n.startswith("__aeabi"): return n[1:]   # C: x86 premette "_"
    # funzioni membro: accesso, cv di this, convenzione; statiche/globali: accesso, convenzione
    n = re.sub(r"(@@|@)([AIQEMUBJRFNV])([A-D])([A-M])(?=[A-Z?_@0-9])", lambda m: m[1] + m[2] + m[3] + "#", n, count=0) if n.startswith("?") else n
    n = re.sub(r"@@([YCKS])([A-M])(?=[A-Z?_@0-9])", r"@@\1#", n)
    n = re.sub(r"P([68])([A-M])(?=[A-Z?_@0-9])", r"P\1#", n)
    return n

defined, undefined, data = {}, {}, set()
r = subprocess.run([NM, "-A"] + objs, capture_output=True, text=True).stdout
for l in r.splitlines():
    p = l.rsplit(": ", 1)[1].split(None, 2)
    if len(p) == 2: undefined.setdefault(p[1], set()).add(l.split(":")[0].rsplit("/", 1)[-1])
    elif p[1] in "TWVBDRCtdbr" and len(p) == 3:
        if p[1].isupper(): defined.setdefault(p[2], p[1])
canon_def = collections.defaultdict(list)
TMPL = re.compile(r"^\?\?\$(\w+)@(?:(?:PA|AB|AA|PB)?(?:[VU]\w+@@|_?[A-Z]))+@(?=\w)")
for d in defined:
    canon_def[canon(d)].append(d)
    # VC6 non mette gli argomenti dei membri template nel nome
    if d.startswith("??$"):
        t = TMPL.sub(r"?\1@", d)
        t = re.sub(r"^\?\?\$(\w+)@.*?@@(?=Y)", r"?\1@@", t)
        if t != d: canon_def[canon(t)].append(d)
canon_und = collections.defaultdict(list)
for u in undefined: canon_und[canon(u)].append(u)
al = [l.strip()[len("/ALTERNATENAME:"):].split("=", 1) for l in open(rsp) if l.startswith("/ALTERNATENAME:")]
amap = {canon(a): b for a, b in al}

vts, cur, skip = [], None, False
for l in open(vt):
    if l.startswith("%ifdef"): skip = "NOLFSRC_MODERN" not in l; continue
    if l.startswith("%else"): skip = not skip; continue
    if l.startswith("%endif"): skip = False; continue
    if skip: continue
    if l.startswith("vtable "): cur = [l.split()[1], []]; vts.append(cur)
    elif l.startswith("    ") and l.strip() and not l.strip().startswith("#"): cur[1].append(l.split()[0])

strings = {"??_C@_00A@?$AA@": ("nolf_str_empty", ""), "??_C@_02NGAF@wb?$AA@": ("nolf_str_wb", "wb")}
def resolve(n, seen=()):
    if n in strings: return strings[n][0]
    if n == "__purecall": return "_purecall"
    c = canon(n)
    if c in canon_def: return canon_def[c][0]
    if c in amap and c not in seen: return resolve(amap[c], seen + (c,))
    return None

def sig(n):
    m = re.search(r"@@(?:[A-Z][A-D]|[YCKS])#(.*)$", canon(n)); return m[1] if m else ""
def fl(s): return re.sub(r"[^MN]", "", re.sub(r"[VUPQA]*[?A-Za-z0-9_$]+@@", "", s))

lines, review, missing = [], [], []
vtnames = {canon(v[0]) for v in vts}
for u in sorted(undefined):
    if u in defined or canon(u) in vtnames: continue
    t = resolve(u)
    if t:
        lines.append((u, t))
        if fl(sig(u)) != fl(sig(t)): review.append((u, t))
    elif u.startswith("?") or u not in (): missing.append(u)

os.makedirs(out, exist_ok=True)
asm = [".syntax unified", ".section .rodata.nolf_vtables,\"a\",%progbits", ".p2align 2"]
q = lambda s: '"%s"' % s
for sym, text in strings.values(): asm += [".globl " + sym, sym + ": .asciz \"%s\"" % text, ".p2align 2"]
vmiss = []
for name, slots in vts:
    asm += [".globl " + q(name), ".type %s,%%object" % q(name), q(name) + ":"]
    for s in slots:
        t = resolve(s)
        if not t: vmiss.append((name, s))
        asm.append("\t.word " + (q(t) if t else "nolf_missing_slot"))
    asm.append(".size %s, .-%s" % (q(name), q(name)))
# vtable alias verso vtable generate
# quel che resta senza definizione (classi viste a meta', virtuali puri): si
# ferma dicendo il proprio nome, mai in silenzio
stub = [m for m in missing if m.startswith("?") and m not in ("??_U@YAPAXI@Z", "??_V@YAXPAX@Z", "??2@YAPAXI@Z", "??3@YAXPAX@Z")]
asm += [".text", ".thumb"]
for i, m in enumerate(stub):
    asm += [".globl " + q(m), ".type %s,%%function" % q(m), ".thumb_func", q(m) + ":", "\tldr r0, =.Lm%d" % i, "\tb nolf_missing", ".pool"]
asm += [".section .rodata.nolf_missing,\"aS\",%progbits"] + [".Lm%d: .asciz %s" % (i, q(m)) for i, m in enumerate(stub)]
open(out + "/vtables.s", "w").write("\n".join(asm) + "\n")
gen = {canon(v[0]): v[0] for v in vts}
open(out + "/aliases.txt", "w").write("".join("%s %s\n" % x for x in lines))
open(out + "/missing.txt", "w").write("".join("%s\t%s\n" % (m, ",".join(sorted(undefined[m])[:4])) for m in missing))
open(out + "/review.txt", "w").write("".join("%s\n    -> %s\n" % x for x in review))
open(out + "/vtmissing.txt", "w").write("".join("%s\t%s\n" % x for x in vmiss))
open(out + "/vtnames.txt", "w").write("".join(v[0] + "\n" for v in vts))
print("definiti %d, non definiti %d, risolti con alias %d, firme float da rivedere %d, mancanti %d, vtable %d (voci mancanti %d)" % (
    len(defined), len([u for u in undefined if u not in defined]), len(lines), len(review), len(missing), len(vts), len(vmiss)))
