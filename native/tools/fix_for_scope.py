#!/usr/bin/env python3
"""Lo scope dei for di VC6: la variabile dichiarata nel for vive fino alla fine
del blocco che lo contiene. Legge gli errori "use of undeclared identifier" di
clang da un log e sposta la dichiarazione prima del for interessato.
  fix_for_scope.py LOG"""
import re, sys, collections
todo = collections.defaultdict(set)
for l in open(sys.argv[1], errors="replace"):
    m = re.match(r"(/\S+?):(\d+):\d+: error: use of undeclared identifier '(\w+)'", l)
    if m: todo[m[1]].add((int(m[2]), m[3]))
for f, uses in todo.items():
    lines = open(f, encoding="latin-1").read().split("\n"); hoist = {}
    for ln, name in sorted(uses):
        pat = re.compile(r"\bfor(\s*)\(\s*((?:unsigned\s+)?\w+(?:\s*\*)?)\s*\b(" + name + r")\b\s*(=|;)")
        depth = 0
        for k in range(ln - 2, max(-1, ln - 500), -1):
            t = re.sub(r"//.*|\"(\\.|[^\"])*\"|'(\\.|[^'])'", "", lines[k]); m = pat.search(t)
            for ch in reversed(t[m.end():] if m else t):
                depth += (ch == "}") - (ch == "{" and depth > 0)
            if m and depth <= 0: hoist.setdefault(k, set()).add((m[2], name)); break
        else: print("MANUALE %s:%d %s" % (f, ln, name))
    for k, hs in sorted(hoist.items(), reverse=True):
        for typ, name in hs:
            prev = next((lines[j].strip() for j in range(k - 1, -1, -1) if lines[j].strip()), "")
            if re.search(r"(\)|else)$", prev) and re.match(r"(if|else|while|for)\b", prev): print("MANUALE corpo senza graffe %s:%d" % (f, k + 1)); continue
            ind = re.match(r"\s*", lines[k])[0]
            new = re.sub(r"\bfor(\s*)\(\s*" + re.escape(typ) + r"\s*\b" + name + r"\b", r"for\1(" + name, lines[k], count=1)
            lines[k] = "%s%s %s; // NOLFSRC_VITA: scope dei for di VC6\n%s" % (ind, typ, name, new)
    open(f, "w", encoding="latin-1").write("\n".join(lines))
    print(f.split("/src/")[-1], len(hoist))
